// SPDX-License-Identifier: GPL-2.0-only
/*
 * USB 2.0 PHY of the Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/reset.h>

#define PMU_USB_SYS		0x210
#define PMU_USB_SYS_IDDQ	BIT(31)
#define PMU_USB_SYS_RESUME	BIT(24)
#define PMU_USB_SYS_RESET	(BIT(4) | BIT(0))
#define PMU_USB_TUNE		0x218
#define PMU_USB_TUNE_LEVEL	GENMASK(2, 0)

struct fh_usb_phy {
	struct regmap *regmap;
	struct clk *clk;
	struct reset_control *utmi_reset;
};

static int fh_usb_phy_power_on(struct phy *phy)
{
	struct fh_usb_phy *fh = phy_get_drvdata(phy);
	int ret;

	ret = clk_prepare_enable(fh->clk);
	if (ret)
		return ret;

	regmap_clear_bits(fh->regmap, PMU_USB_SYS, PMU_USB_SYS_IDDQ);
	fsleep(1000);
	regmap_set_bits(fh->regmap, PMU_USB_SYS, PMU_USB_SYS_RESET);
	fsleep(1000);
	regmap_clear_bits(fh->regmap, PMU_USB_SYS, PMU_USB_SYS_RESET);
	regmap_set_bits(fh->regmap, PMU_USB_TUNE, PMU_USB_TUNE_LEVEL);

	ret = reset_control_assert(fh->utmi_reset);
	if (!ret) {
		fsleep(1000);
		ret = reset_control_deassert(fh->utmi_reset);
	}
	if (ret) {
		clk_disable_unprepare(fh->clk);
		return ret;
	}
	msleep(20);

	regmap_set_bits(fh->regmap, PMU_USB_SYS, PMU_USB_SYS_RESUME);
	fsleep(1000);

	return 0;
}

static int fh_usb_phy_power_off(struct phy *phy)
{
	struct fh_usb_phy *fh = phy_get_drvdata(phy);

	regmap_clear_bits(fh->regmap, PMU_USB_SYS, PMU_USB_SYS_RESUME);
	clk_disable_unprepare(fh->clk);

	return 0;
}

static const struct phy_ops fh_usb_phy_ops = {
	.power_on = fh_usb_phy_power_on,
	.power_off = fh_usb_phy_power_off,
	.owner = THIS_MODULE,
};

static int fh_usb_phy_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct phy_provider *provider;
	struct fh_usb_phy *fh;
	struct phy *phy;

	fh = devm_kzalloc(dev, sizeof(*fh), GFP_KERNEL);
	if (!fh)
		return -ENOMEM;

	fh->regmap = syscon_node_to_regmap(dev->of_node->parent);
	if (IS_ERR(fh->regmap))
		return dev_err_probe(dev, PTR_ERR(fh->regmap),
				     "no PMU registers\n");

	fh->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(fh->clk))
		return dev_err_probe(dev, PTR_ERR(fh->clk), "no clock\n");

	fh->utmi_reset = devm_reset_control_get_exclusive(dev, NULL);
	if (IS_ERR(fh->utmi_reset))
		return dev_err_probe(dev, PTR_ERR(fh->utmi_reset),
				     "no reset\n");

	phy = devm_phy_create(dev, NULL, &fh_usb_phy_ops);
	if (IS_ERR(phy))
		return dev_err_probe(dev, PTR_ERR(phy), "cannot create PHY\n");

	phy_set_drvdata(phy, fh);
	phy_set_bus_width(phy, 16);

	provider = devm_of_phy_provider_register(dev, of_phy_simple_xlate);

	return PTR_ERR_OR_ZERO(provider);
}

static const struct of_device_id fh_usb_phy_of_match[] = {
	{ .compatible = "fullhan,fh8626v100-usb-phy" },
	{ }
};
MODULE_DEVICE_TABLE(of, fh_usb_phy_of_match);

static struct platform_driver fh_usb_phy_driver = {
	.probe = fh_usb_phy_probe,
	.driver = {
		.name = "fh8626v100-usb-phy",
		.of_match_table = fh_usb_phy_of_match,
	},
};
module_platform_driver(fh_usb_phy_driver);

MODULE_DESCRIPTION("USB 2.0 PHY of the Fullhan FH8626V100");
MODULE_LICENSE("GPL");
