// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3536D V100 video output unit: the VGA output (HD DACs).
 *
 * The connector is described by the vga-connector node on port 0 of the VOU
 * and comes from drm_bridge_connector. The chain is encoder -> DAC bridge
 * (this file) -> vga-connector. The vga-connector reads the EDID of the
 * monitor when the DT gives it a ddc-i2c-bus. The DAC bridge supplies what the
 * DT cannot: without a DDC (or when the monitor has no EDID) the connector
 * has no modes, so it offers the standard VESA modes up to the limits of the
 * block and prefers 1024x768.
 */

#include <linux/bitfield.h>
#include <linux/err.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_state_helper.h>
#include <drm/drm_bridge.h>
#include <drm/drm_bridge_connector.h>
#include <drm/drm_color_mgmt.h>
#include <drm/drm_connector.h>
#include <drm/drm_crtc.h>
#include <drm/drm_edid.h>
#include <drm/drm_encoder.h>
#include <drm/drm_modes.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_of.h>
#include <drm/drm_print.h>

#include "hi3536d_vou.h"
#include "hi3536d_vou_regs.h"

/*
 * The pixel clock range of the VGA interface. The data sheet (9.1.3.4)
 * specifies 40 to 162 MHz. The lower limit is 25 MHz here: the vendor timing
 * table has 640x480 at 60 Hz (25.175 MHz) and the VGA output with the PLL
 * locked at 25.175 and 33.75 MHz gives a stable picture on a monitor (checked
 * on silicon), so the 40 MHz of the data sheet is not a limit of the DACs or
 * the sync generator, only the range the manufacturer tested.
 */
#define VOU_VGA_PIXCLK_MIN_KHZ	25000

/*
 * The conversion of the VGA interface from the YCbCr of the mixer to RGB:
 * BT.709, full range (vendor code: BT709_TO_RGB_PC, s5.10 coefficients of the
 * exact BT.709 matrix, neutral contrast, saturation and hue; the vendor
 * default raises the saturation). Row by row (R, G, B), the columns are Y, Cb
 * and Cr. The color transformation matrix of the CRTC (RGB to RGB, applied
 * after this conversion) is multiplied into it, so one matrix does both.
 */
static const s16 hi3536d_vou_vga_csc_coef[9] = {
	1024, 0, 1613,
	1024, -192, -479,
	1024, 1900, 0,
};

static const s16 hi3536d_vou_vga_csc_in_dc[3] = { 0, -128, -128 };
static const s16 hi3536d_vou_vga_csc_out_dc[3] = { 0, 0, 0 };

/* the coefficients are 15 bit signed with 10 fraction bits: -16 up to just below 16 */
#define VOU_CSC_COEF_MAX	(16 * 1024 - 1)
#define VOU_CSC_COEF_MIN	(-16 * 1024)

/*
 * The coefficients of the interface conversion with the color matrix @ctm
 * (S31.32 sign-magnitude numbers, row by row) applied to the RGB result, or
 * the plain conversion for no matrix. A coefficient the hardware cannot
 * represent is refused: there is no clipping after the VGA interface
 * conversion, so a matrix is not scaled down behind the caller's back.
 */
static int hi3536d_vou_vga_csc_coefs(const struct drm_color_ctm *ctm, s16 out[9])
{
	int i, j, k;

	for (i = 0; i < 3; i++) {
		for (j = 0; j < 3; j++) {
			s64 sum = 0;

			for (k = 0; k < 3; k++) {
				s64 m = hi3536d_vou_vga_csc_coef[k * 3 + j];
				s64 c;

				if (ctm) {
					u64 raw = ctm->matrix[i * 3 + k];

					/* 16 or more cannot give a representable coefficient */
					if ((raw & ~BIT_ULL(63)) >> 32 >= 16)
						return -ERANGE;
					c = raw & ~BIT_ULL(63);
					if (raw & BIT_ULL(63))
						c = -c;
				} else {
					c = i == k ? 1LL << 32 : 0;
				}
				sum += c * m;
			}
			/* round to nearest: the sum has 32 more fraction bits */
			sum = (sum + (1LL << 31)) >> 32;
			if (sum < VOU_CSC_COEF_MIN || sum > VOU_CSC_COEF_MAX)
				return -ERANGE;
			out[i * 3 + j] = sum;
		}
	}

	return 0;
}

int hi3536d_vou_vga_csc_check(const struct drm_crtc_state *state)
{
	s16 coef[9];

	if (!state->ctm)
		return 0;
	if (state->ctm->length != sizeof(struct drm_color_ctm))
		return -EINVAL;

	return hi3536d_vou_vga_csc_coefs(state->ctm->data, coef);
}

/*
 * Set the conversion of the interface: off when the color bar is shown (the
 * bar of the channel is RGB, behind the mixer: it must not go through the
 * YCbCr to RGB conversion; the whole IDC register is 0, the DC values act
 * with the enable bit clear), else the BT.709 conversion with the color matrix.
 */
void hi3536d_vou_vga_csc_update(struct hi3536d_vou *vou, const struct drm_crtc_state *state)
{
	s16 coef[9];

	if (vou->colorbar) {
		vou_write(vou, VOU_INTF_VGA + VOU_INTF_CSC + VOU_CSC_IDC, 0);
		return;
	}
	/* checked by the atomic check: the matrix is representable */
	if (hi3536d_vou_vga_csc_coefs(state->ctm ? state->ctm->data : NULL, coef))
		return;
	hi3536d_vou_csc_program(vou, VOU_INTF_VGA + VOU_INTF_CSC, coef,
				hi3536d_vou_vga_csc_in_dc,
				hi3536d_vou_vga_csc_out_dc, true);
}

static const u32 hi3536d_vou_dac_regs[] = {
	VOU_VO_DAC_R_CTRL, VOU_VO_DAC_G_CTRL, VOU_VO_DAC_B_CTRL,
};

/*
 * Route DHD1 to the VGA interface and turn the DACs on, in the order of the
 * vendor code: the mux, the DAC outputs, the conversion, the sync polarity,
 * the gain and the enables. Everything is written here, none of it is taken
 * from the reset or boot loader state. The DHD1 interface enable (the last
 * step of the CRTC enable) came before this.
 */
static void hi3536d_vou_vga_enable(struct hi3536d_vou *vou,
				   const struct drm_crtc_state *crtc_state)
{
	const struct drm_display_mode *mode = &crtc_state->adjusted_mode;
	u32 inv = 0;
	int i;

	vou_update(vou, VOU_VO_MUX, VOU_VO_MUX_VGA_SEL, FIELD_PREP(VOU_VO_MUX_VGA_SEL, 1));
	vou_update(vou, VOU_VO_MUX_DAC,
		   VOU_VO_MUX_DAC2_SEL | VOU_VO_MUX_DAC1_SEL | VOU_VO_MUX_DAC0_SEL,
		   FIELD_PREP(VOU_VO_MUX_DAC2_SEL, VOU_DAC_SEL_VGA_B) |
		   FIELD_PREP(VOU_VO_MUX_DAC1_SEL, VOU_DAC_SEL_VGA_G) |
		   FIELD_PREP(VOU_VO_MUX_DAC0_SEL, VOU_DAC_SEL_VGA_R));

	hi3536d_vou_vga_csc_update(vou, crtc_state);

	/* the sync pulses are active high by default; invert the negative ones */
	if (mode->flags & DRM_MODE_FLAG_NHSYNC)
		inv |= VOU_INTF_SYNC_INV_HS;
	if (mode->flags & DRM_MODE_FLAG_NVSYNC)
		inv |= VOU_INTF_SYNC_INV_VS;
	vou_write(vou, VOU_INTF_VGA + VOU_INTF_SYNC_INV, inv);

	/* the band gap with its chopper, an internal reference, then the DACs at the gain */
	vou_update(vou, VOU_VO_DAC_CTRL,
		   VOU_VO_DAC_CTRL_ENVBG | VOU_VO_DAC_CTRL_PDCHOPPER | VOU_VO_DAC_CTRL_ENEXTREF,
		   VOU_VO_DAC_CTRL_ENVBG);
	for (i = 0; i < ARRAY_SIZE(hi3536d_vou_dac_regs); i++) {
		vou_update(vou, hi3536d_vou_dac_regs[i],
			   VOU_VO_DAC_GC | VOU_VO_DAC_CABLECTR,
			   FIELD_PREP(VOU_VO_DAC_GC, vou->dac_gain));
		vou_update(vou, hi3536d_vou_dac_regs[i], VOU_VO_DAC_EN, VOU_VO_DAC_EN);
	}
}

static void hi3536d_vou_vga_disable(struct hi3536d_vou *vou)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(hi3536d_vou_dac_regs); i++)
		vou_update(vou, hi3536d_vou_dac_regs[i], VOU_VO_DAC_EN, 0);
	vou_update(vou, VOU_VO_DAC_CTRL, VOU_VO_DAC_CTRL_ENVBG, 0);
}

struct hi3536d_vou_dac {
	struct drm_bridge bridge;
};

static int hi3536d_vou_dac_attach(struct drm_bridge *bridge, struct drm_encoder *encoder,
				  enum drm_bridge_attach_flags flags)
{
	if (!(flags & DRM_BRIDGE_ATTACH_NO_CONNECTOR))
		return -EINVAL;

	return 0;
}

/* The DACs have no load or hot-plug sense in use: always connected. */
static enum drm_connector_status
hi3536d_vou_dac_detect(struct drm_bridge *bridge, struct drm_connector *connector)
{
	return connector_status_connected;
}

/* No EDID: offer the standard VESA modes and prefer XGA. */
static int hi3536d_vou_dac_get_modes(struct drm_bridge *bridge, struct drm_connector *connector)
{
	int count = drm_add_modes_noedid(connector, VOU_MAX_WIDTH, VOU_MAX_HEIGHT);

	drm_set_preferred_mode(connector, 1024, 768);

	return count;
}

static enum drm_mode_status
hi3536d_vou_dac_mode_valid(struct drm_bridge *bridge, const struct drm_display_info *info,
			   const struct drm_display_mode *mode)
{
	if (mode->clock < VOU_VGA_PIXCLK_MIN_KHZ)
		return MODE_CLOCK_LOW;

	return MODE_OK;
}

static const struct drm_bridge_funcs hi3536d_vou_dac_bridge_funcs = {
	.atomic_reset = drm_atomic_helper_bridge_reset,
	.atomic_duplicate_state = drm_atomic_helper_bridge_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_bridge_destroy_state,
	.attach = hi3536d_vou_dac_attach,
	.mode_valid = hi3536d_vou_dac_mode_valid,
	.detect = hi3536d_vou_dac_detect,
	.get_modes = hi3536d_vou_dac_get_modes,
};

static void hi3536d_vou_vga_encoder_enable(struct drm_encoder *encoder,
					   struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(encoder->dev);
	struct drm_connector *connector =
		drm_atomic_get_new_connector_for_encoder(state, encoder);
	struct drm_connector_state *conn_state =
		drm_atomic_get_new_connector_state(state, connector);
	struct drm_crtc_state *crtc_state =
		drm_atomic_get_new_crtc_state(state, conn_state->crtc);

	/* the CRTC could not power the HD domain: no register may be touched */
	if (!vou->hd_on)
		return;

	hi3536d_vou_vga_enable(vou, crtc_state);
}

static void hi3536d_vou_vga_encoder_disable(struct drm_encoder *encoder,
					    struct drm_atomic_state *state)
{
	struct hi3536d_vou *vou = to_vou(encoder->dev);

	if (vou->hd_on)
		hi3536d_vou_vga_disable(vou);
}

static const struct drm_encoder_helper_funcs hi3536d_vou_vga_encoder_helper_funcs = {
	.atomic_enable = hi3536d_vou_vga_encoder_enable,
	.atomic_disable = hi3536d_vou_vga_encoder_disable,
};

static const struct drm_encoder_funcs hi3536d_vou_encoder_funcs = {
	.destroy = drm_encoder_cleanup,
};

int hi3536d_vou_vga_init(struct hi3536d_vou *vou)
{
	struct device *dev = vou->drm.dev;
	struct drm_connector *connector;
	struct hi3536d_vou_dac *dac;
	struct drm_bridge *next;
	int ret;

	/* port 0 is the vga-connector; no vga-connector, no VGA output */
	next = devm_drm_of_get_bridge(dev, dev->of_node, 0, 0);
	if (IS_ERR(next)) {
		if (PTR_ERR(next) == -ENODEV)
			return 0;
		return dev_err_probe(dev, PTR_ERR(next), "VGA connector\n");
	}

	dac = devm_drm_bridge_alloc(dev, struct hi3536d_vou_dac, bridge,
				    &hi3536d_vou_dac_bridge_funcs);
	if (IS_ERR(dac))
		return PTR_ERR(dac);
	dac->bridge.type = DRM_MODE_CONNECTOR_VGA;
	dac->bridge.ops = DRM_BRIDGE_OP_DETECT | DRM_BRIDGE_OP_MODES;

	ret = devm_drm_bridge_add(dev, &dac->bridge);
	if (ret)
		return ret;

	vou->vga_encoder.possible_crtcs = drm_crtc_mask(&vou->crtc);
	ret = drm_encoder_init(&vou->drm, &vou->vga_encoder, &hi3536d_vou_encoder_funcs,
			       DRM_MODE_ENCODER_DAC, NULL);
	if (ret)
		return ret;
	drm_encoder_helper_add(&vou->vga_encoder, &hi3536d_vou_vga_encoder_helper_funcs);

	ret = drm_bridge_attach(&vou->vga_encoder, &dac->bridge, NULL,
				DRM_BRIDGE_ATTACH_NO_CONNECTOR);
	if (ret)
		return ret;
	ret = drm_bridge_attach(&vou->vga_encoder, next, &dac->bridge,
				DRM_BRIDGE_ATTACH_NO_CONNECTOR);
	if (ret)
		return ret;

	connector = drm_bridge_connector_init(&vou->drm, &vou->vga_encoder);
	if (IS_ERR(connector))
		return PTR_ERR(connector);

	ret = drm_connector_attach_encoder(connector, &vou->vga_encoder);
	if (ret)
		return ret;

	vou->has_vga = true;

	return 0;
}
