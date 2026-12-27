// SPDX-License-Identifier: GPL-2.0-only
/*
 * The SATA PHY of Molchip's FY01 (MC6630, MC6830)
 *
 * It is set up through the VDU's system registers and reset by the AHCI
 * controller. The settings are those of Molchip's driver for 6 Gbit/s.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/mfd/syscon.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

#define VDU_SATA_CFG		0x54
#define  VDU_SATA_CFG_7_0	GENMASK(7, 0)
#define   VDU_SATA_CFG_HBA_RST	0xe0
#define VDU_CMPHY_CFG0		0x6c
#define  VDU_CMPHY_CFG0_9_0	GENMASK(9, 0)
#define   VDU_CMPHY_CFG0_GEN3	0x112
#define VDU_CMPHY_CFG1		0x70
#define  VDU_CMPHY_CFG1_2_1	GENMASK(2, 1)
#define  VDU_CMPHY_CFG1_7_4	GENMASK(7, 4)
#define  VDU_CMPHY_CFG1_16_10	GENMASK(16, 10)
#define   VDU_CMPHY_CFG1_GEN3	0x34		/* Swing and de-emphasis */
#define  VDU_CMPHY_CFG1_18	BIT(18)
#define  VDU_CMPHY_CFG1_22_20	GENMASK(22, 20)
#define VDU_CMPHY_DEBUG0	0x78
#define  VDU_CMPHY_DEBUG0_19_0	GENMASK(19, 0)
#define   VDU_CMPHY_DEBUG0_BUF	0xc00		/* Buffer mode 1 */

static int fy01_sata_phy_init(struct phy *phy)
{
	struct regmap *vdu = phy_get_drvdata(phy);
	int ret;

	ret = regmap_update_bits(vdu, VDU_CMPHY_CFG0, VDU_CMPHY_CFG0_9_0,
				 VDU_CMPHY_CFG0_GEN3);
	if (ret)
		return ret;

	ret = regmap_update_bits(vdu, VDU_CMPHY_CFG1,
				 VDU_CMPHY_CFG1_2_1 | VDU_CMPHY_CFG1_7_4 |
				 VDU_CMPHY_CFG1_16_10 | VDU_CMPHY_CFG1_18 |
				 VDU_CMPHY_CFG1_22_20,
				 FIELD_PREP(VDU_CMPHY_CFG1_16_10,
					    VDU_CMPHY_CFG1_GEN3));
	if (ret)
		return ret;

	ret = regmap_update_bits(vdu, VDU_CMPHY_DEBUG0, VDU_CMPHY_DEBUG0_19_0,
				 VDU_CMPHY_DEBUG0_BUF);
	if (ret)
		return ret;

	return regmap_update_bits(vdu, VDU_SATA_CFG, VDU_SATA_CFG_7_0,
				  VDU_SATA_CFG_HBA_RST);
}

static const struct phy_ops fy01_sata_phy_ops = {
	.init = fy01_sata_phy_init,
	.owner = THIS_MODULE,
};

static int fy01_sata_phy_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct phy_provider *provider;
	struct regmap *vdu;
	struct phy *phy;

	vdu = syscon_regmap_lookup_by_phandle(dev->of_node,
					      "molchip,syscon-vdu");
	if (IS_ERR(vdu))
		return dev_err_probe(dev, PTR_ERR(vdu),
				     "no VDU system registers\n");

	phy = devm_phy_create(dev, NULL, &fy01_sata_phy_ops);
	if (IS_ERR(phy))
		return dev_err_probe(dev, PTR_ERR(phy),
				     "failed to create the PHY\n");
	phy_set_drvdata(phy, vdu);

	provider = devm_of_phy_provider_register(dev, of_phy_simple_xlate);

	return PTR_ERR_OR_ZERO(provider);
}

static const struct of_device_id fy01_sata_phy_of_match[] = {
	{ .compatible = "molchip,fy01-sata-phy" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_sata_phy_of_match);

static struct platform_driver fy01_sata_phy_driver = {
	.probe = fy01_sata_phy_probe,
	.driver = {
		.name = "fy01-sata-phy",
		.of_match_table = fy01_sata_phy_of_match,
	},
};
module_platform_driver(fy01_sata_phy_driver);

MODULE_DESCRIPTION("Molchip FY01 SATA PHY driver");
MODULE_LICENSE("GPL");
