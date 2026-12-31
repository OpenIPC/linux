/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon Hi3536D V100 video output unit (VOU) DRM driver: shared
 * definitions.
 */

#ifndef HI3536D_VOU_H
#define HI3536D_VOU_H

#include <linux/io.h>
#include <linux/spinlock.h>

#include <drm/drm_crtc.h>
#include <drm/drm_device.h>
#include <drm/drm_encoder.h>
#include <drm/drm_plane.h>

/* the largest picture of the display channel (data sheet 9.1.3.4: up to 2560x1440) */
#define VOU_MAX_WIDTH		2560
#define VOU_MAX_HEIGHT		1440

/*
 * The pixel clock range of the display channel DHD1 (data sheet 9.1.1, 13.5 to
 * 162 MHz; the upper limit is the one that matters for the VGA and the HDMI
 * output alike). The lower limit of each interface is in its own file.
 */
#define VOU_PIXCLK_MAX_KHZ	162000

/* the size of the cursor image the driver advertises (the layer takes 2x2 to 256x256) */
#define VOU_CURSOR_SIZE		64
#define VOU_CURSOR_MIN_SIZE	2
#define VOU_CURSOR_MAX_SIZE	256

/* the stride of a layer counts 16 byte units, so the stride and the address are 16 byte aligned */
#define VOU_ADDR_ALIGN		16

/* the pixel clock must come out within 0.5 percent of the mode clock */
#define VOU_PIXCLK_TOL_PPM	5000

struct clk;
struct reset_control;

/**
 * struct hi3536d_vou_plane - one layer of the video output unit as a plane
 * @base: the DRM plane
 * @reg: for a graphics layer the offset of its register block
 */
struct hi3536d_vou_plane {
	struct drm_plane base;
	u32 reg;
};

/**
 * struct hi3536d_vou_frame - the lines of one frame of the display channel
 * @vtotal: lines per frame
 * @vfp: lines of the vertical front porch
 * @vbb: lines from the vertical sync to the first active line (sync and back porch)
 * @line_ns: duration of one line in nanoseconds
 *
 * The timing line counter (DHD1_STATE) counts from the vertical sync, so the
 * active lines are @vbb to @vtotal - @vfp - 1.
 */
struct hi3536d_vou_frame {
	unsigned int vtotal, vfp, vbb, line_ns;
};

/**
 * struct hi3536d_vou - the video output unit
 * @drm: the DRM device
 * @base: the register window
 * @bus: bus clock gate (vou_hcken)
 * @core: operating clock gate (vou_cken)
 * @hd0: HD0 clock gate (vou_hd0_cken): the clock of the display channel, the
 *	interfaces and the layers' display side; its rate is the pixel clock
 * @dac: DAC clock gate (hd_dac_cken)
 * @rst: soft reset of the block
 * @dac_gain: DACGC of the three VGA DACs
 * @g4: graphics layer G4, the primary plane
 * @g2: the cursor layer G2
 * @v3: the video layer V3, an overlay plane (the register offset is not used)
 * @crtc: the display channel DHD1
 * @vga_encoder: the encoder of the VGA DACs
 * @has_vga: the VGA output is described in the DT
 * @irq: the VDP interrupt
 * @lock: protects @vblank_on and the interrupt mask register
 * @hd_on: the HD domain is on (HD0 and DAC clocks, pixel clock rate held) and
 *	the CRTC holds a runtime PM reference; written by the CRTC enable and
 *	disable only, the register accesses that need the HD clocks check it
 * @v3_held_fb: the framebuffer the video layer may still read after a switch-off or a
 *	change that could not be confirmed (the import did not complete), kept until the
 *	layer is confirmed off or the block is powered down; only touched with the
 *	plane commit, which is serialized
 * @vblank_on: the vblank interrupt is wanted
 * @colorbar: show the color bar of the channel at the next mode set (debugfs)
 * @frame: the lines of the current mode, written by the CRTC enable
 */
struct hi3536d_vou {
	struct drm_device drm;
	void __iomem *base;

	struct clk *bus;
	struct clk *core;
	struct clk *hd0;
	struct clk *dac;
	struct reset_control *rst;
	u32 dac_gain;

	struct hi3536d_vou_plane g4;
	struct hi3536d_vou_plane g2;
	struct hi3536d_vou_plane v3;
	struct drm_crtc crtc;
	struct drm_encoder vga_encoder;
	bool has_vga;
	int irq;

	spinlock_t lock;	/* protects vblank_on and the interrupt mask register */
	bool hd_on;
	struct drm_framebuffer *v3_held_fb;
	/* the framebuffer a page flip replaced, checked in the commit tail */
	struct drm_framebuffer *v3_flip_fb;
	bool vblank_on;
	bool colorbar;
	struct hi3536d_vou_frame frame;
};

#define to_vou(d)	container_of(d, struct hi3536d_vou, drm)

static inline u32 vou_read(struct hi3536d_vou *vou, u32 reg)
{
	return readl(vou->base + reg);
}

static inline void vou_write(struct hi3536d_vou *vou, u32 reg, u32 val)
{
	writel(val, vou->base + reg);
}

static inline void vou_update(struct hi3536d_vou *vou, u32 reg, u32 mask, u32 val)
{
	vou_write(vou, reg, (vou_read(vou, reg) & ~mask) | val);
}

/* hi3536d_vou_drv.c */
int hi3536d_vou_hd_power_on(struct hi3536d_vou *vou, unsigned long pix_hz);
void hi3536d_vou_hd_power_off(struct hi3536d_vou *vou);
unsigned int hi3536d_vou_pixclk_ppm(struct hi3536d_vou *vou, unsigned long want);
void hi3536d_vou_csc_program(struct hi3536d_vou *vou, u32 reg, const s16 *coef,
			     const s16 *in_dc, const s16 *out_dc, bool enable);

/* hi3536d_vou_crtc.c */
int hi3536d_vou_crtc_init(struct hi3536d_vou *vou);
void hi3536d_vou_in_blanking(struct hi3536d_vou *vou, bool sensitive,
			     void (*write)(struct hi3536d_vou *vou, const void *arg),
			     const void *arg, const char *what);
irqreturn_t hi3536d_vou_irq(int irq, void *data);

/* hi3536d_vou_plane.c */
int hi3536d_vou_planes_init(struct hi3536d_vou *vou);
void hi3536d_vou_planes_hw_init(struct hi3536d_vou *vou);
void hi3536d_vou_planes_hw_disable(struct hi3536d_vou *vou);
dma_addr_t hi3536d_vou_fb_addr(const struct drm_plane_state *state, unsigned int plane);

/* hi3536d_vou_video.c */
int hi3536d_vou_video_init(struct hi3536d_vou *vou);
void hi3536d_vou_video_hw_init(struct hi3536d_vou *vou);
void hi3536d_vou_video_off(struct hi3536d_vou *vou);
void hi3536d_vou_video_release_fb(struct hi3536d_vou *vou);
void hi3536d_vou_video_flip_done(struct hi3536d_vou *vou);

/* hi3536d_vou_vga.c */
int hi3536d_vou_vga_init(struct hi3536d_vou *vou);
int hi3536d_vou_vga_csc_check(const struct drm_crtc_state *state);
void hi3536d_vou_vga_csc_update(struct hi3536d_vou *vou, const struct drm_crtc_state *state);

#endif /* HI3536D_VOU_H */
