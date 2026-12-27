// SPDX-License-Identifier: GPL-2.0-only
/*
 * DesignWare MMC glue for the Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 */

#include <linux/bitfield.h>
#include <linux/mfd/syscon.h>
#include <linux/mmc/host.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

#include "dw_mmc.h"
#include "dw_mmc-pltfm.h"

/* Clock phases of SD0, in steps of 90 degrees */
#define PMU_CLK_SEL		0x028
#define PMU_CLK_SEL_SAMPLE	GENMASK(10, 9)
#define PMU_CLK_SEL_DRIVE	GENMASK(8, 7)

static int dw_mci_fh_init(struct dw_mci *host)
{
	struct regmap *regmap;

	regmap = syscon_regmap_lookup_by_phandle(host->dev->of_node,
						 "fullhan,pmu");
	if (IS_ERR(regmap))
		return dev_err_probe(host->dev, PTR_ERR(regmap),
				     "no PMU registers\n");

	return regmap_update_bits(regmap, PMU_CLK_SEL,
				  PMU_CLK_SEL_SAMPLE | PMU_CLK_SEL_DRIVE,
				  FIELD_PREP(PMU_CLK_SEL_SAMPLE, 0) |
				  FIELD_PREP(PMU_CLK_SEL_DRIVE, 2));
}

static const struct dw_mci_drv_data fh8626v100_drv_data = {
	.init = dw_mci_fh_init,
};

static const struct of_device_id dw_mci_fh_match[] = {
	{ .compatible = "fullhan,fh8626v100-dw-mshc" },
	{ }
};
MODULE_DEVICE_TABLE(of, dw_mci_fh_match);

static int dw_mci_fh_probe(struct platform_device *pdev)
{
	return dw_mci_pltfm_register(pdev, &fh8626v100_drv_data);
}

static struct platform_driver dw_mci_fh_driver = {
	.probe = dw_mci_fh_probe,
	.remove = dw_mci_pltfm_remove,
	.driver = {
		.name = "dwmmc_fullhan",
		.probe_type = PROBE_PREFER_ASYNCHRONOUS,
		.of_match_table = dw_mci_fh_match,
		.pm = pm_ptr(&dw_mci_pmops),
	},
};
module_platform_driver(dw_mci_fh_driver);

MODULE_DESCRIPTION("DesignWare MMC glue for the Fullhan FH8626V100");
MODULE_LICENSE("GPL");
