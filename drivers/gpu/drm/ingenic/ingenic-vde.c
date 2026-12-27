// SPDX-License-Identifier: GPL-2.0
/*
 * Display engine (VDE) of the Ingenic A1
 *
 * Copyright (c) 2026 OpenIPC
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of_reserved_mem.h>
#include <linux/platform_device.h>

#include <drm/clients/drm_client_setup.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_blend.h>
#include <drm/drm_bridge.h>
#include <drm/drm_bridge_connector.h>
#include <drm/drm_color_mgmt.h>
#include <drm/drm_crtc.h>
#include <drm/drm_drv.h>
#include <drm/drm_encoder.h>
#include <drm/drm_fb_dma_helper.h>
#include <drm/drm_fbdev_dma.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_managed.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_of.h>
#include <drm/drm_print.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_simple_kms_helper.h>
#include <drm/drm_vblank.h>

#define VDE_LATCH			0x00010
#define VDE_LATCH_ALL			BIT(0)
#define VDE_RESET			0x00030
#define VDE_ENABLE			0x00040
#define VDE_LAYERS			0x00044
#define VDE_LAYER_VIDEO0		BIT(0)
#define VDE_LAYER_VIDEO1		BIT(4)
#define VDE_LAYER_GUI			BIT(8)
#define VDE_LAYER_CURSOR		BIT(12)
#define VDE_LAYER_SIZE(n)		(0x00050 + (n) * 4)
#define VDE_VIDEO0_FORMAT		0x00080
#define VDE_VIDEO0_WIDTH		0x00084
#define VDE_VIDEO0_HEIGHT		0x00088
#define VDE_VIDEO1_FORMAT		0x00580
#define VDE_VIDEO_NV12			0x00400020
#define VDE_WINDOW_STEP			0x20
#define VDE_WINDOW_Y			0x08
#define VDE_WINDOW_Y_STRIDE		0x0c
#define VDE_WINDOW_C			0x10
#define VDE_WINDOW_C_STRIDE		0x14
#define VDE_CURSOR_FORMAT		0x005e0
#define VDE_CURSOR_ADDR			0x005e4
#define VDE_CURSOR_STRIDE		0x005e8
#define VDE_CURSOR_POS			0x005ec
#define VDE_CURSOR_SIZE			0x005f0
#define VDE_GUI_FORMAT			0x00624
#define VDE_GUI_ADDR			0x0063c
#define VDE_GUI_STRIDE			0x00640

#define VDE_BUS_STOP			0x10000
#define VDE_BUS_STOP_EN			0x10004
#define VDE_BUS_IDLE			0x1000c

#define VDE_PIPE			0x20004
#define VDE_PIPE_ON			0x14015000
#define VDE_PIPE_OFF			0x02000000
#define VDE_CSC				0x202a0
#define VDE_ALPHA01			0x202bc
#define VDE_ALPHA_GLOBAL		BIT(16)
#define VDE_ALPHA_PIXEL			BIT(17)

#define VDE_OUTPUT			0x30000
#define VDE_OUTPUT_VGA			BIT(0)
#define VDE_OUTPUT_HDMI			BIT(4)
#define VDE_ACTIVE			0x30010
#define VDE_TOTAL			0x30020
#define VDE_HSYNC			0x30024
#define VDE_VSYNC			0x30028
#define VDE_HSYNC2			0x3002c
#define VDE_VSYNC2			0x30030
#define VDE_HACTIVE			0x30034
#define VDE_VACTIVE			0x30038
#define VDE_POLARITY			0x3003c
#define VDE_VGA_HSYNC_LOW		BIT(0)
#define VDE_VGA_VSYNC_LOW		BIT(4)
#define VDE_TFT_SYNC_LOW		(BIT(8) | BIT(12))
#define VDE_HDMI_HSYNC_LOW		BIT(16)
#define VDE_HDMI_VSYNC_LOW		BIT(20)
#define VDE_VGA_ORDER			0x300a4
#define VDE_VGA_ORDER_RGB		0x102

#define VDE_INT				0x60000
#define VDE_INT_ALL			0x1f
#define VDE_INT_EN			0x60020
#define VDE_INT_CLR			0x60024
#define VDE_INT_STATUS			0x60028
#define VDE_INT_FRAME_END		BIT(0)

#define VDE_VIDEO0_PLANES		28
#define VDE_VIDEO1_PLANES		2

/* how far the pixel clock may be off, in per mille */
#define VDE_CLOCK_TOLERANCE		20

enum vde_kind {
	VDE_VIDEO0,
	VDE_VIDEO1,
	VDE_GUI,
	VDE_CURSOR,
};

struct vde_plane {
	struct drm_plane base;
	enum vde_kind kind;
	unsigned int window;
};

struct vde {
	struct drm_device drm;
	void __iomem *base;
	void __iomem *dac;
	struct clk *bus_clk;
	struct clk *core_clk;
	struct clk *pixel_clk;
	struct clk *hdmi_clk;
	struct clk *dac_clk;
	struct drm_crtc crtc;
};

struct vde_encoder {
	struct drm_encoder base;
	bool dac;
};

struct vde_mixer {
	u32 key0, key1, mask0, mask1, ctrl;
	unsigned int alpha_shift, alpha01_shift;
};

static const struct vde_mixer vde_mixer_gui = {
	0x202c0, 0x202c4, 0x202d0, 0x202d4, 0x202d8, 8, 0,
};

static const struct vde_mixer vde_mixer_cursor = {
	0x202c8, 0x202cc, 0x202dc, 0x202e0, 0x202e4, 0, 16,
};

static const struct {
	u32 reg, val;
} vde_pipe_defaults[] = {
	{ 0x20200, 0x000003ff }, { 0x20204, 0x000003ff },
	{ 0x20208, 0x000003ff }, { 0x2020c, 0x000003ff },
	{ 0x20210, 0x000003ff }, { 0x20214, 0x000003ff },
	{ 0x20218, 0x04000400 }, { 0x2021c, 0x04000400 },
	{ 0x20220, 0x04000400 }, { 0x20224, 0x00000400 },
	{ 0x20228, 0x00000000 }, { 0x2022c, 0x00000400 },
	{ 0x20230, 0x00000000 }, { 0x20234, 0x00000400 },
	{ 0x20254, 0x00010000 }, { 0x20258, 0x00010400 },
	{ 0x2025c, 0x03ff0000 }, { 0x20260, 0x03ff0000 },
	{ 0x20264, 0x00000001 }, { 0x20268, 0x00210001 },
	{ 0x2026c, 0x00000000 },
	{ 0x20008, 0x00808000 }, { 0x20270, 0x00808000 },
	{ 0x007d0, 0xffffffff }, { 0x007d4, 0xffffffff },
	{ 0x007e0, 0xffffffff }, { 0x007e4, 0xffffffff },
};

/* 3.10 fixed point: Y, V to red, U and V to green, U to blue */
static const u16 vde_csc[2][2][5] = {
	[DRM_COLOR_YCBCR_BT601] = {
		[DRM_COLOR_YCBCR_LIMITED_RANGE] =
			{ 0x04a8, 0x0662, 0x3e6f, 0x3cc0, 0x0812 },
		[DRM_COLOR_YCBCR_FULL_RANGE] =
			{ 0x0400, 0x059c, 0x3ea0, 0x3d25, 0x0717 },
	},
	[DRM_COLOR_YCBCR_BT709] = {
		[DRM_COLOR_YCBCR_LIMITED_RANGE] =
			{ 0x04a8, 0x072c, 0x3f26, 0x3dde, 0x0873 },
		[DRM_COLOR_YCBCR_FULL_RANGE] =
			{ 0x0400, 0x064d, 0x3f40, 0x3e21, 0x076c },
	},
};

static inline struct vde *to_vde(struct drm_device *drm)
{
	return container_of(drm, struct vde, drm);
}

static inline struct vde_plane *to_vde_plane(struct drm_plane *plane)
{
	return container_of(plane, struct vde_plane, base);
}

static inline struct vde_encoder *to_vde_encoder(struct drm_encoder *encoder)
{
	return container_of(encoder, struct vde_encoder, base);
}

static inline void vde_write(struct vde *vde, u32 reg, u32 val)
{
	writel(val, vde->base + reg);
}

static inline void vde_rmw(struct vde *vde, u32 reg, u32 clear, u32 set)
{
	writel((readl(vde->base + reg) & ~clear) | set, vde->base + reg);
}

/* Planes */

static const u32 vde_video_formats[] = {
	DRM_FORMAT_NV12,
};

static const u32 vde_rgb_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_XBGR8888,
	DRM_FORMAT_ABGR8888,
	DRM_FORMAT_XRGB1555,
	DRM_FORMAT_ARGB1555,
};

static const u32 vde_cursor_formats[] = {
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_ABGR8888,
	DRM_FORMAT_ARGB1555,
};

static u32 vde_rgb_format(const struct drm_format_info *format)
{
	switch (format->format) {
	case DRM_FORMAT_XBGR8888:
	case DRM_FORMAT_ABGR8888:
		return 5;
	case DRM_FORMAT_XRGB1555:
	case DRM_FORMAT_ARGB1555:
		return 12;
	default:
		return 0;
	}
}

static bool vde_is_video(struct drm_plane *plane)
{
	return to_vde_plane(plane)->kind <= VDE_VIDEO1;
}

static u32 vde_plane_addr(struct drm_plane_state *state, int i)
{
	struct drm_framebuffer *fb = state->fb;
	const struct drm_format_info *format = fb->format;
	unsigned int x = state->src.x1 >> 16, y = state->src.y1 >> 16;

	if (i) {
		x /= format->hsub;
		y /= format->vsub;
	}

	return drm_fb_dma_get_gem_obj(fb, i)->dma_addr + fb->offsets[i] +
	       y * fb->pitches[i] + x * format->cpp[i];
}

static u32 vde_window(const struct vde_plane *plane)
{
	return (plane->kind == VDE_VIDEO1 ? 0x590 : 0xf0) +
	       plane->window * VDE_WINDOW_STEP;
}

static int vde_plane_atomic_check(struct drm_plane *plane,
				  struct drm_atomic_commit *commit)
{
	struct drm_plane_state *state =
		drm_atomic_get_new_plane_state(commit, plane);
	struct drm_crtc_state *crtc_state;
	int ret;

	if (!state->crtc)
		return 0;

	crtc_state = drm_atomic_get_new_crtc_state(commit, state->crtc);
	if (WARN_ON(!crtc_state))
		return -EINVAL;

	ret = drm_atomic_helper_check_plane_state(state, crtc_state,
						  DRM_PLANE_NO_SCALING,
						  DRM_PLANE_NO_SCALING,
						  to_vde_plane(plane)->kind != VDE_GUI,
						  true);
	if (ret || !state->visible)
		return ret;

	if (vde_is_video(plane) &&
	    (!IS_ALIGNED(state->src.x1 >> 16, 8) ||
	     !IS_ALIGNED(state->src.y1 >> 16, 2) ||
	     (state->dst.x1 | state->dst.y1 | state->dst.x2 | state->dst.y2) & 1))
		return -EINVAL;

	return 0;
}

static void vde_mixer_update(struct vde *vde, const struct vde_mixer *mixer,
			     const struct drm_format_info *format)
{
	u32 key0 = 0xffff0000, mode = 0;

	if (!format->has_alpha) {
		key0 |= 0xff << mixer->alpha_shift;
		mode = VDE_ALPHA_GLOBAL;
	} else if (format->cpp[0] == 2) {
		vde_rmw(vde, VDE_ALPHA01, 0xffff << mixer->alpha01_shift,
			0xff00 << mixer->alpha01_shift);
		mode = VDE_ALPHA_PIXEL;
	}

	vde_write(vde, mixer->key0, key0);
	vde_write(vde, mixer->key1, 0xffffffff);
	vde_write(vde, mixer->mask0, 0);
	vde_write(vde, mixer->mask1, mode);
	vde_write(vde, mixer->ctrl, 0x00ffff00);
}

static void vde_csc_update(struct vde *vde, const struct drm_plane_state *state)
{
	const u16 *c = vde_csc[state->color_encoding][state->color_range];
	bool full = state->color_range == DRM_COLOR_YCBCR_FULL_RANGE;

	vde_write(vde, VDE_CSC + 0x00, c[0]);
	vde_write(vde, VDE_CSC + 0x04, c[0] << 16 | c[1]);
	vde_write(vde, VDE_CSC + 0x08, c[3] << 16 | c[2]);
	vde_write(vde, VDE_CSC + 0x0c, c[4] << 16 | c[0]);
	vde_write(vde, VDE_CSC + 0x10, 0);
	vde_write(vde, VDE_CSC + 0x14, full ? 0x8000 : 0x8010);
	vde_write(vde, VDE_CSC + 0x18, 0xff00ff00);
}

static void vde_plane_atomic_disable(struct drm_plane *plane,
				     struct drm_atomic_commit *commit)
{
	struct vde *vde = to_vde(plane->dev);
	struct vde_plane *vp = to_vde_plane(plane);
	u32 reg = vde_window(vp);

	switch (vp->kind) {
	case VDE_VIDEO0:
	case VDE_VIDEO1:
		vde_write(vde, reg + (vp->kind == VDE_VIDEO1 ? 0x00 : 0x04), 0);
		vde_write(vde, reg + VDE_WINDOW_Y, 0);
		vde_write(vde, reg + VDE_WINDOW_Y_STRIDE, 0);
		vde_write(vde, reg + VDE_WINDOW_C, 0);
		vde_write(vde, reg + VDE_WINDOW_C_STRIDE, 0);
		break;
	case VDE_CURSOR:
		vde_write(vde, VDE_CURSOR_SIZE, 0);
		break;
	default:
		break;
	}
}

static void vde_plane_atomic_update(struct drm_plane *plane,
				    struct drm_atomic_commit *commit)
{
	struct drm_plane_state *state =
		drm_atomic_get_new_plane_state(commit, plane);
	struct vde *vde = to_vde(plane->dev);
	struct vde_plane *vp = to_vde_plane(plane);
	struct drm_framebuffer *fb = state->fb;
	u32 reg = vde_window(vp);
	u32 pos, size;

	if (!state->visible) {
		vde_plane_atomic_disable(plane, commit);
		return;
	}

	pos = state->dst.y1 << 16 | state->dst.x1;
	size = drm_rect_height(&state->dst) << 16 | drm_rect_width(&state->dst);

	switch (vp->kind) {
	case VDE_VIDEO0:
	case VDE_VIDEO1:
		vde_write(vde, reg + (vp->kind == VDE_VIDEO1 ? 0x04 : 0x00), pos);
		vde_write(vde, reg + (vp->kind == VDE_VIDEO1 ? 0x00 : 0x04), size);
		vde_write(vde, reg + VDE_WINDOW_Y, vde_plane_addr(state, 0));
		vde_write(vde, reg + VDE_WINDOW_Y_STRIDE, fb->pitches[0]);
		vde_write(vde, reg + VDE_WINDOW_C, vde_plane_addr(state, 1));
		vde_write(vde, reg + VDE_WINDOW_C_STRIDE, fb->pitches[1]);
		vde_csc_update(vde, state);
		break;
	case VDE_GUI:
		vde_mixer_update(vde, &vde_mixer_gui, fb->format);
		vde_write(vde, VDE_GUI_FORMAT, vde_rgb_format(fb->format));
		vde_write(vde, VDE_GUI_ADDR, vde_plane_addr(state, 0));
		vde_write(vde, VDE_GUI_STRIDE, fb->pitches[0]);
		break;
	case VDE_CURSOR:
		vde_mixer_update(vde, &vde_mixer_cursor, fb->format);
		vde_write(vde, VDE_CURSOR_FORMAT, vde_rgb_format(fb->format));
		vde_write(vde, VDE_CURSOR_ADDR, vde_plane_addr(state, 0));
		vde_write(vde, VDE_CURSOR_STRIDE, fb->pitches[0]);
		vde_write(vde, VDE_CURSOR_POS, pos);
		vde_write(vde, VDE_CURSOR_SIZE, size);
		break;
	}
}

static const struct drm_plane_helper_funcs vde_plane_helper_funcs = {
	.atomic_check = vde_plane_atomic_check,
	.atomic_update = vde_plane_atomic_update,
	.atomic_disable = vde_plane_atomic_disable,
};

static const struct drm_plane_funcs vde_plane_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.reset = drm_atomic_helper_plane_reset,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_plane_destroy_state,
};

static struct drm_plane *vde_plane_create(struct vde *vde, enum vde_kind kind,
					  unsigned int window)
{
	static const enum drm_plane_type types[] = {
		[VDE_VIDEO0] = DRM_PLANE_TYPE_OVERLAY,
		[VDE_VIDEO1] = DRM_PLANE_TYPE_OVERLAY,
		[VDE_GUI] = DRM_PLANE_TYPE_PRIMARY,
		[VDE_CURSOR] = DRM_PLANE_TYPE_CURSOR,
	};
	const u32 *formats = vde_video_formats;
	unsigned int num = ARRAY_SIZE(vde_video_formats);
	struct vde_plane *vp;
	int ret;

	if (kind == VDE_GUI) {
		formats = vde_rgb_formats;
		num = ARRAY_SIZE(vde_rgb_formats);
	} else if (kind == VDE_CURSOR) {
		formats = vde_cursor_formats;
		num = ARRAY_SIZE(vde_cursor_formats);
	}

	vp = drmm_universal_plane_alloc(&vde->drm, struct vde_plane, base, 1,
					&vde_plane_funcs, formats, num, NULL,
					types[kind], NULL);
	if (IS_ERR(vp))
		return ERR_CAST(vp);

	vp->kind = kind;
	vp->window = window;
	drm_plane_helper_add(&vp->base, &vde_plane_helper_funcs);

	ret = drm_plane_create_zpos_immutable_property(&vp->base, kind);
	if (ret)
		return ERR_PTR(ret);

	if (kind > VDE_VIDEO1)
		ret = drm_plane_create_blend_mode_property(&vp->base,
				BIT(DRM_MODE_BLEND_PREMULTI) |
				BIT(DRM_MODE_BLEND_COVERAGE));
	else
		ret = drm_plane_create_color_properties(&vp->base,
				BIT(DRM_COLOR_YCBCR_BT601) |
				BIT(DRM_COLOR_YCBCR_BT709),
				BIT(DRM_COLOR_YCBCR_LIMITED_RANGE) |
				BIT(DRM_COLOR_YCBCR_FULL_RANGE),
				DRM_COLOR_YCBCR_BT709,
				DRM_COLOR_YCBCR_LIMITED_RANGE);
	if (ret)
		return ERR_PTR(ret);

	return &vp->base;
}

/* CRTC */

/* the CGU rounds down: ask for a little more if that comes closer */
static unsigned long vde_pixel_request(struct vde *vde, unsigned long want)
{
	unsigned long more = want + want / 1000 * VDE_CLOCK_TOLERANCE;
	long low = clk_round_rate(vde->pixel_clk, want);
	long high = clk_round_rate(vde->pixel_clk, more);

	return abs(high - (long)want) < abs(low - (long)want) ? more : want;
}

static enum drm_mode_status
vde_crtc_mode_valid(struct drm_crtc *crtc, const struct drm_display_mode *mode)
{
	struct vde *vde = to_vde(crtc->dev);
	long want = mode->clock * 1000L, rate;

	if (mode->flags & (DRM_MODE_FLAG_INTERLACE | DRM_MODE_FLAG_DBLCLK))
		return MODE_NO_INTERLACE;
	if (mode->hdisplay & 1 || mode->vdisplay & 1)
		return MODE_BAD;

	rate = clk_round_rate(vde->pixel_clk, vde_pixel_request(vde, want));
	if (rate <= 0 || abs(rate - want) > want / 1000 * VDE_CLOCK_TOLERANCE)
		return MODE_CLOCK_RANGE;

	return MODE_OK;
}

static int vde_crtc_atomic_check(struct drm_crtc *crtc,
				 struct drm_atomic_commit *commit)
{
	struct drm_crtc_state *state = drm_atomic_get_new_crtc_state(commit, crtc);
	const struct drm_plane_state *seen[VDE_VIDEO0_PLANES + VDE_VIDEO1_PLANES];
	const struct drm_plane_state *plane_state;
	struct drm_plane *plane;
	unsigned int num = 0, i;

	drm_atomic_crtc_state_for_each_plane_state(plane, plane_state, state) {
		if (!vde_is_video(plane) || !plane_state->visible)
			continue;

		for (i = 0; i < num; i++) {
			struct drm_rect r = plane_state->dst;

			if (seen[i]->color_encoding != plane_state->color_encoding ||
			    seen[i]->color_range != plane_state->color_range)
				return -EINVAL;
			if (to_vde_plane(seen[i]->plane)->kind == to_vde_plane(plane)->kind &&
			    drm_rect_intersect(&r, &seen[i]->dst))
				return -EINVAL;
		}
		seen[num++] = plane_state;
	}

	return 0;
}

static void vde_crtc_atomic_flush(struct drm_crtc *crtc,
				  struct drm_atomic_commit *commit)
{
	static const u32 bits[] = {
		[VDE_VIDEO0] = VDE_LAYER_VIDEO0,
		[VDE_VIDEO1] = VDE_LAYER_VIDEO1,
		[VDE_GUI] = VDE_LAYER_GUI,
		[VDE_CURSOR] = VDE_LAYER_CURSOR,
	};
	struct drm_pending_vblank_event *event = crtc->state->event;
	struct vde *vde = to_vde(crtc->dev);
	struct drm_plane *plane;
	u32 layers = 0;

	drm_atomic_crtc_for_each_plane(plane, crtc)
		if (plane->state->visible)
			layers |= bits[to_vde_plane(plane)->kind];

	vde_write(vde, VDE_LAYERS, layers);

	spin_lock_irq(&crtc->dev->event_lock);
	vde_rmw(vde, VDE_LATCH, 0, VDE_LATCH_ALL);
	if (event) {
		crtc->state->event = NULL;
		if (drm_crtc_vblank_get(crtc))
			drm_crtc_send_vblank_event(crtc, event);
		else
			drm_crtc_arm_vblank_event(crtc, event);
	}
	spin_unlock_irq(&crtc->dev->event_lock);
}

static void vde_stop(struct vde *vde)
{
	u32 val;

	vde_rmw(vde, VDE_ENABLE, BIT(0), 0);
	vde_rmw(vde, VDE_LATCH, 0, VDE_LATCH_ALL);
	vde_write(vde, VDE_BUS_STOP_EN, 1);
	vde_rmw(vde, VDE_BUS_STOP, 0, BIT(0));
	if (readl_poll_timeout(vde->base + VDE_BUS_IDLE, val, val == 1,
			       1000, 100000))
		drm_err(&vde->drm, "the bus master did not stop\n");
	vde_rmw(vde, VDE_RESET, 0, BIT(0));
	msleep(10);
}

static void vde_crtc_atomic_enable(struct drm_crtc *crtc,
				   struct drm_atomic_commit *commit)
{
	const struct drm_display_mode *m = &crtc->state->adjusted_mode;
	struct vde *vde = to_vde(crtc->dev);
	unsigned long rate = m->crtc_clock * 1000UL;
	u32 hsync = m->crtc_hsync_end - m->crtc_hsync_start;
	u32 vsync = m->crtc_vsync_end - m->crtc_vsync_start;
	u32 hstart = m->crtc_htotal - m->crtc_hsync_start + 1;
	u32 vstart = m->crtc_vtotal - m->crtc_vsync_start + 1;
	u32 size = m->crtc_vdisplay << 16 | m->crtc_hdisplay;
	u32 polarity = VDE_TFT_SYNC_LOW;
	unsigned int i;

	clk_set_rate(vde->pixel_clk, vde_pixel_request(vde, rate));
	clk_set_rate(vde->core_clk, rate > 198000000 ? 594000000 : 396000000);
	if (clk_prepare_enable(vde->bus_clk) ||
	    clk_prepare_enable(vde->core_clk) ||
	    clk_prepare_enable(vde->pixel_clk))
		drm_err(&vde->drm, "cannot start the clocks\n");

	if (readl(vde->base + VDE_ENABLE) & BIT(0))
		vde_stop(vde);

	if (m->flags & DRM_MODE_FLAG_NHSYNC)
		polarity |= VDE_VGA_HSYNC_LOW | VDE_HDMI_HSYNC_LOW;
	if (m->flags & DRM_MODE_FLAG_NVSYNC)
		polarity |= VDE_VGA_VSYNC_LOW | VDE_HDMI_VSYNC_LOW;

	vde_write(vde, VDE_ACTIVE, size);
	vde_write(vde, VDE_TOTAL, m->crtc_vtotal << 16 | m->crtc_htotal);
	vde_write(vde, VDE_HACTIVE, (hstart + m->crtc_hdisplay) << 16 | hstart);
	vde_write(vde, VDE_VACTIVE, (vstart + m->crtc_vdisplay) << 16 | vstart);
	vde_write(vde, VDE_HSYNC, (hsync + 1) << 16 | 1);
	vde_write(vde, VDE_HSYNC2, (hsync + 1) << 16 | 1);
	vde_write(vde, VDE_VSYNC, (vsync + 1) << 16 | 1);
	vde_write(vde, VDE_VSYNC2, (vsync + 1) << 16 | 1);
	vde_write(vde, VDE_POLARITY, polarity);

	for (i = 0; i < 4; i++)
		vde_write(vde, VDE_LAYER_SIZE(i), size);
	vde_write(vde, VDE_VIDEO0_FORMAT, VDE_VIDEO_NV12);
	vde_write(vde, VDE_VIDEO0_WIDTH, m->crtc_hdisplay << 16);
	vde_write(vde, VDE_VIDEO0_HEIGHT, m->crtc_vdisplay << 16);
	vde_write(vde, VDE_VIDEO1_FORMAT, VDE_VIDEO_NV12);

	for (i = 0; i < ARRAY_SIZE(vde_pipe_defaults); i++)
		vde_write(vde, vde_pipe_defaults[i].reg, vde_pipe_defaults[i].val);
	vde_write(vde, VDE_PIPE, VDE_PIPE_ON);

	vde_write(vde, VDE_LAYERS, 0);
	vde_rmw(vde, VDE_ENABLE, 0, BIT(0));
	vde_rmw(vde, VDE_LATCH, 0, VDE_LATCH_ALL);

	vde_write(vde, VDE_INT_CLR, ~0);
	vde_rmw(vde, VDE_INT, 0, VDE_INT_ALL);
	drm_crtc_vblank_on(crtc);
}

static void vde_crtc_atomic_disable(struct drm_crtc *crtc,
				    struct drm_atomic_commit *commit)
{
	struct vde *vde = to_vde(crtc->dev);

	drm_crtc_vblank_off(crtc);

	vde_write(vde, VDE_PIPE, VDE_PIPE_OFF);
	vde_write(vde, VDE_LAYERS, 0);
	vde_stop(vde);
	vde_rmw(vde, VDE_INT, VDE_INT_ALL, 0);

	clk_disable_unprepare(vde->pixel_clk);
	clk_disable_unprepare(vde->core_clk);
	clk_disable_unprepare(vde->bus_clk);

	spin_lock_irq(&crtc->dev->event_lock);
	if (crtc->state->event) {
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
	}
	spin_unlock_irq(&crtc->dev->event_lock);
}

static int vde_crtc_enable_vblank(struct drm_crtc *crtc)
{
	struct vde *vde = to_vde(crtc->dev);

	vde_write(vde, VDE_INT_CLR, VDE_INT_FRAME_END);
	vde_rmw(vde, VDE_INT_EN, 0, VDE_INT_FRAME_END);

	return 0;
}

static void vde_crtc_disable_vblank(struct drm_crtc *crtc)
{
	vde_rmw(to_vde(crtc->dev), VDE_INT_EN, VDE_INT_FRAME_END, 0);
}

static const struct drm_crtc_helper_funcs vde_crtc_helper_funcs = {
	.mode_valid = vde_crtc_mode_valid,
	.atomic_check = vde_crtc_atomic_check,
	.atomic_flush = vde_crtc_atomic_flush,
	.atomic_enable = vde_crtc_atomic_enable,
	.atomic_disable = vde_crtc_atomic_disable,
};

static const struct drm_crtc_funcs vde_crtc_funcs = {
	.reset = drm_atomic_helper_crtc_reset,
	.set_config = drm_atomic_helper_set_config,
	.page_flip = drm_atomic_helper_page_flip,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
	.enable_vblank = vde_crtc_enable_vblank,
	.disable_vblank = vde_crtc_disable_vblank,
};

static irqreturn_t vde_irq(int irq, void *data)
{
	struct vde *vde = data;
	u32 status = readl(vde->base + VDE_INT_STATUS);

	if (!status)
		return IRQ_NONE;

	vde_write(vde, VDE_INT_CLR, status);
	if (status & VDE_INT_FRAME_END)
		drm_crtc_handle_vblank(&vde->crtc);

	return IRQ_HANDLED;
}

/* Outputs */

static void vde_dac_enable(struct vde *vde)
{
	static const u16 off[] = {
		0x58, 0x5c, 0x6c, 0x70, 0x80, 0x84, 0x00,
	};
	static const struct {
		u16 reg, val;
	} on[] = {
		{ 0x000, 0x1f }, { 0x020, 0x64 }, { 0x2b8, 0x04 },
		{ 0x2cc, 0x08 }, { 0x2c0, 0x80 }, { 0x288, 0x06 },
		{ 0x294, 0x06 }, { 0x2a0, 0x06 }, { 0x2c4, 0x24 },
		{ 0x2c8, 0x00 }, { 0x2d8, 0x00 }, { 0x2e0, 0x00 },
		{ 0x2e8, 0x00 },
	};
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(off); i++)
		writel(0, vde->dac + off[i]);
	msleep(20);
	for (i = 0; i < ARRAY_SIZE(on); i++)
		writel(on[i].val, vde->dac + on[i].reg);
	msleep(20);
}

static void vde_dac_disable(struct vde *vde)
{
	static const struct {
		u16 reg, bit;
	} off[] = {
		{ 0x280, 0x08 }, { 0x288, 0x04 }, { 0x294, 0x04 }, { 0x2a0, 0x04 },
	};
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(off); i++)
		writel(readl(vde->dac + off[i].reg) & ~off[i].bit,
		       vde->dac + off[i].reg);
}

static void vde_encoder_atomic_enable(struct drm_encoder *encoder,
				      struct drm_atomic_commit *commit)
{
	struct vde *vde = to_vde(encoder->dev);

	if (!to_vde_encoder(encoder)->dac) {
		vde_rmw(vde, VDE_OUTPUT, 0, VDE_OUTPUT_HDMI);
		return;
	}

	if (clk_prepare_enable(vde->hdmi_clk) ||
	    clk_prepare_enable(vde->dac_clk))
		drm_err(&vde->drm, "cannot start the DAC's clocks\n");
	vde_write(vde, VDE_VGA_ORDER, VDE_VGA_ORDER_RGB);
	vde_dac_enable(vde);
	vde_rmw(vde, VDE_OUTPUT, 0, VDE_OUTPUT_VGA);
}

static void vde_encoder_atomic_disable(struct drm_encoder *encoder,
				       struct drm_atomic_commit *commit)
{
	struct vde *vde = to_vde(encoder->dev);

	if (!to_vde_encoder(encoder)->dac) {
		vde_rmw(vde, VDE_OUTPUT, VDE_OUTPUT_HDMI, 0);
		return;
	}

	vde_rmw(vde, VDE_OUTPUT, VDE_OUTPUT_VGA, 0);
	vde_dac_disable(vde);
	clk_disable_unprepare(vde->dac_clk);
	clk_disable_unprepare(vde->hdmi_clk);
}

static const struct drm_encoder_helper_funcs vde_encoder_helper_funcs = {
	.atomic_enable = vde_encoder_atomic_enable,
	.atomic_disable = vde_encoder_atomic_disable,
};

static int vde_output_init(struct vde *vde, unsigned int port)
{
	struct drm_device *drm = &vde->drm;
	struct drm_connector *connector;
	struct drm_bridge *bridge;
	struct vde_encoder *ve;
	int ret;

	bridge = devm_drm_of_get_bridge(drm->dev, drm->dev->of_node, port, 0);
	if (IS_ERR(bridge)) {
		if (PTR_ERR(bridge) == -ENODEV)
			return 0;
		return dev_err_probe(drm->dev, PTR_ERR(bridge),
				     "cannot get the bridge of port %u\n", port);
	}

	ve = drmm_simple_encoder_alloc(drm, struct vde_encoder, base,
				       port ? DRM_MODE_ENCODER_DAC :
					      DRM_MODE_ENCODER_TMDS);
	if (IS_ERR(ve))
		return PTR_ERR(ve);

	ve->dac = port;
	ve->base.possible_crtcs = drm_crtc_mask(&vde->crtc);
	drm_encoder_helper_add(&ve->base, &vde_encoder_helper_funcs);

	ret = drm_bridge_attach(&ve->base, bridge, NULL,
				DRM_BRIDGE_ATTACH_NO_CONNECTOR);
	if (ret)
		return dev_err_probe(drm->dev, ret,
				     "cannot attach the bridge of port %u\n", port);

	connector = drm_bridge_connector_init(drm, &ve->base);
	if (IS_ERR(connector))
		return dev_err_probe(drm->dev, PTR_ERR(connector),
				     "cannot create the connector of port %u\n", port);

	return 0;
}

/* Device */

static const struct drm_mode_config_funcs vde_mode_config_funcs = {
	.fb_create = drm_gem_fb_create,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

static const struct drm_mode_config_helper_funcs vde_mode_config_helper_funcs = {
	.atomic_commit_tail = drm_atomic_helper_commit_tail_rpm,
};

DEFINE_DRM_GEM_DMA_FOPS(vde_fops);

static const struct drm_driver vde_drm_driver = {
	.driver_features = DRIVER_GEM | DRIVER_MODESET | DRIVER_ATOMIC,
	.fops = &vde_fops,
	DRM_GEM_DMA_DRIVER_OPS,
	DRM_FBDEV_DMA_DRIVER_OPS,
	.name = "ingenic-vde",
	.desc = "Ingenic A1 display engine",
	.major = 1,
};

static int vde_modeset_init(struct vde *vde)
{
	struct drm_device *drm = &vde->drm;
	struct drm_plane *gui, *cursor, *plane;
	struct drm_encoder *encoder;
	unsigned int i;
	u32 clones = 0;
	int ret;

	ret = drmm_mode_config_init(drm);
	if (ret)
		return ret;

	drm->mode_config.max_width = 4096;
	drm->mode_config.max_height = 4096;
	drm->mode_config.cursor_width = 64;
	drm->mode_config.cursor_height = 64;
	drm->mode_config.funcs = &vde_mode_config_funcs;
	drm->mode_config.helper_private = &vde_mode_config_helper_funcs;

	gui = vde_plane_create(vde, VDE_GUI, 0);
	if (IS_ERR(gui))
		return PTR_ERR(gui);
	cursor = vde_plane_create(vde, VDE_CURSOR, 0);
	if (IS_ERR(cursor))
		return PTR_ERR(cursor);
	for (i = 0; i < VDE_VIDEO0_PLANES + VDE_VIDEO1_PLANES; i++) {
		if (i < VDE_VIDEO0_PLANES)
			plane = vde_plane_create(vde, VDE_VIDEO0, i);
		else
			plane = vde_plane_create(vde, VDE_VIDEO1,
						 i - VDE_VIDEO0_PLANES);
		if (IS_ERR(plane))
			return PTR_ERR(plane);
	}

	ret = drmm_crtc_init_with_planes(drm, &vde->crtc, gui, cursor,
					 &vde_crtc_funcs, NULL);
	if (ret)
		return ret;
	drm_crtc_helper_add(&vde->crtc, &vde_crtc_helper_funcs);

	for (i = 0; i < 2; i++) {
		ret = vde_output_init(vde, i);
		if (ret)
			return ret;
	}

	drm_for_each_encoder(encoder, drm)
		clones |= drm_encoder_mask(encoder);
	if (!clones)
		return dev_err_probe(drm->dev, -ENODEV, "no output is connected\n");
	drm_for_each_encoder(encoder, drm)
		encoder->possible_clones = clones;

	ret = drm_vblank_init(drm, 1);
	if (ret)
		return ret;

	drm_mode_config_reset(drm);

	return 0;
}

static int vde_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct vde *vde;
	int ret, irq;

	vde = devm_drm_dev_alloc(dev, &vde_drm_driver, struct vde, drm);
	if (IS_ERR(vde))
		return PTR_ERR(vde);
	platform_set_drvdata(pdev, vde);

	vde->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(vde->base))
		return PTR_ERR(vde->base);
	vde->dac = devm_platform_ioremap_resource(pdev, 1);
	if (IS_ERR(vde->dac))
		return PTR_ERR(vde->dac);

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;

	vde->bus_clk = devm_clk_get(dev, "bus");
	if (IS_ERR(vde->bus_clk))
		return dev_err_probe(dev, PTR_ERR(vde->bus_clk), "no bus clock\n");
	vde->core_clk = devm_clk_get(dev, "core");
	if (IS_ERR(vde->core_clk))
		return dev_err_probe(dev, PTR_ERR(vde->core_clk), "no core clock\n");
	vde->pixel_clk = devm_clk_get(dev, "pixel");
	if (IS_ERR(vde->pixel_clk))
		return dev_err_probe(dev, PTR_ERR(vde->pixel_clk), "no pixel clock\n");
	vde->hdmi_clk = devm_clk_get(dev, "hdmi");
	if (IS_ERR(vde->hdmi_clk))
		return dev_err_probe(dev, PTR_ERR(vde->hdmi_clk), "no HDMI clock\n");
	vde->dac_clk = devm_clk_get(dev, "dac");
	if (IS_ERR(vde->dac_clk))
		return dev_err_probe(dev, PTR_ERR(vde->dac_clk), "no DAC clock\n");

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;

	dma_set_max_seg_size(dev, UINT_MAX);

	ret = of_reserved_mem_device_init(dev);
	if (ret && ret != -ENODEV)
		return ret;

	ret = vde_modeset_init(vde);
	if (ret)
		goto err_mem;

	ret = devm_request_irq(dev, irq, vde_irq, 0, dev_name(dev), vde);
	if (ret)
		goto err_mem;

	drm_kms_helper_poll_init(&vde->drm);

	ret = drm_dev_register(&vde->drm, 0);
	if (ret)
		goto err_poll;

	drm_client_setup(&vde->drm, NULL);

	return 0;

err_poll:
	drm_kms_helper_poll_fini(&vde->drm);
err_mem:
	of_reserved_mem_device_release(dev);
	return ret;
}

static void vde_remove(struct platform_device *pdev)
{
	struct vde *vde = platform_get_drvdata(pdev);

	drm_dev_unregister(&vde->drm);
	drm_kms_helper_poll_fini(&vde->drm);
	drm_atomic_helper_shutdown(&vde->drm);
	of_reserved_mem_device_release(&pdev->dev);
}

static void vde_shutdown(struct platform_device *pdev)
{
	struct vde *vde = platform_get_drvdata(pdev);

	if (vde)
		drm_atomic_helper_shutdown(&vde->drm);
}

static const struct of_device_id vde_of_match[] = {
	{ .compatible = "ingenic,a1-vde" },
	{ }
};
MODULE_DEVICE_TABLE(of, vde_of_match);

static struct platform_driver vde_driver = {
	.probe = vde_probe,
	.remove = vde_remove,
	.shutdown = vde_shutdown,
	.driver = {
		.name = "ingenic-vde",
		.of_match_table = vde_of_match,
	},
};
module_platform_driver(vde_driver);

MODULE_DESCRIPTION("Ingenic A1 display engine driver");
MODULE_LICENSE("GPL");
