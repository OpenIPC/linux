// SPDX-License-Identifier: GPL-2.0
/*
 * HiSilicon motion detection unit (MDU) V4L2 memory-to-memory driver.
 *
 * Luma pictures go in on the output queue; the previous picture of the queue
 * is the reference. For every picture one metadata buffer comes out
 * (V4L2_META_FMT_HISI_MDU): the map of sums of absolute differences, the list
 * of moving objects and the statistics of the hardware.
 *
 * Copyright (C) 2026 Dylan Corrales
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/hisi-mdu.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/mfd/syscon.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>
#include <linux/reset.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>

#include <media/v4l2-common.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-mem2mem.h>
#include <media/videobuf2-dma-contig.h>

#include "hisi-mdu-regs.h"

#define HISI_MDU_NAME		"hisi-mdu"

#define HISI_MDU_MIN_SIZE	16
#define HISI_MDU_SIZE_ALIGN	16	/* whole 16x16 windows, as the vendor API */
#define HISI_MDU_STRIDE_ALIGN	64	/* data sheet: stride multiple of 64 bytes */
/* One in the hardware, one held as reference, one for the application */
#define HISI_MDU_MIN_OUT_BUFS	3
#define HISI_MDU_MAX_OBJS	128
#define HISI_MDU_DEF_OBJS	32
#define HISI_MDU_DEF_WIDTH	640
#define HISI_MDU_DEF_HEIGHT	480
#define HISI_MDU_DEF_THRESHOLD	100	/* vendor recommendation */
#define HISI_MDU_MAX_THRESHOLD	4080	/* 16 x 255: largest SAD of a 4x4 block */
#define HISI_MDU_DEF_BG_WEIGHT	128
#define HISI_MDU_TIMEOUT_MS	200	/* software watchdog without a clock rate */
#define HISI_MDU_WATCHDOG_MIN_MS	50
#define HISI_MDU_WATCHDOG_MAX_MS	5000
/*
 * Measured on the Hi3520D: a search pass takes 0.689 MDU clock cycles per
 * pixel. The hardware timeout is an interrupt flag (the job still ends), so
 * give it a wide margin against DDR contention.
 */
#define HISI_MDU_CYCLES_PER_KPIX	689
#define HISI_MDU_TIMEOUT_MARGIN		4
#define HISI_MDU_AUTOSUSPEND_MS	100

/**
 * struct hisi_mdu_variant - per-SoC differences
 * @name: name reported in VIDIOC_QUERYCAP
 * @max_width: largest picture width
 * @max_height: largest picture height
 */
struct hisi_mdu_variant {
	const char *name;
	u16 max_width;
	u16 max_height;
};

struct hisi_mdu_fmt {
	u32 fourcc;
	u8 size_quarters;	/* sizeimage = bytesperline * height * q / 4 */
};

static const struct hisi_mdu_fmt hisi_mdu_fmts[] = {
	{ V4L2_PIX_FMT_GREY, 4 },
	{ V4L2_PIX_FMT_NV12, 6 },
	{ V4L2_PIX_FMT_NV21, 6 },
	{ V4L2_PIX_FMT_NV16, 8 },
	{ V4L2_PIX_FMT_NV61, 8 },
};

struct hisi_mdu_params {
	u32 algorithm;
	u32 block16;
	u32 sad16;
	u32 bg_weight;
	u32 max_objs;
	u32 min_obj_w;
	u32 min_obj_h;
	u32 threshold;
};

/* Layout of one result buffer for a given set of parameters */
struct hisi_mdu_layout {
	u32 obj_offset;
	u32 sad_offset;
	u32 sad_cols;
	u32 sad_rows;
	u32 sad_stride;
	u32 size;
};

struct hisi_mdu_dev {
	struct device *dev;
	const struct hisi_mdu_variant *var;
	void __iomem *base;
	struct clk *clk;
	struct reset_control *rst;
	int irq;

	struct regmap *sel_map;		/* MDU/DDRT port select */
	u32 sel_off;
	u32 sel_bit;
	u32 sel_val;

	struct v4l2_device v4l2_dev;
	struct video_device vfd;
	struct v4l2_m2m_dev *m2m_dev;
	struct mutex lock;		/* video device and queue ioctls, ctxs */
	struct list_head ctxs;		/* open files */

	/*
	 * A job belongs to exactly one finisher. device_run() publishes it in
	 * @curr; the interrupt moves it to @done for its thread, the watchdog
	 * takes it from @curr. Whoever finds its pointer NULL has lost and
	 * leaves the job alone.
	 */
	spinlock_t hw_lock;		/* curr, done, done_status */
	struct hisi_mdu_ctx *curr;	/* job the hardware is running */
	struct hisi_mdu_ctx *done;	/* job the interrupt has claimed */
	u32 done_status;		/* interrupt status of @done */
	struct delayed_work watchdog;
};

struct hisi_mdu_ctx {
	struct v4l2_fh fh;
	struct list_head node;		/* in hisi_mdu_dev.ctxs, under dev->lock */
	struct hisi_mdu_dev *dev;
	struct v4l2_ctrl_handler hdl;

	spinlock_t ctrl_lock;		/* params */
	struct hisi_mdu_params params;

	/* Snapshot for the running job: what the hardware was programmed with */
	struct hisi_mdu_params job;
	struct hisi_mdu_layout job_lay;

	struct v4l2_pix_format src_fmt;

	struct vb2_v4l2_buffer *ref;	/* previous picture, kept until the next job */
	void *bg_cpu;
	dma_addr_t bg_dma;
	size_t bg_size;
	u32 bg_stride;
	u32 sequence;
};

static const struct hisi_mdu_variant hisi_mdu_hi3520d = {
	.name = "Hi3520D MDU",
	.max_width = 960,
	.max_height = 576,
};

static inline u32 mdu_read(struct hisi_mdu_dev *mdu, u32 off)
{
	return readl(mdu->base + off);
}

static inline void mdu_write(struct hisi_mdu_dev *mdu, u32 off, u32 val)
{
	writel(val, mdu->base + off);
}

static inline struct hisi_mdu_ctx *file_to_ctx(struct file *file)
{
	return container_of(file_to_v4l2_fh(file), struct hisi_mdu_ctx, fh);
}

static const struct hisi_mdu_fmt *hisi_mdu_find_fmt(u32 fourcc)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(hisi_mdu_fmts); i++)
		if (hisi_mdu_fmts[i].fourcc == fourcc)
			return &hisi_mdu_fmts[i];

	return NULL;
}

/* ------------------------------------------------------------ result layout */

static void hisi_mdu_calc_layout(u32 width, u32 height, u32 max_objs,
				 bool block16, bool sad16,
				 struct hisi_mdu_layout *lay)
{
	u32 win = block16 ? 16 : 8;

	lay->obj_offset = sizeof(struct hisi_mdu_result);
	lay->sad_offset = lay->obj_offset +
			  ALIGN(max_objs * sizeof(struct hisi_mdu_obj), 16);
	lay->sad_cols = DIV_ROUND_UP(width, win);
	lay->sad_rows = DIV_ROUND_UP(height, win);
	lay->sad_stride = ALIGN(lay->sad_cols * (sad16 ? 2 : 1), 16);
	lay->size = lay->sad_offset + lay->sad_rows * lay->sad_stride;
}

/* Buffer size for a picture size: the worst case of every parameter */
static u32 hisi_mdu_meta_size(u32 width, u32 height)
{
	struct hisi_mdu_layout lay;

	hisi_mdu_calc_layout(width, height, HISI_MDU_MAX_OBJS, false, true,
			     &lay);

	return lay.size;
}

/* ----------------------------------------------------------------- hardware */

static void hisi_mdu_hw_reset(struct hisi_mdu_dev *mdu)
{
	reset_control_assert(mdu->rst);
	usleep_range(10, 20);
	reset_control_deassert(mdu->rst);
	usleep_range(10, 20);
}

/* Hardware timeout (cycles) of one job: four times the nominal time */
static u32 hisi_mdu_cycle_budget(const struct hisi_mdu_ctx *ctx)
{
	u64 cycles = div_u64((u64)ctx->src_fmt.width * ctx->src_fmt.height *
			     HISI_MDU_CYCLES_PER_KPIX, 1000);

	if (ctx->job.algorithm == HISI_MDU_ALG_BACKGROUND)
		cycles *= 2;
	return min_t(u64, cycles * HISI_MDU_TIMEOUT_MARGIN, U32_MAX);
}

/* Called with hw_lock held: register writes only, nothing here may sleep */
static void hisi_mdu_hw_start(struct hisi_mdu_dev *mdu,
			      struct hisi_mdu_ctx *ctx,
			      dma_addr_t cur, dma_addr_t ref, dma_addr_t res,
			      u32 budget)
{
	const struct hisi_mdu_params *p = &ctx->job;
	const struct hisi_mdu_layout *lay = &ctx->job_lay;
	u32 stride = ctx->src_fmt.bytesperline;
	u32 mode, v;

	mode = MDU_MODE_WRLOCK | MDU_MODE_SAD_OUT | MDU_MODE_OBJ_OUT |
	       MDU_MODE_EG_FIND | MDU_MODE_CLKGATE;
	if (p->algorithm == HISI_MDU_ALG_FRAME_REF)
		mode |= MDU_MODE_FRAME_REF;
	else
		mode |= MDU_MODE_BG_UPDATE;
	if (p->sad16)
		mode |= MDU_MODE_SAD16;
	if (budget) {
		mdu_write(mdu, MDU_TIMEOUT, budget);
		mode |= MDU_MODE_TIMEOUT_EN;
	}

	mdu_write(mdu, MDU_INTCLR, MDU_INT_ALL);
	mdu_write(mdu, MDU_INTEN, MDU_INT_ALL);

	mdu_write(mdu, MDU_VEDIMGSIZE,
		  ((ctx->src_fmt.height - 1) << MDU_IMG_HEIGHT_SHIFT) |
		  (ctx->src_fmt.width - 1));
	mdu_write(mdu, MDU_MODE, mode);

	mdu_write(mdu, MDU_REF_YADDR, ref);
	mdu_write(mdu, MDU_REF_YSTRIDE, stride);
	mdu_write(mdu, MDU_CUR_YADDR, cur);
	mdu_write(mdu, MDU_CUR_YSTRIDE, stride);
	mdu_write(mdu, MDU_BACKGROUND_ADDR, ctx->bg_dma);
	mdu_write(mdu, MDU_BACKGROUND_STRIDE, ctx->bg_stride);
	mdu_write(mdu, MDU_MBSAD_ADDR, res + lay->sad_offset);
	mdu_write(mdu, MDU_MBSAD_STRIDE, lay->sad_stride);
	mdu_write(mdu, MDU_OBJ_ADDR, res + lay->obj_offset);

	mdu_write(mdu, MDU_BG_UP_WEIGHT,
		  (p->bg_weight << 8) | MDU_WEIGHT_SUM_EXP);
	mdu_write(mdu, MDU_MBSAD_TH, p->threshold);
	mdu_write(mdu, MDU_WND_SIZE, p->block16);

	/* keep the search timeout in [31:16] at its reset value */
	v = mdu_read(mdu, MDU_MIN_OBJ_SIZE) & 0xffff0000;
	mdu_write(mdu, MDU_MIN_OBJ_SIZE, v | (p->min_obj_h << 8) | p->min_obj_w);
	mdu_write(mdu, MDU_MAX_OBJ_CNT, p->max_objs);

	/* everything is programmed: start last, as the vendor driver does */
	mdu_write(mdu, MDU_START, 1);
}

static void hisi_mdu_read_stats(struct hisi_mdu_dev *mdu,
				struct hisi_mdu_stats *st, u32 cnt_reg,
				u32 max_objs)
{
	u32 v = mdu_read(mdu, cnt_reg);

	st->obj_count = min(v & 0xffff, max_objs);
	st->max_obj_index = v >> 16;
	st->max_obj_size = mdu_read(mdu, cnt_reg + 4);
	st->total_obj_size = mdu_read(mdu, cnt_reg + 8);
	st->move_pix_count = mdu_read(mdu, cnt_reg + 12);
}

/* ----------------------------------------------------------------- job flow */

/*
 * Fill the header from the snapshot the job was started with and hand both
 * buffers back. @ran is false when the block could not be powered: the
 * hardware was never started, so there is nothing to read or reset and no
 * runtime PM reference to drop.
 */
static void hisi_mdu_job_done(struct hisi_mdu_dev *mdu,
			      struct hisi_mdu_ctx *ctx, u32 status, bool ran)
{
	const struct hisi_mdu_params *p = &ctx->job;
	const struct hisi_mdu_layout *lay = &ctx->job_lay;
	enum vb2_buffer_state state = VB2_BUF_STATE_ERROR;
	struct vb2_v4l2_buffer *src, *dst;
	struct hisi_mdu_result *hdr;
	bool ok;

	src = v4l2_m2m_src_buf_remove(ctx->fh.m2m_ctx);
	dst = v4l2_m2m_dst_buf_remove(ctx->fh.m2m_ctx);

	ok = ran && (status & MDU_INT_ENDOFPIC) &&
	     !(status & (MDU_INT_BUS_ERR | MDU_INT_CFG_ERR | MDU_INT_TIMEOUT));
	if (status & MDU_INT_BUS_ERR)
		dev_err_ratelimited(mdu->dev, "bus error\n");
	if (status & MDU_INT_CFG_ERR)
		dev_err_ratelimited(mdu->dev, "configuration error\n");

	hdr = vb2_plane_vaddr(&dst->vb2_buf, 0);
	if (hdr) {
		memset(hdr, 0, sizeof(*hdr));
		hdr->version = HISI_MDU_RESULT_VERSION;
		hdr->status = status;
		hdr->width = ctx->src_fmt.width;
		hdr->height = ctx->src_fmt.height;
		hdr->sad_cols = lay->sad_cols;
		hdr->sad_rows = lay->sad_rows;
		hdr->sad_stride = lay->sad_stride;
		hdr->sad_offset = lay->sad_offset;
		hdr->obj_offset = lay->obj_offset;
		hdr->obj_capacity = p->max_objs;
		hdr->frame_sequence = ctx->sequence;
		if (p->algorithm == HISI_MDU_ALG_BACKGROUND)
			hdr->flags |= HISI_MDU_FLAG_BACKGROUND;
		if (p->sad16)
			hdr->flags |= HISI_MDU_FLAG_SAD16;
		if (!ctx->ref)
			hdr->flags |= HISI_MDU_FLAG_FIRST;
		if (ok) {
			hisi_mdu_read_stats(mdu, &hdr->stats, MDU_OBJ_CNT,
					    p->max_objs);
			hdr->obj_valid = hdr->stats.obj_count;
			if (p->algorithm == HISI_MDU_ALG_BACKGROUND) {
				hisi_mdu_read_stats(mdu, &hdr->stats_bg,
						    MDU_OBJ_CNT1, p->max_objs);
				/* only the background search stores objects */
				hdr->obj_valid = hdr->stats_bg.obj_count;
			}
			state = VB2_BUF_STATE_DONE;
		} else {
			hdr->flags |= HISI_MDU_FLAG_ERROR;
		}
	}

	if (state == VB2_BUF_STATE_DONE) {
		vb2_set_plane_payload(&dst->vb2_buf, 0, lay->size);
	} else {
		vb2_set_plane_payload(&dst->vb2_buf, 0, hdr ? sizeof(*hdr) : 0);
		/* the block did not finish cleanly: do not trust its state */
		if (ran)
			hisi_mdu_hw_reset(mdu);
	}

	v4l2_m2m_buf_copy_metadata(src, dst);
	dst->sequence = ctx->sequence++;
	dst->field = V4L2_FIELD_NONE;

	/* The previous reference is free now; this picture is the next one */
	if (ctx->ref)
		v4l2_m2m_buf_done(ctx->ref, VB2_BUF_STATE_DONE);
	ctx->ref = src;
	v4l2_m2m_buf_done(dst, state);

	if (ran)
		pm_runtime_put_autosuspend(mdu->dev);
	v4l2_m2m_job_finish(mdu->m2m_dev, ctx->fh.m2m_ctx);
}

static void hisi_mdu_device_run(void *priv)
{
	struct hisi_mdu_ctx *ctx = priv;
	struct hisi_mdu_dev *mdu = ctx->dev;
	struct vb2_v4l2_buffer *src, *dst;
	dma_addr_t cur, ref, res;
	unsigned long flags, rate;
	u32 budget, wd_ms;
	int ret;

	src = v4l2_m2m_next_src_buf(ctx->fh.m2m_ctx);
	dst = v4l2_m2m_next_dst_buf(ctx->fh.m2m_ctx);

	/*
	 * One consistent snapshot of the controls for the whole job: the
	 * hardware is programmed from it and the header is written from it,
	 * whatever user space sets while the picture is in the block.
	 */
	spin_lock_irqsave(&ctx->ctrl_lock, flags);
	ctx->job = ctx->params;
	spin_unlock_irqrestore(&ctx->ctrl_lock, flags);
	hisi_mdu_calc_layout(ctx->src_fmt.width, ctx->src_fmt.height,
			     ctx->job.max_objs, ctx->job.block16,
			     ctx->job.sad16, &ctx->job_lay);

	cur = vb2_dma_contig_plane_dma_addr(&src->vb2_buf, 0);
	/* The first picture of a stream is its own reference */
	ref = ctx->ref ? vb2_dma_contig_plane_dma_addr(&ctx->ref->vb2_buf, 0) :
			 cur;
	res = vb2_dma_contig_plane_dma_addr(&dst->vb2_buf, 0);

	ret = pm_runtime_resume_and_get(mdu->dev);
	if (ret) {
		/* No reference is held and the job was never published */
		dev_err_ratelimited(mdu->dev, "cannot power up: %d\n", ret);
		hisi_mdu_job_done(mdu, ctx, 0, false);
		return;
	}

	/*
	 * Software watchdog: eight times the nominal job time, at least 50 ms
	 * and at most 5 s. A clock that reports no rate (0 Hz) gives no hardware
	 * timeout and a fixed watchdog.
	 */
	rate = clk_get_rate(mdu->clk);
	budget = rate ? hisi_mdu_cycle_budget(ctx) : 0;
	wd_ms = HISI_MDU_TIMEOUT_MS;
	if (budget)
		wd_ms = clamp_t(u64, div64_u64((u64)budget * 2 * MSEC_PER_SEC,
					       rate),
				HISI_MDU_WATCHDOG_MIN_MS,
				HISI_MDU_WATCHDOG_MAX_MS);

	/*
	 * Publish the job, arm the watchdog and start the block in one
	 * section: an interrupt can only be taken once the job it belongs to
	 * is in @curr, and hisi_mdu_hw_start() clears what an earlier job may
	 * have left pending before it starts this one.
	 */
	spin_lock_irqsave(&mdu->hw_lock, flags);
	mdu->curr = ctx;
	schedule_delayed_work(&mdu->watchdog, msecs_to_jiffies(wd_ms));
	hisi_mdu_hw_start(mdu, ctx, cur, ref, res, budget);
	spin_unlock_irqrestore(&mdu->hw_lock, flags);
}

/*
 * The interrupt is enabled only while the block is powered (runtime PM), so
 * the status register can always be read here.
 */
static irqreturn_t hisi_mdu_irq(int irq, void *data)
{
	struct hisi_mdu_dev *mdu = data;
	u32 status;

	spin_lock(&mdu->hw_lock);
	status = mdu_read(mdu, MDU_INTSTAT) & MDU_INT_ALL;
	if (!status) {
		spin_unlock(&mdu->hw_lock);
		return IRQ_NONE;
	}
	mdu_write(mdu, MDU_INTCLR, status);
	if (!mdu->curr) {
		/*
		 * No running job. If the thread has not yet taken the job this
		 * interrupt follows (an error raised after the end of the
		 * picture), the cause still belongs to it; otherwise the job
		 * is finished or the watchdog took it, and the cause is
		 * dropped. It can never reach the next job.
		 */
		if (mdu->done)
			mdu->done_status |= status;
		spin_unlock(&mdu->hw_lock);
		return IRQ_HANDLED;
	}
	mdu->done = mdu->curr;
	mdu->done_status = status;
	mdu->curr = NULL;
	spin_unlock(&mdu->hw_lock);

	return IRQ_WAKE_THREAD;
}

static irqreturn_t hisi_mdu_irq_thread(int irq, void *data)
{
	struct hisi_mdu_dev *mdu = data;
	struct hisi_mdu_ctx *ctx;
	unsigned long flags;
	u32 status;

	spin_lock_irqsave(&mdu->hw_lock, flags);
	ctx = mdu->done;
	status = mdu->done_status;
	mdu->done = NULL;
	spin_unlock_irqrestore(&mdu->hw_lock, flags);

	if (!ctx)
		return IRQ_HANDLED;

	/*
	 * Synchronous: a watchdog instance that has already started must not
	 * run against the next job, which job_done() below can start.
	 */
	cancel_delayed_work_sync(&mdu->watchdog);
	hisi_mdu_job_done(mdu, ctx, status, true);

	return IRQ_HANDLED;
}

static void hisi_mdu_watchdog(struct work_struct *work)
{
	struct hisi_mdu_dev *mdu =
		container_of(work, struct hisi_mdu_dev, watchdog.work);
	struct hisi_mdu_ctx *ctx;
	unsigned long flags;

	spin_lock_irqsave(&mdu->hw_lock, flags);
	/* The interrupt claimed the job (or it is gone): the thread finishes it */
	ctx = mdu->curr;
	mdu->curr = NULL;
	spin_unlock_irqrestore(&mdu->hw_lock, flags);
	if (!ctx)
		return;

	/* job_done() resets the block, as for every job that did not end well */
	dev_err_ratelimited(mdu->dev, "job timed out, resetting\n");
	hisi_mdu_job_done(mdu, ctx, 0, true);
}

/*
 * No job_abort: a job is ended by the interrupt or by the watchdog, which
 * claim it under hw_lock. An abort called from STREAMOFF, close or remove()
 * would be a third finisher, so a hung job makes those calls wait for the
 * watchdog instead (at least 50 ms, eight times the nominal job time).
 */
static const struct v4l2_m2m_ops hisi_mdu_m2m_ops = {
	.device_run = hisi_mdu_device_run,
};

/* ------------------------------------------------------------------- queues */

static int hisi_mdu_queue_setup(struct vb2_queue *vq, unsigned int *nbuffers,
				unsigned int *nplanes, unsigned int sizes[],
				struct device *alloc_devs[])
{
	struct hisi_mdu_ctx *ctx = vb2_get_drv_priv(vq);
	u32 size;

	if (V4L2_TYPE_IS_OUTPUT(vq->type)) {
		size = ctx->src_fmt.sizeimage;
		/*
		 * One buffer stays held as the reference: also with
		 * VIDIOC_CREATE_BUFS (REQBUFS has min_reqbufs_allocation)
		 * the queue gets at least HISI_MDU_MIN_OUT_BUFS buffers.
		 */
		if (vb2_get_num_buffers(vq) + *nbuffers < HISI_MDU_MIN_OUT_BUFS)
			*nbuffers = HISI_MDU_MIN_OUT_BUFS -
				    vb2_get_num_buffers(vq);
	} else {
		size = hisi_mdu_meta_size(ctx->src_fmt.width,
					  ctx->src_fmt.height);
	}

	if (*nplanes)
		return sizes[0] < size ? -EINVAL : 0;

	*nplanes = 1;
	sizes[0] = size;

	return 0;
}

static int hisi_mdu_buf_prepare(struct vb2_buffer *vb)
{
	struct hisi_mdu_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	u32 size;

	if (V4L2_TYPE_IS_OUTPUT(vb->vb2_queue->type)) {
		size = ctx->src_fmt.sizeimage;
		if (vb2_plane_size(vb, 0) < size)
			return -EINVAL;
		vb2_set_plane_payload(vb, 0, size);
	} else {
		size = hisi_mdu_meta_size(ctx->src_fmt.width,
					  ctx->src_fmt.height);
		if (vb2_plane_size(vb, 0) < size)
			return -EINVAL;
	}

	/* the hardware ignores the low four address bits */
	if (vb2_dma_contig_plane_dma_addr(vb, 0) & 0xf)
		return -EINVAL;

	return 0;
}

static void hisi_mdu_buf_queue(struct vb2_buffer *vb)
{
	struct hisi_mdu_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);

	v4l2_m2m_buf_queue(ctx->fh.m2m_ctx, to_vb2_v4l2_buffer(vb));
}

static void hisi_mdu_return_buffers(struct hisi_mdu_ctx *ctx,
				    struct vb2_queue *vq,
				    enum vb2_buffer_state state)
{
	struct vb2_v4l2_buffer *vbuf;

	for (;;) {
		if (V4L2_TYPE_IS_OUTPUT(vq->type))
			vbuf = v4l2_m2m_src_buf_remove(ctx->fh.m2m_ctx);
		else
			vbuf = v4l2_m2m_dst_buf_remove(ctx->fh.m2m_ctx);
		if (!vbuf)
			break;
		v4l2_m2m_buf_done(vbuf, state);
	}

	/* The reference was processed; it is only held back for the next job */
	if (V4L2_TYPE_IS_OUTPUT(vq->type) && ctx->ref) {
		v4l2_m2m_buf_done(ctx->ref, VB2_BUF_STATE_DONE);
		ctx->ref = NULL;
	}
}

static void hisi_mdu_free_bg(struct hisi_mdu_ctx *ctx)
{
	if (!ctx->bg_cpu)
		return;

	dma_free_coherent(ctx->dev->dev, ctx->bg_size, ctx->bg_cpu,
			  ctx->bg_dma);
	ctx->bg_cpu = NULL;
}

static int hisi_mdu_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	struct hisi_mdu_ctx *ctx = vb2_get_drv_priv(vq);

	if (!V4L2_TYPE_IS_OUTPUT(vq->type))
		return 0;

	ctx->sequence = 0;
	ctx->ref = NULL;

	/*
	 * The background picture is owned by the driver and starts at zero
	 * (cleared below: the DMA API does not promise zeroed memory). It is
	 * always provided, so a stray enable bit cannot write into a user
	 * buffer.
	 */
	ctx->bg_stride = ctx->src_fmt.bytesperline;
	ctx->bg_size = ctx->bg_stride * ctx->src_fmt.height;
	ctx->bg_cpu = dma_alloc_coherent(ctx->dev->dev, ctx->bg_size,
					 &ctx->bg_dma, GFP_KERNEL);
	if (!ctx->bg_cpu) {
		hisi_mdu_return_buffers(ctx, vq, VB2_BUF_STATE_QUEUED);
		return -ENOMEM;
	}
	memset(ctx->bg_cpu, 0, ctx->bg_size);

	return 0;
}

static void hisi_mdu_stop_streaming(struct vb2_queue *vq)
{
	struct hisi_mdu_ctx *ctx = vb2_get_drv_priv(vq);

	hisi_mdu_return_buffers(ctx, vq, VB2_BUF_STATE_ERROR);
	if (V4L2_TYPE_IS_OUTPUT(vq->type))
		hisi_mdu_free_bg(ctx);
}

static const struct vb2_ops hisi_mdu_qops = {
	.queue_setup = hisi_mdu_queue_setup,
	.buf_prepare = hisi_mdu_buf_prepare,
	.buf_queue = hisi_mdu_buf_queue,
	.start_streaming = hisi_mdu_start_streaming,
	.stop_streaming = hisi_mdu_stop_streaming,
};

static int hisi_mdu_queue_init(void *priv, struct vb2_queue *src_vq,
			       struct vb2_queue *dst_vq)
{
	struct hisi_mdu_ctx *ctx = priv;
	int ret;

	src_vq->type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
	src_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	src_vq->drv_priv = ctx;
	src_vq->ops = &hisi_mdu_qops;
	src_vq->mem_ops = &vb2_dma_contig_memops;
	src_vq->buf_struct_size = sizeof(struct v4l2_m2m_buffer);
	src_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	src_vq->min_reqbufs_allocation = HISI_MDU_MIN_OUT_BUFS;
	src_vq->lock = &ctx->dev->lock;
	src_vq->dev = ctx->dev->dev;

	ret = vb2_queue_init(src_vq);
	if (ret)
		return ret;

	/* The driver writes the header through a kernel mapping: MMAP only */
	dst_vq->type = V4L2_BUF_TYPE_META_CAPTURE;
	dst_vq->io_modes = VB2_MMAP;
	dst_vq->drv_priv = ctx;
	dst_vq->ops = &hisi_mdu_qops;
	dst_vq->mem_ops = &vb2_dma_contig_memops;
	dst_vq->buf_struct_size = sizeof(struct v4l2_m2m_buffer);
	dst_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	dst_vq->lock = &ctx->dev->lock;
	dst_vq->dev = ctx->dev->dev;

	return vb2_queue_init(dst_vq);
}

/* ----------------------------------------------------------------- controls */

static const char * const hisi_mdu_alg_menu[] = {
	"Background",
	"Frame reference",
};

static const char * const hisi_mdu_block_menu[] = {
	"8x8",
	"16x16",
};

static const char * const hisi_mdu_sad_menu[] = {
	"8 bit",
	"16 bit",
};

static int hisi_mdu_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct hisi_mdu_ctx *ctx =
		container_of(ctrl->handler, struct hisi_mdu_ctx, hdl);
	unsigned long flags;

	spin_lock_irqsave(&ctx->ctrl_lock, flags);
	switch (ctrl->id) {
	case V4L2_CID_HISI_MDU_ALGORITHM:
		ctx->params.algorithm = ctrl->val;
		break;
	case V4L2_CID_HISI_MDU_BLOCK_SIZE:
		ctx->params.block16 = ctrl->val;
		break;
	case V4L2_CID_HISI_MDU_SAD_BITS:
		ctx->params.sad16 = ctrl->val;
		break;
	case V4L2_CID_HISI_MDU_BG_WEIGHT:
		ctx->params.bg_weight = ctrl->val;
		break;
	case V4L2_CID_HISI_MDU_MAX_OBJECTS:
		ctx->params.max_objs = ctrl->val;
		break;
	case V4L2_CID_HISI_MDU_MIN_OBJ_WIDTH:
		ctx->params.min_obj_w = ctrl->val;
		break;
	case V4L2_CID_HISI_MDU_MIN_OBJ_HEIGHT:
		ctx->params.min_obj_h = ctrl->val;
		break;
	case V4L2_CID_DETECT_MD_GLOBAL_THRESHOLD:
		ctx->params.threshold = ctrl->val;
		break;
	default:
		spin_unlock_irqrestore(&ctx->ctrl_lock, flags);
		return -EINVAL;
	}
	spin_unlock_irqrestore(&ctx->ctrl_lock, flags);

	return 0;
}

static const struct v4l2_ctrl_ops hisi_mdu_ctrl_ops = {
	.s_ctrl = hisi_mdu_s_ctrl,
};

static void hisi_mdu_new_menu(struct hisi_mdu_ctx *ctx, u32 id,
			      const char *name, const char * const *items,
			      u8 max, u8 def)
{
	struct v4l2_ctrl_config cfg = {
		.ops = &hisi_mdu_ctrl_ops,
		.id = id,
		.name = name,
		.type = V4L2_CTRL_TYPE_MENU,
		.max = max,
		.def = def,
		.qmenu = items,
	};

	v4l2_ctrl_new_custom(&ctx->hdl, &cfg, NULL);
}

static void hisi_mdu_new_int(struct hisi_mdu_ctx *ctx, u32 id,
			     const char *name, s64 min, s64 max, s64 def)
{
	struct v4l2_ctrl_config cfg = {
		.ops = &hisi_mdu_ctrl_ops,
		.id = id,
		.name = name,
		.type = V4L2_CTRL_TYPE_INTEGER,
		.min = min,
		.max = max,
		.step = 1,
		.def = def,
	};

	v4l2_ctrl_new_custom(&ctx->hdl, &cfg, NULL);
}

static int hisi_mdu_init_ctrls(struct hisi_mdu_ctx *ctx)
{
	v4l2_ctrl_handler_init(&ctx->hdl, 8);

	hisi_mdu_new_menu(ctx, V4L2_CID_HISI_MDU_ALGORITHM, "Detection Algorithm",
			  hisi_mdu_alg_menu, HISI_MDU_ALG_FRAME_REF,
			  HISI_MDU_ALG_FRAME_REF);
	hisi_mdu_new_menu(ctx, V4L2_CID_HISI_MDU_BLOCK_SIZE, "SAD Block Size",
			  hisi_mdu_block_menu, HISI_MDU_BLOCK_16x16,
			  HISI_MDU_BLOCK_8x8);
	hisi_mdu_new_menu(ctx, V4L2_CID_HISI_MDU_SAD_BITS, "SAD Entry Width",
			  hisi_mdu_sad_menu, HISI_MDU_SAD_16BIT,
			  HISI_MDU_SAD_16BIT);
	hisi_mdu_new_int(ctx, V4L2_CID_HISI_MDU_BG_WEIGHT,
			 "Background Update Weight", 1, 255,
			 HISI_MDU_DEF_BG_WEIGHT);
	hisi_mdu_new_int(ctx, V4L2_CID_HISI_MDU_MAX_OBJECTS, "Maximum Objects",
			 1, HISI_MDU_MAX_OBJS, HISI_MDU_DEF_OBJS);
	hisi_mdu_new_int(ctx, V4L2_CID_HISI_MDU_MIN_OBJ_WIDTH,
			 "Minimum Object Width", 1, 255, 1);
	hisi_mdu_new_int(ctx, V4L2_CID_HISI_MDU_MIN_OBJ_HEIGHT,
			 "Minimum Object Height", 1, 255, 1);
	v4l2_ctrl_new_std(&ctx->hdl, &hisi_mdu_ctrl_ops,
			  V4L2_CID_DETECT_MD_GLOBAL_THRESHOLD, 0,
			  HISI_MDU_MAX_THRESHOLD, 1, HISI_MDU_DEF_THRESHOLD);

	if (ctx->hdl.error)
		return ctx->hdl.error;

	/* Defaults are applied by the first job through the stored params */
	ctx->params.algorithm = HISI_MDU_ALG_FRAME_REF;
	ctx->params.block16 = HISI_MDU_BLOCK_8x8;
	ctx->params.sad16 = HISI_MDU_SAD_16BIT;
	ctx->params.bg_weight = HISI_MDU_DEF_BG_WEIGHT;
	ctx->params.max_objs = HISI_MDU_DEF_OBJS;
	ctx->params.min_obj_w = 1;
	ctx->params.min_obj_h = 1;
	ctx->params.threshold = HISI_MDU_DEF_THRESHOLD;

	return 0;
}

/* -------------------------------------------------------------- ioctl calls */

static void hisi_mdu_fill_src(const struct hisi_mdu_dev *mdu,
			      struct v4l2_pix_format *pix,
			      const struct hisi_mdu_fmt *fmt)
{
	u32 width = pix->width;
	u32 height = pix->height;
	u32 bpl;

	v4l_bound_align_image(&width, HISI_MDU_MIN_SIZE, mdu->var->max_width,
			      ilog2(HISI_MDU_SIZE_ALIGN),
			      &height, HISI_MDU_MIN_SIZE, mdu->var->max_height,
			      ilog2(HISI_MDU_SIZE_ALIGN), 0);

	/* The stride register has 16 bits */
	bpl = clamp(ALIGN(pix->bytesperline, HISI_MDU_STRIDE_ALIGN),
		    ALIGN(width, HISI_MDU_STRIDE_ALIGN),
		    (u32)(U16_MAX & ~(HISI_MDU_STRIDE_ALIGN - 1)));

	pix->width = width;
	pix->height = height;
	pix->pixelformat = fmt->fourcc;
	pix->bytesperline = bpl;
	pix->sizeimage = bpl * height * fmt->size_quarters / 4;
	pix->field = V4L2_FIELD_NONE;
	if (!pix->colorspace)
		pix->colorspace = V4L2_COLORSPACE_REC709;
	pix->priv = 0;
}

static int hisi_mdu_querycap(struct file *file, void *priv,
			     struct v4l2_capability *cap)
{
	struct hisi_mdu_ctx *ctx = file_to_ctx(file);

	strscpy(cap->driver, HISI_MDU_NAME, sizeof(cap->driver));
	strscpy(cap->card, ctx->dev->var->name, sizeof(cap->card));
	snprintf(cap->bus_info, sizeof(cap->bus_info), "platform:%s",
		 dev_name(ctx->dev->dev));

	return 0;
}

static int hisi_mdu_enum_fmt_out(struct file *file, void *priv,
				 struct v4l2_fmtdesc *f)
{
	if (f->index >= ARRAY_SIZE(hisi_mdu_fmts))
		return -EINVAL;

	f->pixelformat = hisi_mdu_fmts[f->index].fourcc;

	return 0;
}

static int hisi_mdu_enum_fmt_meta(struct file *file, void *priv,
				  struct v4l2_fmtdesc *f)
{
	if (f->index)
		return -EINVAL;

	f->pixelformat = V4L2_META_FMT_HISI_MDU;

	return 0;
}

static int hisi_mdu_enum_framesizes(struct file *file, void *priv,
				    struct v4l2_frmsizeenum *fsize)
{
	const struct hisi_mdu_variant *var = file_to_ctx(file)->dev->var;

	if (fsize->index || !hisi_mdu_find_fmt(fsize->pixel_format))
		return -EINVAL;

	fsize->type = V4L2_FRMSIZE_TYPE_STEPWISE;
	fsize->stepwise.min_width = HISI_MDU_MIN_SIZE;
	fsize->stepwise.max_width = var->max_width;
	fsize->stepwise.step_width = HISI_MDU_SIZE_ALIGN;
	fsize->stepwise.min_height = HISI_MDU_MIN_SIZE;
	fsize->stepwise.max_height = var->max_height;
	fsize->stepwise.step_height = HISI_MDU_SIZE_ALIGN;

	return 0;
}

static int hisi_mdu_g_fmt_out(struct file *file, void *priv,
			      struct v4l2_format *f)
{
	f->fmt.pix = file_to_ctx(file)->src_fmt;

	return 0;
}

static int hisi_mdu_try_fmt_out(struct file *file, void *priv,
				struct v4l2_format *f)
{
	struct hisi_mdu_ctx *ctx = file_to_ctx(file);
	const struct hisi_mdu_fmt *fmt;

	fmt = hisi_mdu_find_fmt(f->fmt.pix.pixelformat);
	if (!fmt)
		fmt = &hisi_mdu_fmts[0];

	hisi_mdu_fill_src(ctx->dev, &f->fmt.pix, fmt);

	return 0;
}

static int hisi_mdu_s_fmt_out(struct file *file, void *priv,
			      struct v4l2_format *f)
{
	struct hisi_mdu_ctx *ctx = file_to_ctx(file);

	/* The metadata size follows the picture size: both queues must be idle */
	if (vb2_is_busy(v4l2_m2m_get_src_vq(ctx->fh.m2m_ctx)) ||
	    vb2_is_busy(v4l2_m2m_get_dst_vq(ctx->fh.m2m_ctx)))
		return -EBUSY;

	hisi_mdu_try_fmt_out(file, priv, f);
	ctx->src_fmt = f->fmt.pix;

	return 0;
}

static int hisi_mdu_g_fmt_meta(struct file *file, void *priv,
			       struct v4l2_format *f)
{
	struct hisi_mdu_ctx *ctx = file_to_ctx(file);
	struct v4l2_meta_format *meta = &f->fmt.meta;

	/* Not line based: width, height and bytesperline are zero */
	memset(meta, 0, sizeof(*meta));
	meta->dataformat = V4L2_META_FMT_HISI_MDU;
	meta->buffersize = hisi_mdu_meta_size(ctx->src_fmt.width,
					      ctx->src_fmt.height);

	return 0;
}

static const struct v4l2_ioctl_ops hisi_mdu_ioctl_ops = {
	.vidioc_querycap = hisi_mdu_querycap,

	.vidioc_enum_fmt_vid_out = hisi_mdu_enum_fmt_out,
	.vidioc_g_fmt_vid_out = hisi_mdu_g_fmt_out,
	.vidioc_try_fmt_vid_out = hisi_mdu_try_fmt_out,
	.vidioc_s_fmt_vid_out = hisi_mdu_s_fmt_out,

	.vidioc_enum_fmt_meta_cap = hisi_mdu_enum_fmt_meta,
	.vidioc_g_fmt_meta_cap = hisi_mdu_g_fmt_meta,
	.vidioc_try_fmt_meta_cap = hisi_mdu_g_fmt_meta,
	.vidioc_s_fmt_meta_cap = hisi_mdu_g_fmt_meta,

	.vidioc_enum_framesizes = hisi_mdu_enum_framesizes,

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

/* ---------------------------------------------------------- file operations */

static int hisi_mdu_open(struct file *file)
{
	struct hisi_mdu_dev *mdu = video_drvdata(file);
	struct hisi_mdu_ctx *ctx;
	int ret;

	ctx = kzalloc_obj(*ctx);
	if (!ctx)
		return -ENOMEM;

	if (mutex_lock_interruptible(&mdu->lock)) {
		ret = -ERESTARTSYS;
		goto err_free;
	}

	ctx->dev = mdu;
	spin_lock_init(&ctx->ctrl_lock);

	v4l2_fh_init(&ctx->fh, video_devdata(file));

	ctx->src_fmt.width = HISI_MDU_DEF_WIDTH;
	ctx->src_fmt.height = HISI_MDU_DEF_HEIGHT;
	hisi_mdu_fill_src(mdu, &ctx->src_fmt, &hisi_mdu_fmts[0]);

	ret = hisi_mdu_init_ctrls(ctx);
	if (ret)
		goto err_exit;
	ctx->fh.ctrl_handler = &ctx->hdl;

	ctx->fh.m2m_ctx = v4l2_m2m_ctx_init(mdu->m2m_dev, ctx,
					    hisi_mdu_queue_init);
	if (IS_ERR(ctx->fh.m2m_ctx)) {
		ret = PTR_ERR(ctx->fh.m2m_ctx);
		goto err_exit;
	}

	v4l2_fh_add(&ctx->fh, file);
	list_add_tail(&ctx->node, &mdu->ctxs);
	mutex_unlock(&mdu->lock);

	return 0;

err_exit:
	v4l2_ctrl_handler_free(&ctx->hdl);
	v4l2_fh_exit(&ctx->fh);
	mutex_unlock(&mdu->lock);
err_free:
	kfree(ctx);

	return ret;
}

static int hisi_mdu_release(struct file *file)
{
	struct hisi_mdu_dev *mdu = video_drvdata(file);
	struct hisi_mdu_ctx *ctx = file_to_ctx(file);

	mutex_lock(&mdu->lock);
	list_del(&ctx->node);
	v4l2_m2m_ctx_release(ctx->fh.m2m_ctx);
	hisi_mdu_free_bg(ctx);
	v4l2_ctrl_handler_free(&ctx->hdl);
	v4l2_fh_del(&ctx->fh, file);
	v4l2_fh_exit(&ctx->fh);
	mutex_unlock(&mdu->lock);
	kfree(ctx);

	return 0;
}

static const struct v4l2_file_operations hisi_mdu_fops = {
	.owner = THIS_MODULE,
	.open = hisi_mdu_open,
	.release = hisi_mdu_release,
	.poll = v4l2_m2m_fop_poll,
	.unlocked_ioctl = video_ioctl2,
	.mmap = v4l2_m2m_fop_mmap,
};

/*
 * Called when the last user of the video device is gone: with an open file
 * the device outlives the unbind of the driver, and the file release still
 * needs the mutex, the mem2mem device and the V4L2 device (which holds the
 * reference to the platform device the buffers were allocated from).
 */
static void hisi_mdu_vfd_release(struct video_device *vfd)
{
	struct hisi_mdu_dev *mdu = container_of(vfd, struct hisi_mdu_dev, vfd);

	v4l2_m2m_release(mdu->m2m_dev);
	v4l2_device_unregister(&mdu->v4l2_dev);
	mutex_destroy(&mdu->lock);
	kfree(mdu);
}

static const struct video_device hisi_mdu_videodev = {
	.name = HISI_MDU_NAME,
	.fops = &hisi_mdu_fops,
	.ioctl_ops = &hisi_mdu_ioctl_ops,
	.minor = -1,
	/* hisi_mdu_vfd_release() is set once the device is registered, see probe */
	.release = video_device_release_empty,
	.vfl_dir = VFL_DIR_M2M,
	.device_caps = V4L2_CAP_VIDEO_OUTPUT | V4L2_CAP_META_CAPTURE |
		       V4L2_CAP_STREAMING,
};

/* --------------------------------------------------------- power management */

/*
 * The block must have its clock running and its reset released before any
 * register access: reading a clock-gated block can stall the bus. Nothing is
 * taken over from the boot loader or a previous owner: the reset is pulsed on
 * every power-up, and the DDR master port the MDU shares with the DDR test
 * unit is switched to the MDU.
 */
static int hisi_mdu_runtime_resume(struct device *dev)
{
	struct hisi_mdu_dev *mdu = dev_get_drvdata(dev);
	int ret;

	/*
	 * No failure is returned as it is: -EAGAIN is the one error the runtime
	 * PM core does not keep. Any other error would be kept in the state of
	 * the device and every later resume would fail with -EINVAL without
	 * calling this function, so one transient failure would end all
	 * motion detection until the driver is rebound. The next picture
	 * resumes again (probe maps the -EAGAIN of its first resume to -EIO).
	 */
	ret = clk_prepare_enable(mdu->clk);
	if (ret) {
		dev_err_ratelimited(dev, "cannot enable the clock: %d\n", ret);
		return -EAGAIN;
	}

	ret = reset_control_assert(mdu->rst);
	if (ret)
		goto err_clk;
	usleep_range(10, 20);
	ret = reset_control_deassert(mdu->rst);
	if (ret)
		goto err_clk;
	usleep_range(10, 20);

	ret = regmap_update_bits(mdu->sel_map, mdu->sel_off, BIT(mdu->sel_bit),
				 mdu->sel_val << mdu->sel_bit);
	if (ret)
		goto err_rst;

	enable_irq(mdu->irq);

	return 0;

err_rst:
	reset_control_assert(mdu->rst);
err_clk:
	clk_disable_unprepare(mdu->clk);
	dev_err_ratelimited(dev, "cannot power up the block: %d\n", ret);

	return -EAGAIN;
}

static int hisi_mdu_runtime_suspend(struct device *dev)
{
	struct hisi_mdu_dev *mdu = dev_get_drvdata(dev);

	/* Waits for a handler and its thread: none runs on a stopped block */
	disable_irq(mdu->irq);
	reset_control_assert(mdu->rst);
	clk_disable_unprepare(mdu->clk);

	return 0;
}

/*
 * Keep further jobs from starting and wait for the running one. The wait is
 * on the mem2mem context of that job, which the release of its file frees:
 * the lock the release holds for that keeps the context alive until the wait
 * is over. The interrupt and the watchdog finish a job without it.
 */
static void hisi_mdu_quiesce(struct hisi_mdu_dev *mdu)
{
	mutex_lock(&mdu->lock);
	v4l2_m2m_suspend(mdu->m2m_dev);
	mutex_unlock(&mdu->lock);
}

/* System sleep: let a running job finish, then power the block down */
static int hisi_mdu_suspend(struct device *dev)
{
	struct hisi_mdu_dev *mdu = dev_get_drvdata(dev);
	int ret;

	hisi_mdu_quiesce(mdu);

	ret = pm_runtime_force_suspend(dev);
	/* A failed suspend gets no resume call: do not leave the queue stopped */
	if (ret)
		v4l2_m2m_resume(mdu->m2m_dev);

	return ret;
}

static int hisi_mdu_resume(struct device *dev)
{
	struct hisi_mdu_dev *mdu = dev_get_drvdata(dev);
	int ret;

	ret = pm_runtime_force_resume(dev);
	/*
	 * Resume the queue even when the block did not come back: a job then
	 * ends with an error (its runtime resume fails) instead of waiting
	 * for a block that never answers.
	 */
	v4l2_m2m_resume(mdu->m2m_dev);

	return ret;
}

static const struct dev_pm_ops hisi_mdu_pm_ops = {
	SYSTEM_SLEEP_PM_OPS(hisi_mdu_suspend, hisi_mdu_resume)
	RUNTIME_PM_OPS(hisi_mdu_runtime_suspend, hisi_mdu_runtime_resume, NULL)
};

/* -------------------------------------------------------------------- probe */

/*
 * The MDU and the DDR test unit share one DDR master port, and the port can
 * belong to the DDR test unit after a reset. The property is required: the
 * driver does not rely on what the boot loader selected.
 */
static int hisi_mdu_get_select(struct hisi_mdu_dev *mdu)
{
	unsigned int args[3];

	mdu->sel_map =
		syscon_regmap_lookup_by_phandle_args(mdu->dev->of_node,
						     "hisilicon,ddrt-select",
						     ARRAY_SIZE(args), args);
	if (IS_ERR(mdu->sel_map))
		return dev_err_probe(mdu->dev, PTR_ERR(mdu->sel_map),
				     "no usable hisilicon,ddrt-select\n");

	if (args[1] > 31 || args[2] > 1)
		return dev_err_probe(mdu->dev, -EINVAL,
				     "hisilicon,ddrt-select: bad bit %u or value %u\n",
				     args[1], args[2]);

	mdu->sel_off = args[0];
	mdu->sel_bit = args[1];
	mdu->sel_val = args[2];

	return 0;
}

static int hisi_mdu_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct hisi_mdu_dev *mdu;
	int ret;

	/* Not devm: freed by the video device release, see hisi_mdu_vfd_release() */
	mdu = kzalloc_obj(*mdu);
	if (!mdu)
		return -ENOMEM;

	mdu->dev = dev;
	mdu->var = of_device_get_match_data(dev);
	if (!mdu->var) {
		ret = -ENODEV;
		goto err_free;
	}

	mutex_init(&mdu->lock);
	INIT_LIST_HEAD(&mdu->ctxs);
	spin_lock_init(&mdu->hw_lock);
	INIT_DELAYED_WORK(&mdu->watchdog, hisi_mdu_watchdog);
	platform_set_drvdata(pdev, mdu);

	mdu->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(mdu->base)) {
		ret = PTR_ERR(mdu->base);
		goto err_mutex;
	}

	mdu->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(mdu->clk)) {
		ret = dev_err_probe(dev, PTR_ERR(mdu->clk), "no clock\n");
		goto err_mutex;
	}

	mdu->rst = devm_reset_control_get_exclusive(dev, NULL);
	if (IS_ERR(mdu->rst)) {
		ret = dev_err_probe(dev, PTR_ERR(mdu->rst), "no reset\n");
		goto err_mutex;
	}

	ret = hisi_mdu_get_select(mdu);
	if (ret)
		goto err_mutex;

	mdu->irq = platform_get_irq(pdev, 0);
	if (mdu->irq < 0) {
		ret = mdu->irq;
		goto err_mutex;
	}

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret) {
		ret = dev_err_probe(dev, ret, "no 32-bit DMA\n");
		goto err_mutex;
	}
	/* Imported (dma-buf) pictures are mapped as one segment */
	dma_set_max_seg_size(dev, DMA_BIT_MASK(32));

	/*
	 * Stays disabled until the clock runs and the reset is released:
	 * runtime resume enables it, runtime suspend disables it.
	 */
	ret = devm_request_threaded_irq(dev, mdu->irq, hisi_mdu_irq,
					hisi_mdu_irq_thread, IRQF_NO_AUTOEN,
					dev_name(dev), mdu);
	if (ret) {
		ret = dev_err_probe(dev, ret, "cannot request irq\n");
		goto err_mutex;
	}

	pm_runtime_set_autosuspend_delay(dev, HISI_MDU_AUTOSUSPEND_MS);
	pm_runtime_use_autosuspend(dev);
	pm_runtime_enable(dev);

	/* Safe probe: clock on and reset released before the first read */
	ret = pm_runtime_resume_and_get(dev);
	if (ret) {
		/* -EAGAIN: the clock or the reset failed, see hisi_mdu_runtime_resume() */
		ret = dev_err_probe(dev, ret == -EAGAIN ? -EIO : ret,
				    "cannot power up\n");
		goto err_pm;
	}
	dev_dbg(dev, "%s, raw interrupt status 0x%08x\n", mdu->var->name,
		mdu_read(mdu, MDU_RAWINT));
	pm_runtime_put_autosuspend(dev);

	ret = v4l2_device_register(dev, &mdu->v4l2_dev);
	if (ret)
		goto err_pm;

	mdu->m2m_dev = v4l2_m2m_init(&hisi_mdu_m2m_ops);
	if (IS_ERR(mdu->m2m_dev)) {
		ret = PTR_ERR(mdu->m2m_dev);
		dev_err(dev, "cannot init mem2mem device: %d\n", ret);
		goto err_v4l2;
	}

	mdu->vfd = hisi_mdu_videodev;
	mdu->vfd.lock = &mdu->lock;
	mdu->vfd.v4l2_dev = &mdu->v4l2_dev;
	video_set_drvdata(&mdu->vfd, mdu);

	ret = video_register_device(&mdu->vfd, VFL_TYPE_VIDEO, -1);
	if (ret) {
		dev_err(dev, "cannot register video device: %d\n", ret);
		goto err_m2m;
	}
	/*
	 * A failed registration puts the device, which calls the release
	 * callback: the empty one of the template, so the error path below
	 * does the freeing. From here on the last user of the device frees it.
	 */
	mdu->vfd.release = hisi_mdu_vfd_release;

	v4l2_info(&mdu->v4l2_dev, "%s registered as /dev/video%d\n",
		  mdu->var->name, mdu->vfd.num);

	return 0;

err_m2m:
	v4l2_m2m_release(mdu->m2m_dev);
err_v4l2:
	v4l2_device_unregister(&mdu->v4l2_dev);
err_pm:
	/*
	 * Also after a failed first resume: pm_runtime_set_suspended() clears
	 * the runtime PM error, which would otherwise fail every resume of a
	 * later probe.
	 */
	pm_runtime_dont_use_autosuspend(dev);
	pm_runtime_disable(dev);
	if (!pm_runtime_status_suspended(dev))
		hisi_mdu_runtime_suspend(dev);
	pm_runtime_set_suspended(dev);
	/* The handler gets @mdu: it must be gone before @mdu is freed */
	devm_free_irq(dev, mdu->irq, mdu);
err_mutex:
	mutex_destroy(&mdu->lock);
err_free:
	kfree(mdu);

	return ret;
}

/*
 * Stop the queues of every open file. The jobs that were queued but never
 * started would never run (the mem2mem device is suspended for good): their
 * buffers are returned with an error, which also wakes a thread that sleeps
 * in a blocking VIDIOC_DQBUF (video_unregister_device() wakes the ones in
 * poll()). No job is running and none can be queued any more: the mem2mem
 * device is idle and the video device is gone.
 */
static void hisi_mdu_cancel_all(struct hisi_mdu_dev *mdu)
{
	struct hisi_mdu_ctx *ctx;

	mutex_lock(&mdu->lock);
	list_for_each_entry(ctx, &mdu->ctxs, node) {
		/* The file argument is not used by the core */
		v4l2_m2m_streamoff(NULL, ctx->fh.m2m_ctx,
				   V4L2_BUF_TYPE_VIDEO_OUTPUT);
		v4l2_m2m_streamoff(NULL, ctx->fh.m2m_ctx,
				   V4L2_BUF_TYPE_META_CAPTURE);
	}
	mutex_unlock(&mdu->lock);
}

static void hisi_mdu_remove(struct platform_device *pdev)
{
	struct hisi_mdu_dev *mdu = platform_get_drvdata(pdev);

	/*
	 * Keep further jobs from starting and wait for the running one: this
	 * returns once the interrupt or the watchdog has finished it, which
	 * needs the mem2mem device, the interrupt and the clock to be alive.
	 */
	hisi_mdu_quiesce(mdu);
	cancel_delayed_work_sync(&mdu->watchdog);

	/* Nothing runs any more: the interrupt is disabled and the block off */
	pm_runtime_dont_use_autosuspend(&pdev->dev);
	pm_runtime_disable(&pdev->dev);
	if (!pm_runtime_status_suspended(&pdev->dev))
		hisi_mdu_runtime_suspend(&pdev->dev);
	pm_runtime_set_suspended(&pdev->dev);
	devm_free_irq(&pdev->dev, mdu->irq, mdu);

	/*
	 * The video device goes last: files that are still open keep @mdu,
	 * the mem2mem device and the V4L2 device alive until they are closed
	 * (the release callback of the video device frees them), and when none
	 * is open that happens inside video_unregister_device(). From here on
	 * open and every ioctl fail with -ENODEV in the V4L2 core, and no job
	 * can start: the mem2mem device stays suspended for good, so nothing
	 * reaches the registers, the clock or the reset that devres releases
	 * after this function.
	 *
	 * The buffers that are still queued are returned after that, so that
	 * no ioctl can queue a new one; a reference keeps @mdu for it.
	 */
	get_device(&mdu->vfd.dev);
	video_unregister_device(&mdu->vfd);
	hisi_mdu_cancel_all(mdu);
	put_device(&mdu->vfd.dev);
}

static const struct of_device_id hisi_mdu_of_match[] = {
	{ .compatible = "hisilicon,hi3520dv100-mdu", .data = &hisi_mdu_hi3520d },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, hisi_mdu_of_match);

static struct platform_driver hisi_mdu_driver = {
	.probe = hisi_mdu_probe,
	.remove = hisi_mdu_remove,
	.driver = {
		.name = HISI_MDU_NAME,
		.of_match_table = hisi_mdu_of_match,
		.pm = pm_ptr(&hisi_mdu_pm_ops),
	},
};
module_platform_driver(hisi_mdu_driver);

MODULE_AUTHOR("Dylan Corrales <deathcamel58@gmail.com>");
MODULE_DESCRIPTION("HiSilicon motion detection unit (MDU) V4L2 mem2mem driver");
MODULE_LICENSE("GPL");
