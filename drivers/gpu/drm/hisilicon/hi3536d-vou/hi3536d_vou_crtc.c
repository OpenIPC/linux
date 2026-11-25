// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3536D V100 video output unit: the HD display channel DHD1 as
 * the CRTC.
 *
 * Enable order, after the vendor boot loader code (VOU_DRV_Open): the runtime
 * PM reference (bus clock, reset), the pixel clock and the HD clock gates, the
 * mixer, the DHD1 timing, the interrupt threshold, then the interface enable
 * and the register update. The encoder sets up its interface after this (the
 * helpers call the encoder enable after the CRTC enable) and the layer is
 * programmed by the plane (the commit tail updates the planes after the CRTC
 * enable).
 */

#include <linux/bitfield.h>
#include <linux/interrupt.h>
#include <linux/pm_runtime.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_color_mgmt.h>
#include <drm/drm_crtc.h>
#include <drm/drm_modes.h>
#include <drm/drm_print.h>
#include <drm/drm_vblank.h>

#include "hi3536d_vou.h"
#include "hi3536d_vou_regs.h"

/* Apply the interrupt enables: the diagnostics always, the vblank on demand. */
static void hi3536d_vou_update_intmsk(struct hi3536d_vou *vou)
{
	u32 mask = VOU_INT_DHD1_UF | VOU_INT_M0_BE;

	lockdep_assert_held(&vou->lock);

	/* the mask register needs the HD clocks: nothing to write while they are off */
	if (!vou->hd_on)
		return;
	if (vou->vblank_on)
		mask |= VOU_INT_DHD1_VTTHD1;
	vou_write(vou, VOU_VOINTMSK, mask);
}

irqreturn_t hi3536d_vou_irq(int irq, void *data)
{
	struct hi3536d_vou *vou = data;
	u32 st;

	/*
	 * The interrupt is only enabled while the block is resumed (runtime PM).
	 * The masked status has only the interrupts that are enabled; a write of
	 * 1 clears a bit.
	 */
	st = vou_read(vou, VOU_VOMSKINTSTA);
	if (!st)
		return IRQ_NONE;

	vou_write(vou, VOU_VOMSKINTSTA, st);

	if (st & VOU_INT_DHD1_VTTHD1)
		drm_crtc_handle_vblank(&vou->crtc);
	if (st & VOU_INT_DHD1_UF)
		drm_err_ratelimited(&vou->drm, "DHD1 underflow\n");
	if (st & VOU_INT_M0_BE)
		drm_err_ratelimited(&vou->drm, "AXI bus error\n");

	return IRQ_HANDLED;
}

static int hi3536d_vou_enable_vblank(struct drm_crtc *crtc)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	unsigned long flags;

	spin_lock_irqsave(&vou->lock, flags);
	/* no interrupt without the HD domain: the core must not wait for one */
	if (!vou->hd_on) {
		spin_unlock_irqrestore(&vou->lock, flags);
		return -EINVAL;
	}
	vou->vblank_on = true;
	hi3536d_vou_update_intmsk(vou);
	spin_unlock_irqrestore(&vou->lock, flags);

	return 0;
}

static void hi3536d_vou_disable_vblank(struct drm_crtc *crtc)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	unsigned long flags;

	spin_lock_irqsave(&vou->lock, flags);
	vou->vblank_on = false;
	hi3536d_vou_update_intmsk(vou);
	spin_unlock_irqrestore(&vou->lock, flags);
}

/*
 * Every timing register holds the value minus 1, so every porch and sync
 * width is at least 1, and each field has its width in bits (data sheet,
 * DHD1_VSYNC, DHD1_HSYNC1, DHD1_HSYNC2, DHD1_PWR): the back blanking fields
 * hold the sync width plus the back porch.
 */
static bool hi3536d_vou_timing_ok(const struct drm_display_mode *mode)
{
	int hfp = mode->hsync_start - mode->hdisplay;
	int hsync = mode->hsync_end - mode->hsync_start;
	int hbp = mode->htotal - mode->hsync_end;
	int vfp = mode->vsync_start - mode->vdisplay;
	int vsync = mode->vsync_end - mode->vsync_start;
	int vbp = mode->vtotal - mode->vsync_end;

	return hfp >= 1 && hsync >= 1 && hbp >= 1 &&
	       mode->vtotal - mode->vdisplay - vfp + VOU_VTTHD_PIPE_LINES <=
			FIELD_MAX(VOU_DHD1_VTTHD_VTMGTHD1) &&
	       vfp >= 1 && vsync >= 1 && vbp >= 1 &&
	       mode->hdisplay - 1 <= FIELD_MAX(VOU_DHD1_HSYNC1_HACT) &&
	       mode->vdisplay - 1 <= FIELD_MAX(VOU_DHD1_VSYNC_VACT) &&
	       hfp - 1 <= FIELD_MAX(VOU_DHD1_HSYNC2_HFB) &&
	       hsync - 1 <= FIELD_MAX(VOU_DHD1_PWR_HPW) &&
	       hsync + hbp - 1 <= FIELD_MAX(VOU_DHD1_HSYNC1_HBB) &&
	       vfp - 1 <= FIELD_MAX(VOU_DHD1_VSYNC_VFB) &&
	       vsync - 1 <= FIELD_MAX(VOU_DHD1_PWR_VPW) &&
	       vsync + vbp - 1 <= FIELD_MAX(VOU_DHD1_VSYNC_VBB);
}

/*
 * The scanout position for the vblank time stamps: the DRM convention counts
 * from the first active line (0), negative in the vertical blanking (-1: one
 * line before the active picture). The hardware counter starts at the vertical
 * sync, so the lines of the vsync and the back porch come first, then the
 * active lines, then the front porch. There is no horizontal counter.
 */
static bool hi3536d_vou_get_scanout_position(struct drm_crtc *crtc, bool in_vblank_irq,
					     int *vpos, int *hpos, ktime_t *stime,
					     ktime_t *etime,
					     const struct drm_display_mode *mode)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	int vbb = mode->crtc_vtotal - mode->crtc_vdisplay -
		  (mode->crtc_vsync_start - mode->crtc_vdisplay);
	int line;

	/* the registers are only readable while the HD domain is clocked */
	if (!READ_ONCE(vou->hd_on))
		return false;

	if (stime)
		*stime = ktime_get();
	line = FIELD_GET(VOU_DHD1_STATE_VCNT, vou_read(vou, VOU_DHD1_STATE));
	if (etime)
		*etime = ktime_get();

	*hpos = 0;
	*vpos = line - vbb;
	if (*vpos >= mode->crtc_vdisplay)
		*vpos -= mode->crtc_vtotal;

	return true;
}

/*
 * The core calls this for the mode of every commit that changes the mode, in
 * the atomic check as well, so the checks here cannot be bypassed.
 */
static enum drm_mode_status
hi3536d_vou_crtc_mode_valid(struct drm_crtc *crtc, const struct drm_display_mode *mode)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);

	/* DHD1 is programmed for progressive output only */
	if (mode->flags & DRM_MODE_FLAG_INTERLACE)
		return MODE_NO_INTERLACE;
	if (mode->flags & DRM_MODE_FLAG_DBLSCAN)
		return MODE_NO_DBLESCAN;
	if (mode->flags & DRM_MODE_FLAG_CLKDIV2)
		return MODE_BAD;
	if (mode->hdisplay > VOU_MAX_WIDTH || mode->vdisplay > VOU_MAX_HEIGHT)
		return MODE_BAD;
	/* the layer width is even (G4_IRESO), the height may be odd (progressive) */
	if (mode->hdisplay & 1)
		return MODE_BAD;
	if (!mode->clock)
		return MODE_NOCLOCK;
	if (mode->clock > VOU_PIXCLK_MAX_KHZ)
		return MODE_CLOCK_HIGH;

	if (!hi3536d_vou_timing_ok(mode))
		return MODE_BAD;

	if (hi3536d_vou_pixclk_ppm(vou, mode->clock * 1000UL) > VOU_PIXCLK_TOL_PPM)
		return MODE_NOCLOCK;

	return MODE_OK;
}

/*
 * The timing registers hold the value minus 1 (data sheet): the active
 * sizes, the front porches, HPW and VPW; the back blanking registers hold the
 * sync width plus the back porch minus 1 (vendor code, hbb = hsync + hbp).
 * The bottom field registers are for interlaced output and zero here.
 */
static void hi3536d_vou_set_timing(struct hi3536d_vou *vou, const struct drm_display_mode *m)
{
	u32 hfp = m->hsync_start - m->hdisplay;
	u32 hsync = m->hsync_end - m->hsync_start;
	u32 hbb = m->htotal - m->hdisplay - hfp;	/* hsync + back porch */
	u32 vfp = m->vsync_start - m->vdisplay;
	u32 vsync = m->vsync_end - m->vsync_start;
	u32 vbb = m->vtotal - m->vdisplay - vfp;	/* vsync + back porch */
	/* the vblank interrupt at the first active line, after the layer import */
	u32 vtthd = vbb + VOU_VTTHD_PIPE_LINES;

	vou_write(vou, VOU_DHD1_VSYNC, FIELD_PREP(VOU_DHD1_VSYNC_VFB, vfp - 1) |
		  FIELD_PREP(VOU_DHD1_VSYNC_VBB, vbb - 1) |
		  FIELD_PREP(VOU_DHD1_VSYNC_VACT, m->vdisplay - 1));
	vou_write(vou, VOU_DHD1_HSYNC1, FIELD_PREP(VOU_DHD1_HSYNC1_HBB, hbb - 1) |
		  FIELD_PREP(VOU_DHD1_HSYNC1_HACT, m->hdisplay - 1));
	vou_write(vou, VOU_DHD1_HSYNC2, FIELD_PREP(VOU_DHD1_HSYNC2_HMID, 0) |
		  FIELD_PREP(VOU_DHD1_HSYNC2_HFB, hfp - 1));
	vou_write(vou, VOU_DHD1_VPLUS, 0);
	vou_write(vou, VOU_DHD1_PWR, FIELD_PREP(VOU_DHD1_PWR_VPW, vsync - 1) |
		  FIELD_PREP(VOU_DHD1_PWR_HPW, hsync - 1));
	vou_update(vou, VOU_DHD1_VTTHD,
		   VOU_DHD1_VTTHD_THD1_MODE | VOU_DHD1_VTTHD_VTMGTHD1,
		   FIELD_PREP(VOU_DHD1_VTTHD_VTMGTHD1, vtthd));
	/* progressive, with the color bar if asked for (RGB) */
	vou_update(vou, VOU_DHD1_CTRL,
		   VOU_DHD1_CTRL_IOP | VOU_DHD1_CTRL_CBAR_EN | VOU_DHD1_CTRL_CBAR_SEL,
		   VOU_DHD1_CTRL_IOP | (vou->colorbar ? VOU_DHD1_CTRL_CBAR_EN : 0));
}

static void hi3536d_vou_crtc_atomic_enable(struct drm_crtc *crtc,
					   struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	const struct drm_display_mode *mode = &crtc->state->adjusted_mode;
	unsigned long flags;
	int ret;

	/* the bus clock and the reset first: held until the HD domain is off again */
	ret = pm_runtime_resume_and_get(vou->drm.dev);
	if (ret < 0) {
		drm_err(&vou->drm, "cannot resume the VOU: %d\n", ret);
		return;
	}

	ret = hi3536d_vou_hd_power_on(vou, mode->clock * 1000UL);
	if (ret) {
		drm_err(&vou->drm, "cannot power the HD domain: %d\n", ret);
		pm_runtime_put_sync(vou->drm.dev);
		return;
	}

	vou_write(vou, VOU_VOMSKINTSTA, VOU_INT_ALL);
	vou_update(vou, VOU_DHD1_CTRL, VOU_DHD1_CTRL_INTF_EN, 0);

	/* mixer 2 (the DHD1 mixer): no layer yet, the flush sets the order; black background */
	vou_write(vou, VOU_CBM_BKG2, FIELD_PREP(VOU_CBM_BKG2_Y, 0) |
		  FIELD_PREP(VOU_CBM_BKG2_CB, VOU_CBM_BKG_CHROMA_MID) |
		  FIELD_PREP(VOU_CBM_BKG2_CR, VOU_CBM_BKG_CHROMA_MID));
	vou_write(vou, VOU_CBM_MIX2, 0);

	hi3536d_vou_set_timing(vou, mode);

	spin_lock_irqsave(&vou->lock, flags);
	vou->hd_on = true;
	hi3536d_vou_update_intmsk(vou);
	spin_unlock_irqrestore(&vou->lock, flags);

	vou_update(vou, VOU_DHD1_CTRL, 0, VOU_DHD1_CTRL_INTF_EN);
	vou_update(vou, VOU_DHD1_CTRL, 0, VOU_DHD1_CTRL_REGUP);

	drm_crtc_vblank_on(crtc);
}

static void hi3536d_vou_crtc_atomic_disable(struct drm_crtc *crtc,
					    struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	unsigned long flags;

	/* hd_on is clear when atomic_enable could not power the domain: nothing to undo */
	if (vou->hd_on) {
		/*
		 * Layers off. The layer registers are imported once per frame, so
		 * wait for two frames: the layers are off, nothing is read from
		 * memory any more, when the interface and the clocks go. (The
		 * interface enable itself is an instant register.)
		 */
		hi3536d_vou_planes_hw_disable(vou);
		drm_crtc_wait_one_vblank(crtc);
		drm_crtc_wait_one_vblank(crtc);
	}

	drm_crtc_vblank_off(crtc);

	if (vou->hd_on) {
		spin_lock_irqsave(&vou->lock, flags);
		vou->hd_on = false;
		vou_write(vou, VOU_VOINTMSK, 0);
		spin_unlock_irqrestore(&vou->lock, flags);

		vou_update(vou, VOU_DHD1_CTRL, VOU_DHD1_CTRL_INTF_EN, 0);
		vou_update(vou, VOU_DHD1_CTRL, 0, VOU_DHD1_CTRL_REGUP);
		hi3536d_vou_hd_power_off(vou);
		/* the bus clock and the reset off */
		pm_runtime_put_sync(vou->drm.dev);
	}

	if (crtc->state->event && !crtc->state->active) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}
}

/*
 * The mixer blends the layers in its five priority slots, the first one at the
 * bottom: the layers that are shown go in the slot of their normalized zpos.
 */
static void hi3536d_vou_update_mixer(struct hi3536d_vou *vou, struct drm_crtc *crtc)
{
	struct drm_plane *plane;
	u32 mix = 0;

	drm_atomic_crtc_for_each_plane(plane, crtc) {
		unsigned int slot = plane->state->normalized_zpos;
		u32 code;

		if (!plane->state->visible || slot >= VOU_CBM_MIX2_SLOTS)
			continue;

		if (plane == &vou->g2.base)
			code = VOU_CBM_LAYER_G2;
		else
			code = VOU_CBM_LAYER_G4;
		mix |= code << (VOU_CBM_MIX2_SLOT_BITS * slot);
	}

	vou_write(vou, VOU_CBM_MIX2, mix);
}

static int hi3536d_vou_crtc_atomic_check(struct drm_crtc *crtc,
					 struct drm_atomic_state *state)
{
	struct drm_crtc_state *new_state = drm_atomic_get_new_crtc_state(state, crtc);
	struct hi3536d_vou *vou = to_vou(crtc->dev);

	if (new_state->color_mgmt_changed && vou->has_vga)
		return hi3536d_vou_vga_csc_check(new_state);

	return 0;
}

static void hi3536d_vou_crtc_atomic_flush(struct drm_crtc *crtc,
					  struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	struct drm_pending_vblank_event *event = crtc->state->event;

	if (vou->hd_on && crtc->state->active) {
		hi3536d_vou_update_mixer(vou, crtc);
		/* the matrix of a mode set is programmed by the encoder enable */
		if (crtc->state->color_mgmt_changed && !drm_atomic_crtc_needs_modeset(crtc->state))
			hi3536d_vou_vga_csc_update(vou, crtc->state);
	}

	if (!event)
		return;

	crtc->state->event = NULL;

	spin_lock_irq(&crtc->dev->event_lock);
	/* a pipe that did not come up has no vblank: do not leave the event pending */
	if (vou->hd_on && crtc->state->active && drm_crtc_vblank_get(crtc) == 0)
		drm_crtc_arm_vblank_event(crtc, event);
	else
		drm_crtc_send_vblank_event(crtc, event);
	spin_unlock_irq(&crtc->dev->event_lock);
}

static const struct drm_crtc_helper_funcs hi3536d_vou_crtc_helper_funcs = {
	.mode_valid = hi3536d_vou_crtc_mode_valid,
	.atomic_check = hi3536d_vou_crtc_atomic_check,
	.atomic_enable = hi3536d_vou_crtc_atomic_enable,
	.atomic_disable = hi3536d_vou_crtc_atomic_disable,
	.atomic_flush = hi3536d_vou_crtc_atomic_flush,
	.get_scanout_position = hi3536d_vou_get_scanout_position,
};

static const struct drm_crtc_funcs hi3536d_vou_crtc_funcs = {
	.reset = drm_atomic_helper_crtc_reset,
	.destroy = drm_crtc_cleanup,
	.set_config = drm_atomic_helper_set_config,
	.page_flip = drm_atomic_helper_page_flip,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_crtc_destroy_state,
	.get_vblank_timestamp = drm_crtc_vblank_helper_get_vblank_timestamp,
	.enable_vblank = hi3536d_vou_enable_vblank,
	.disable_vblank = hi3536d_vou_disable_vblank,
};

int hi3536d_vou_crtc_init(struct hi3536d_vou *vou)
{
	int ret;

	ret = drm_crtc_init_with_planes(&vou->drm, &vou->crtc, &vou->g4.base, &vou->g2.base,
					&hi3536d_vou_crtc_funcs, NULL);
	if (ret)
		return ret;

	drm_crtc_helper_add(&vou->crtc, &hi3536d_vou_crtc_helper_funcs);
	/* a color transformation matrix, no look-up tables */
	drm_crtc_enable_color_mgmt(&vou->crtc, 0, true, 0);

	return 0;
}
