// SPDX-License-Identifier: GPL-2.0
/*
 * dwmac-ingenic.c - Ingenic SoCs DWMAC specific glue layer
 *
 * Copyright (c) 2021 周琰杰 (Zhou Yanjie) <zhouyanjie@wanyeetech.com>
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/kernel.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_net.h>
#include <linux/phy.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/stmmac.h>

#include "stmmac_platform.h"

#define MACPHYC_TXCLK_SEL_MASK		GENMASK(31, 31)
#define MACPHYC_TXCLK_SEL_OUTPUT	0x1
#define MACPHYC_TXCLK_SEL_INPUT		0x0
#define MACPHYC_MODE_SEL_MASK		GENMASK(31, 31)
#define MACPHYC_MODE_SEL_RMII		0x0
#define MACPHYC_TX_SEL_MASK			GENMASK(19, 19)
#define MACPHYC_TX_SEL_ORIGIN		0x0
#define MACPHYC_TX_SEL_DELAY		0x1
#define MACPHYC_TX_DELAY_MASK		GENMASK(18, 12)
#define MACPHYC_RX_SEL_MASK			GENMASK(11, 11)
#define MACPHYC_RX_SEL_ORIGIN		0x0
#define MACPHYC_RX_SEL_DELAY		0x1
#define MACPHYC_RX_DELAY_MASK		GENMASK(10, 4)
#define MACPHYC_SOFT_RST_MASK		GENMASK(3, 3)
#define MACPHYC_PHY_INFT_MASK		GENMASK(2, 0)

#define A1_MACPHYC_SPEED_MASK		GENMASK(31, 29)
#define A1_MACPHYC_SPEED_1000		3
#define A1_MACPHYC_SPEED_100		4
#define A1_MACPHYC_SPEED_10		7
#define A1_MACPHYC_INFT_MASK		GENMASK(1, 0)
#define A1_MACPHYC_INFT_RGMII		1
#define A1_MACPHYC_INFT_RMII		2

#define MACPHYC_TX_DELAY_PS_MAX		2496
#define MACPHYC_TX_DELAY_PS_MIN		20

#define MACPHYC_RX_DELAY_PS_MAX		2496
#define MACPHYC_RX_DELAY_PS_MIN		20

enum ingenic_mac_version {
	ID_A1,
	ID_JZ4775,
	ID_X1000,
	ID_X1600,
	ID_X1830,
	ID_X2000,
	ID_T23,
};

struct ingenic_mac {
	const struct ingenic_soc_info *soc_info;
	struct plat_stmmacenet_data *plat_dat;
	struct device *dev;
	struct regmap *regmap;
	struct clk *macphy_clk;

	int rx_delay;
	int tx_delay;
};

/*
 * A camera has 64 MB of RAM and a 100 Mbit/s PHY, and every receive descriptor
 * holds a page. The vendor's kernel has 128 descriptors as well.
 */
#define CAMERA_RING_SIZE	128

struct ingenic_soc_info {
	enum ingenic_mac_version version;
	u32 mask;

	int (*set_mode)(struct ingenic_mac *mac, u8 phy_intf_sel);
	int (*init)(struct ingenic_mac *mac);

	u8 valid_phy_intf_sel;

	/* 0: the default of stmmac */
	unsigned int ring_size;
};

static int jz4775_mac_set_mode(struct ingenic_mac *mac, u8 phy_intf_sel)
{
	unsigned int val;

	val = FIELD_PREP(MACPHYC_PHY_INFT_MASK, phy_intf_sel) |
	      FIELD_PREP(MACPHYC_TXCLK_SEL_MASK, MACPHYC_TXCLK_SEL_INPUT);

	/* Update MAC PHY control register */
	return regmap_update_bits(mac->regmap, 0, mac->soc_info->mask, val);
}

static int x1000_mac_set_mode(struct ingenic_mac *mac, u8 phy_intf_sel)
{
	/* Update MAC PHY control register */
	return regmap_update_bits(mac->regmap, 0, mac->soc_info->mask, 0);
}

static int x1600_mac_set_mode(struct ingenic_mac *mac, u8 phy_intf_sel)
{
	unsigned int val;

	val = FIELD_PREP(MACPHYC_PHY_INFT_MASK, phy_intf_sel);

	/* Update MAC PHY control register */
	return regmap_update_bits(mac->regmap, 0, mac->soc_info->mask, val);
}

static int x1830_mac_set_mode(struct ingenic_mac *mac, u8 phy_intf_sel)
{
	unsigned int val;

	val = FIELD_PREP(MACPHYC_MODE_SEL_MASK, MACPHYC_MODE_SEL_RMII) |
	      FIELD_PREP(MACPHYC_PHY_INFT_MASK, phy_intf_sel);

	/* Update MAC PHY control register */
	return regmap_update_bits(mac->regmap, 0, mac->soc_info->mask, val);
}

static int x2000_mac_set_mode(struct ingenic_mac *mac, u8 phy_intf_sel)
{
	unsigned int val;

	val = FIELD_PREP(MACPHYC_PHY_INFT_MASK, phy_intf_sel);

	if (phy_intf_sel == PHY_INTF_SEL_RMII) {
		val |= FIELD_PREP(MACPHYC_TX_SEL_MASK, MACPHYC_TX_SEL_ORIGIN) |
		       FIELD_PREP(MACPHYC_RX_SEL_MASK, MACPHYC_RX_SEL_ORIGIN);
	} else if (phy_intf_sel == PHY_INTF_SEL_RGMII) {
		if (mac->tx_delay == 0)
			val |= FIELD_PREP(MACPHYC_TX_SEL_MASK, MACPHYC_TX_SEL_ORIGIN);
		else
			val |= FIELD_PREP(MACPHYC_TX_SEL_MASK, MACPHYC_TX_SEL_DELAY) |
			       FIELD_PREP(MACPHYC_TX_DELAY_MASK, (mac->tx_delay + 9750) / 19500 - 1);

		if (mac->rx_delay == 0)
			val |= FIELD_PREP(MACPHYC_RX_SEL_MASK, MACPHYC_RX_SEL_ORIGIN);
		else
			val |= FIELD_PREP(MACPHYC_RX_SEL_MASK, MACPHYC_RX_SEL_DELAY) |
				   FIELD_PREP(MACPHYC_RX_DELAY_MASK, (mac->rx_delay + 9750) / 19500 - 1);
	}

	/* Update MAC PHY control register */
	return regmap_update_bits(mac->regmap, 0, mac->soc_info->mask, val);
}

static int a1_mac_set_mode(struct ingenic_mac *mac, u8 phy_intf_sel)
{
	unsigned int val;

	val = phy_intf_sel == PHY_INTF_SEL_RMII ? A1_MACPHYC_INFT_RMII :
						  A1_MACPHYC_INFT_RGMII;

	return regmap_update_bits(mac->regmap, 0, mac->soc_info->mask, val);
}

static void a1_mac_fix_speed(void *bsp_priv, phy_interface_t interface,
			     int speed, unsigned int mode)
{
	struct ingenic_mac *mac = bsp_priv;
	unsigned int val;

	switch (speed) {
	case SPEED_1000:
		val = A1_MACPHYC_SPEED_1000;
		break;
	case SPEED_100:
		val = A1_MACPHYC_SPEED_100;
		break;
	default:
		val = A1_MACPHYC_SPEED_10;
		break;
	}

	regmap_update_bits(mac->regmap, 0, A1_MACPHYC_SPEED_MASK,
			   FIELD_PREP(A1_MACPHYC_SPEED_MASK, val));
}

static int a1_mac_init(struct ingenic_mac *mac)
{
	struct plat_stmmacenet_data *plat_dat = mac->plat_dat;
	struct clk *phy_clk;

	/* What the SoC feeds the external PHY */
	phy_clk = devm_clk_get_enabled(mac->dev, "phy");
	if (IS_ERR(phy_clk))
		return dev_err_probe(mac->dev, PTR_ERR(phy_clk),
				     "no PHY clock\n");

	plat_dat->clk_tx_i = devm_clk_get_enabled(mac->dev, "tx");
	if (IS_ERR(plat_dat->clk_tx_i))
		return dev_err_probe(mac->dev, PTR_ERR(plat_dat->clk_tx_i),
				     "no TX clock\n");

	plat_dat->set_clk_tx_rate = stmmac_set_clk_tx_rate;
	plat_dat->fix_mac_speed = a1_mac_fix_speed;
	plat_dat->flags |= STMMAC_FLAG_XGMAC_10_100;

	return 0;
}

static int ingenic_set_phy_intf_sel(void *bsp_priv, u8 phy_intf_sel)
{
	struct ingenic_mac *mac = bsp_priv;

	if (!mac->soc_info->set_mode)
		return 0;

	if (phy_intf_sel >= BITS_PER_BYTE ||
	    ~mac->soc_info->valid_phy_intf_sel & BIT(phy_intf_sel))
		return -EINVAL;

	dev_dbg(mac->dev, "MAC PHY control register: interface %s\n",
		phy_modes(mac->plat_dat->phy_interface));

	return mac->soc_info->set_mode(mac, phy_intf_sel);
}

static int ingenic_mac_probe(struct platform_device *pdev)
{
	struct plat_stmmacenet_data *plat_dat;
	struct stmmac_resources stmmac_res;
	struct ingenic_mac *mac;
	const struct ingenic_soc_info *data;
	u32 tx_delay_ps, rx_delay_ps;
	unsigned long rate;
	int ret;

	ret = stmmac_get_platform_resources(pdev, &stmmac_res);
	if (ret)
		return ret;

	plat_dat = devm_stmmac_probe_config_dt(pdev, stmmac_res.mac);
	if (IS_ERR(plat_dat))
		return PTR_ERR(plat_dat);

	mac = devm_kzalloc(&pdev->dev, sizeof(*mac), GFP_KERNEL);
	if (!mac)
		return -ENOMEM;

	data = of_device_get_match_data(&pdev->dev);
	if (!data) {
		dev_err(&pdev->dev, "No of match data provided\n");
		return -EINVAL;
	}

	/* Get MAC PHY control register */
	mac->regmap = syscon_regmap_lookup_by_phandle(pdev->dev.of_node, "mode-reg");
	if (IS_ERR(mac->regmap)) {
		dev_err(&pdev->dev, "%s: Failed to get syscon regmap\n", __func__);
		return PTR_ERR(mac->regmap);
	}

	if (data->version == ID_T23) {
		mac->macphy_clk = devm_clk_get_optional_enabled(&pdev->dev,
								"macphy");
		if (IS_ERR(mac->macphy_clk))
			return dev_err_probe(&pdev->dev,
					     PTR_ERR(mac->macphy_clk),
					     "Failed to get macphy clock\n");

		/*
		 * The PHY's reference is 50 MHz, or 25 MHz for a PHY that needs
		 * it. The boot loader knows which, and has reset the PHY with
		 * that clock running: keep 25 MHz, the link never comes up if
		 * the rate changes under the PHY.
		 */
		rate = clk_get_rate(mac->macphy_clk);
		if (rate >= 24500000 && rate <= 25500000) {
			dev_info(&pdev->dev, "keeping the 25 MHz PHY clock\n");
		} else if (mac->macphy_clk) {
			ret = clk_set_rate(mac->macphy_clk, 50000000);
			if (ret)
				return dev_err_probe(&pdev->dev, ret,
						     "Failed to set the macphy clock\n");
		}
	}

	if (!of_property_read_u32(pdev->dev.of_node, "tx-clk-delay-ps", &tx_delay_ps)) {
		if (tx_delay_ps >= MACPHYC_TX_DELAY_PS_MIN &&
			tx_delay_ps <= MACPHYC_TX_DELAY_PS_MAX) {
			mac->tx_delay = tx_delay_ps * 1000;
		} else {
			dev_err(&pdev->dev, "Invalid TX clock delay: %dps\n", tx_delay_ps);
			return -EINVAL;
		}
	}

	if (!of_property_read_u32(pdev->dev.of_node, "rx-clk-delay-ps", &rx_delay_ps)) {
		if (rx_delay_ps >= MACPHYC_RX_DELAY_PS_MIN &&
			rx_delay_ps <= MACPHYC_RX_DELAY_PS_MAX) {
			mac->rx_delay = rx_delay_ps * 1000;
		} else {
			dev_err(&pdev->dev, "Invalid RX clock delay: %dps\n", rx_delay_ps);
			return -EINVAL;
		}
	}

	mac->soc_info = data;
	mac->dev = &pdev->dev;
	mac->plat_dat = plat_dat;

	plat_dat->bsp_priv = mac;
	plat_dat->dma_tx_size = data->ring_size;
	plat_dat->dma_rx_size = data->ring_size;
	plat_dat->set_phy_intf_sel = ingenic_set_phy_intf_sel;

	if (data->init) {
		ret = data->init(mac);
		if (ret)
			return ret;
	}

	return devm_stmmac_pltfr_probe(pdev, plat_dat, &stmmac_res);
}

static struct ingenic_soc_info a1_soc_info = {
	.version = ID_A1,
	.mask = A1_MACPHYC_INFT_MASK,

	.set_mode = a1_mac_set_mode,
	.init = a1_mac_init,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RGMII) |
			      BIT(PHY_INTF_SEL_RMII),
};

static struct ingenic_soc_info jz4775_soc_info = {
	.version = ID_JZ4775,
	.mask = MACPHYC_TXCLK_SEL_MASK | MACPHYC_SOFT_RST_MASK | MACPHYC_PHY_INFT_MASK,

	.set_mode = jz4775_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_GMII_MII) |
			      BIT(PHY_INTF_SEL_RGMII) |
			      BIT(PHY_INTF_SEL_RMII),
};

static struct ingenic_soc_info x1000_soc_info = {
	.version = ID_X1000,
	.mask = MACPHYC_SOFT_RST_MASK,

	.set_mode = x1000_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RMII),
};

static struct ingenic_soc_info x1600_soc_info = {
	.version = ID_X1600,
	.mask = MACPHYC_SOFT_RST_MASK | MACPHYC_PHY_INFT_MASK,

	.set_mode = x1600_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RMII),
};

static struct ingenic_soc_info x1830_soc_info = {
	.version = ID_X1830,
	.mask = MACPHYC_MODE_SEL_MASK | MACPHYC_SOFT_RST_MASK | MACPHYC_PHY_INFT_MASK,

	.set_mode = x1830_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RMII),
};

static struct ingenic_soc_info t23_soc_info = {
	.version = ID_T23,
	.mask = MACPHYC_TXCLK_SEL_MASK | MACPHYC_SOFT_RST_MASK | MACPHYC_PHY_INFT_MASK,

	.set_mode = jz4775_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RMII),
	.ring_size = CAMERA_RING_SIZE,
};

/*
 * The cameras with these chips have an RMII PHY, and the vendor's kernel runs
 * it with the interface field at 0, not at the value for RMII. Do the same.
 */
static struct ingenic_soc_info t10_soc_info = {
	.version = ID_T23,
	.mask = MACPHYC_TXCLK_SEL_MASK | MACPHYC_SOFT_RST_MASK | MACPHYC_PHY_INFT_MASK,

	.set_mode = x1000_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RMII),
	.ring_size = CAMERA_RING_SIZE,
};

static struct ingenic_soc_info x2000_soc_info = {
	.version = ID_X2000,
	.mask = MACPHYC_TX_SEL_MASK | MACPHYC_TX_DELAY_MASK | MACPHYC_RX_SEL_MASK |
			MACPHYC_RX_DELAY_MASK | MACPHYC_SOFT_RST_MASK | MACPHYC_PHY_INFT_MASK,

	.set_mode = x2000_mac_set_mode,
	.valid_phy_intf_sel = BIT(PHY_INTF_SEL_RGMII) |
			      BIT(PHY_INTF_SEL_RMII),
};

static const struct of_device_id ingenic_mac_of_matches[] = {
	{ .compatible = "ingenic,a1-mac", .data = &a1_soc_info },
	{ .compatible = "ingenic,jz4775-mac", .data = &jz4775_soc_info },
	{ .compatible = "ingenic,x1000-mac", .data = &x1000_soc_info },
	{ .compatible = "ingenic,x1600-mac", .data = &x1600_soc_info },
	{ .compatible = "ingenic,x1830-mac", .data = &x1830_soc_info },
	{ .compatible = "ingenic,t10-mac", .data = &t10_soc_info },
	{ .compatible = "ingenic,t20-mac", .data = &t10_soc_info },
	{ .compatible = "ingenic,t21-mac", .data = &t10_soc_info },
	{ .compatible = "ingenic,t23-mac", .data = &t23_soc_info },
	{ .compatible = "ingenic,t30-mac", .data = &t10_soc_info },
	{ .compatible = "ingenic,x2000-mac", .data = &x2000_soc_info },
	{ }
};
MODULE_DEVICE_TABLE(of, ingenic_mac_of_matches);

static struct platform_driver ingenic_mac_driver = {
	.probe		= ingenic_mac_probe,
	.driver		= {
		.name	= "ingenic-mac",
		.pm		= &stmmac_pltfr_pm_ops,
		.of_match_table = ingenic_mac_of_matches,
	},
};
module_platform_driver(ingenic_mac_driver);

MODULE_AUTHOR("周琰杰 (Zhou Yanjie) <zhouyanjie@wanyeetech.com>");
MODULE_DESCRIPTION("Ingenic SoCs DWMAC specific glue layer");
MODULE_LICENSE("GPL v2");
