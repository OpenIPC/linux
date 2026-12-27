// SPDX-License-Identifier: GPL-2.0-only
/*
 * Ethernet of the Molchip FY01 (MC6630, MC6830)
 *
 * The DWMAC is wired to a 10/100 PHY inside the chip, by MII or RMII, or to
 * the pins, by RGMII. System registers in three blocks select which.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/mfd/syscon.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/phy.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/stmmac.h>

#include "stmmac.h"
#include "stmmac_platform.h"

#define AHB_GMAC_IF		0x00
#define  AHB_GMAC_IF_SEL	GENMASK(18, 16)
#define   AHB_GMAC_IF_MII	1
#define   AHB_GMAC_IF_RMII	3
#define   AHB_GMAC_IF_RGMII	4

#define APB_GMAC_IF		0x0c
#define  APB_GMAC_IF_SEL	GENMASK(2, 0)	/* PHY_INTF_SEL_* */

#define GLB_GMAC_PHY		0x64
#define  GLB_GMAC_PHY_EXTERNAL	BIT(6)
#define GLB_GMAC_REF		0xb8
#define  GLB_GMAC_REF_EN	BIT(0)

struct fy01_dwmac {
	struct regmap *ahb;
	struct regmap *apb;
	struct regmap *glb;
};

static int fy01_dwmac_set_phy_intf_sel(void *priv, u8 phy_intf_sel)
{
	struct fy01_dwmac *dwmac = priv;
	bool external = false;
	u32 sel;
	int ret;

	switch (phy_intf_sel) {
	case PHY_INTF_SEL_GMII_MII:
		sel = AHB_GMAC_IF_MII;
		break;
	case PHY_INTF_SEL_RMII:
		sel = AHB_GMAC_IF_RMII;
		break;
	case PHY_INTF_SEL_RGMII:
		sel = AHB_GMAC_IF_RGMII;
		external = true;
		break;
	default:
		return -EINVAL;
	}

	ret = regmap_update_bits(dwmac->ahb, AHB_GMAC_IF, AHB_GMAC_IF_SEL,
				 FIELD_PREP(AHB_GMAC_IF_SEL, sel));
	if (ret)
		return ret;

	ret = regmap_update_bits(dwmac->apb, APB_GMAC_IF, APB_GMAC_IF_SEL,
				 FIELD_PREP(APB_GMAC_IF_SEL, phy_intf_sel));
	if (ret)
		return ret;

	ret = regmap_update_bits(dwmac->glb, GLB_GMAC_REF, GLB_GMAC_REF_EN,
				 external ? GLB_GMAC_REF_EN : 0);
	if (ret)
		return ret;

	return regmap_update_bits(dwmac->glb, GLB_GMAC_PHY,
				  GLB_GMAC_PHY_EXTERNAL,
				  external ? GLB_GMAC_PHY_EXTERNAL : 0);
}

static int fy01_dwmac_probe(struct platform_device *pdev)
{
	struct plat_stmmacenet_data *plat;
	struct device *dev = &pdev->dev;
	struct stmmac_resources res;
	struct fy01_dwmac *dwmac;
	int ret;

	ret = stmmac_get_platform_resources(pdev, &res);
	if (ret)
		return ret;

	plat = devm_stmmac_probe_config_dt(pdev, res.mac);
	if (IS_ERR(plat))
		return dev_err_probe(dev, PTR_ERR(plat),
				     "dt configuration failed\n");

	dwmac = devm_kzalloc(dev, sizeof(*dwmac), GFP_KERNEL);
	if (!dwmac)
		return -ENOMEM;

	dwmac->ahb = syscon_regmap_lookup_by_phandle(dev->of_node,
						     "molchip,syscon-ahb");
	if (IS_ERR(dwmac->ahb))
		return dev_err_probe(dev, PTR_ERR(dwmac->ahb),
				     "no AHB system registers\n");

	dwmac->apb = syscon_regmap_lookup_by_phandle(dev->of_node,
						     "molchip,syscon-apb");
	if (IS_ERR(dwmac->apb))
		return dev_err_probe(dev, PTR_ERR(dwmac->apb),
				     "no APB system registers\n");

	dwmac->glb = syscon_regmap_lookup_by_phandle(dev->of_node,
						     "molchip,syscon-glb");
	if (IS_ERR(dwmac->glb))
		return dev_err_probe(dev, PTR_ERR(dwmac->glb),
				     "no global system registers\n");

	plat->bsp_priv = dwmac;
	plat->set_phy_intf_sel = fy01_dwmac_set_phy_intf_sel;

	return devm_stmmac_pltfr_probe(pdev, plat, &res);
}

static const struct of_device_id fy01_dwmac_match[] = {
	{ .compatible = "molchip,fy01-gmac" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_dwmac_match);

static struct platform_driver fy01_dwmac_driver = {
	.probe = fy01_dwmac_probe,
	.driver = {
		.name = "fy01-dwmac",
		.pm = &stmmac_pltfr_pm_ops,
		.of_match_table = fy01_dwmac_match,
	},
};
module_platform_driver(fy01_dwmac_driver);

MODULE_DESCRIPTION("Molchip FY01 DWMAC glue layer");
MODULE_LICENSE("GPL");
