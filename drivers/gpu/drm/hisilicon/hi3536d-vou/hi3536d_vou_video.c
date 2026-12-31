// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3536D V100 video output unit: the video layer V3 as an overlay
 * plane for semi-planar YCbCr pictures (NV12, NV21, NV16, NV61).
 *
 * V3 reads its pictures from memory in "regions" (up to 16, one is used here).
 * In the multi-region mode, which is the one that works with a window that is
 * not the whole screen, the layer window is the whole screen (the hardware
 * flags every other window as a multi-region register error and shuts the
 * layer off) and the plane is one region in it. The picture is shown 1:1: the
 * layer has a scaler, but it needs coefficient tables that are not documented,
 * so the plane takes the source and destination rectangles with the same size.
 * The layer converts to the YCbCr 709 full range of the mixer with one of its
 * four built-in matrices.
 *
 * The registers of the layer are double buffered: a write of V3_UPD imports
 * them, once per frame, and the hardware clears the bit when it is done. It
 * does that only while the layer is in the mixer. A request that is made while
 * the layer is not in the mixer stays pending, and is imported at the moment
 * the layer is bound again; that import raises the multi-region error flag, and
 * while the flag is set a write of the region enable is dropped. So the layer
 * is switched on and off by two rules, see hi3536d_vou_video_enable() and
 * hi3536d_vou_video_idle():
 *
 *  - Every update is imported while the layer is in the mixer. The CRTC binds
 *    a layer that is switched on before the plane update and keeps a layer
 *    that is switched off in the mixer until the plane update is done, and the
 *    code here waits for the import before it returns.
 *  - A switch-on starts from a state that is verified, not assumed: no update
 *    pending, layer and region off, no error flag.
 *
 * The color conversion matrix is the one register of the layer that is not
 * double buffered (an instant register), see hi3536d_vou_video_csc().
 */

#include <linux/bitfield.h>
#include <linux/iopoll.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_blend.h>
#include <drm/drm_color_mgmt.h>
#include <drm/drm_fb_dma_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_plane.h>
#include <drm/drm_print.h>
#include <drm/drm_vblank.h>

#include "hi3536d_vou.h"
#include "hi3536d_vou_regs.h"

/* the size limits of a region (data sheet 9.1.3.5) */
#define VOU_V3_MIN_SIZE		32
#define VOU_V3_MAX_WIDTH	2560
#define VOU_V3_MAX_HEIGHT	1440

/*
 * The data sheet allows 4:2:0 input up to 1920 x 1200 only; above that the
 * input must be 4:2:2.
 */
#define VOU_V3_420_MAX_WIDTH	1920
#define VOU_V3_420_MAX_HEIGHT	1200

/*
 * How long the hardware may take to import a register update. The import is
 * done once per frame; the slowest mode of the channel (25 MHz pixel clock)
 * runs at more than 20 frames per second.
 */
#define VOU_V3_IMPORT_POLL_US	200
#define VOU_V3_IMPORT_TIMEOUT_US	50000

struct hi3536d_vou_video_format {
	u32 fourcc;
	u8 ifmt;
	bool cb_first;
};

static const struct hi3536d_vou_video_format hi3536d_vou_video_formats[] = {
	{ DRM_FORMAT_NV12, VOU_V3_IFMT_YCBCR420, true },
	{ DRM_FORMAT_NV21, VOU_V3_IFMT_YCBCR420, false },
	{ DRM_FORMAT_NV16, VOU_V3_IFMT_YCBCR422, true },
	{ DRM_FORMAT_NV61, VOU_V3_IFMT_YCBCR422, false },
};

static const u32 hi3536d_vou_video_fourccs[] = {
	DRM_FORMAT_NV12, DRM_FORMAT_NV21, DRM_FORMAT_NV16, DRM_FORMAT_NV61,
};

static const struct hi3536d_vou_video_format *hi3536d_vou_video_format(u32 fourcc)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(hi3536d_vou_video_formats); i++)
		if (hi3536d_vou_video_formats[i].fourcc == fourcc)
			return &hi3536d_vou_video_formats[i];

	return NULL;
}

/**
 * struct hi3536d_vou_video_params - what the hardware needs to show a region
 * @fmt: the pixel format
 * @screen_w: width of the screen, and of the layer window
 * @screen_h: height of the screen, and of the layer window
 * @x: left edge of the region on the screen
 * @y: top edge of the region on the screen
 * @w: width of the region
 * @h: height of the region
 * @laddr: bus address of the first luma sample shown
 * @caddr: bus address of the first chroma sample shown
 * @lstride: luma pitch in bytes
 * @cstride: chroma pitch in bytes
 * @csc_mode: color conversion matrix (VOU_V3_CSC_*)
 * @alpha: global alpha, 0 to 255
 */
struct hi3536d_vou_video_params {
	const struct hi3536d_vou_video_format *fmt;
	u32 screen_w, screen_h;
	u32 x, y, w, h;
	u32 laddr, caddr;
	u32 lstride, cstride;
	u32 csc_mode;
	u8 alpha;
};

static u32 hi3536d_vou_video_pos(u32 x, u32 y)
{
	return FIELD_PREP(VOU_GFX_RES_Y, y) | FIELD_PREP(VOU_GFX_RES_X, x);
}

/* the layer is on when the layer and its region are enabled in the registers */
static bool hi3536d_vou_video_is_on(struct hi3536d_vou *vou)
{
	return (vou_read(vou, VOU_V3_CTRL) & VOU_V3_CTRL_SURFACE_EN) &&
	       (vou_read(vou, VOU_V3_P0CTRL) & VOU_V3_P0CTRL_EN);
}

/*
 * The state a running layer must be in once its update was imported: the layer
 * and the region enabled and no multi-region error (the hardware flags an
 * inconsistent window or region and then shuts the layer off).
 */
static bool hi3536d_vou_video_is_up(struct hi3536d_vou *vou)
{
	return hi3536d_vou_video_is_on(vou) && !vou_read(vou, VOU_V3_MRG_ERR);
}

static void hi3536d_vou_video_report(struct hi3536d_vou *vou, const char *what)
{
	drm_err_ratelimited(&vou->drm,
			    "video layer: %s (V3_CTRL %#x, V3_P0CTRL %#x, V3_MRG_ERR %u, V3_UPD %#x)\n",
			    what, vou_read(vou, VOU_V3_CTRL), vou_read(vou, VOU_V3_P0CTRL),
			    vou_read(vou, VOU_V3_MRG_ERR), vou_read(vou, VOU_V3_UPD));
}

static bool hi3536d_vou_video_update_pending(struct hi3536d_vou *vou)
{
	return vou_read(vou, VOU_V3_UPD) & VOU_V3_UPD_REGUP;
}

static void hi3536d_vou_video_regup(struct hi3536d_vou *vou)
{
	vou_write(vou, VOU_V3_UPD, VOU_V3_UPD_REGUP);
}

/*
 * Wait until the hardware has imported the update requested before: it clears
 * the update bit when it is done. The layer is in the mixer when this is
 * called, so that happens within a frame. If it does not (the bit is stuck, or
 * the channel does not run), wait two frames instead: the import is done once
 * per frame, and the wait can begin right before it. Returns -ETIMEDOUT if
 * the update is still pending after that.
 */
static int hi3536d_vou_video_wait_import(struct hi3536d_vou *vou)
{
	u32 upd;

	if (!read_poll_timeout(vou_read, upd, !(upd & VOU_V3_UPD_REGUP),
			       VOU_V3_IMPORT_POLL_US, VOU_V3_IMPORT_TIMEOUT_US,
			       false, vou, VOU_V3_UPD))
		return 0;

	drm_warn_once(&vou->drm, "V3_UPD does not clear after an update, waiting for two frames\n");
	drm_crtc_wait_one_vblank(&vou->crtc);
	drm_crtc_wait_one_vblank(&vou->crtc);

	return hi3536d_vou_video_update_pending(vou) ? -ETIMEDOUT : 0;
}

/* clear the multi-region error flag: 0 if it is clear afterwards */
static int hi3536d_vou_video_clear_error(struct hi3536d_vou *vou)
{
	vou_write(vou, VOU_V3_MRGERRCLR, 1);

	return vou_read(vou, VOU_V3_MRG_ERR) ? -EIO : 0;
}

/*
 * Switch the layer off without waiting for the import. Used where the whole
 * block is reset or powered down right after.
 *
 * The region is switched off first, then the layer, both in the one update,
 * as the vendor code does. A layer that is off, with nothing pending, is left
 * alone: the layer may not be in the mixer any more (its last switch-off was
 * imported before it left), and a request made then would stay pending.
 */
void hi3536d_vou_video_off(struct hi3536d_vou *vou)
{
	if (!(vou_read(vou, VOU_V3_CTRL) & VOU_V3_CTRL_SURFACE_EN) &&
	    !(vou_read(vou, VOU_V3_P0CTRL) & VOU_V3_P0CTRL_EN) &&
	    !hi3536d_vou_video_update_pending(vou))
		return;

	vou_write(vou, VOU_V3_P0CTRL, 0);
	vou_update(vou, VOU_V3_CTRL, VOU_V3_CTRL_SURFACE_EN, 0);
	hi3536d_vou_video_regup(vou);
}

/*
 * Switch the layer off and wait until the hardware has imported that, while
 * the layer is still in the mixer: the update is not left pending.
 */
static int hi3536d_vou_video_stop(struct hi3536d_vou *vou)
{
	hi3536d_vou_video_off(vou);

	return hi3536d_vou_video_wait_import(vou);
}

/*
 * The layer can not be confirmed off (or the change of its picture did not
 * import): the hardware may still read the framebuffer it was given before, so
 * keep that one until the layer is confirmed off or the block is powered down.
 * One slot is enough: the layer is programmed only after it was confirmed idle,
 * which releases the framebuffer held before.
 */
static void hi3536d_vou_video_hold_fb(struct hi3536d_vou *vou, struct drm_framebuffer *fb)
{
	if (!fb || vou->v3_held_fb)
		return;

	drm_framebuffer_get(fb);
	vou->v3_held_fb = fb;
	drm_err_ratelimited(&vou->drm,
			    "video layer: not confirmed off, keeping its framebuffer\n");
}

/* The layer is confirmed idle, or the block is powered down: nothing reads the framebuffer. */
void hi3536d_vou_video_release_fb(struct hi3536d_vou *vou)
{
	if (!vou->v3_held_fb)
		return;

	drm_framebuffer_put(vou->v3_held_fb);
	vou->v3_held_fb = NULL;
}

/*
 * Bring the layer to the idle state a switch-on starts from, and verify it:
 * the layer and the region off in the hardware (not only in the registers
 * written), no update pending, no error flag. A layer that is on, or that has
 * an update pending that nobody waited for, is switched off and that import is
 * waited for first; the layer is in the mixer by now, so the import is done
 * within a frame and the flag is clear after it. Returns 0 if the layer is
 * idle.
 */
static int hi3536d_vou_video_idle(struct hi3536d_vou *vou)
{
	int ret;

	if ((vou_read(vou, VOU_V3_CTRL) & VOU_V3_CTRL_SURFACE_EN) ||
	    (vou_read(vou, VOU_V3_P0CTRL) & VOU_V3_P0CTRL_EN) ||
	    hi3536d_vou_video_update_pending(vou)) {
		ret = hi3536d_vou_video_stop(vou);
		if (ret)
			return ret;
	}

	/* the hardware has imported the switch-off: it reads nothing any more */
	hi3536d_vou_video_release_fb(vou);

	return hi3536d_vou_video_clear_error(vou);
}

/*
 * A page flip does not wait for its import. Called from the commit tail after
 * the vblank, while the old framebuffer is still referenced: if the import is
 * not done by then, that framebuffer is kept.
 */
void hi3536d_vou_video_flip_done(struct hi3536d_vou *vou)
{
	struct drm_framebuffer *fb = vou->v3_flip_fb;

	vou->v3_flip_fb = NULL;
	if (fb && vou->hd_on && hi3536d_vou_video_wait_import(vou))
		hi3536d_vou_video_hold_fb(vou, fb);
}

/*
 * The idle state, written after every reset of the block (the registers are at
 * their data sheet defaults then, but nothing is assumed): layer and region
 * off, update by frame, the multi-region mode, the horizontal chroma
 * replicated (no filter coefficients needed), no scaling, no rim and no
 * background (the part of the layer window outside of the region is
 * transparent), and a global alpha of 255. The undocumented bit 10 of the
 * control register must be set (it is after reset): it is kept by the
 * read-modify-write and checked. No update is requested here, see
 * hi3536d_vou_gfx_hw_init(); the switch-on checks that nothing is pending.
 *
 * V3_VSR is the ratio of the vertical luma scaler, which is off (its enable,
 * bit 31 of V3_VSP, is written 0): the ratio is not used. It is written with
 * the data sheet value for 1:1, as the vendor code does. It does not read back
 * (0 after the reset and with the scaler on as well), so the value can not be
 * verified, and nothing checks it.
 */
void hi3536d_vou_video_hw_init(struct hi3536d_vou *vou)
{
	if (!(vou_read(vou, VOU_V3_CTRL) & VOU_V3_CTRL_NOSEC))
		drm_warn_once(&vou->drm, "V3_CTRL bit 10 is clear after the reset, the video layer may not read normal memory\n");

	vou_update(vou, VOU_V3_CTRL,
		   VOU_V3_CTRL_SURFACE_EN | VOU_V3_CTRL_MUTE_EN | VOU_V3_CTRL_IFIR_MODE |
		   VOU_V3_CTRL_VUP_MODE | VOU_V3_CTRL_LM_RMODE | VOU_V3_CTRL_CHM_RMODE |
		   VOU_V3_CTRL_DCMP_EN | VOU_V3_CTRL_REQ_CTRL,
		   FIELD_PREP(VOU_V3_CTRL_IFIR_MODE, VOU_V3_IFIR_REPLICATE));
	vou_write(vou, VOU_V3_PRERD, VOU_V3_PRERD_EN);
	vou_write(vou, VOU_V3_MULTI_MODE, VOU_V3_MULTI_MODE_MRG);
	vou_write(vou, VOU_V3_FDRFIFOTHD, VOU_V3_FDRFIFOTHD_RESET);
	vou_write(vou, VOU_V3_HSP, 0);
	vou_write(vou, VOU_V3_VSP, 0);
	vou_write(vou, VOU_V3_VSR, VOU_V3_VSR_1_TO_1);
	vou_write(vou, VOU_V3_VOFFSET, 0);
	vou_write(vou, VOU_V3_VBOFFSET, 0);
	vou_write(vou, VOU_V3_CBMPARA, FIELD_PREP(VOU_V3_CBMPARA_GALPHA, 0xff));
	vou_write(vou, VOU_V3_BK, FIELD_PREP(VOU_V3_BK_CB, VOU_CBM_BKG_CHROMA_MID) |
		  FIELD_PREP(VOU_V3_BK_CR, VOU_CBM_BKG_CHROMA_MID));
	vou_write(vou, VOU_V3_ALPHA, 0);
	vou_write(vou, VOU_V3_RIMWIDTH, 0);
	vou_write(vou, VOU_V3_P0CTRL, 0);
	vou_write(vou, VOU_V3_MRGERRCLR, 1);
}

static int hi3536d_vou_video_atomic_check(struct drm_plane *plane,
					  struct drm_atomic_state *state)
{
	struct drm_plane_state *new_state = drm_atomic_get_new_plane_state(state, plane);
	const struct drm_format_info *info;
	struct drm_framebuffer *fb;
	struct drm_crtc_state *crtc_state;
	u32 x, y, w, h;
	int ret;

	/*
	 * The core does not touch the visible flag when a plane is taken off its
	 * CRTC: without a CRTC the plane is not shown.
	 */
	if (!new_state->crtc) {
		new_state->visible = false;
		return 0;
	}

	crtc_state = drm_atomic_get_new_crtc_state(state, new_state->crtc);
	if (WARN_ON(!crtc_state))
		return -EINVAL;

	/* no scaling: the layer is shown 1:1 */
	ret = drm_atomic_helper_check_plane_state(new_state, crtc_state,
						  DRM_PLANE_NO_SCALING,
						  DRM_PLANE_NO_SCALING,
						  true, true);
	if (ret)
		return ret;
	if (!new_state->visible)
		return 0;

	fb = new_state->fb;
	info = fb->format;
	x = new_state->dst.x1;
	y = new_state->dst.y1;
	w = drm_rect_width(&new_state->dst);
	h = drm_rect_height(&new_state->dst);

	/* the source is whole pixels */
	if ((new_state->src.x1 | new_state->src.y1) & 0xffff)
		return -EINVAL;

	/*
	 * A region is an even number of pixels wide, between 32 x 32 and
	 * 2560 x 1440. The position is kept even as well (conservative: the
	 * chroma is shared by two pixels, and the data sheet says nothing
	 * about an odd start).
	 */
	if ((x | y | w | h) & 1)
		return -EINVAL;
	if (w < VOU_V3_MIN_SIZE || h < VOU_V3_MIN_SIZE ||
	    w > VOU_V3_MAX_WIDTH || h > VOU_V3_MAX_HEIGHT)
		return -EINVAL;
	/* 4:2:0 above 1920 x 1200 is not supported by the layer */
	if (info->vsub > 1 && (w > VOU_V3_420_MAX_WIDTH || h > VOU_V3_420_MAX_HEIGHT))
		return -EINVAL;

	/*
	 * The first sample shown: the chroma plane is addressed in pairs and (for
	 * 4:2:0) rows of two lines, so a cropped source must start on one; the
	 * hardware takes any address aligned to 2 bytes.
	 */
	x = new_state->src.x1 >> 16;
	y = new_state->src.y1 >> 16;
	if ((x & 1) || (info->vsub > 1 && (y & 1)))
		return -EINVAL;

	/* the strides are two 16 bit fields of 16 byte units (data sheet: 128 bit aligned) */
	if ((fb->pitches[0] | fb->pitches[1]) & (VOU_ADDR_ALIGN - 1) ||
	    fb->pitches[0] > U16_MAX || fb->pitches[1] > U16_MAX)
		return -EINVAL;
	if ((hi3536d_vou_fb_addr(new_state, 0) |
	     hi3536d_vou_fb_addr(new_state, 1)) & 1)
		return -EINVAL;
	/* the layer reads 32 bit addresses */
	if (upper_32_bits(hi3536d_vou_fb_addr(new_state, 0) +
			  (u64)fb->pitches[0] * h) ||
	    upper_32_bits(hi3536d_vou_fb_addr(new_state, 1) +
			  (u64)fb->pitches[1] * DIV_ROUND_UP(h, info->vsub)))
		return -EINVAL;

	return 0;
}

static u32 hi3536d_vou_video_csc_mode(const struct drm_plane_state *state)
{
	bool full = state->color_range == DRM_COLOR_YCBCR_FULL_RANGE;

	if (state->color_encoding == DRM_COLOR_YCBCR_BT601)
		return full ? VOU_V3_CSC_601_FULL : VOU_V3_CSC_601_LIMITED;

	return full ? VOU_V3_CSC_709_FULL : VOU_V3_CSC_709_LIMITED;
}

static void hi3536d_vou_video_get_params(struct hi3536d_vou_video_params *p,
					 struct drm_plane_state *new_state,
					 const struct drm_crtc_state *crtc_state)
{
	struct drm_framebuffer *fb = new_state->fb;

	p->fmt = hi3536d_vou_video_format(fb->format->format);
	p->screen_w = crtc_state->adjusted_mode.hdisplay;
	p->screen_h = crtc_state->adjusted_mode.vdisplay;
	p->x = new_state->dst.x1;
	p->y = new_state->dst.y1;
	p->w = drm_rect_width(&new_state->dst);
	p->h = drm_rect_height(&new_state->dst);
	/* the layer reads 32 bit addresses (checked in atomic_check) */
	p->laddr = lower_32_bits(hi3536d_vou_fb_addr(new_state, 0));
	p->caddr = lower_32_bits(hi3536d_vou_fb_addr(new_state, 1));
	p->lstride = fb->pitches[0];
	p->cstride = fb->pitches[1];
	p->csc_mode = hi3536d_vou_video_csc_mode(new_state);
	p->alpha = new_state->alpha >> 8;
}

/* the memory the region reads: the only part a page flip changes */
static void hi3536d_vou_video_set_buffer(struct hi3536d_vou *vou,
					 const struct hi3536d_vou_video_params *p)
{
	vou_write(vou, VOU_V3_P0LADDR, p->laddr);
	vou_write(vou, VOU_V3_P0CADDR, p->caddr);
	vou_write(vou, VOU_V3_P0STRIDE, FIELD_PREP(VOU_V3_P0STRIDE_C, p->cstride) |
		  FIELD_PREP(VOU_V3_P0STRIDE_L, p->lstride));
}

static void hi3536d_vou_video_csc_write(struct hi3536d_vou *vou, const void *arg)
{
	vou_write(vou, VOU_V3_CSC_IDC, *(const u32 *)arg);
}

/*
 * The color conversion matrix of the layer is an instant register, it takes
 * effect when it is written and not with the update: on a layer that is on it
 * is written in the vertical blanking (see hi3536d_vou_in_blanking()), so that
 * a frame does not have two matrices. A register that holds the value already
 * is left alone. The layer is off when it is switched on, nothing is shown
 * then.
 */
static void hi3536d_vou_video_csc(struct hi3536d_vou *vou, u32 mode)
{
	u32 idc = VOU_V3_CSC_IDC_EN | FIELD_PREP(VOU_V3_CSC_IDC_MODE, mode);

	if (vou_read(vou, VOU_V3_CSC_IDC) == idc)
		return;

	hi3536d_vou_in_blanking(vou, hi3536d_vou_video_is_on(vou),
				hi3536d_vou_video_csc_write, &idc, "video color matrix");
}

/*
 * Everything the layer needs except the enables and the update request: the
 * format, the color conversion, the upsampling, the layer window and the
 * region. The order follows the vendor code: format and windows, then the
 * region, last the memory.
 */
static void hi3536d_vou_video_program(struct hi3536d_vou *vou,
				      const struct hi3536d_vou_video_params *p)
{
	u32 screen = hi3536d_vou_video_pos(p->screen_w - 1, p->screen_h - 1);
	bool is420 = p->fmt->ifmt == VOU_V3_IFMT_YCBCR420;

	vou_update(vou, VOU_V3_CTRL,
		   VOU_V3_CTRL_MUTE_EN | VOU_V3_CTRL_IFIR_MODE | VOU_V3_CTRL_VUP_MODE |
		   VOU_V3_CTRL_LM_RMODE | VOU_V3_CTRL_CHM_RMODE | VOU_V3_CTRL_UV_ORDER |
		   VOU_V3_CTRL_DCMP_EN | VOU_V3_CTRL_REQ_CTRL | VOU_V3_CTRL_IFMT,
		   FIELD_PREP(VOU_V3_CTRL_IFIR_MODE, VOU_V3_IFIR_REPLICATE) |
		   FIELD_PREP(VOU_V3_CTRL_IFMT, p->fmt->ifmt) |
		   (p->fmt->cb_first ? VOU_V3_CTRL_UV_ORDER : 0));
	hi3536d_vou_video_csc(vou, p->csc_mode);
	/* 4:2:0 needs the vertical chroma upsampling to 4:2:2, 4:2:2 passes */
	vou_write(vou, VOU_V3_VSP, is420 ?
		  VOU_V3_VSP_VCHMSC_EN |
		  FIELD_PREP(VOU_V3_VSP_ZME_IN_FMT, VOU_V3_ZME_FMT_YCBCR420) : 0);
	vou_write(vou, VOU_V3_CBMPARA, FIELD_PREP(VOU_V3_CBMPARA_GALPHA, p->alpha));

	/* the layer window is the screen: the input, output, video and display windows alike */
	vou_write(vou, VOU_V3_IRESO, screen);
	vou_write(vou, VOU_V3_ORESO, screen);
	vou_write(vou, VOU_V3_DFPOS, 0);
	vou_write(vou, VOU_V3_DLPOS, screen);
	vou_write(vou, VOU_V3_VFPOS, 0);
	vou_write(vou, VOU_V3_VLPOS, screen);

	/* the region: its width, its rectangle in the window and its memory */
	vou_write(vou, VOU_V3_P0RESO, p->w - 1);
	vou_write(vou, VOU_V3_P0VFPOS, hi3536d_vou_video_pos(p->x, p->y));
	vou_write(vou, VOU_V3_P0VLPOS, hi3536d_vou_video_pos(p->x + p->w - 1, p->y + p->h - 1));
	hi3536d_vou_video_set_buffer(vou, p);
}

/*
 * Switch the layer on from the idle state. The order, in which the region
 * enable can not be lost:
 *
 *  1. The layer is brought to the verified idle state (see
 *     hi3536d_vou_video_idle()): nothing is pending, so no import can happen
 *     while the registers are written, and no error flag is set.
 *  2. The format, the windows, the region and its memory are written while the
 *     layer and the region are off (the vendor code writes the region
 *     registers first and the region enable after them, too, and the layer
 *     enable after that).
 *  3. The error flag is cleared right before the region enable (the data sheet
 *     does not say when it is raised, and a region enable written while it is
 *     set does not stay), and the enable is read back.
 *  4. The layer is enabled and the update requested, which imports the whole
 *     set at once; the import is waited for, and the layer is checked to be
 *     up: enabled, and no error flag.
 *
 * Every write of the sequence is to a layer that is in the mixer (the CRTC
 * binds it before the plane update). A failure is reported and leaves the
 * layer idle: it is switched off and that is imported.
 *
 * @old_fb is the framebuffer the layer showed before: it is kept if the layer
 * can not be confirmed idle in step 1, and is no longer read after that.
 */
static void hi3536d_vou_video_enable(struct hi3536d_vou *vou,
				     const struct hi3536d_vou_video_params *p,
				     struct drm_framebuffer *old_fb)
{
	int ret;

	ret = hi3536d_vou_video_idle(vou);
	if (ret) {
		hi3536d_vou_video_report(vou, "the layer is not idle");
		hi3536d_vou_video_hold_fb(vou, old_fb);
		return;
	}

	hi3536d_vou_video_program(vou, p);

	vou_write(vou, VOU_V3_MRGERRCLR, 1);
	vou_write(vou, VOU_V3_P0CTRL, VOU_V3_P0CTRL_EN);
	if (!(vou_read(vou, VOU_V3_P0CTRL) & VOU_V3_P0CTRL_EN)) {
		hi3536d_vou_video_report(vou, "the region enable did not stick");
		goto fail;
	}

	vou_update(vou, VOU_V3_CTRL, 0, VOU_V3_CTRL_SURFACE_EN);
	hi3536d_vou_video_regup(vou);
	ret = hi3536d_vou_video_wait_import(vou);
	if (!ret && hi3536d_vou_video_is_up(vou))
		return;

	hi3536d_vou_video_report(vou, "the layer did not come up");
fail:
	hi3536d_vou_video_stop(vou);
	hi3536d_vou_video_clear_error(vou);
}

/* Switch the layer off, imported while it is in the mixer, ready for the next switch-on. */
static int hi3536d_vou_video_disable(struct hi3536d_vou *vou)
{
	int ret;

	ret = hi3536d_vou_video_idle(vou);
	if (ret)
		hi3536d_vou_video_report(vou, "the layer could not be switched off");

	return ret;
}

/*
 * Change a running layer: the window, the region, the format, the colors.
 * The region stays enabled, the registers are imported together with the next
 * update, and the result is checked after that. An update still pending (from
 * a commit that did not wait for the vblank) is waited for first, so that its
 * import does not take a half written region.
 */
static void hi3536d_vou_video_reprogram(struct hi3536d_vou *vou,
					const struct hi3536d_vou_video_params *p,
					struct drm_framebuffer *old_fb)
{
	if (!hi3536d_vou_video_update_pending(vou) || !hi3536d_vou_video_wait_import(vou)) {
		hi3536d_vou_video_program(vou, p);
		hi3536d_vou_video_regup(vou);
		if (!hi3536d_vou_video_wait_import(vou) && hi3536d_vou_video_is_up(vou))
			return;
	}

	hi3536d_vou_video_report(vou, "the layer went off after a change");
	/* start over from the idle state */
	hi3536d_vou_video_enable(vou, p, old_fb);
}

static bool hi3536d_vou_video_same_setup(const struct drm_plane_state *old_state,
					 struct drm_plane_state *new_state,
					 const struct drm_crtc_state *crtc_state)
{
	return old_state->visible && old_state->crtc == new_state->crtc &&
	       !drm_atomic_crtc_needs_modeset(crtc_state) &&
	       drm_rect_equals(&old_state->dst, &new_state->dst) &&
	       old_state->fb->format == new_state->fb->format &&
	       old_state->color_encoding == new_state->color_encoding &&
	       old_state->color_range == new_state->color_range &&
	       old_state->alpha == new_state->alpha;
}

static void hi3536d_vou_video_atomic_update(struct drm_plane *plane,
					    struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(plane->dev);
	struct drm_plane_state *new_state = drm_atomic_get_new_plane_state(state, plane);
	struct drm_plane_state *old_state = drm_atomic_get_old_plane_state(state, plane);
	struct drm_crtc_state *crtc_state;
	struct hi3536d_vou_video_params p;

	if (!vou->hd_on)
		return;

	if (!new_state->visible) {
		if (hi3536d_vou_video_disable(vou))
			hi3536d_vou_video_hold_fb(vou, old_state->fb);
		return;
	}

	crtc_state = drm_atomic_get_new_crtc_state(state, new_state->crtc);
	hi3536d_vou_video_get_params(&p, new_state, crtc_state);
	if (!p.fmt)
		return;

	if (!hi3536d_vou_video_is_up(vou)) {
		/* a layer that is on but flagged was shut off by the hardware */
		if (hi3536d_vou_video_is_on(vou))
			hi3536d_vou_video_report(vou, "the layer was shut off");
		/*
		 * A mode set: the timing of the channel is imported with the first
		 * frame of the new mode, and the layer window is checked against it,
		 * so the layer is programmed after that frame.
		 */
		if (drm_atomic_crtc_needs_modeset(crtc_state))
			drm_crtc_wait_one_vblank(&vou->crtc);
		hi3536d_vou_video_enable(vou, &p, old_state->fb);
	} else if (hi3536d_vou_video_same_setup(old_state, new_state, crtc_state)) {
		/*
		 * A page flip: the memory only, no wait here. The import is
		 * checked after the vblank (hi3536d_vou_video_flip_done()), and
		 * the next update checks the layer.
		 */
		hi3536d_vou_video_set_buffer(vou, &p);
		hi3536d_vou_video_regup(vou);
		vou->v3_flip_fb = old_state->fb;
	} else {
		hi3536d_vou_video_reprogram(vou, &p, old_state->fb);
	}
}

static void hi3536d_vou_video_atomic_disable(struct drm_plane *plane,
					     struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(plane->dev);
	struct drm_plane_state *old_state = drm_atomic_get_old_plane_state(state, plane);

	if (vou->hd_on && hi3536d_vou_video_disable(vou))
		hi3536d_vou_video_hold_fb(vou, old_state->fb);
}

static const struct drm_plane_helper_funcs hi3536d_vou_video_helper_funcs = {
	.prepare_fb = drm_gem_plane_helper_prepare_fb,
	.atomic_check = hi3536d_vou_video_atomic_check,
	.atomic_update = hi3536d_vou_video_atomic_update,
	.atomic_disable = hi3536d_vou_video_atomic_disable,
};

static const struct drm_plane_funcs hi3536d_vou_video_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.destroy = drm_plane_cleanup,
	.reset = drm_atomic_helper_plane_reset,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_plane_destroy_state,
};

int hi3536d_vou_video_init(struct hi3536d_vou *vou)
{
	struct drm_plane *plane = &vou->v3.base;
	int ret;

	/* the CRTC the plane can be on is set when the CRTC exists */
	ret = drm_universal_plane_init(&vou->drm, plane, 0, &hi3536d_vou_video_funcs,
				       hi3536d_vou_video_fourccs,
				       ARRAY_SIZE(hi3536d_vou_video_fourccs),
				       NULL, DRM_PLANE_TYPE_OVERLAY, "video");
	if (ret)
		return ret;

	drm_plane_helper_add(plane, &hi3536d_vou_video_helper_funcs);

	/* a global alpha: the pictures have no alpha of their own */
	ret = drm_plane_create_alpha_property(plane);
	if (ret)
		return ret;
	ret = drm_plane_create_color_properties(plane,
						BIT(DRM_COLOR_YCBCR_BT601) |
						BIT(DRM_COLOR_YCBCR_BT709),
						BIT(DRM_COLOR_YCBCR_LIMITED_RANGE) |
						BIT(DRM_COLOR_YCBCR_FULL_RANGE),
						DRM_COLOR_YCBCR_BT601,
						DRM_COLOR_YCBCR_LIMITED_RANGE);
	if (ret)
		return ret;

	/* below the graphics layer by default, the mixer decides */
	return drm_plane_create_zpos_property(plane, 0, 0, 1);
}
