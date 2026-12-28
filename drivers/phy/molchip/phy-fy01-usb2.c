// SPDX-License-Identifier: GPL-2.0-only
/*
 * The two USB 2.0 PHYs of Molchip's FY01 (MC6630, MC6830), as hosts
 *
 * The settings are those of Molchip's drivers. Nothing documents them.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/delay.h>
#include <linux/mfd/syscon.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/reset.h>

#define FY01_USB2_PORTS		2

/* AHB system registers */
#define AHB_USB_BIST(n)		(0x7c + 0xc * (n))
#define  AHB_USB_BIST_EN	BIT(0)

/* APB system registers: the boot loader copies the chip's ID here */
#define APB_CHIP_ID		0x10
#define  APB_CHIP_ID_ECO	0x38b55000

/* Analogue registers */
#define ANA_USB_CFG		0x48
#define  ANA_USB_CFG_14_12	GENMASK(14, 12)
#define ANA_USB_PARA(n)		(0x5c + 0xc * (n))
#define  ANA_USB_PARA_2_0	GENMASK(2, 0)
#define  ANA_USB_PARA_6_4	GENMASK(6, 4)
#define  ANA_USB_PARA_LS_SLOW_EN BIT(10)
#define  ANA_USB_PARA_LS_SLOW	BIT(11)
#define ANA_USB_PHY(n)		(0x60 + 0xc * (n))
#define  ANA_USB_PHY_ENHANCE	GENMASK(2, 1)
#define  ANA_USB_PHY_6_4	GENMASK(6, 4)
#define  ANA_USB_PHY_10_8	GENMASK(10, 8)
#define  ANA_USB_PHY_14		BIT(14)
#define  ANA_USB_PHY_POWER	BIT(18)
#define ANA_USB_DIG(n)		(0x64 + 0xc * (n))
#define  ANA_USB_DIG_SQU_DELAY	GENMASK(4, 1)
#define  ANA_USB_DIG_DIS_INV	BIT(5)
#define  ANA_USB_DIG_CLK_INV	BIT(6)
#define  ANA_USB_DIG_HOST	BIT(13)		/* VBUS valid and ID low */
#define  ANA_USB_DIG_DIS_UPDATE	BIT(14)
#define  ANA_USB_DIG_21_19	GENMASK(21, 19)
#define ANA_USB_R45		0x74
#define  ANA_USB_R45_TUNE	BIT(8)

struct fy01_usb2_port {
	unsigned int index;
	struct phy *phy;
	struct reset_control *utmi_rst;
};

struct fy01_usb2 {
	struct regmap *ahb;
	struct regmap *ana;
	bool eco;
	struct fy01_usb2_port ports[FY01_USB2_PORTS];
};

static int fy01_usb2_power_on(struct phy *phy)
{
	struct fy01_usb2 *usb2 = dev_get_drvdata(phy->dev.parent);
	struct fy01_usb2_port *port = phy_get_drvdata(phy);
	unsigned int n = port->index;
	u32 val;
	int ret;

	ret = regmap_clear_bits(usb2->ahb, AHB_USB_BIST(n), AHB_USB_BIST_EN);
	if (ret)
		return ret;

	ret = regmap_update_bits(usb2->ana, ANA_USB_PARA(n),
				 ANA_USB_PARA_2_0 | ANA_USB_PARA_6_4 |
				 ANA_USB_PARA_LS_SLOW_EN | ANA_USB_PARA_LS_SLOW,
				 FIELD_PREP(ANA_USB_PARA_2_0, 1) |
				 FIELD_PREP(ANA_USB_PARA_6_4, 2) |
				 ANA_USB_PARA_LS_SLOW);
	if (ret)
		return ret;

	ret = regmap_update_bits(usb2->ana, ANA_USB_DIG(n),
				 ANA_USB_DIG_SQU_DELAY | ANA_USB_DIG_DIS_INV |
				 ANA_USB_DIG_CLK_INV | ANA_USB_DIG_HOST |
				 ANA_USB_DIG_DIS_UPDATE | ANA_USB_DIG_21_19,
				 FIELD_PREP(ANA_USB_DIG_SQU_DELAY, 7) |
				 ANA_USB_DIG_HOST |
				 FIELD_PREP(ANA_USB_DIG_21_19, 2));
	if (ret)
		return ret;

	val = FIELD_PREP(ANA_USB_PHY_10_8, 7);
	if (usb2->eco)
		val |= ANA_USB_PHY_POWER | FIELD_PREP(ANA_USB_PHY_ENHANCE, 3);
	ret = regmap_update_bits(usb2->ana, ANA_USB_PHY(n),
				 ANA_USB_PHY_ENHANCE | ANA_USB_PHY_6_4 |
				 ANA_USB_PHY_10_8 | ANA_USB_PHY_14 |
				 (usb2->eco ? ANA_USB_PHY_POWER : 0), val);
	if (ret)
		return ret;

	ret = reset_control_assert(port->utmi_rst);
	if (ret)
		return ret;
	usleep_range(1000, 1100);

	return reset_control_deassert(port->utmi_rst);
}

static int fy01_usb2_power_off(struct phy *phy)
{
	struct fy01_usb2_port *port = phy_get_drvdata(phy);

	return reset_control_assert(port->utmi_rst);
}

static const struct phy_ops fy01_usb2_ops = {
	.power_on = fy01_usb2_power_on,
	.power_off = fy01_usb2_power_off,
	.owner = THIS_MODULE,
};

static struct phy *fy01_usb2_xlate(struct device *dev,
				   const struct of_phandle_args *args)
{
	struct fy01_usb2 *usb2 = dev_get_drvdata(dev);

	if (args->args_count != 1 || args->args[0] >= FY01_USB2_PORTS)
		return ERR_PTR(-EINVAL);

	return usb2->ports[args->args[0]].phy;
}

static int fy01_usb2_probe(struct platform_device *pdev)
{
	static const char * const resets[] = { "utmi0", "utmi1" };
	struct device *dev = &pdev->dev;
	struct phy_provider *provider;
	struct fy01_usb2 *usb2;
	struct regmap *apb;
	unsigned int i;
	u32 id;
	int ret;

	usb2 = devm_kzalloc(dev, sizeof(*usb2), GFP_KERNEL);
	if (!usb2)
		return -ENOMEM;
	platform_set_drvdata(pdev, usb2);

	usb2->ahb = syscon_regmap_lookup_by_phandle(dev->of_node,
						    "molchip,syscon-ahb");
	if (IS_ERR(usb2->ahb))
		return dev_err_probe(dev, PTR_ERR(usb2->ahb),
				     "no AHB system registers\n");

	usb2->ana = syscon_regmap_lookup_by_phandle(dev->of_node,
						    "molchip,syscon-ana");
	if (IS_ERR(usb2->ana))
		return dev_err_probe(dev, PTR_ERR(usb2->ana),
				     "no analogue registers\n");

	apb = syscon_regmap_lookup_by_phandle(dev->of_node,
					      "molchip,syscon-apb");
	if (IS_ERR(apb))
		return dev_err_probe(dev, PTR_ERR(apb),
				     "no APB system registers\n");

	ret = regmap_read(apb, APB_CHIP_ID, &id);
	if (ret)
		return ret;
	usb2->eco = id == APB_CHIP_ID_ECO;

	/* For both ports */
	ret = regmap_update_bits(usb2->ana, ANA_USB_CFG, ANA_USB_CFG_14_12,
				 FIELD_PREP(ANA_USB_CFG_14_12, 6));
	if (ret)
		return ret;
	ret = regmap_clear_bits(usb2->ana, ANA_USB_R45, ANA_USB_R45_TUNE);
	if (ret)
		return ret;
	usleep_range(1000, 1100);
	ret = regmap_set_bits(usb2->ana, ANA_USB_R45, ANA_USB_R45_TUNE);
	if (ret)
		return ret;

	for (i = 0; i < FY01_USB2_PORTS; i++) {
		struct fy01_usb2_port *port = &usb2->ports[i];

		port->index = i;

		port->utmi_rst = devm_reset_control_get_exclusive(dev, resets[i]);
		if (IS_ERR(port->utmi_rst))
			return dev_err_probe(dev, PTR_ERR(port->utmi_rst),
					     "no reset %s\n", resets[i]);

		port->phy = devm_phy_create(dev, NULL, &fy01_usb2_ops);
		if (IS_ERR(port->phy))
			return dev_err_probe(dev, PTR_ERR(port->phy),
					     "failed to create PHY %u\n", i);
		phy_set_drvdata(port->phy, port);
	}

	provider = devm_of_phy_provider_register(dev, fy01_usb2_xlate);

	return PTR_ERR_OR_ZERO(provider);
}

static const struct of_device_id fy01_usb2_of_match[] = {
	{ .compatible = "molchip,fy01-usb2-phy" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_usb2_of_match);

static struct platform_driver fy01_usb2_driver = {
	.probe = fy01_usb2_probe,
	.driver = {
		.name = "fy01-usb2-phy",
		.of_match_table = fy01_usb2_of_match,
	},
};
module_platform_driver(fy01_usb2_driver);

MODULE_DESCRIPTION("Molchip FY01 USB 2.0 PHY driver");
MODULE_LICENSE("GPL");
