// SPDX-License-Identifier: GPL-2.0-only
/*
 * DWMAC glue for the Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 */

#include <linux/clk.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/phy.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/stmmac.h>

#include "stmmac_platform.h"

#define PMU_CLK_SEL		0x028
#define PMU_CLK_SEL_MAC_100M	BIT(2)

static void fh_dwmac_fix_mac_speed(void *bsp_priv, phy_interface_t interface,
				   int speed, unsigned int mode)
{
	regmap_assign_bits(bsp_priv, PMU_CLK_SEL, PMU_CLK_SEL_MAC_100M,
			   speed == SPEED_100);
}

static int fh_dwmac_probe(struct platform_device *pdev)
{
	struct plat_stmmacenet_data *plat_dat;
	struct stmmac_resources stmmac_res;
	struct device *dev = &pdev->dev;
	struct regmap *regmap;
	struct clk *clk;
	int ret;

	ret = stmmac_get_platform_resources(pdev, &stmmac_res);
	if (ret)
		return ret;

	plat_dat = devm_stmmac_probe_config_dt(pdev, stmmac_res.mac);
	if (IS_ERR(plat_dat))
		return PTR_ERR(plat_dat);

	regmap = syscon_regmap_lookup_by_phandle(dev->of_node, "fullhan,pmu");
	if (IS_ERR(regmap))
		return dev_err_probe(dev, PTR_ERR(regmap),
				     "no PMU registers\n");

	clk = devm_clk_get_enabled(dev, "rmii");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no RMII clock\n");

	plat_dat->core_type = DWMAC_CORE_GMAC;
	plat_dat->max_speed = SPEED_100;
	plat_dat->bsp_priv = regmap;
	plat_dat->fix_mac_speed = fh_dwmac_fix_mac_speed;

	return devm_stmmac_pltfr_probe(pdev, plat_dat, &stmmac_res);
}

static const struct of_device_id fh_dwmac_match[] = {
	{ .compatible = "fullhan,fh8626v100-gmac" },
	{ }
};
MODULE_DEVICE_TABLE(of, fh_dwmac_match);

static struct platform_driver fh_dwmac_driver = {
	.probe = fh_dwmac_probe,
	.driver = {
		.name = "fullhan-dwmac",
		.pm = &stmmac_pltfr_pm_ops,
		.of_match_table = fh_dwmac_match,
	},
};
module_platform_driver(fh_dwmac_driver);

MODULE_DESCRIPTION("DWMAC glue for the Fullhan FH8626V100");
MODULE_LICENSE("GPL");
