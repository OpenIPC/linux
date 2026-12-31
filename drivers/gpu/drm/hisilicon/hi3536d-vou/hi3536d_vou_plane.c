// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3536D V100 video output unit: the graphics layers. G4 is the
 * primary plane and G2 the cursor plane; both have the same register block
 * (at 0x8000 and 0x7000), so one set of plane functions serves both.
 */

#include <linux/bitfield.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_blend.h>
#include <drm/drm_fb_dma_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_plane.h>
#include <drm/drm_print.h>

#include "hi3536d_vou.h"
#include "hi3536d_vou_regs.h"

/*
 * The formats of the graphics layers. The layer reads the pixel word as
 * 0xAARRGGBB (little endian in memory, the DRM naming), and the pixel alpha is
 * switched off for the X variants, so one format code serves both. The
 * ARGB1555 alpha bit selects one of two alpha values (see
 * hi3536d_vou_gfx_hw_init()).
 */
struct hi3536d_vou_gfx_format {
	u32 fourcc;
	u8 ifmt;
};

/*
 * The data sheet documents these two format codes only (0x49 ARGB1555, 0x68
 * ARGB8888; the others are reserved). The vendor code has more codes for the
 * whole chip family (RGB565 0x42, ARGB4444 0x48, RGB888 0x50): on this chip
 * they gave a wrong picture (tested), so they are not offered.
 */
static const struct hi3536d_vou_gfx_format hi3536d_vou_gfx_formats[] = {
	{ DRM_FORMAT_XRGB8888, VOU_GFX_IFMT_ARGB8888 },
	{ DRM_FORMAT_ARGB8888, VOU_GFX_IFMT_ARGB8888 },
	{ DRM_FORMAT_XRGB1555, VOU_GFX_IFMT_ARGB1555 },
	{ DRM_FORMAT_ARGB1555, VOU_GFX_IFMT_ARGB1555 },
};

static const u32 hi3536d_vou_cursor_formats[] = {
	DRM_FORMAT_ARGB8888,
};

static const struct hi3536d_vou_gfx_format *hi3536d_vou_gfx_format(u32 fourcc)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(hi3536d_vou_gfx_formats); i++)
		if (hi3536d_vou_gfx_formats[i].fourcc == fourcc)
			return &hi3536d_vou_gfx_formats[i];

	return NULL;
}

#define to_vou_plane(p)	container_of(p, struct hi3536d_vou_plane, base)

/*
 * The layer registers are double buffered: a write of the update bit imports
 * them at the next frame (a few lines before the active picture, see
 * VOU_VTTHD_PIPE_LINES), also for a plain page flip.
 */
static void hi3536d_vou_gfx_regup(struct hi3536d_vou *vou, u32 base)
{
	vou_write(vou, base + VOU_GFX_UPD, VOU_GFX_UPD_REGUP);
}

static void hi3536d_vou_gfx_off(struct hi3536d_vou *vou, u32 base)
{
	vou_update(vou, base + VOU_GFX_CTRL, VOU_GFX_CTRL_SURFACE_EN, 0);
	hi3536d_vou_gfx_regup(vou, base);
}

/*
 * The layer in a defined idle state, written after every reset of the block
 * (the registers are at their data sheet defaults then): off, no
 * decompression, update by frame, the data extension of the 5 and 6 bit
 * components that replicates the upper bits, no color key, the alpha values of
 * the ARGB1555 alpha bit (0 transparent, 1 opaque), and the color space
 * conversion on: the mixer works in YCbCr 709 full range and the layer
 * converts its RGB with its built-in matrix. No update is requested here: a
 * pending request would import the registers at the first frame of the
 * channel, in the middle of the first plane update (the first update's request
 * imports the whole register set).
 */
static void hi3536d_vou_gfx_hw_init(struct hi3536d_vou *vou, u32 base)
{
	vou_update(vou, base + VOU_GFX_CTRL,
		   VOU_GFX_CTRL_SURFACE_EN | VOU_GFX_CTRL_UPD_MODE |
		   VOU_GFX_CTRL_READ_MODE | VOU_GFX_CTRL_DCMP_EN |
		   VOU_GFX_CTRL_BITEXT | VOU_GFX_CTRL_IFMT,
		   FIELD_PREP(VOU_GFX_CTRL_BITEXT, VOU_GFX_BITEXT_REPLICATE) |
		   FIELD_PREP(VOU_GFX_CTRL_IFMT, VOU_GFX_IFMT_ARGB8888));
	vou_write(vou, base + VOU_GFX_SFPOS, 0);
	vou_write(vou, base + VOU_GFX_CKEYMAX,
		  FIELD_PREP(VOU_GFX_CKEY_VA, VOU_GFX_ALPHA_TRANSPARENT));
	vou_write(vou, base + VOU_GFX_CKEYMIN,
		  FIELD_PREP(VOU_GFX_CKEY_VA, VOU_GFX_ALPHA_OPAQUE));
	vou_write(vou, base + VOU_GFX_CSC + VOU_CSC_IDC, VOU_CSC_IDC_EN |
		  FIELD_PREP(VOU_GFX_CSC_IDC_MODE, VOU_GFX_CSC_MODE_RGB_2_YUV_709_FULL));
}

void hi3536d_vou_planes_hw_init(struct hi3536d_vou *vou)
{
	/* the cursor layer is bound to no channel after reset */
	vou_update(vou, VOU_GDC_CORRESP, VOU_GDC_CORRESP_G2,
		   FIELD_PREP(VOU_GDC_CORRESP_G2, VOU_GDC_CORRESP_DHD1));
	hi3536d_vou_gfx_hw_init(vou, VOU_G4_BASE);
	hi3536d_vou_gfx_hw_init(vou, VOU_G2_BASE);
	hi3536d_vou_video_hw_init(vou);
}

void hi3536d_vou_planes_hw_disable(struct hi3536d_vou *vou)
{
	hi3536d_vou_gfx_off(vou, VOU_G4_BASE);
	hi3536d_vou_gfx_off(vou, VOU_G2_BASE);
	hi3536d_vou_video_off(vou);
}

/*
 * The source x offset is added to the layer address, which is 16 byte
 * aligned and the stride is counted in 16 byte units: only the offsets that
 * keep the address aligned can be shown (the source position register did not
 * move the picture on silicon).
 */
static int hi3536d_vou_gfx_atomic_check(struct drm_plane *plane,
					struct drm_atomic_state *state)
{
	struct drm_plane_state *new_state = drm_atomic_get_new_plane_state(state, plane);
	bool cursor = plane->type == DRM_PLANE_TYPE_CURSOR;
	struct drm_crtc_state *crtc_state;
	unsigned int align_px, x;
	int ret;

	if (!new_state->crtc)
		return 0;

	crtc_state = drm_atomic_get_new_crtc_state(state, new_state->crtc);
	if (WARN_ON(!crtc_state))
		return -EINVAL;

	ret = drm_atomic_helper_check_plane_state(new_state, crtc_state,
						  DRM_PLANE_NO_SCALING,
						  DRM_PLANE_NO_SCALING,
						  cursor, true);
	if (ret)
		return ret;
	if (!new_state->visible)
		return 0;

	/* a source x offset of whole 16 byte words; the cursor hides a few pixels more */
	align_px = VOU_ADDR_ALIGN / new_state->fb->format->cpp[0];
	x = new_state->src.x1 >> 16;
	if (x % align_px) {
		if (!cursor)
			return -EINVAL;
		x = round_up(x, align_px) - x;
		new_state->src.x1 += x << 16;
		new_state->dst.x1 += x;
		/* a cursor clipped at the left edge can lose all of its visible width here */
		if (drm_rect_width(&new_state->dst) <= 0) {
			new_state->visible = false;
			return 0;
		}
	}
	/* the layer width is even, the height is free: a clipped cursor loses a pixel */
	if (drm_rect_width(&new_state->dst) & 1) {
		if (!cursor)
			return -EINVAL;
		new_state->dst.x2--;
		new_state->src.x2 -= 1 << 16;
		if (drm_rect_width(&new_state->dst) <= 0) {
			new_state->visible = false;
			return 0;
		}
	}
	if (cursor) {
		/* the layer takes 2x2 to 256x256: a clipped cursor of one line is hidden */
		if (drm_rect_width(&new_state->dst) > VOU_CURSOR_MAX_SIZE ||
		    drm_rect_height(&new_state->dst) > VOU_CURSOR_MAX_SIZE)
			return -EINVAL;
		if (drm_rect_height(&new_state->dst) < VOU_CURSOR_MIN_SIZE)
			new_state->visible = false;
	}

	return 0;
}

/*
 * The bus address of the first sample shown. The clipped source rectangle of
 * the plane state is used: drm_fb_dma_get_gem_addr() takes src_x and src_y,
 * which do not move when the plane is clipped at the left or the top edge.
 */
dma_addr_t hi3536d_vou_fb_addr(const struct drm_plane_state *state, unsigned int plane)
{
	struct drm_framebuffer *fb = state->fb;
	u32 x = state->src.x1 >> 16;
	u32 y = state->src.y1 >> 16;

	if (plane) {
		x /= fb->format->hsub;
		y /= fb->format->vsub;
	}

	return drm_fb_dma_get_gem_obj(fb, plane)->dma_addr + fb->offsets[plane] +
	       y * fb->pitches[plane] + x * fb->format->cpp[plane];
}

/*
 * Program a graphics layer from a plane state. The HD domain is only powered
 * while the CRTC is on; the commit tail of the driver updates the planes after
 * the CRTC enable, so the domain is up by now.
 */
static void hi3536d_vou_gfx_program(struct hi3536d_vou *vou, u32 base,
				    struct drm_plane_state *new_state)
{
	struct drm_framebuffer *fb = new_state->fb;
	const struct hi3536d_vou_gfx_format *fmt;
	u32 w = drm_rect_width(&new_state->dst);
	u32 h = drm_rect_height(&new_state->dst);
	u32 cbm = VOU_GFX_CBMPARA_PALPHA_RANGE |
		  FIELD_PREP(VOU_GFX_CBMPARA_GALPHA, new_state->alpha >> 8);

	fmt = hi3536d_vou_gfx_format(fb->format->format);
	if (!fmt)
		return;

	/* pixel alpha for the formats that have it, unless the blend mode says none */
	if (fb->format->has_alpha && new_state->pixel_blend_mode != DRM_MODE_BLEND_PIXEL_NONE) {
		cbm |= VOU_GFX_CBMPARA_PALPHA_EN;
		if (new_state->pixel_blend_mode == DRM_MODE_BLEND_PREMULTI)
			cbm |= VOU_GFX_CBMPARA_PREMULT_EN;
	}

	/* the layer reads 32 bit addresses (the DMA mask of the device) */
	vou_write(vou, base + VOU_GFX_ADDR,
		  lower_32_bits(hi3536d_vou_fb_addr(new_state, 0)));
	/* the stride counts 16 byte units (vendor code: pitch >> 4) */
	vou_write(vou, base + VOU_GFX_STRIDE, fb->pitches[0] >> 4);
	vou_write(vou, base + VOU_GFX_IRESO, FIELD_PREP(VOU_GFX_RES_Y, h - 1) |
		  FIELD_PREP(VOU_GFX_RES_X, w - 1));
	vou_write(vou, base + VOU_GFX_DFPOS, FIELD_PREP(VOU_GFX_RES_Y, new_state->dst.y1) |
		  FIELD_PREP(VOU_GFX_RES_X, new_state->dst.x1));
	vou_write(vou, base + VOU_GFX_DLPOS, FIELD_PREP(VOU_GFX_RES_Y, new_state->dst.y2 - 1) |
		  FIELD_PREP(VOU_GFX_RES_X, new_state->dst.x2 - 1));
	vou_write(vou, base + VOU_GFX_CBMPARA, cbm);
	vou_update(vou, base + VOU_GFX_CTRL,
		   VOU_GFX_CTRL_SURFACE_EN | VOU_GFX_CTRL_IFMT,
		   VOU_GFX_CTRL_SURFACE_EN | FIELD_PREP(VOU_GFX_CTRL_IFMT, fmt->ifmt));
	hi3536d_vou_gfx_regup(vou, base);
}

static void hi3536d_vou_gfx_atomic_update(struct drm_plane *plane,
					  struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(plane->dev);
	struct drm_plane_state *new_state = drm_atomic_get_new_plane_state(state, plane);
	struct hi3536d_vou_plane *p = to_vou_plane(plane);

	if (!vou->hd_on)
		return;

	if (!new_state->visible) {
		hi3536d_vou_gfx_off(vou, p->reg);
		return;
	}

	hi3536d_vou_gfx_program(vou, p->reg, new_state);
}

static void hi3536d_vou_gfx_atomic_disable(struct drm_plane *plane,
					   struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(plane->dev);

	if (vou->hd_on)
		hi3536d_vou_gfx_off(vou, to_vou_plane(plane)->reg);
}

static const struct drm_plane_helper_funcs hi3536d_vou_gfx_helper_funcs = {
	.prepare_fb = drm_gem_plane_helper_prepare_fb,
	.atomic_check = hi3536d_vou_gfx_atomic_check,
	.atomic_update = hi3536d_vou_gfx_atomic_update,
	.atomic_disable = hi3536d_vou_gfx_atomic_disable,
};

static const struct drm_plane_funcs hi3536d_vou_gfx_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.destroy = drm_plane_cleanup,
	.reset = drm_atomic_helper_plane_reset,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_plane_destroy_state,
};

static int hi3536d_vou_gfx_init(struct hi3536d_vou *vou, struct hi3536d_vou_plane *p,
				u32 reg, enum drm_plane_type type)
{
	u32 formats[ARRAY_SIZE(hi3536d_vou_gfx_formats)];
	int ret, i, n = 0;

	p->reg = reg;
	if (type == DRM_PLANE_TYPE_CURSOR) {
		ret = drm_universal_plane_init(&vou->drm, &p->base, 0, &hi3536d_vou_gfx_funcs,
					       hi3536d_vou_cursor_formats,
					       ARRAY_SIZE(hi3536d_vou_cursor_formats),
					       NULL, type, "cursor");
	} else {
		for (i = 0; i < ARRAY_SIZE(hi3536d_vou_gfx_formats); i++)
			formats[n++] = hi3536d_vou_gfx_formats[i].fourcc;
		ret = drm_universal_plane_init(&vou->drm, &p->base, 0, &hi3536d_vou_gfx_funcs,
					       formats, n, NULL, type, "graphics");
	}
	if (ret)
		return ret;

	drm_plane_helper_add(&p->base, &hi3536d_vou_gfx_helper_funcs);

	ret = drm_plane_create_alpha_property(&p->base);
	if (ret)
		return ret;
	ret = drm_plane_create_blend_mode_property(&p->base,
						   BIT(DRM_MODE_BLEND_PIXEL_NONE) |
						   BIT(DRM_MODE_BLEND_PREMULTI) |
						   BIT(DRM_MODE_BLEND_COVERAGE));
	if (ret)
		return ret;

	/*
	 * The stacking: the cursor is always on top. The graphics layer and the
	 * video layer swap places as the mixer allows, the graphics layer is
	 * above the video layer by default.
	 */
	if (type == DRM_PLANE_TYPE_CURSOR)
		return drm_plane_create_zpos_immutable_property(&p->base, 2);

	return drm_plane_create_zpos_property(&p->base, 1, 0, 1);
}

int hi3536d_vou_planes_init(struct hi3536d_vou *vou)
{
	int ret;

	ret = hi3536d_vou_gfx_init(vou, &vou->g4, VOU_G4_BASE, DRM_PLANE_TYPE_PRIMARY);
	if (ret)
		return ret;
	ret = hi3536d_vou_gfx_init(vou, &vou->g2, VOU_G2_BASE, DRM_PLANE_TYPE_CURSOR);
	if (ret)
		return ret;

	return hi3536d_vou_video_init(vou);
}
