// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VGS (video graphics system) scaler and rotator, V4L2 mem2mem driver
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * The VGS of the Hi3536D V100 is an offline engine: a job is a linked list of
 * register images ("nodes") in memory. The driver builds the nodes of one
 * job (scale, crop, 4:2:0 / 4:2:2 conversion, or a 90 / 180 / 270 degree
 * rotation), writes the address of the first one to the block and waits for
 * the interrupt after the last one. The OSD overlay, cover, line drawing and
 * luminance statistics functions are not used.
 *
 * No data sheet describes the registers: see hisi-vgs-regs.h for where the
 * layout comes from and for the items the first board run left open (tagged
 * UNVERIFIED).
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/mfd/syscon.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>
#include <linux/reset.h>
#include <linux/slab.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-rect.h>
#include <media/videobuf2-dma-contig.h>

#include "hisi-vgs.h"
#include "hisi-vgs-regs.h"

static const struct hisi_vgs_variant hisi_vgs_hi3536dv100 = {
	.name = "Hi3536D V100 VGS",
	/*
	 * The vendor's limits (V8): the board ran 32 x 32 to 2048 x 4096 and
	 * the hardware accepts more, but it stalls on a node it dislikes, so
	 * the driver stays inside what the vendor checks. Wider pictures need
	 * the vendor's split into stripes.
	 */
	.lim = {
		.max_width = 2048,
		.max_height = 4096,
		.max_down = 15,
		.max_up = 16,
	},
	.outstanding = VGS_OUTSTANDING_VAL,
	.misc_reg = VGS_MISC_CTRL2,
	.misc_bootram = VGS_MISC_BOOTRAM,
};

/* The chroma pairs are opaque to the engine: both orders work (board run 1), but never mixed */
static const struct hisi_vgs_fmt hisi_vgs_fmts[] = {
	{ V4L2_PIX_FMT_NV21, true, true },	/* the HiSilicon order */
	{ V4L2_PIX_FMT_NV12, true, false },
	{ V4L2_PIX_FMT_NV61, false, true },
	{ V4L2_PIX_FMT_NV16, false, false },
};

static inline u32 vgs_read(struct hisi_vgs_dev *vgs, u32 off)
{
	return readl(vgs->base + off);
}

static inline void vgs_write(struct hisi_vgs_dev *vgs, u32 off, u32 val)
{
	writel(val, vgs->base + off);
}

static inline struct hisi_vgs_ctx *file_to_ctx(struct file *file)
{
	return container_of(file_to_v4l2_fh(file), struct hisi_vgs_ctx, fh);
}

static const struct hisi_vgs_fmt *hisi_vgs_find_fmt(u32 fourcc)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(hisi_vgs_fmts); i++)
		if (hisi_vgs_fmts[i].fourcc == fourcc)
			return &hisi_vgs_fmts[i];

	return NULL;
}

static const struct hisi_vgs_fmt *hisi_vgs_pick_fmt(bool vu, bool c420)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(hisi_vgs_fmts); i++)
		if (hisi_vgs_fmts[i].vu == vu && hisi_vgs_fmts[i].c420 == c420)
			return &hisi_vgs_fmts[i];

	return &hisi_vgs_fmts[0];
}

static bool hisi_vgs_rot90(const struct hisi_vgs_ctx *ctx)
{
	return ctx->rotation == 90 || ctx->rotation == 270;
}

/*
 * 90 and 270 degrees need 4:2:0 and a picture that fits turned; 180 degrees any
 * picture
 */
static bool hisi_vgs_rot_fits(const struct hisi_vgs_ctx *ctx,
			      const struct v4l2_pix_format_mplane *src, u32 rotation)
{
	return hisi_vgs_rot_ok(rotation, hisi_vgs_find_fmt(src->pixelformat)->c420, src->width,
			       src->height, &ctx->dev->var->lim);
}

/*
 * The sizes one side of the scaler may have when the other side has @ref
 * pixels: @ref / @div (rounded up) to @ref * @mul, even, within @min..@max.
 */
static void hisi_vgs_size_range(u32 ref, u32 div, u32 mul, u32 min_size, u32 max_size, u32 *lo,
				u32 *hi)
{
	*lo = max(min_size, ALIGN(DIV_ROUND_UP(ref, div), 2));
	*hi = min(max_size, ref * mul) & ~1U;
}

/* ---------------------------------------------------------------- formats */

static void hisi_vgs_set_colorimetry(struct v4l2_pix_format_mplane *pix,
				     const struct v4l2_pix_format_mplane *src)
{
	if (src) {
		pix->colorspace = src->colorspace;
		pix->ycbcr_enc = src->ycbcr_enc;
		pix->quantization = src->quantization;
		pix->xfer_func = src->xfer_func;
		return;
	}

	/* The engine does no color conversion: keep what the application describes */
	if (!pix->colorspace || pix->colorspace >= V4L2_COLORSPACE_LAST)
		pix->colorspace = V4L2_COLORSPACE_REC709;
	if (pix->ycbcr_enc >= V4L2_YCBCR_ENC_LAST)
		pix->ycbcr_enc = V4L2_YCBCR_ENC_DEFAULT;
	if (pix->quantization > V4L2_QUANTIZATION_LIM_RANGE)
		pix->quantization = V4L2_QUANTIZATION_DEFAULT;
	if (pix->xfer_func >= V4L2_XFER_FUNC_LAST)
		pix->xfer_func = V4L2_XFER_FUNC_DEFAULT;
}

/*
 * Make @pix a format the block can produce. A CAPTURE picture has the chroma
 * order of the source (4:2:0 only when the picture is turned by 90 or 270
 * degrees) and a fixed size when it is rotated: the scaler is not used then.
 * An OUTPUT picture keeps 4:2:0 and a size the turn can take while 90 or 270
 * degrees are set, so that TRY_FMT reports what S_FMT accepts.
 * Without a rotation its size is limited to what the scaler can make of the
 * cropped source (15 times down, 16 times up), so that no stream of buffers
 * can be guaranteed to fail.
 */
static void hisi_vgs_try_fmt(struct hisi_vgs_ctx *ctx, struct v4l2_pix_format_mplane *pix,
			     bool capture)
{
	const struct hisi_vgs_variant *var = ctx->dev->var;
	const struct hisi_vgs_fmt *fmt = hisi_vgs_find_fmt(pix->pixelformat);
	u32 w, h, bpl, size;

	if (!fmt)
		fmt = &hisi_vgs_fmts[0];

	w = clamp(pix->width, HISI_VGS_MIN_SIZE, var->lim.max_width) & ~1U;
	h = clamp(pix->height, HISI_VGS_MIN_SIZE, var->lim.max_height) & ~1U;

	if (!capture && hisi_vgs_rot90(ctx)) {
		/* What hisi_vgs_rot_ok() lets S_FMT(OUTPUT) keep while the picture is turned */
		fmt = hisi_vgs_pick_fmt(fmt->vu, true);
		h = min(h, var->lim.max_width);
		w = min(w, var->lim.max_height);
	}

	if (capture) {
		const struct hisi_vgs_fmt *sf = hisi_vgs_find_fmt(ctx->src_fmt.pixelformat);

		fmt = hisi_vgs_pick_fmt(sf->vu, fmt->c420 || hisi_vgs_rot90(ctx));
		if (hisi_vgs_rot90(ctx)) {
			w = ctx->src_fmt.height;
			h = ctx->src_fmt.width;
		} else if (ctx->rotation == 180) {
			w = ctx->src_fmt.width;
			h = ctx->src_fmt.height;
		} else {
			u32 lo, hi;

			hisi_vgs_size_range(ctx->crop.width, var->lim.max_down, var->lim.max_up,
					    HISI_VGS_MIN_SIZE, var->lim.max_width, &lo, &hi);
			w = clamp(w, lo, hi);
			hisi_vgs_size_range(ctx->crop.height, var->lim.max_down, var->lim.max_up,
					    HISI_VGS_MIN_SIZE, var->lim.max_height, &lo, &hi);
			h = clamp(h, lo, hi);
		}
	}

	bpl = clamp(pix->plane_fmt[0].bytesperline, w, HISI_VGS_MAX_STRIDE);
	bpl = ALIGN(bpl, HISI_VGS_STRIDE_ALIGN);
	size = bpl * h * (fmt->c420 ? 3 : 4) / 2;

	memset(pix->reserved, 0, sizeof(pix->reserved));
	memset(pix->plane_fmt, 0, sizeof(pix->plane_fmt));
	pix->flags = 0;
	pix->width = w;
	pix->height = h;
	pix->pixelformat = fmt->fourcc;
	pix->field = V4L2_FIELD_NONE;
	pix->num_planes = 1;
	pix->plane_fmt[0].bytesperline = bpl;
	pix->plane_fmt[0].sizeimage = size;
	hisi_vgs_set_colorimetry(pix, capture ? &ctx->src_fmt : NULL);
}

static void hisi_vgs_full_crop(struct hisi_vgs_ctx *ctx)
{
	ctx->crop.left = 0;
	ctx->crop.top = 0;
	ctx->crop.width = ctx->src_fmt.width;
	ctx->crop.height = ctx->src_fmt.height;
}

static bool hisi_vgs_fmt_differs(const struct v4l2_pix_format_mplane *a,
				 const struct v4l2_pix_format_mplane *b)
{
	return a->pixelformat != b->pixelformat || a->width != b->width ||
	       a->height != b->height ||
	       a->plane_fmt[0].bytesperline != b->plane_fmt[0].bytesperline;
}

/* The CAPTURE format the OUTPUT format and the rotation lead to; -EBUSY when it cannot change */
static int hisi_vgs_sync_dst(struct hisi_vgs_ctx *ctx)
{
	struct vb2_queue *dq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	struct v4l2_pix_format_mplane dst = ctx->dst_fmt;

	hisi_vgs_try_fmt(ctx, &dst, true);
	if (!hisi_vgs_fmt_differs(&dst, &ctx->dst_fmt)) {
		/* The colorimetry follows the OUTPUT queue; it does not change the buffers */
		hisi_vgs_set_colorimetry(&ctx->dst_fmt, &ctx->src_fmt);
		return 0;
	}
	if (vb2_is_busy(dq))
		return -EBUSY;
	ctx->dst_fmt = dst;

	return 0;
}

static int hisi_vgs_g_fmt(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);

	f->fmt.pix_mp = V4L2_TYPE_IS_OUTPUT(f->type) ? ctx->src_fmt : ctx->dst_fmt;

	return 0;
}

static int hisi_vgs_try_fmt_ioctl(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);

	hisi_vgs_try_fmt(ctx, &f->fmt.pix_mp, !V4L2_TYPE_IS_OUTPUT(f->type));

	return 0;
}

static int hisi_vgs_s_fmt_cap(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);
	struct vb2_queue *vq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx, f->type);

	if (vb2_is_busy(vq))
		return -EBUSY;

	hisi_vgs_try_fmt(ctx, &f->fmt.pix_mp, true);
	ctx->dst_fmt = f->fmt.pix_mp;

	return 0;
}

static int hisi_vgs_s_fmt_out(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);
	struct vb2_queue *vq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx, f->type);
	struct v4l2_pix_format_mplane old = ctx->src_fmt;
	struct v4l2_rect crop = ctx->crop;
	int ret;

	if (vb2_is_busy(vq))
		return -EBUSY;

	hisi_vgs_try_fmt(ctx, &f->fmt.pix_mp, false);
	if (!hisi_vgs_rot_fits(ctx, &f->fmt.pix_mp, ctx->rotation))
		return -EINVAL;

	ctx->src_fmt = f->fmt.pix_mp;
	hisi_vgs_full_crop(ctx);
	ret = hisi_vgs_sync_dst(ctx);
	if (ret) {
		ctx->src_fmt = old;
		ctx->crop = crop;
		return ret;
	}

	return 0;
}

static int hisi_vgs_enum_fmt_out(struct file *file, void *priv, struct v4l2_fmtdesc *f)
{
	if (f->index >= ARRAY_SIZE(hisi_vgs_fmts))
		return -EINVAL;

	f->pixelformat = hisi_vgs_fmts[f->index].fourcc;

	return 0;
}

static int hisi_vgs_enum_fmt_cap(struct file *file, void *priv, struct v4l2_fmtdesc *f)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);
	const struct hisi_vgs_fmt *sf = hisi_vgs_find_fmt(ctx->src_fmt.pixelformat);
	unsigned int i, n = 0;

	for (i = 0; i < ARRAY_SIZE(hisi_vgs_fmts); i++) {
		if (hisi_vgs_fmts[i].vu != sf->vu)
			continue;
		if (hisi_vgs_rot90(ctx) && !hisi_vgs_fmts[i].c420)
			continue;
		if (n++ == f->index) {
			f->pixelformat = hisi_vgs_fmts[i].fourcc;
			return 0;
		}
	}

	return -EINVAL;
}

static int hisi_vgs_enum_framesizes(struct file *file, void *priv, struct v4l2_frmsizeenum *fsize)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);
	const struct hisi_vgs_variant *var = ctx->dev->var;

	if (fsize->index || !hisi_vgs_find_fmt(fsize->pixel_format))
		return -EINVAL;

	fsize->type = V4L2_FRMSIZE_TYPE_STEPWISE;
	fsize->stepwise.min_width = HISI_VGS_MIN_SIZE;
	fsize->stepwise.max_width = var->lim.max_width;
	fsize->stepwise.step_width = 2;
	fsize->stepwise.min_height = HISI_VGS_MIN_SIZE;
	fsize->stepwise.max_height = var->lim.max_height;
	fsize->stepwise.step_height = 2;

	return 0;
}

/* The rectangle of the whole CAPTURE picture: all of it is written */
static void hisi_vgs_compose_rect(const struct hisi_vgs_ctx *ctx, struct v4l2_rect *r)
{
	r->left = 0;
	r->top = 0;
	r->width = ctx->dst_fmt.width;
	r->height = ctx->dst_fmt.height;
}

/*
 * The video core maps the _MPLANE buffer types of a selection to the plain
 * ones before the driver sees them (v4l_g_selection(), v4l_s_selection()), and
 * passes every other type on: test for the two video types, in both spellings,
 * and refuse the rest (an OUTPUT type of another kind is no OUTPUT queue of
 * this device).
 */
static bool hisi_vgs_sel_out(u32 type)
{
	return type == V4L2_BUF_TYPE_VIDEO_OUTPUT || type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
}

static bool hisi_vgs_sel_cap(u32 type)
{
	return type == V4L2_BUF_TYPE_VIDEO_CAPTURE || type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
}

static int hisi_vgs_g_selection(struct file *file, void *priv, struct v4l2_selection *s)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);

	if (hisi_vgs_sel_out(s->type)) {
		switch (s->target) {
		case V4L2_SEL_TGT_CROP:
			s->r = ctx->crop;
			return 0;
		case V4L2_SEL_TGT_CROP_DEFAULT:
		case V4L2_SEL_TGT_CROP_BOUNDS:
			s->r.left = 0;
			s->r.top = 0;
			s->r.width = ctx->src_fmt.width;
			s->r.height = ctx->src_fmt.height;
			return 0;
		}
		return -EINVAL;
	}

	if (!hisi_vgs_sel_cap(s->type))
		return -EINVAL;

	switch (s->target) {
	case V4L2_SEL_TGT_COMPOSE:
	case V4L2_SEL_TGT_COMPOSE_DEFAULT:
	case V4L2_SEL_TGT_COMPOSE_BOUNDS:
		hisi_vgs_compose_rect(ctx, &s->r);
		return 0;
	}

	return -EINVAL;
}

/*
 * The crop the application asked for, as the block can do it: even edges
 * (4:2:0 chroma), at least HISI_VGS_MIN_SIZE, inside the source, and a size
 * that keeps the scale ratio to the CAPTURE size in range. V4L2_SEL_FLAG_GE
 * rounds the edges outward, V4L2_SEL_FLAG_LE inward; the result is checked
 * against the flags afterwards.
 */
static void hisi_vgs_adjust_crop(const struct hisi_vgs_ctx *ctx, const struct v4l2_selection *s,
				 struct v4l2_rect *r)
{
	const struct hisi_vgs_variant *var = ctx->dev->var;
	u32 left = clamp_t(s32, s->r.left, 0, U16_MAX);
	u32 top = clamp_t(s32, s->r.top, 0, U16_MAX);
	u32 right = left + min_t(u32, s->r.width, U16_MAX);
	u32 bottom = top + min_t(u32, s->r.height, U16_MAX);
	u32 wlo, whi, hlo, hhi, w, h;

	if (s->flags & V4L2_SEL_FLAG_GE) {
		left &= ~1U;
		top &= ~1U;
		right = ALIGN(right, 2);
		bottom = ALIGN(bottom, 2);
	} else if (s->flags & V4L2_SEL_FLAG_LE) {
		left = ALIGN(left, 2);
		top = ALIGN(top, 2);
		right &= ~1U;
		bottom &= ~1U;
	} else {
		right = (left & ~1U) + ((right - left) & ~1U);
		bottom = (top & ~1U) + ((bottom - top) & ~1U);
		left &= ~1U;
		top &= ~1U;
	}
	w = right > left ? right - left : 0;
	h = bottom > top ? bottom - top : 0;

	hisi_vgs_size_range(ctx->dst_fmt.width, var->lim.max_up, var->lim.max_down,
			    HISI_VGS_MIN_SIZE, ctx->src_fmt.width, &wlo, &whi);
	hisi_vgs_size_range(ctx->dst_fmt.height, var->lim.max_up, var->lim.max_down,
			    HISI_VGS_MIN_SIZE, ctx->src_fmt.height, &hlo, &hhi);
	r->width = clamp(w, wlo, whi);
	r->height = clamp(h, hlo, hhi);
	r->left = min(left, ctx->src_fmt.width - r->width) & ~1U;
	r->top = min(top, ctx->src_fmt.height - r->height) & ~1U;
}

/*
 * v4l2_rect_enclosed() adds the unsigned width to the left edge in 32 bits: a
 * request of left 1 and width 0xffffffff ends at 0 and passes V4L2_SEL_FLAG_GE.
 * Compare the edges in 64 bits.
 */
static bool hisi_vgs_rect_enclosed(const struct v4l2_rect *in, const struct v4l2_rect *out)
{
	return in->left >= out->left && in->top >= out->top &&
	       (s64)in->left + in->width <= (s64)out->left + out->width &&
	       (s64)in->top + in->height <= (s64)out->top + out->height;
}

static int hisi_vgs_s_selection(struct file *file, void *priv, struct v4l2_selection *s)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);
	struct v4l2_rect req = s->r, r;

	if (hisi_vgs_sel_cap(s->type)) {
		/* the whole CAPTURE picture is written: the rectangle cannot be chosen */
		if (s->target != V4L2_SEL_TGT_COMPOSE)
			return -EINVAL;
		hisi_vgs_compose_rect(ctx, &r);
	} else if (hisi_vgs_sel_out(s->type) && s->target == V4L2_SEL_TGT_CROP) {
		/* A crop is only built for jobs that do not rotate (the vendor builder; V6) */
		if (ctx->rotation) {
			if (req.left || req.top || req.width != ctx->src_fmt.width ||
			    req.height != ctx->src_fmt.height)
				return -EINVAL;
			r = ctx->crop;
		} else {
			hisi_vgs_adjust_crop(ctx, s, &r);
		}
	} else {
		return -EINVAL;
	}

	if (((s->flags & V4L2_SEL_FLAG_GE) && !hisi_vgs_rect_enclosed(&req, &r)) ||
	    ((s->flags & V4L2_SEL_FLAG_LE) && !hisi_vgs_rect_enclosed(&r, &req)))
		return -ERANGE;

	if (hisi_vgs_sel_out(s->type)) {
		spin_lock(&ctx->lock);
		ctx->crop = r;
		spin_unlock(&ctx->lock);
	}
	s->r = r;

	return 0;
}

static int hisi_vgs_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct hisi_vgs_ctx *ctx = container_of(ctrl->handler, struct hisi_vgs_ctx, ctrls);
	u32 old = ctx->rotation;
	struct v4l2_rect crop = ctx->crop;
	int ret;

	if (ctrl->id != V4L2_CID_ROTATE)
		return -EINVAL;

	if (!hisi_vgs_rot_fits(ctx, &ctx->src_fmt, ctrl->val))
		return -EINVAL;

	/*
	 * A queued job reads the rotation and the crop under this lock: they change
	 * together with the CAPTURE format or not at all, so a refused rotation is
	 * never seen by a job.
	 */
	spin_lock(&ctx->lock);
	ctx->rotation = ctrl->val;
	if (ctx->rotation)
		hisi_vgs_full_crop(ctx);
	ret = hisi_vgs_sync_dst(ctx);
	if (ret) {
		ctx->rotation = old;
		ctx->crop = crop;
	}
	spin_unlock(&ctx->lock);

	return ret;
}

static const struct v4l2_ctrl_ops hisi_vgs_ctrl_ops = {
	.s_ctrl = hisi_vgs_s_ctrl,
};

static int hisi_vgs_querycap(struct file *file, void *priv, struct v4l2_capability *cap)
{
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);

	strscpy(cap->driver, HISI_VGS_NAME, sizeof(cap->driver));
	strscpy(cap->card, ctx->dev->var->name, sizeof(cap->card));
	snprintf(cap->bus_info, sizeof(cap->bus_info), "platform:%s", dev_name(ctx->dev->dev));

	return 0;
}

static const struct v4l2_ioctl_ops hisi_vgs_ioctl_ops = {
	.vidioc_querycap = hisi_vgs_querycap,

	.vidioc_enum_fmt_vid_cap = hisi_vgs_enum_fmt_cap,
	.vidioc_enum_fmt_vid_out = hisi_vgs_enum_fmt_out,
	.vidioc_enum_framesizes = hisi_vgs_enum_framesizes,
	.vidioc_g_fmt_vid_cap_mplane = hisi_vgs_g_fmt,
	.vidioc_g_fmt_vid_out_mplane = hisi_vgs_g_fmt,
	.vidioc_try_fmt_vid_cap_mplane = hisi_vgs_try_fmt_ioctl,
	.vidioc_try_fmt_vid_out_mplane = hisi_vgs_try_fmt_ioctl,
	.vidioc_s_fmt_vid_cap_mplane = hisi_vgs_s_fmt_cap,
	.vidioc_s_fmt_vid_out_mplane = hisi_vgs_s_fmt_out,
	.vidioc_g_selection = hisi_vgs_g_selection,
	.vidioc_s_selection = hisi_vgs_s_selection,

	.vidioc_reqbufs = v4l2_m2m_ioctl_reqbufs,
	.vidioc_querybuf = v4l2_m2m_ioctl_querybuf,
	.vidioc_qbuf = v4l2_m2m_ioctl_qbuf,
	.vidioc_dqbuf = v4l2_m2m_ioctl_dqbuf,
	.vidioc_prepare_buf = v4l2_m2m_ioctl_prepare_buf,
	.vidioc_create_bufs = v4l2_m2m_ioctl_create_bufs,
	.vidioc_expbuf = v4l2_m2m_ioctl_expbuf,
	.vidioc_streamon = v4l2_m2m_ioctl_streamon,
	.vidioc_streamoff = v4l2_m2m_ioctl_streamoff,

	.vidioc_subscribe_event = v4l2_ctrl_subscribe_event,
	.vidioc_unsubscribe_event = v4l2_event_unsubscribe,
};

/* ----------------------------------------------------------------- hardware */

static int hisi_vgs_hw_init(struct hisi_vgs_dev *vgs)
{
	const struct hisi_vgs_variant *var = vgs->var;
	unsigned int val;
	int ret;

	/*
	 * The reset value of this bit is 1: the RAM of the block is the boot RAM
	 * and the block does not work (the vendor clears it when it enables the
	 * clock; board run 1 saw 1 after a Linux boot and 0 after this write; V2:
	 * whether a job fails with it set is unobserved). Program it and check
	 * it back.
	 */
	ret = regmap_update_bits(vgs->misc, var->misc_reg, var->misc_bootram, 0);
	if (!ret)
		ret = regmap_read(vgs->misc, var->misc_reg, &val);
	if (ret)
		return ret;
	if (val & var->misc_bootram) {
		dev_err(vgs->dev, "the VGS RAM is still the boot RAM (MISC 0x%x = 0x%08x)\n",
			var->misc_reg, val);
		return -EIO;
	}

	vgs_write(vgs, VGS_OUTSTANDING, var->outstanding);

	return 0;
}

/*
 * Pulse the reset of the block for @us microseconds and wait as long after
 * it. Every power-up uses the short pulse (HISI_VGS_RESET_US_RESUME: every
 * job of board run 1 started after one, the block had been idle for 200 ms).
 * A stalled engine (a node it dislikes never raises an interrupt) was only
 * recovered with a pulse of 1 ms (the kit's), so the error path takes the
 * long one (HISI_VGS_RESET_US_RECOVER).
 */
static int hisi_vgs_reset_pulse(struct hisi_vgs_dev *vgs, unsigned int us)
{
	int ret;

	ret = reset_control_assert(vgs->rst);
	if (ret)
		return ret;
	usleep_range(us, 2 * us);
	ret = reset_control_deassert(vgs->rst);
	if (ret)
		return ret;
	usleep_range(us, 2 * us);

	return 0;
}

/* Reset the block and program it again; a failure keeps new jobs away until a reset works */
static int hisi_vgs_hw_reset(struct hisi_vgs_dev *vgs)
{
	int ret;

	ret = hisi_vgs_reset_pulse(vgs, HISI_VGS_RESET_US_RECOVER);
	if (!ret)
		ret = hisi_vgs_hw_init(vgs);
	WRITE_ONCE(vgs->dead, ret != 0);
	if (ret)
		dev_err(vgs->dev, "cannot reset the block (%d): no job starts until a reset works\n",
			ret);

	return ret;
}

/*
 * Acknowledge every bit INT_STATUS has, as the vendor does (INT_CLEAR takes all
 * ones, V11), and say once when a bit outside VGS_INT_CAUSES was set: the
 * interrupt is level triggered, so a cause nobody clears would raise it again
 * at once, for ever.
 */
static void hisi_vgs_ack(struct hisi_vgs_dev *vgs, u32 raw)
{
	u32 unknown = raw & ~(u32)VGS_INT_CAUSES;

	vgs_write(vgs, VGS_INT_CLEAR, ~0U);
	if (unknown)
		dev_warn_once(vgs->dev, "unknown INT_STATUS bits 0x%x cleared (INT_STATUS 0x%08x)\n",
			      unknown, raw);
}

static void hisi_vgs_check_idle(struct hisi_vgs_dev *vgs)
{
	u32 st = vgs_read(vgs, VGS_INT_STATUS);

	dev_info(vgs->dev, "%s: INT_STATUS 0x%08x NODE_ID 0x%08x\n", vgs->var->name, st,
		 vgs_read(vgs, VGS_NODE_ID));

	/* An interrupt cause left over would end the first job early */
	if (st) {
		dev_warn(vgs->dev, "interrupt cause 0x%x pending after reset release, clearing it\n",
			 st);
		hisi_vgs_ack(vgs, st);
	}
}

/*
 * Start the list at the first node. Called with hw_lock held, after the job is
 * published in @curr: a cause that is still pending belongs to no job (a
 * reset that did not clear it, an interrupt the watchdog already gave up on)
 * and must not end this one.
 */
static int hisi_vgs_hw_start(struct hisi_vgs_dev *vgs)
{
	u32 st = vgs_read(vgs, VGS_INT_STATUS);
	unsigned int i;

	if (st) {
		dev_warn_ratelimited(vgs->dev, "stale interrupt cause 0x%x before a job, clearing it\n",
				     st);
		hisi_vgs_ack(vgs, st);
	}

	/* The vendor reads the address back and retries up to 16 times: it read back at once */
	for (i = 0; i < 16; i++) {
		vgs_write(vgs, VGS_NEXT_NODE, vgs->node_dma);
		if (vgs_read(vgs, VGS_NEXT_NODE) == vgs->node_dma)
			break;
	}
	if (i == 16)
		return -EIO;

	vgs_write(vgs, VGS_START, VGS_START_GO);

	return 0;
}

/* ------------------------------------------------------------------ jobs */

/* Payload, metadata and frame numbers of the buffers of the job that ends with @state */
static void hisi_vgs_set_result(struct hisi_vgs_ctx *ctx, enum vb2_buffer_state state)
{
	struct vb2_v4l2_buffer *src, *dst;

	src = v4l2_m2m_next_src_buf(ctx->fh.m2m_ctx);
	dst = v4l2_m2m_next_dst_buf(ctx->fh.m2m_ctx);
	vb2_set_plane_payload(&dst->vb2_buf, 0,
			      state == VB2_BUF_STATE_DONE ?
			      ctx->dst_fmt.plane_fmt[0].sizeimage : 0);
	v4l2_m2m_buf_copy_metadata(src, dst);
	/* The two queues count their frames separately, like the other mem2mem drivers */
	src->sequence = ctx->sequence_out++;
	dst->sequence = ctx->sequence_cap++;
}

/* Hand the buffers of a job that the caller owns back and let the next one run */
static void hisi_vgs_finish(struct hisi_vgs_dev *vgs, struct hisi_vgs_ctx *ctx,
			    enum vb2_buffer_state state)
{
	hisi_vgs_set_result(ctx, state);
	pm_runtime_put_autosuspend(vgs->dev);
	v4l2_m2m_buf_done_and_job_finish(vgs->m2m_dev, ctx->fh.m2m_ctx, state);
}

/*
 * Finish a job the caller owns (it cleared @curr or took @done under hw_lock)
 * with what the interrupt reported: @status 0 is the watchdog.
 */
static void hisi_vgs_job_done(struct hisi_vgs_dev *vgs, struct hisi_vgs_ctx *ctx, u32 status,
			      u32 node)
{
	enum vb2_buffer_state state = VB2_BUF_STATE_ERROR;

	if ((status & VGS_INT_CAUSES) == VGS_INT_DONE) {
		/*
		 * The node id is the only evidence that the chain reached its last
		 * node (0 for one node, 1 for the two of a rotation on the board): a
		 * DONE of another node is a partial picture. It is no general
		 * generation check: a late DONE of an earlier job with the same node
		 * count has the same id (the ownership rule in the interrupt handler
		 * is what keeps that one away), so it is only cheap.
		 */
		if (node == vgs->last_node) {
			state = VB2_BUF_STATE_DONE;
		} else {
			dev_err_ratelimited(vgs->dev,
					    "interrupt of node %u, expected %u (INT_STATUS 0x%x): job failed\n",
					    node, vgs->last_node, status);
		}
	} else if (status & VGS_INT_CAUSES) {
		/* The error causes never rose on the board (V4): a bad node stalls the block */
		dev_err_ratelimited(vgs->dev, "job failed (INT_STATUS 0x%x, node %u)\n",
				    status, node);
	} else {
		dev_err_ratelimited(vgs->dev, "job timed out, resetting\n");
	}

	/* The block did not finish cleanly: do not trust its state */
	if (state != VB2_BUF_STATE_DONE)
		hisi_vgs_hw_reset(vgs);

	hisi_vgs_finish(vgs, ctx, state);
}

/* The job the OUTPUT and CAPTURE formats, the crop and the rotation describe */
static void hisi_vgs_make_job(struct hisi_vgs_ctx *ctx, struct vb2_buffer *src,
			      struct vb2_buffer *dst, struct hisi_vgs_job *job)
{
	const struct v4l2_pix_format_mplane *sf = &ctx->src_fmt, *df = &ctx->dst_fmt;
	const struct hisi_vgs_fmt *sfmt = hisi_vgs_find_fmt(sf->pixelformat);
	const struct hisi_vgs_fmt *dfmt = hisi_vgs_find_fmt(df->pixelformat);
	/* The engine has 32-bit addresses and the DMA mask is 32 bits: nothing is cut off */
	u32 sa = vb2_dma_contig_plane_dma_addr(src, 0);
	u32 da = vb2_dma_contig_plane_dma_addr(dst, 0);
	struct v4l2_rect crop;
	u32 rotation;

	/* The formats cannot change while buffers are queued, the crop and the rotation can */
	spin_lock(&ctx->lock);
	crop = ctx->crop;
	rotation = ctx->rotation;
	spin_unlock(&ctx->lock);

	memset(job, 0, sizeof(*job));
	/* NV12 family: one stride for both planes, the chroma plane follows the luma plane */
	hisi_vgs_set_pic(&job->in, sf->width, sf->height, sf->plane_fmt[0].bytesperline, sa,
			 sfmt->c420);
	hisi_vgs_set_pic(&job->out, df->width, df->height, df->plane_fmt[0].bytesperline, da,
			 dfmt->c420);

	if (crop.left || crop.top || crop.width != sf->width || crop.height != sf->height) {
		job->crop_x = crop.left;
		job->crop_y = crop.top;
		job->crop_w = crop.width;
		job->crop_h = crop.height;
	}
	job->rotation = rotation;
}

static void hisi_vgs_device_run(void *priv)
{
	struct hisi_vgs_ctx *ctx = priv;
	struct hisi_vgs_dev *vgs = ctx->dev;
	struct vb2_v4l2_buffer *src, *dst;
	struct hisi_vgs_job job;
	unsigned long flags;
	unsigned int i, n;
	int ret;

	src = v4l2_m2m_next_src_buf(ctx->fh.m2m_ctx);
	dst = v4l2_m2m_next_dst_buf(ctx->fh.m2m_ctx);

	/* The engine writes the whole picture: never into a smaller buffer */
	if (vb2_plane_size(&src->vb2_buf, 0) < ctx->src_fmt.plane_fmt[0].sizeimage ||
	    vb2_plane_size(&dst->vb2_buf, 0) < ctx->dst_fmt.plane_fmt[0].sizeimage) {
		dev_err_ratelimited(vgs->dev, "buffer too small for the current format\n");
		goto err;
	}

	hisi_vgs_make_job(ctx, &src->vb2_buf, &dst->vb2_buf, &job);
	/* The engine validates nothing and stalls on a node it dislikes: refuse such a job here */
	if (!hisi_vgs_job_valid(&job, &vgs->var->lim)) {
		dev_err_ratelimited(vgs->dev, "the job is outside what the block can do, not started\n");
		goto err;
	}

	ret = pm_runtime_resume_and_get(vgs->dev);
	if (ret < 0)
		goto err;

	/* A reset that failed earlier is tried again before anything starts */
	if (READ_ONCE(vgs->dead) && hisi_vgs_hw_reset(vgs)) {
		pm_runtime_put_autosuspend(vgs->dev);
		goto err;
	}

	for (i = 0; i < VGS_COEF_TABLES; i++)
		job.coef[i] = vgs->coef_dma + i * VGS_COEF_SLOT;
	hisi_vgs_fill_coefs(&job, vgs->coef_cpu);
	n = hisi_vgs_build_nodes(&job, vgs->node_cpu, vgs->node_dma);

	schedule_delayed_work(&vgs->watchdog, msecs_to_jiffies(HISI_VGS_TIMEOUT_MS));

	/* The lock publishes @curr before START and covers the few register writes */
	spin_lock_irqsave(&vgs->hw_lock, flags);
	vgs->curr = ctx;
	vgs->last_node = n - 1;
	ret = hisi_vgs_hw_start(vgs);
	if (ret) {
		vgs->curr = NULL;
		spin_unlock_irqrestore(&vgs->hw_lock, flags);
		cancel_delayed_work_sync(&vgs->watchdog);
		dev_err_ratelimited(vgs->dev, "NEXT_NODE does not read back, job not started\n");
		hisi_vgs_hw_reset(vgs);
		hisi_vgs_finish(vgs, ctx, VB2_BUF_STATE_ERROR);
		return;
	}
	spin_unlock_irqrestore(&vgs->hw_lock, flags);

	return;

err:
	hisi_vgs_set_result(ctx, VB2_BUF_STATE_ERROR);
	v4l2_m2m_buf_done_and_job_finish(vgs->m2m_dev, ctx->fh.m2m_ctx, VB2_BUF_STATE_ERROR);
}

/*
 * The interrupt claims the running job (clears @curr) and hands it to the
 * thread together with the cause, then the watchdog, which also takes @curr
 * under the lock, can no longer touch it, and the thread cannot be confused
 * with a later job: the next one starts only after the thread finished this
 * one. A cause with no job to give it to (the watchdog was first, or a stale
 * cause) is only acknowledged.
 */
static irqreturn_t hisi_vgs_irq(int irq, void *data)
{
	struct hisi_vgs_dev *vgs = data;
	u32 raw, status, node;

	spin_lock(&vgs->hw_lock);
	raw = vgs_read(vgs, VGS_INT_STATUS);
	if (!raw) {
		spin_unlock(&vgs->hw_lock);
		return IRQ_NONE;
	}
	node = vgs_read(vgs, VGS_NODE_ID);
	hisi_vgs_ack(vgs, raw);
	status = raw & VGS_INT_CAUSES;
	if (!status) {
		/* Only bits hisi_vgs_ack() has already reported: no job ends because of them */
		spin_unlock(&vgs->hw_lock);
		return IRQ_HANDLED;
	}
	if (!vgs->curr) {
		spin_unlock(&vgs->hw_lock);
		dev_warn_ratelimited(vgs->dev, "interrupt cause 0x%x of no running job ignored\n",
				     status);
		return IRQ_HANDLED;
	}
	vgs->done = vgs->curr;
	vgs->done_status = status;
	vgs->done_node = node;
	vgs->curr = NULL;
	spin_unlock(&vgs->hw_lock);

	return IRQ_WAKE_THREAD;
}

static irqreturn_t hisi_vgs_irq_thread(int irq, void *data)
{
	struct hisi_vgs_dev *vgs = data;
	struct hisi_vgs_ctx *ctx;
	unsigned long flags;
	u32 status, node;

	spin_lock_irqsave(&vgs->hw_lock, flags);
	ctx = vgs->done;
	status = vgs->done_status;
	node = vgs->done_node;
	vgs->done = NULL;
	spin_unlock_irqrestore(&vgs->hw_lock, flags);

	if (!ctx)
		return IRQ_HANDLED;

	/* A watchdog that already started finds no running job and returns */
	cancel_delayed_work_sync(&vgs->watchdog);
	hisi_vgs_job_done(vgs, ctx, status, node);

	return IRQ_HANDLED;
}

static void hisi_vgs_watchdog(struct work_struct *work)
{
	struct hisi_vgs_dev *vgs = container_of(work, struct hisi_vgs_dev, watchdog.work);
	struct hisi_vgs_ctx *ctx;
	unsigned long flags;

	spin_lock_irqsave(&vgs->hw_lock, flags);
	/* The interrupt claimed the job (or it is gone): the thread finishes it */
	ctx = vgs->curr;
	vgs->curr = NULL;
	spin_unlock_irqrestore(&vgs->hw_lock, flags);

	if (ctx)
		hisi_vgs_job_done(vgs, ctx, 0, 0);
}

static const struct v4l2_m2m_ops hisi_vgs_m2m_ops = {
	.device_run = hisi_vgs_device_run,
};

/* ------------------------------------------------------------ vb2 queues */

static int hisi_vgs_queue_setup(struct vb2_queue *vq, unsigned int *nbuffers,
				unsigned int *nplanes, unsigned int sizes[],
				struct device *alloc_devs[])
{
	struct hisi_vgs_ctx *ctx = vb2_get_drv_priv(vq);
	u32 size = V4L2_TYPE_IS_OUTPUT(vq->type) ? ctx->src_fmt.plane_fmt[0].sizeimage :
						    ctx->dst_fmt.plane_fmt[0].sizeimage;

	if (*nplanes)
		return *nplanes == 1 && sizes[0] >= size ? 0 : -EINVAL;

	*nplanes = 1;
	sizes[0] = size;

	return 0;
}

static int hisi_vgs_buf_prepare(struct vb2_buffer *vb)
{
	struct hisi_vgs_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct vb2_v4l2_buffer *vbuf = to_vb2_v4l2_buffer(vb);
	u32 size = V4L2_TYPE_IS_OUTPUT(vb->vb2_queue->type) ? ctx->src_fmt.plane_fmt[0].sizeimage :
							       ctx->dst_fmt.plane_fmt[0].sizeimage;

	/*
	 * Progressive pictures only: an application may leave the field of an
	 * OUTPUT buffer to the driver, but never asks for an interlaced one.
	 * Every buffer leaves the driver with V4L2_FIELD_NONE.
	 */
	if (V4L2_TYPE_IS_OUTPUT(vb->vb2_queue->type)) {
		if (vbuf->field == V4L2_FIELD_ANY)
			vbuf->field = V4L2_FIELD_NONE;
		if (vbuf->field != V4L2_FIELD_NONE)
			return -EINVAL;
	} else {
		vbuf->field = V4L2_FIELD_NONE;
	}

	/*
	 * The engine reads and writes a picture from the start of the plane. A
	 * plane that starts later (an application sets a data_offset on an OUTPUT
	 * buffer, for example to skip a header) would be processed from the wrong
	 * place, so it is refused instead of being silently shifted. (rga and
	 * mdp3 ignore the offset; the byte address the engine takes is only
	 * proven at the register level, V4b, so the offset is not added here.)
	 */
	if (vb->planes[0].data_offset) {
		dev_dbg(ctx->dev->dev, "plane data_offset %u not supported\n",
			vb->planes[0].data_offset);
		return -EINVAL;
	}

	if (vb2_plane_size(vb, 0) < size) {
		dev_dbg(ctx->dev->dev, "plane too small: %lu < %u\n", vb2_plane_size(vb, 0), size);
		return -EINVAL;
	}
	if (V4L2_TYPE_IS_CAPTURE(vb->vb2_queue->type))
		vb2_set_plane_payload(vb, 0, size);

	return 0;
}

static void hisi_vgs_buf_queue(struct vb2_buffer *vb)
{
	struct hisi_vgs_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);

	v4l2_m2m_buf_queue(ctx->fh.m2m_ctx, to_vb2_v4l2_buffer(vb));
}

static void hisi_vgs_stop_streaming(struct vb2_queue *vq)
{
	struct hisi_vgs_ctx *ctx = vb2_get_drv_priv(vq);
	struct vb2_v4l2_buffer *vbuf;

	for (;;) {
		if (V4L2_TYPE_IS_OUTPUT(vq->type))
			vbuf = v4l2_m2m_src_buf_remove(ctx->fh.m2m_ctx);
		else
			vbuf = v4l2_m2m_dst_buf_remove(ctx->fh.m2m_ctx);
		if (!vbuf)
			break;
		v4l2_m2m_buf_done(vbuf, VB2_BUF_STATE_ERROR);
	}

	/* The numbers of a queue restart with its next stream */
	if (V4L2_TYPE_IS_OUTPUT(vq->type))
		ctx->sequence_out = 0;
	else
		ctx->sequence_cap = 0;
}

static const struct vb2_ops hisi_vgs_qops = {
	.queue_setup = hisi_vgs_queue_setup,
	.buf_prepare = hisi_vgs_buf_prepare,
	.buf_queue = hisi_vgs_buf_queue,
	.stop_streaming = hisi_vgs_stop_streaming,
};

static int hisi_vgs_queue_init(void *priv, struct vb2_queue *src_vq, struct vb2_queue *dst_vq)
{
	struct hisi_vgs_ctx *ctx = priv;
	int ret;

	src_vq->type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	src_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	src_vq->drv_priv = ctx;
	src_vq->ops = &hisi_vgs_qops;
	src_vq->mem_ops = &vb2_dma_contig_memops;
	src_vq->buf_struct_size = sizeof(struct hisi_vgs_buf);
	src_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	src_vq->lock = &ctx->dev->lock;
	src_vq->dev = ctx->dev->dev;

	ret = vb2_queue_init(src_vq);
	if (ret)
		return ret;

	dst_vq->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	dst_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	dst_vq->drv_priv = ctx;
	dst_vq->ops = &hisi_vgs_qops;
	dst_vq->mem_ops = &vb2_dma_contig_memops;
	dst_vq->buf_struct_size = sizeof(struct hisi_vgs_buf);
	dst_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	dst_vq->lock = &ctx->dev->lock;
	dst_vq->dev = ctx->dev->dev;

	return vb2_queue_init(dst_vq);
}

/* ------------------------------------------------------------- file ops */

static int hisi_vgs_open(struct file *file)
{
	struct hisi_vgs_dev *vgs = video_drvdata(file);
	struct hisi_vgs_ctx *ctx;
	int ret;

	ctx = kzalloc_obj(*ctx);
	if (!ctx)
		return -ENOMEM;

	if (mutex_lock_interruptible(&vgs->lock)) {
		ret = -ERESTARTSYS;
		goto err_free;
	}

	ctx->dev = vgs;
	spin_lock_init(&ctx->lock);
	v4l2_fh_init(&ctx->fh, video_devdata(file));

	ctx->src_fmt.pixelformat = V4L2_PIX_FMT_NV21;
	ctx->src_fmt.width = 640;
	ctx->src_fmt.height = 480;
	hisi_vgs_try_fmt(ctx, &ctx->src_fmt, false);
	hisi_vgs_full_crop(ctx);
	ctx->dst_fmt = ctx->src_fmt;
	hisi_vgs_try_fmt(ctx, &ctx->dst_fmt, true);

	v4l2_ctrl_handler_init(&ctx->ctrls, 1);
	v4l2_ctrl_new_std(&ctx->ctrls, &hisi_vgs_ctrl_ops, V4L2_CID_ROTATE, 0, 270, 90, 0);
	if (ctx->ctrls.error) {
		ret = ctx->ctrls.error;
		goto err_ctrls;
	}
	ctx->fh.ctrl_handler = &ctx->ctrls;

	ctx->fh.m2m_ctx = v4l2_m2m_ctx_init(vgs->m2m_dev, ctx, hisi_vgs_queue_init);
	if (IS_ERR(ctx->fh.m2m_ctx)) {
		ret = PTR_ERR(ctx->fh.m2m_ctx);
		goto err_ctrls;
	}

	v4l2_fh_add(&ctx->fh, file);
	mutex_unlock(&vgs->lock);

	return 0;

err_ctrls:
	v4l2_ctrl_handler_free(&ctx->ctrls);
	v4l2_fh_exit(&ctx->fh);
	mutex_unlock(&vgs->lock);
err_free:
	kfree(ctx);

	return ret;
}

static int hisi_vgs_release(struct file *file)
{
	struct hisi_vgs_dev *vgs = video_drvdata(file);
	struct hisi_vgs_ctx *ctx = file_to_ctx(file);

	mutex_lock(&vgs->lock);
	v4l2_m2m_ctx_release(ctx->fh.m2m_ctx);
	v4l2_ctrl_handler_free(&ctx->ctrls);
	v4l2_fh_del(&ctx->fh, file);
	v4l2_fh_exit(&ctx->fh);
	mutex_unlock(&vgs->lock);
	kfree(ctx);

	return 0;
}

static const struct v4l2_file_operations hisi_vgs_fops = {
	.owner = THIS_MODULE,
	.open = hisi_vgs_open,
	.release = hisi_vgs_release,
	.poll = v4l2_m2m_fop_poll,
	.unlocked_ioctl = video_ioctl2,
	.mmap = v4l2_m2m_fop_mmap,
};

/*
 * Called when the last user of the video device is gone: with an open file
 * the device can outlive the unbind of the driver, and the file release still
 * needs the mutex, the mem2mem device and the V4L2 device.
 */
static void hisi_vgs_vfd_release(struct video_device *vfd)
{
	struct hisi_vgs_dev *vgs = container_of(vfd, struct hisi_vgs_dev, vfd);

	v4l2_m2m_release(vgs->m2m_dev);
	v4l2_device_unregister(&vgs->v4l2_dev);
	mutex_destroy(&vgs->lock);
	kfree(vgs);
}

static const struct video_device hisi_vgs_videodev = {
	.name = HISI_VGS_NAME,
	.fops = &hisi_vgs_fops,
	.ioctl_ops = &hisi_vgs_ioctl_ops,
	.minor = -1,
	/* hisi_vgs_vfd_release() is set once the device is registered, see probe */
	.release = video_device_release_empty,
	.vfl_dir = VFL_DIR_M2M,
	.device_caps = V4L2_CAP_VIDEO_M2M_MPLANE | V4L2_CAP_STREAMING,
};

/* --------------------------------------------------------- power management */

/*
 * The block must have its clock running and its reset released before any
 * register access, and its RAM must not be the boot RAM (V2).
 */
static int hisi_vgs_runtime_resume(struct device *dev)
{
	struct hisi_vgs_dev *vgs = dev_get_drvdata(dev);
	int ret;

	ret = clk_prepare_enable(vgs->clk);
	if (ret)
		return ret;

	ret = hisi_vgs_reset_pulse(vgs, HISI_VGS_RESET_US_RESUME);
	if (!ret)
		ret = hisi_vgs_hw_init(vgs);
	/*
	 * A callback that fails is stored in power.runtime_error and every later
	 * resume then returns -EINVAL without calling it, until a rebind. The block
	 * stays powered instead and is marked dead: the next job resets and
	 * programs it again (device_run()), and fails alone when that fails too.
	 */
	if (ret)
		dev_err(dev, "cannot power up the block (%d): the next job tries again\n", ret);
	WRITE_ONCE(vgs->dead, ret != 0);

	enable_irq(vgs->irq);

	return 0;
}

static int hisi_vgs_runtime_suspend(struct device *dev)
{
	struct hisi_vgs_dev *vgs = dev_get_drvdata(dev);

	disable_irq(vgs->irq);
	reset_control_assert(vgs->rst);
	clk_disable_unprepare(vgs->clk);

	return 0;
}

/*
 * Keep further jobs from starting and wait for the running one. The wait is
 * on the mem2mem context of that job, which the release of its file frees:
 * the lock the release holds for that keeps the context alive until the wait
 * is over. The interrupt and the watchdog finish a job without it.
 */
static void hisi_vgs_quiesce(struct hisi_vgs_dev *vgs)
{
	mutex_lock(&vgs->lock);
	v4l2_m2m_suspend(vgs->m2m_dev);
	mutex_unlock(&vgs->lock);
}

static int hisi_vgs_suspend(struct device *dev)
{
	struct hisi_vgs_dev *vgs = dev_get_drvdata(dev);

	int ret;

	hisi_vgs_quiesce(vgs);

	ret = pm_runtime_force_suspend(dev);
	if (ret) {
		/* The PM core does not resume a device whose suspend failed */
		v4l2_m2m_resume(vgs->m2m_dev);
		return ret;
	}

	return 0;
}

static int hisi_vgs_resume(struct device *dev)
{
	struct hisi_vgs_dev *vgs = dev_get_drvdata(dev);
	int ret;

	ret = pm_runtime_force_resume(dev);
	if (ret)
		dev_err(dev, "cannot power the block up again: %d\n", ret);

	/* Queued jobs run either way: the next one powers the block up or fails loudly */
	v4l2_m2m_resume(vgs->m2m_dev);

	return ret;
}

static const struct dev_pm_ops hisi_vgs_pm_ops = {
	SYSTEM_SLEEP_PM_OPS(hisi_vgs_suspend, hisi_vgs_resume)
	RUNTIME_PM_OPS(hisi_vgs_runtime_suspend, hisi_vgs_runtime_resume, NULL)
};

/* ------------------------------------------------------------------ probe */

static void hisi_vgs_log_qos(struct hisi_vgs_dev *vgs)
{
	unsigned int wr, rd;

	/* Only reported: the vendor values are not known for this master */
	if (regmap_read(vgs->misc, VGS_MISC_WQOS, &wr) ||
	    regmap_read(vgs->misc, VGS_MISC_RQOS, &rd))
		return;

	dev_info(vgs->dev, "DDR priority of the block: write %lu read %lu (left as found)\n",
		 FIELD_GET(VGS_MISC_QOS_MASK, wr), FIELD_GET(VGS_MISC_QOS_MASK, rd));
}

static int hisi_vgs_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct hisi_vgs_dev *vgs;
	int ret;

	/* Not devm: freed by the video device release, see hisi_vgs_vfd_release() */
	vgs = kzalloc_obj(*vgs);
	if (!vgs)
		return -ENOMEM;

	vgs->dev = dev;
	mutex_init(&vgs->lock);
	vgs->var = of_device_get_match_data(dev);
	if (!vgs->var) {
		ret = -ENODEV;
		goto err_free;
	}

	spin_lock_init(&vgs->hw_lock);
	INIT_DELAYED_WORK(&vgs->watchdog, hisi_vgs_watchdog);
	platform_set_drvdata(pdev, vgs);

	vgs->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(vgs->base)) {
		ret = PTR_ERR(vgs->base);
		goto err_free;
	}

	vgs->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(vgs->clk)) {
		ret = dev_err_probe(dev, PTR_ERR(vgs->clk), "no clock\n");
		goto err_free;
	}

	vgs->rst = devm_reset_control_get_exclusive(dev, NULL);
	if (IS_ERR(vgs->rst)) {
		ret = dev_err_probe(dev, PTR_ERR(vgs->rst), "no reset\n");
		goto err_free;
	}

	vgs->misc = syscon_regmap_lookup_by_phandle(dev->of_node, "hisilicon,misc-ctrl");
	if (IS_ERR(vgs->misc)) {
		ret = dev_err_probe(dev, PTR_ERR(vgs->misc), "no hisilicon,misc-ctrl\n");
		goto err_free;
	}

	vgs->irq = platform_get_irq(pdev, 0);
	if (vgs->irq < 0) {
		ret = vgs->irq;
		goto err_free;
	}

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret) {
		ret = dev_err_probe(dev, ret, "no 32-bit DMA\n");
		goto err_free;
	}
	dma_set_max_seg_size(dev, DMA_BIT_MASK(32));

	/* Nodes (two at most) and the coefficient tables are rewritten for every job */
	vgs->node_cpu = dmam_alloc_coherent(dev, VGS_NODE_SIZE * VGS_NODE_MAX, &vgs->node_dma,
					    GFP_KERNEL);
	vgs->coef_cpu = dmam_alloc_coherent(dev, VGS_COEF_SLOT * VGS_COEF_TABLES, &vgs->coef_dma,
					    GFP_KERNEL);
	if (!vgs->node_cpu || !vgs->coef_cpu) {
		ret = -ENOMEM;
		goto err_free;
	}
	if (!IS_ALIGNED(vgs->node_dma, VGS_NODE_ALIGN) || !IS_ALIGNED(vgs->coef_dma, 16)) {
		ret = dev_err_probe(dev, -EINVAL, "DMA memory is not 16 byte aligned\n");
		goto err_free;
	}

	/* Stays disabled until the clock runs and the reset is released */
	ret = devm_request_threaded_irq(dev, vgs->irq, hisi_vgs_irq, hisi_vgs_irq_thread,
					IRQF_NO_AUTOEN, dev_name(dev), vgs);
	if (ret) {
		ret = dev_err_probe(dev, ret, "cannot request irq\n");
		goto err_free;
	}

	pm_runtime_set_autosuspend_delay(dev, HISI_VGS_AUTOSUSPEND_MS);
	pm_runtime_use_autosuspend(dev);
	pm_runtime_enable(dev);

	/*
	 * Clock on and reset released before the first read. The block has no ID
	 * register: show what it reads like after the reset so that a different
	 * revision shows up in the log.
	 */
	ret = pm_runtime_resume_and_get(dev);
	if (ret) {
		pm_runtime_disable(dev);
		ret = dev_err_probe(dev, ret, "cannot power up\n");
		goto err_free;
	}
	hisi_vgs_check_idle(vgs);
	hisi_vgs_log_qos(vgs);
	pm_runtime_put_autosuspend(dev);

	ret = v4l2_device_register(dev, &vgs->v4l2_dev);
	if (ret)
		goto err_pm;

	vgs->m2m_dev = v4l2_m2m_init(&hisi_vgs_m2m_ops);
	if (IS_ERR(vgs->m2m_dev)) {
		ret = PTR_ERR(vgs->m2m_dev);
		dev_err(dev, "cannot init mem2mem device: %d\n", ret);
		goto err_v4l2;
	}

	vgs->vfd = hisi_vgs_videodev;
	vgs->vfd.lock = &vgs->lock;
	vgs->vfd.v4l2_dev = &vgs->v4l2_dev;
	video_set_drvdata(&vgs->vfd, vgs);

	ret = video_register_device(&vgs->vfd, VFL_TYPE_VIDEO, -1);
	if (ret) {
		dev_err(dev, "cannot register video device: %d\n", ret);
		goto err_m2m;
	}
	/*
	 * A failed registration puts the device, which calls the release
	 * callback: the empty one of the template, so the error path above
	 * does the freeing. From here on the last user of the device frees it.
	 */
	vgs->vfd.release = hisi_vgs_vfd_release;

	v4l2_info(&vgs->v4l2_dev, "registered as /dev/video%d\n", vgs->vfd.num);

	return 0;

err_m2m:
	v4l2_m2m_release(vgs->m2m_dev);
err_v4l2:
	v4l2_device_unregister(&vgs->v4l2_dev);
err_pm:
	pm_runtime_dont_use_autosuspend(dev);
	pm_runtime_disable(dev);
	if (!pm_runtime_status_suspended(dev))
		hisi_vgs_runtime_suspend(dev);
	pm_runtime_set_suspended(dev);
err_free:
	mutex_destroy(&vgs->lock);
	kfree(vgs);

	return ret;
}

static void hisi_vgs_remove(struct platform_device *pdev)
{
	struct hisi_vgs_dev *vgs = platform_get_drvdata(pdev);

	/*
	 * No new jobs; a running one ends by its interrupt or, at the latest,
	 * by the watchdog. Then the block is powered down. The video device
	 * goes last: files that are still open keep @vgs, the mem2mem device
	 * and the V4L2 device alive until they are closed (the release
	 * callback of the video device frees them), and when none is open
	 * that happens inside video_unregister_device().
	 */
	hisi_vgs_quiesce(vgs);
	cancel_delayed_work_sync(&vgs->watchdog);

	pm_runtime_dont_use_autosuspend(&pdev->dev);
	pm_runtime_disable(&pdev->dev);
	if (!pm_runtime_status_suspended(&pdev->dev))
		hisi_vgs_runtime_suspend(&pdev->dev);
	pm_runtime_set_suspended(&pdev->dev);

	devm_free_irq(&pdev->dev, vgs->irq, vgs);
	video_unregister_device(&vgs->vfd);
}

static const struct of_device_id hisi_vgs_of_match[] = {
	{ .compatible = "hisilicon,hi3536dv100-vgs", .data = &hisi_vgs_hi3536dv100 },
	{ }
};
MODULE_DEVICE_TABLE(of, hisi_vgs_of_match);

static struct platform_driver hisi_vgs_driver = {
	.probe = hisi_vgs_probe,
	.remove = hisi_vgs_remove,
	.driver = {
		.name = HISI_VGS_NAME,
		.pm = pm_ptr(&hisi_vgs_pm_ops),
		.of_match_table = hisi_vgs_of_match,
	},
};
module_platform_driver(hisi_vgs_driver);

MODULE_DESCRIPTION("HiSilicon VGS scaler and rotator V4L2 mem2mem driver");
MODULE_AUTHOR("Dylan Corrales <deathcamel58@gmail.com>");
MODULE_LICENSE("GPL");
