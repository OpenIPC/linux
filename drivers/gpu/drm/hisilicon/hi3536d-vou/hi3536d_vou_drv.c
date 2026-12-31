// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon Hi3536D V100 video output unit (VOU) DRM driver.
 *
 * Graphics layer G4 is scanned out through the HD channel DHD1 to the VGA
 * DACs. The register sequence follows the vendor boot loader code of the SDK
 * (vou_drv.c, vou_hal.c) and the data sheet; hi3536d_vou_crtc.c has the order.
 * Nothing is taken from what the boot loader left: the clocks, the reset, the
 * pixel clock source, the DACs and the layer are all set here. The pin
 * function of VGA_HS and VGA_VS comes from the pin control state of the node.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/math64.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/pm_runtime.h>
#include <linux/reset.h>

#include <drm/clients/drm_client_setup.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_dumb_buffers.h>
#include <drm/drm_fbdev_dma.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_modeset_helper.h>
#include <drm/drm_print.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_vblank.h>

#include "hi3536d_vou.h"
#include "hi3536d_vou_regs.h"

/* the default of the DACGC field of the three DACs (vendor code: 0xa) */
#define VOU_DAC_GAIN_DEFAULT	0xa

/*
 * Settling times in microseconds. The data sheet gives no figures; these are
 * conservative values that were run on silicon (the vendor code waits for
 * the end of the reset by a fixed delay as well).
 */
#define VOU_CLK_SETTLE_US	100
#define VOU_RESET_PULSE_US	10
#define VOU_RESET_SETTLE_US	1000
#define VOU_QUIESCE_MS		80

/*
 * The color space conversion blocks of the interfaces: input DC, output DC,
 * the DC of the third component and five coefficient registers. The DC values
 * are 11 bit two's complement (the 8 bit value times 4), the coefficients
 * s5.10 in 15 bits. The DC fields count the components the other way round
 * from the coefficients (vendor code): the field of component 0 holds the
 * third (Cr, B) component, the field of component 2 the first (Y, R).
 */
static u32 hi3536d_vou_csc_dc(s16 dc)
{
	return (u32)(dc * 4) & GENMASK(10, 0);
}

static u32 hi3536d_vou_csc_cf(s16 cf)
{
	return (u32)cf & GENMASK(14, 0);
}

/*
 * Program one conversion block from the nine coefficients (row by row) and the
 * three input and output DC values (8 bit, in the order of the coefficients).
 */
void hi3536d_vou_csc_program(struct hi3536d_vou *vou, u32 reg, const s16 *coef,
			     const s16 *in_dc, const s16 *out_dc, bool enable)
{
	vou_write(vou, reg + VOU_CSC_IDC,
		  (enable ? VOU_CSC_IDC_EN : 0) |
		  FIELD_PREP(VOU_CSC_IDC_DC1, hi3536d_vou_csc_dc(in_dc[1])) |
		  FIELD_PREP(VOU_CSC_IDC_DC0, hi3536d_vou_csc_dc(in_dc[2])));
	/* the output is a 10 bit unsigned number */
	vou_write(vou, reg + VOU_CSC_ODC,
		  FIELD_PREP(VOU_CSC_ODC_DC1, hi3536d_vou_csc_dc(out_dc[1])) |
		  FIELD_PREP(VOU_CSC_ODC_DC0, hi3536d_vou_csc_dc(out_dc[2])));
	vou_write(vou, reg + VOU_CSC_IODC,
		  FIELD_PREP(VOU_CSC_IODC_ODC2, hi3536d_vou_csc_dc(out_dc[0])) |
		  FIELD_PREP(VOU_CSC_IODC_IDC2, hi3536d_vou_csc_dc(in_dc[0])));
	vou_write(vou, reg + VOU_CSC_P0,
		  FIELD_PREP(VOU_CSC_HI, hi3536d_vou_csc_cf(coef[1])) |
		  FIELD_PREP(VOU_CSC_LO, hi3536d_vou_csc_cf(coef[0])));
	vou_write(vou, reg + VOU_CSC_P1,
		  FIELD_PREP(VOU_CSC_HI, hi3536d_vou_csc_cf(coef[3])) |
		  FIELD_PREP(VOU_CSC_LO, hi3536d_vou_csc_cf(coef[2])));
	vou_write(vou, reg + VOU_CSC_P2,
		  FIELD_PREP(VOU_CSC_HI, hi3536d_vou_csc_cf(coef[5])) |
		  FIELD_PREP(VOU_CSC_LO, hi3536d_vou_csc_cf(coef[4])));
	vou_write(vou, reg + VOU_CSC_P3,
		  FIELD_PREP(VOU_CSC_HI, hi3536d_vou_csc_cf(coef[7])) |
		  FIELD_PREP(VOU_CSC_LO, hi3536d_vou_csc_cf(coef[6])));
	vou_write(vou, reg + VOU_CSC_P4,
		  FIELD_PREP(VOU_CSC_LO, hi3536d_vou_csc_cf(coef[8])));
}

/* the error in ppm of @got against @want, UINT_MAX if there is no rate */
static unsigned int hi3536d_vou_rate_ppm(unsigned long want, long got)
{
	if (got <= 0 || !want)
		return UINT_MAX;

	return min_t(u64, UINT_MAX, div64_ul(abs_diff((unsigned long)got, want) *
					     1000000ULL, want));
}

/* the error in ppm of the pixel clock the clock tree gives for @want */
unsigned int hi3536d_vou_pixclk_ppm(struct hi3536d_vou *vou, unsigned long want)
{
	return hi3536d_vou_rate_ppm(want, clk_round_rate(vou->hd0, want));
}

/*
 * The HD domain (DHD1, the interfaces and the DACs) is clocked by the HD0
 * clock, the DACs by their own gate. The HD0 divider passes the rate request
 * on to the VPLL0 divider and the VPLL0 (the clock driver models the chain),
 * so one clk_set_rate() sets the pixel clock; it is set before the gates are
 * opened and held (exclusive) until the domain is off again, so that nothing
 * else moves the VPLL0 under a running picture.
 */
int hi3536d_vou_hd_power_on(struct hi3536d_vou *vou, unsigned long pix_hz)
{
	struct device *dev = vou->drm.dev;
	int ret;

	ret = clk_set_rate(vou->hd0, pix_hz);
	if (ret) {
		dev_err(dev, "cannot set the pixel clock to %lu Hz: %d\n", pix_hz, ret);
		return ret;
	}
	/* the clock tree rounds: refuse a rate that is not what the mode needs */
	if (hi3536d_vou_rate_ppm(pix_hz, clk_get_rate(vou->hd0)) > VOU_PIXCLK_TOL_PPM) {
		dev_err(dev, "the pixel clock runs at %lu Hz, not the %lu Hz asked for\n",
			clk_get_rate(vou->hd0), pix_hz);
		return -EINVAL;
	}

	ret = clk_rate_exclusive_get(vou->hd0);
	if (ret)
		return ret;

	ret = clk_prepare_enable(vou->hd0);
	if (ret)
		goto err_rate;
	ret = clk_prepare_enable(vou->dac);
	if (ret)
		goto err_hd0;
	/* let the clocks settle before the first access to the HD registers */
	usleep_range(VOU_CLK_SETTLE_US, 2 * VOU_CLK_SETTLE_US);

	return 0;

err_hd0:
	clk_disable_unprepare(vou->hd0);
err_rate:
	clk_rate_exclusive_put(vou->hd0);
	return ret;
}

void hi3536d_vou_hd_power_off(struct hi3536d_vou *vou)
{
	clk_disable_unprepare(vou->dac);
	clk_disable_unprepare(vou->hd0);
	clk_rate_exclusive_put(vou->hd0);
}

/*
 * Runtime PM covers the bus and operating clocks and the soft reset of the
 * block, which sets every register back to its default (all layers and the
 * interface off): the state after a resume does not depend on the boot loader.
 * The interrupt is only enabled while the block is resumed, so the handler
 * never reads a register of a block that is clocked off.
 */
static int hi3536d_vou_runtime_suspend(struct device *dev)
{
	struct hi3536d_vou *vou = dev_get_drvdata(dev);

	disable_irq(vou->irq);
	reset_control_assert(vou->rst);
	clk_disable_unprepare(vou->core);
	clk_disable_unprepare(vou->bus);

	return 0;
}

/*
 * The global registers and the idle state of the layer, written after every
 * reset of the block (the reset sets all registers back to their defaults).
 */
static void hi3536d_vou_regs_init(struct hi3536d_vou *vou)
{
	/* vendor code: clock gating on, all AXI masters on master 0 */
	vou_write(vou, VOU_VOCTRL, VOU_VOCTRL_CK_GT_EN);
	vou_write(vou, VOU_VOAXISEL, 0);
	/* outstanding requests of the master: multiple IDs, VOU_AXI_OSTD each (vendor code) */
	vou_update(vou, VOU_VOAXICTRL, VOU_VOAXICTRL_M0_MASK,
		   VOU_VOAXICTRL_M0_ID_SEL |
		   FIELD_PREP(VOU_VOAXICTRL_M0_WR_OSTD, VOU_AXI_OSTD) |
		   FIELD_PREP(VOU_VOAXICTRL_M0_RID1_OSTD, VOU_AXI_OSTD) |
		   FIELD_PREP(VOU_VOAXICTRL_M0_RID0_OSTD, VOU_AXI_OSTD));
	vou_write(vou, VOU_VOINTMSK, 0);
	vou_write(vou, VOU_VOMSKINTSTA, VOU_INT_ALL);
	hi3536d_vou_planes_hw_init(vou);
}

/*
 * The data sheet asks for the layers to be off, and the reset to come after
 * the next frame interrupt, before the block is soft reset (9.1.3.2): the
 * reset must not hit an AXI master that is reading. Whatever a boot loader
 * left running is stopped here, once at probe: the layers are switched off
 * (their registers need the bus and operating clocks only) and two frames,
 * at least 25 Hz, are waited for so that the off has been imported. The
 * runtime resume that follows resets the block.
 */
static int hi3536d_vou_quiesce(struct hi3536d_vou *vou)
{
	int ret;

	ret = clk_prepare_enable(vou->bus);
	if (ret)
		return ret;
	ret = clk_prepare_enable(vou->core);
	if (ret) {
		clk_disable_unprepare(vou->bus);
		return ret;
	}
	usleep_range(VOU_CLK_SETTLE_US, 2 * VOU_CLK_SETTLE_US);

	hi3536d_vou_planes_hw_disable(vou);
	msleep(VOU_QUIESCE_MS);

	clk_disable_unprepare(vou->core);
	clk_disable_unprepare(vou->bus);

	return 0;
}

static int hi3536d_vou_runtime_resume(struct device *dev)
{
	struct hi3536d_vou *vou = dev_get_drvdata(dev);
	int ret;

	ret = clk_prepare_enable(vou->bus);
	if (ret)
		return ret;
	ret = clk_prepare_enable(vou->core);
	if (ret)
		goto err_bus;
	usleep_range(VOU_CLK_SETTLE_US, 2 * VOU_CLK_SETTLE_US);

	/* a reset with the clocks running, whatever state the block was left in */
	ret = reset_control_assert(vou->rst);
	if (ret)
		goto err_core;
	usleep_range(VOU_RESET_PULSE_US, 2 * VOU_RESET_PULSE_US);
	ret = reset_control_deassert(vou->rst);
	if (ret)
		goto err_core;
	usleep_range(VOU_RESET_SETTLE_US, 2 * VOU_RESET_SETTLE_US);

	if (!clk_get_rate(vou->core))
		dev_warn_once(dev, "the operating clock rate is not known (the 202.5 MHz clock reads 0 Hz)\n");

	hi3536d_vou_regs_init(vou);
	enable_irq(vou->irq);

	return 0;

err_core:
	clk_disable_unprepare(vou->core);
err_bus:
	clk_disable_unprepare(vou->bus);
	return ret;
}

/*
 * The stride of a layer counts 16 byte units and the address is 16 byte
 * aligned: refuse a frame buffer that cannot be scanned out at all when it is
 * created, not at the first commit.
 */
static struct drm_framebuffer *
hi3536d_vou_fb_create(struct drm_device *drm, struct drm_file *file,
		      const struct drm_format_info *info,
		      const struct drm_mode_fb_cmd2 *cmd)
{
	unsigned int i;

	for (i = 0; i < info->num_planes; i++) {
		if ((cmd->pitches[i] | cmd->offsets[i]) & (VOU_ADDR_ALIGN - 1)) {
			drm_dbg_kms(drm, "plane %u: pitch %u or offset %u is not 16 byte aligned\n",
				    i, cmd->pitches[i], cmd->offsets[i]);
			return ERR_PTR(-EINVAL);
		}
	}

	return drm_gem_fb_create(drm, file, info, cmd);
}

static const struct drm_mode_config_funcs hi3536d_vou_mode_config_funcs = {
	.fb_create = hi3536d_vou_fb_create,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

/*
 * The HD domain is gated while the CRTC is off: update the planes only after
 * the CRTC (and with it the clocks) has been enabled, as
 * drm_atomic_helper_commit_tail_rpm() does. On top of that, the page flip of
 * the video layer is checked after the vblank and before the next commit may
 * program anything.
 */
static void hi3536d_vou_commit_tail(struct drm_atomic_state *state)
{
	struct drm_device *dev = state->dev;

	drm_atomic_helper_commit_modeset_disables(dev, state);
	drm_atomic_helper_commit_modeset_enables(dev, state);
	drm_atomic_helper_commit_planes(dev, state, DRM_PLANE_COMMIT_ACTIVE_ONLY);
	drm_atomic_helper_fake_vblank(state);
	drm_atomic_helper_wait_for_vblanks(dev, state);
	hi3536d_vou_video_flip_done(to_vou(dev));
	drm_atomic_helper_commit_hw_done(state);
	drm_atomic_helper_cleanup_planes(dev, state);
}

static const struct drm_mode_config_helper_funcs hi3536d_vou_mode_config_helpers = {
	.atomic_commit_tail = hi3536d_vou_commit_tail,
};

DEFINE_DRM_GEM_DMA_FOPS(hi3536d_vou_fops);

/* the pitch of a layer is a multiple of 16 bytes: align the pitch of dumb buffers */
static int hi3536d_vou_dumb_create(struct drm_file *file_priv, struct drm_device *drm,
				   struct drm_mode_create_dumb *args)
{
	int ret;

	ret = drm_mode_size_dumb(drm, args, VOU_ADDR_ALIGN, 0);
	if (ret)
		return ret;

	return drm_gem_dma_dumb_create_internal(file_priv, drm, args);
}

static void hi3536d_vou_debugfs_init(struct drm_minor *minor)
{
	struct hi3536d_vou *vou = to_vou(minor->dev);

	/*
	 * Test aid: the color bar of the display channel (RGB, behind the
	 * mixer) instead of the picture, applied at the next mode set. It shows
	 * the DAC and cable path with no frame buffer involved.
	 */
	debugfs_create_bool("colorbar", 0644, minor->debugfs_root, &vou->colorbar);
}

static const struct drm_driver hi3536d_vou_driver = {
	.driver_features = DRIVER_GEM | DRIVER_MODESET | DRIVER_ATOMIC,
	.fops = &hi3536d_vou_fops,
	.name = "hi3536d-vou",
	.desc = "HiSilicon Hi3536D VOU",
	.major = 1,
	.minor = 0,
	.debugfs_init = hi3536d_vou_debugfs_init,
	DRM_GEM_DMA_DRIVER_OPS_WITH_DUMB_CREATE(hi3536d_vou_dumb_create),
	DRM_FBDEV_DMA_DRIVER_OPS,
};

static int hi3536d_vou_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct hi3536d_vou *vou;
	struct drm_device *drm;
	int ret;

	vou = devm_drm_dev_alloc(dev, &hi3536d_vou_driver, struct hi3536d_vou, drm);
	if (IS_ERR(vou))
		return PTR_ERR(vou);
	drm = &vou->drm;
	spin_lock_init(&vou->lock);
	platform_set_drvdata(pdev, vou);

	vou->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(vou->base))
		return PTR_ERR(vou->base);

	vou->bus = devm_clk_get(dev, "bus");
	if (IS_ERR(vou->bus))
		return dev_err_probe(dev, PTR_ERR(vou->bus), "bus clock\n");
	vou->core = devm_clk_get(dev, "core");
	if (IS_ERR(vou->core))
		return dev_err_probe(dev, PTR_ERR(vou->core), "core clock\n");
	vou->hd0 = devm_clk_get(dev, "hd0");
	if (IS_ERR(vou->hd0))
		return dev_err_probe(dev, PTR_ERR(vou->hd0), "hd0 clock\n");
	vou->dac = devm_clk_get(dev, "dac");
	if (IS_ERR(vou->dac))
		return dev_err_probe(dev, PTR_ERR(vou->dac), "dac clock\n");

	vou->rst = devm_reset_control_get_exclusive(dev, NULL);
	if (IS_ERR(vou->rst))
		return dev_err_probe(dev, PTR_ERR(vou->rst), "reset\n");

	vou->dac_gain = VOU_DAC_GAIN_DEFAULT;
	ret = of_property_read_u32(dev->of_node, "hisilicon,vga-dac-gain", &vou->dac_gain);
	if (ret && ret != -EINVAL)
		return dev_err_probe(dev, ret, "hisilicon,vga-dac-gain\n");
	if (vou->dac_gain > VOU_VO_DAC_GC_MAX)
		return dev_err_probe(dev, -EINVAL, "hisilicon,vga-dac-gain %u is above %u\n",
				     vou->dac_gain, VOU_VO_DAC_GC_MAX);

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;

	vou->irq = platform_get_irq(pdev, 0);
	if (vou->irq < 0)
		return vou->irq;
	/* off until the block is resumed: the handler reads registers */
	ret = devm_request_irq(dev, vou->irq, hi3536d_vou_irq, IRQF_NO_AUTOEN,
			       dev_name(dev), vou);
	if (ret)
		return dev_err_probe(dev, ret, "interrupt\n");

	ret = devm_pm_runtime_enable(dev);
	if (ret)
		return ret;
	/*
	 * Resume and suspend once: the resume handler resets the block, so
	 * whatever the boot loader had running is stopped before anything is
	 * set up (the block is suspended after this, the CRTC holds the next
	 * reference).
	 */
	ret = hi3536d_vou_quiesce(vou);
	if (ret)
		return dev_err_probe(dev, ret, "cannot stop the block\n");
	ret = pm_runtime_resume_and_get(dev);
	if (ret)
		return dev_err_probe(dev, ret, "cannot reset the block\n");
	pm_runtime_put_sync(dev);

	ret = drmm_mode_config_init(drm);
	if (ret)
		return ret;
	drm->mode_config.min_width = 64;
	drm->mode_config.min_height = 64;
	drm->mode_config.max_width = VOU_MAX_WIDTH;
	drm->mode_config.max_height = VOU_MAX_HEIGHT;
	drm->mode_config.funcs = &hi3536d_vou_mode_config_funcs;
	drm->mode_config.helper_private = &hi3536d_vou_mode_config_helpers;
	drm->mode_config.normalize_zpos = true;
	drm->mode_config.cursor_width = VOU_CURSOR_SIZE;
	drm->mode_config.cursor_height = VOU_CURSOR_SIZE;

	ret = hi3536d_vou_planes_init(vou);
	if (ret)
		return ret;
	ret = hi3536d_vou_crtc_init(vou);
	if (ret)
		return ret;
	ret = hi3536d_vou_vga_init(vou);
	if (ret)
		return ret;
	if (!vou->has_vga)
		return dev_err_probe(dev, -ENODEV, "no output is described\n");

	ret = drm_vblank_init(drm, 1);
	if (ret)
		return ret;

	drm_mode_config_reset(drm);
	drmm_kms_helper_poll_init(drm);

	ret = drm_dev_register(drm, 0);
	if (ret)
		return ret;

	drm_client_setup_with_fourcc(drm, DRM_FORMAT_XRGB8888);

	return 0;
}

static void hi3536d_vou_remove(struct platform_device *pdev)
{
	struct hi3536d_vou *vou = platform_get_drvdata(pdev);

	/*
	 * Unplug first so that user space gets no new access, stop the polling
	 * and switch the pipe off (which suspends the block, and with it the
	 * interrupt). The devm resources go after this function.
	 */
	drm_dev_unplug(&vou->drm);
	drm_kms_helper_poll_fini(&vou->drm);
	drm_atomic_helper_shutdown(&vou->drm);
}

static void hi3536d_vou_shutdown(struct platform_device *pdev)
{
	drm_atomic_helper_shutdown(platform_get_drvdata(pdev));
}

static int hi3536d_vou_suspend(struct device *dev)
{
	return drm_mode_config_helper_suspend(dev_get_drvdata(dev));
}

static int hi3536d_vou_resume(struct device *dev)
{
	return drm_mode_config_helper_resume(dev_get_drvdata(dev));
}

static const struct dev_pm_ops hi3536d_vou_pm_ops = {
	SYSTEM_SLEEP_PM_OPS(hi3536d_vou_suspend, hi3536d_vou_resume)
	RUNTIME_PM_OPS(hi3536d_vou_runtime_suspend, hi3536d_vou_runtime_resume, NULL)
};

static const struct of_device_id hi3536d_vou_of_match[] = {
	{ .compatible = "hisilicon,hi3536dv100-vou" },
	{ }
};
MODULE_DEVICE_TABLE(of, hi3536d_vou_of_match);

static struct platform_driver hi3536d_vou_platform_driver = {
	.probe = hi3536d_vou_probe,
	.remove = hi3536d_vou_remove,
	.shutdown = hi3536d_vou_shutdown,
	.driver = {
		.name = "hi3536d-vou",
		.of_match_table = hi3536d_vou_of_match,
		.pm = pm_ptr(&hi3536d_vou_pm_ops),
	},
};
module_platform_driver(hi3536d_vou_platform_driver);

MODULE_DESCRIPTION("HiSilicon Hi3536D V100 video output unit DRM driver");
MODULE_AUTHOR("Dylan Corrales <deathcamel58@gmail.com>");
MODULE_LICENSE("GPL");
