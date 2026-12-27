// SPDX-License-Identifier: GPL-2.0
/*
 * DesignWare HDMI transmitter in the Ingenic A1's display engine
 *
 * Copyright (c) 2026 OpenIPC
 */

#include <linux/clk.h>
#include <linux/module.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>

#include <drm/bridge/dw_hdmi.h>
#include <drm/drm_modes.h>

struct vde_hdmi {
	struct dw_hdmi *hdmi;
	struct dw_hdmi_plat_data plat;
	struct phy *phy;
	struct clk *phy_clk;
	struct clk *link_clk;
};

static int vde_hdmi_phy_init(struct dw_hdmi *dw, void *data,
			     const struct drm_display_info *display,
			     const struct drm_display_mode *mode)
{
	struct vde_hdmi *hdmi = data;
	int ret;

	dw_hdmi_set_high_tmds_clock_ratio(dw, display);

	ret = clk_set_rate(hdmi->phy_clk, mode->clock * 1000UL);
	if (ret)
		return ret;

	ret = phy_power_on(hdmi->phy);
	if (ret)
		return ret;

	ret = clk_prepare_enable(hdmi->link_clk);
	if (ret)
		phy_power_off(hdmi->phy);

	return ret;
}

static void vde_hdmi_phy_disable(struct dw_hdmi *dw, void *data)
{
	struct vde_hdmi *hdmi = data;

	clk_disable_unprepare(hdmi->link_clk);
	phy_power_off(hdmi->phy);
}

static const struct dw_hdmi_phy_ops vde_hdmi_phy_ops = {
	.init = vde_hdmi_phy_init,
	.disable = vde_hdmi_phy_disable,
	.read_hpd = dw_hdmi_phy_read_hpd,
};

static enum drm_mode_status
vde_hdmi_mode_valid(struct dw_hdmi *dw, void *data,
		    const struct drm_display_info *info,
		    const struct drm_display_mode *mode)
{
	struct vde_hdmi *hdmi = data;
	long rate = mode->clock * 1000L;

	return clk_round_rate(hdmi->phy_clk, rate) == rate ? MODE_OK :
							     MODE_CLOCK_RANGE;
}

static int vde_hdmi_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct vde_hdmi *hdmi;

	hdmi = devm_kzalloc(dev, sizeof(*hdmi), GFP_KERNEL);
	if (!hdmi)
		return -ENOMEM;

	hdmi->phy = devm_phy_get(dev, "hdmi");
	if (IS_ERR(hdmi->phy))
		return dev_err_probe(dev, PTR_ERR(hdmi->phy), "no PHY\n");
	hdmi->phy_clk = devm_clk_get(dev, "phy");
	if (IS_ERR(hdmi->phy_clk))
		return dev_err_probe(dev, PTR_ERR(hdmi->phy_clk), "no PHY clock\n");
	hdmi->link_clk = devm_clk_get(dev, "link");
	if (IS_ERR(hdmi->link_clk))
		return dev_err_probe(dev, PTR_ERR(hdmi->link_clk), "no link clock\n");

	hdmi->plat.output_port = 1;
	hdmi->plat.priv_data = hdmi;
	hdmi->plat.mode_valid = vde_hdmi_mode_valid;
	hdmi->plat.phy_ops = &vde_hdmi_phy_ops;
	hdmi->plat.phy_name = "inno_dw_hdmi_phy2";
	hdmi->plat.phy_data = hdmi;
	hdmi->plat.phy_force_vendor = true;
	hdmi->plat.use_drm_infoframe = true;

	hdmi->hdmi = dw_hdmi_probe(pdev, &hdmi->plat);
	if (IS_ERR(hdmi->hdmi))
		return PTR_ERR(hdmi->hdmi);

	platform_set_drvdata(pdev, hdmi);

	return 0;
}

static void vde_hdmi_remove(struct platform_device *pdev)
{
	struct vde_hdmi *hdmi = platform_get_drvdata(pdev);

	dw_hdmi_remove(hdmi->hdmi);
}

static const struct of_device_id vde_hdmi_of_match[] = {
	{ .compatible = "ingenic,a1-dw-hdmi" },
	{ }
};
MODULE_DEVICE_TABLE(of, vde_hdmi_of_match);

static struct platform_driver vde_hdmi_driver = {
	.probe = vde_hdmi_probe,
	.remove = vde_hdmi_remove,
	.driver = {
		.name = "ingenic-vde-hdmi",
		.of_match_table = vde_hdmi_of_match,
	},
};
module_platform_driver(vde_hdmi_driver);

MODULE_DESCRIPTION("Ingenic A1 HDMI output driver");
MODULE_LICENSE("GPL");
