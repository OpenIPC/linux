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
#include <linux/delay.h>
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

/* the timing line counter, the HD clocks must be on */
static unsigned int hi3536d_vou_line(struct hi3536d_vou *vou)
{
	return FIELD_GET(VOU_DHD1_STATE_VCNT, vou_read(vou, VOU_DHD1_STATE));
}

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
	unsigned int line;

	/* the registers are only readable while the HD domain is clocked */
	if (!READ_ONCE(vou->hd_on))
		return false;

	if (stime)
		*stime = ktime_get();
	line = hi3536d_vou_line(vou);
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

/*
 * The registers that take effect at once (the data sheet calls them instant
 * registers: the mixer priorities, the color matrices) change the picture in
 * the middle of the frame when they are written while it is scanned out. A
 * layer that is added to the mixer in the middle of a frame makes the channel
 * underflow (probably the layer has no data for the lines it is asked for
 * until its next frame starts); a color matrix changes the colors from the
 * line it is written at. These registers are written in the vertical
 * blanking, between the last active line and a few lines before the layers are
 * imported (vbb - 5, see VOU_VTTHD_PIPE_LINES). Silicon, vbb 35: a layer
 * added to the mixer at line 25 or before, or at a line after the last active
 * one, does not underflow, one added at line 30 or after, up to the last
 * active line, does.
 *
 * The write is made with the interrupts off, between two reads of the line
 * counter, and only if the counter is in the window with some lines to spare;
 * otherwise the code waits for the next window. The window is the lines of
 * the front porch and the lines from the vertical sync to VOU_BLANK_TAIL_LINES
 * before the first active one: 0.3 to 1 ms in the modes of this driver.
 */
#define VOU_BLANK_TAIL_LINES	10
/* the lines the write needs: the interrupts are off and the work is a few bus accesses */
#define VOU_BLANK_GUARD_LINES	4
/* the windows tried before the write is made anyway */
#define VOU_BLANK_TRIES		4
/* the last part of a wait is a busy wait: a sleep may overshoot the window */
#define VOU_BLANK_BUSY_US	300

/* the position of @line in the window: 0 is the first line after the last active one */
static unsigned int hi3536d_vou_blank_pos(const struct hi3536d_vou_frame *f, unsigned int line)
{
	return (line + f->vfp) % f->vtotal;
}

/* the lines of the window: the front porch and the lines up to vbb - tail */
static unsigned int hi3536d_vou_blank_len(const struct hi3536d_vou_frame *f, unsigned int tail)
{
	return f->vfp + (f->vbb >= tail ? f->vbb - tail + 1 : 0);
}

/*
 * The lines until the window starts, 0 if the counter is in the window with
 * @guard lines left.
 */
static unsigned int hi3536d_vou_blank_lines_to(const struct hi3536d_vou_frame *f,
					       unsigned int len, unsigned int guard,
					       unsigned int line)
{
	unsigned int pos = hi3536d_vou_blank_pos(f, line);

	return pos + guard < len ? 0 : f->vtotal - pos;
}

/* wait until the counter is near or in the window: a sleep, then a busy wait */
static void hi3536d_vou_blank_wait(struct hi3536d_vou *vou, unsigned int len, unsigned int guard)
{
	const struct hi3536d_vou_frame *f = &vou->frame;
	unsigned int lines, us, pass;

	for (pass = 0; pass < 3; pass++) {
		lines = hi3536d_vou_blank_lines_to(f, len, guard, hi3536d_vou_line(vou));
		if (!lines)
			return;

		us = DIV_ROUND_UP(lines * f->line_ns, 1000);
		if (us > VOU_BLANK_BUSY_US)
			usleep_range(us - VOU_BLANK_BUSY_US, us - VOU_BLANK_BUSY_US / 2);
		else
			udelay(us);
	}
}

/*
 * Run @write, which writes instant registers, in the vertical blanking if
 * @sensitive (the change shows in the picture), else at once. A write that
 * finds the counter outside of the window (a long interrupt, a preemption
 * during the wait) is not made, the next window is awaited; after
 * VOU_BLANK_TRIES windows it is made anyway, so that the state of the
 * hardware cannot lag behind for good.
 */
void hi3536d_vou_in_blanking(struct hi3536d_vou *vou, bool sensitive,
			     void (*write)(struct hi3536d_vou *vou, const void *arg),
			     const void *arg, const char *what)
{
	const struct hi3536d_vou_frame *f = &vou->frame;
	unsigned int len, guard, try, line0 = 0, line1;
	unsigned long flags;

	/* nothing is scanned out while the channel is off */
	if (!sensitive || !vou->hd_on || !f->vtotal) {
		write(vou, arg);
		return;
	}

	len = hi3536d_vou_blank_len(f, VOU_BLANK_TAIL_LINES);
	guard = len > 2 * VOU_BLANK_GUARD_LINES ? VOU_BLANK_GUARD_LINES : 0;

	for (try = 0; try < VOU_BLANK_TRIES; try++) {
		hi3536d_vou_blank_wait(vou, len, guard);

		local_irq_save(flags);
		line0 = hi3536d_vou_line(vou);
		if (hi3536d_vou_blank_lines_to(f, len, guard, line0)) {
			local_irq_restore(flags);
			dev_warn_ratelimited(vou->drm.dev,
					     "%s: line %u is not in the blanking window of %u lines, waiting for the next one\n",
					     what, line0, len);
			continue;
		}
		write(vou, arg);
		line1 = hi3536d_vou_line(vou);
		local_irq_restore(flags);

		if (hi3536d_vou_blank_pos(f, line1) >= len)
			drm_err_ratelimited(&vou->drm,
					    "%s: written at line %u, after the end of the blanking window\n",
					    what, line1);
		return;
	}

	drm_err_ratelimited(&vou->drm,
			    "%s: no blanking window found in %u tries (line %u), written anyway\n",
			    what, try, line0);
	write(vou, arg);
}

/* the layer in slot @i of a CBM_MIX2 value, 0 for none */
static u32 hi3536d_vou_mixer_slot(u32 mix, unsigned int i)
{
	return (mix >> (VOU_CBM_MIX2_SLOT_BITS * i)) & GENMASK(VOU_CBM_MIX2_SLOT_BITS - 1, 0);
}

static void hi3536d_vou_mixer_set(struct hi3536d_vou *vou, const void *arg)
{
	vou_write(vou, VOU_CBM_MIX2, *(const u32 *)arg);
}

/*
 * Whether @mix adds a layer to @old or puts the layers of @old in another
 * order. Taking a layer out is no such change: the layers that stay keep
 * their order, and a layer that leaves has stopped fetching (its off update was
 * imported). Silicon: taking an idle layer out at line 40, and writing the
 * value that is there, did not disturb the picture.
 */
static bool hi3536d_vou_mixer_adds(u32 old, u32 mix)
{
	unsigned int i, j = 0;

	for (i = 0; i < VOU_CBM_MIX2_SLOTS; i++) {
		u32 code = hi3536d_vou_mixer_slot(mix, i);

		if (!code)
			continue;
		/* the layers of @mix must appear in @old in the same order */
		while (j < VOU_CBM_MIX2_SLOTS && hi3536d_vou_mixer_slot(old, j) != code)
			j++;
		if (j++ == VOU_CBM_MIX2_SLOTS)
			return true;
	}

	return false;
}

/* The only place that writes the mixer priorities, see hi3536d_vou_in_blanking(). */
static void hi3536d_vou_mixer_write(struct hi3536d_vou *vou, u32 mix)
{
	u32 old = vou_read(vou, VOU_CBM_MIX2);

	if (old != mix)
		hi3536d_vou_in_blanking(vou, hi3536d_vou_mixer_adds(old, mix),
					hi3536d_vou_mixer_set, &mix, "mixer");
}

/* The lines of the mode, for the writes of the instant registers. */
static void hi3536d_vou_set_frame(struct hi3536d_vou *vou, const struct drm_display_mode *m)
{
	struct hi3536d_vou_frame *f = &vou->frame;

	f->vtotal = m->vtotal;
	f->vfp = m->vsync_start - m->vdisplay;
	f->vbb = m->vtotal - m->vdisplay - f->vfp;
	f->line_ns = DIV_ROUND_CLOSEST_ULL((u64)m->htotal * 1000000, m->clock);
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
	hi3536d_vou_mixer_write(vou, 0);

	hi3536d_vou_set_timing(vou, mode);
	hi3536d_vou_set_frame(vou, mode);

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
		/* the block is down: the layer reads nothing any more */
		hi3536d_vou_video_release_fb(vou);
	}

	if (crtc->state->event && !crtc->state->active) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}
}

/* the code of a layer in the priority slots of the mixer */
static u32 hi3536d_vou_mixer_code(struct hi3536d_vou *vou, struct drm_plane *plane)
{
	if (plane == &vou->g2.base)
		return VOU_CBM_LAYER_G2;
	if (plane == &vou->v3.base)
		return VOU_CBM_LAYER_V3;

	return VOU_CBM_LAYER_G4;
}

/*
 * Whether the new state of a plane shows it on the CRTC. The visible flag alone
 * does not tell: the core does not update it when a plane is taken off the CRTC
 * (the new state keeps the flag of the old one), and the plane checks do not
 * either.
 */
static bool hi3536d_vou_plane_shown(struct drm_plane *plane, struct drm_crtc *crtc)
{
	return plane->state->crtc == crtc && plane->state->visible;
}

/* leaves room above a shown layer for the layers leaving from above it */
#define VOU_MIXER_KEY(zpos)	(((zpos) + 1) * 16)

/* the sort key of a layer that was shown by the old state and leaves */
static unsigned int hi3536d_vou_leaving_key(struct drm_crtc *crtc,
					    struct drm_atomic_state *state,
					    const struct drm_plane_state *leaving)
{
	unsigned int key = 0, below = 0;
	struct drm_plane *plane;

	drm_atomic_crtc_for_each_plane(plane, crtc) {
		const struct drm_plane_state *old_state;

		if (!hi3536d_vou_plane_shown(plane, crtc))
			continue;

		/* a plane that is not part of the commit has not changed */
		old_state = drm_atomic_get_old_plane_state(state, plane);
		if (!old_state)
			old_state = plane->state;
		else if (!old_state->visible)
			continue;

		if (old_state->normalized_zpos < leaving->normalized_zpos &&
		    old_state->normalized_zpos >= below) {
			below = old_state->normalized_zpos;
			key = VOU_MIXER_KEY(plane->state->normalized_zpos);
		}
	}

	/* above that layer, the leaving ones among themselves in their old order */
	return key + 1 + leaving->normalized_zpos;
}

/*
 * The mixer blends the layers in its five priority slots, the first one at the
 * bottom: the layers that are shown take the slots in the order of their
 * normalized zpos. With @leaving a layer that is shown by the old state and
 * not by the new one is kept at its place: a layer that is switched
 * off must stay in the mixer until the update that switches it off has been
 * imported, the hardware imports the registers of a layer only while the
 * layer is in the mixer.
 */
static void hi3536d_vou_update_mixer(struct hi3536d_vou *vou, struct drm_crtc *crtc,
				     struct drm_atomic_state *state, bool leaving)
{
	struct drm_crtc_state *old_crtc_state = drm_atomic_get_old_crtc_state(state, crtc);
	struct {
		u32 code;
		unsigned int key;
	} layer[VOU_CBM_MIX2_SLOTS], tmp;
	unsigned int n = 0, i, j;
	struct drm_plane *plane;
	u32 mix = 0;

	/*
	 * The layers shown by the new state take their new order. With
	 * @leaving, a layer on its way out goes directly above the staying
	 * layer that was below it: old and new normalized zpos do not compare.
	 */
	drm_atomic_crtc_for_each_plane(plane, crtc) {
		if (!hi3536d_vou_plane_shown(plane, crtc) || n == ARRAY_SIZE(layer))
			continue;

		layer[n].code = hi3536d_vou_mixer_code(vou, plane);
		layer[n++].key = VOU_MIXER_KEY(plane->state->normalized_zpos);
	}

	if (leaving && old_crtc_state) {
		drm_for_each_plane_mask(plane, crtc->dev, old_crtc_state->plane_mask) {
			struct drm_plane_state *old_state =
				drm_atomic_get_old_plane_state(state, plane);

			if (!old_state || !old_state->visible ||
			    hi3536d_vou_plane_shown(plane, crtc) || n == ARRAY_SIZE(layer))
				continue;

			layer[n].code = hi3536d_vou_mixer_code(vou, plane);
			layer[n++].key = hi3536d_vou_leaving_key(crtc, state, old_state);
		}
	}

	for (i = 1; i < n; i++) {
		for (j = i; j > 0 && layer[j - 1].key > layer[j].key; j--) {
			tmp = layer[j];
			layer[j] = layer[j - 1];
			layer[j - 1] = tmp;
		}
	}
	for (i = 0; i < n; i++)
		mix |= layer[i].code << (VOU_CBM_MIX2_SLOT_BITS * i);

	hi3536d_vou_mixer_write(vou, mix);
}

static void hi3536d_vou_matrix_write(struct hi3536d_vou *vou, const void *arg)
{
	hi3536d_vou_vga_csc_update(vou, arg);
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

/*
 * The layers are bound to the mixer before the planes are programmed and a
 * layer that is switched off is unbound after that (atomic_flush): a layer
 * that is switched on must already be part of the picture the channel
 * composes when its first registers are imported, and a layer that is
 * switched off must still be part of it when its last registers are.
 */
static void hi3536d_vou_crtc_atomic_begin(struct drm_crtc *crtc,
					  struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);

	if (vou->hd_on && crtc->state->active)
		hi3536d_vou_update_mixer(vou, crtc, state, true);
}

static void hi3536d_vou_crtc_atomic_flush(struct drm_crtc *crtc,
					  struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(crtc->dev);
	struct drm_pending_vblank_event *event = crtc->state->event;

	if (vou->hd_on && crtc->state->active) {
		hi3536d_vou_update_mixer(vou, crtc, state, false);
		/* the matrix of a mode set is programmed by the encoder enable */
		if (crtc->state->color_mgmt_changed && !drm_atomic_crtc_needs_modeset(crtc->state))
			hi3536d_vou_in_blanking(vou, true, hi3536d_vou_matrix_write, crtc->state,
						"color matrix");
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
	.atomic_begin = hi3536d_vou_crtc_atomic_begin,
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

	/* the primary and cursor planes were attached above, attach the overlay */
	vou->v3.base.possible_crtcs = drm_crtc_mask(&vou->crtc);

	drm_crtc_helper_add(&vou->crtc, &hi3536d_vou_crtc_helper_funcs);
	/* a color transformation matrix, no look-up tables */
	drm_crtc_enable_color_mgmt(&vou->crtc, 0, true, 0);

	return 0;
}
