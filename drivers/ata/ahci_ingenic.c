// SPDX-License-Identifier: GPL-2.0
/*
 * SATA of the Ingenic A1: a DesignWare AHCI controller with two ports, each
 * with an Innosilicon PHY
 */

#include <linux/ahci_platform.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/libata.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include "ahci.h"

#define DRV_NAME		"ahci-ingenic"

#define A1_SATA_PORTS		2

/* Port's PHY control register, among the AHCI port registers */
#define PORT_PHYCR		0x78
#define  PHYCR_POWER_RESET_N	BIT(28)
#define  PHYCR_HOST_SEL		BIT(12)
#define  PHYCR_SPDSEL		BIT(8)
#define  PHYCR_PHY_RESET_N	BIT(4)

/* PHY registers */
#define PHY_RX_OFFSET_C		0x0020
#define PHY_DRV_STRENGTH	0x0028
#define PHY_RX_SQUELCH		0x0030
#define PHY_RX_OFFSET_B		0x0044
#define PHY_RX_CTLE_EQN_BYPS	0x0674
#define PHY_RX_CTLE_EQN		0x0714
#define PHY_RX_OFFSET_A		0x0870
#define PHY_TX_MAIN_LEG_BYPS	0x1c38
#define PHY_TX_MAIN_LEG_VAL	0x1c3c

/* Reset control in the CGU */
#define CGU_SRBC0		0xf0
#define  SRBC0_SATA		BIT(18)

struct ahci_ingenic {
	struct regmap *cgu;
	void __iomem *phy[A1_SATA_PORTS];
};

static const struct ata_port_info ahci_ingenic_port_info = {
	.flags		= AHCI_FLAG_COMMON | ATA_FLAG_NCQ,
	.pio_mask	= ATA_PIO4,
	.udma_mask	= ATA_UDMA6,
	.port_ops	= &ahci_platform_ops,
};

static const struct scsi_host_template ahci_ingenic_sht = {
	AHCI_SHT(DRV_NAME),
};

static void ahci_ingenic_rmw(void __iomem *reg, u32 clear, u32 set)
{
	writel((readl(reg) & ~clear) | set, reg);
}

static void ahci_ingenic_phy_init(struct ahci_host_priv *hpriv,
				  unsigned int port)
{
	struct ahci_ingenic *priv = hpriv->plat_data;
	void __iomem *phycr = hpriv->mmio + 0x100 + port * 0x80 + PORT_PHYCR;
	void __iomem *phy = priv->phy[port];

	/* The vendor's values: squelch, offset calibration, equaliser, eye */
	writel(0x1284, phy + PHY_RX_SQUELCH);
	ahci_ingenic_rmw(phy + PHY_RX_OFFSET_A, GENMASK(7, 0), 0);
	ahci_ingenic_rmw(phy + PHY_RX_OFFSET_B, BIT(16), BIT(17));
	ahci_ingenic_rmw(phy + PHY_RX_OFFSET_C, GENMASK(31, 30), BIT(29));
	writel(0x3, phy + PHY_TX_MAIN_LEG_BYPS);
	writel(0xfc, phy + PHY_TX_MAIN_LEG_VAL);
	writel(0x800, phy + PHY_RX_CTLE_EQN_BYPS);
	writel(0x1cf3f73c, phy + PHY_RX_CTLE_EQN);
	writel(0xb0002c92, phy + PHY_DRV_STRENGTH);

	ahci_ingenic_rmw(phycr, 0, PHYCR_HOST_SEL | PHYCR_SPDSEL);
	udelay(2);
	ahci_ingenic_rmw(phycr, 0, PHYCR_POWER_RESET_N);
	udelay(2);
	ahci_ingenic_rmw(phycr, 0, PHYCR_PHY_RESET_N);
}

static void ahci_ingenic_hw_init(struct ahci_host_priv *hpriv)
{
	struct ahci_ingenic *priv = hpriv->plat_data;
	unsigned int port;

	regmap_set_bits(priv->cgu, CGU_SRBC0, SRBC0_SATA);
	regmap_clear_bits(priv->cgu, CGU_SRBC0, SRBC0_SATA);

	for (port = 0; port < A1_SATA_PORTS; port++)
		ahci_ingenic_phy_init(hpriv, port);
}

static int ahci_ingenic_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct ahci_host_priv *hpriv;
	struct ahci_ingenic *priv;
	unsigned int port;
	int err;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->cgu = syscon_regmap_lookup_by_phandle(dev->of_node, "ingenic,cgu");
	if (IS_ERR(priv->cgu))
		return dev_err_probe(dev, PTR_ERR(priv->cgu), "no CGU\n");

	for (port = 0; port < A1_SATA_PORTS; port++) {
		priv->phy[port] = devm_platform_ioremap_resource(pdev, port + 1);
		if (IS_ERR(priv->phy[port]))
			return PTR_ERR(priv->phy[port]);
	}

	hpriv = ahci_platform_get_resources(pdev, 0);
	if (IS_ERR(hpriv))
		return PTR_ERR(hpriv);
	hpriv->plat_data = priv;
	hpriv->flags |= AHCI_HFLAG_YES_FBS | AHCI_HFLAG_YES_NCQ;

	err = ahci_platform_enable_resources(hpriv);
	if (err)
		return err;

	ahci_ingenic_hw_init(hpriv);

	err = ahci_platform_init_host(pdev, hpriv, &ahci_ingenic_port_info,
				      &ahci_ingenic_sht);
	if (err)
		ahci_platform_disable_resources(hpriv);

	return err;
}

static const struct of_device_id ahci_ingenic_of_match[] = {
	{ .compatible = "ingenic,a1-ahci" },
	{ }
};
MODULE_DEVICE_TABLE(of, ahci_ingenic_of_match);

static struct platform_driver ahci_ingenic_driver = {
	.probe		= ahci_ingenic_probe,
	.remove		= ata_platform_remove_one,
	.shutdown	= ahci_platform_shutdown,
	.driver		= {
		.name		= DRV_NAME,
		.of_match_table	= ahci_ingenic_of_match,
	},
};
module_platform_driver(ahci_ingenic_driver);

MODULE_DESCRIPTION("Ingenic A1 AHCI SATA driver");
MODULE_LICENSE("GPL");
