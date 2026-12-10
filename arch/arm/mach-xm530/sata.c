/*
 * The XM8520D and XM8521DV200 DVRs' SATA: AHCI controllers for the
 * kernel's ahci_platform driver, as their vendor kernels (mach-xm580,
 * mach-xm8520v200) register them.
 *
 * XM8520D: two, at 0x50500000 (IRQ 93) and 0x50600000 (IRQ 94). Each
 * port's set-up is the vendor's xm_sata0_init / xm_sata1_init: its clock
 * and reset in the system controller (+0x150, +0x154), an HBA reset around
 * them, two PHY settings (0x100e2000 for port 0, 0x100e3000 for port 1),
 * then CAP and PI, which this controller lets software write.
 *
 * Each COMRESET must also hold the port's reset step (bit 2 of its clock and
 * reset register) for as long as SControl.DET is 1, as the vendor's libata
 * does it: at 1.5 Gbps the PHY otherwise never sees the device's COMINIT, so
 * a 1.5 Gbps-only disk never links.
 *
 * XM8521DV200 and XM8536E: one, at 0x50500000 (IRQ 46), set up as their
 * vendor kernels (mach-xm8520v200) do: the clock and reset at +0x150 with
 * an HBA reset inside, four PHY settings at 0x100e2000 between, then CAP
 * and PI. Their libata also cycles the port's PHY clock around a link
 * reset (xm530_sata_phy_clk below).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/init.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/ahci_platform.h>
#include <linux/dma-mapping.h>
#include <linux/platform_device.h>
#include <linux/libata.h>
#include <linux/module.h>
#include <linux/string.h>
#include <mach/hardware.h>
#include "ahci.h"

#define SATA_SYS		0x20000000	/* system controller */
#define SATA_SYS_LOCK		0x000
#define SATA_HOST_CAP		0x00
#define SATA_HOST_CTL		0x04		/* GHC: bit 0 resets the HBA */
#define SATA_HOST_PI		0x0c

static u64 xm_sata_dmamask = DMA_BIT_MASK(32);

#ifdef CONFIG_XM530_SATA_XM8520D
static void xm8520d_sata_init(void __iomem *mmio, unsigned int clk,
			      unsigned long phy)
{
	writel(1, __io_address(SATA_SYS + SATA_SYS_LOCK));
	writel(2, __io_address(SATA_SYS + clk));
	writel(1, mmio + SATA_HOST_CTL);
	udelay(250);
	writel(3, __io_address(SATA_SYS + clk));
	udelay(50);
	writel(7, __io_address(SATA_SYS + clk));
	writel(0, mmio + SATA_HOST_CTL);
	writel(0, __io_address(SATA_SYS + SATA_SYS_LOCK));
	writel(0x7d, __io_address(phy + 0x090));
	writel(0x7a, __io_address(phy + 0x5b8));
	writel(0x6f36ff80, mmio + SATA_HOST_CAP);
	writel(1, mmio + SATA_HOST_PI);
	msleep(1);
}

static int xm8520d_sata0_init(struct device *dev, void __iomem *mmio)
{
	xm8520d_sata_init(mmio, 0x150, 0x100e2000);
	return 0;
}

static int xm8520d_sata1_init(struct device *dev, void __iomem *mmio)
{
	xm8520d_sata_init(mmio, 0x154, 0x100e3000);
	return 0;
}

/*
 * SControl.DET = 1 starts a COMRESET and DET = 0 ends it: clear the port's
 * reset step (3) for its length and set it again (7) before it ends.
 */
static int xm8520d_sata_scr_write(struct ata_link *link, unsigned int sc_reg,
				  u32 val)
{
	struct platform_device *pdev = to_platform_device(link->ap->host->dev);
	unsigned int clk = pdev->id ? 0x154 : 0x150;

	if (sc_reg == SCR_CONTROL) {
		if ((val & 0xf) == 1)
			writel(3, __io_address(SATA_SYS + clk));
		else if ((val & 0xf) == 0)
			writel(7, __io_address(SATA_SYS + clk));
	}
	return ahci_ops.scr_write(link, sc_reg, val);
}

static struct ata_port_operations xm8520d_sata_ops = {
	.inherits	= &ahci_ops,
	.scr_write	= xm8520d_sata_scr_write,
};

static const struct ata_port_info xm8520d_sata_port_info = {
	.flags		= AHCI_FLAG_COMMON,
	.pio_mask	= ATA_PIO4,
	.udma_mask	= ATA_UDMA6,
	.port_ops	= &xm8520d_sata_ops,
};

static struct ahci_platform_data xm_sata_pdata[] = {
	{
		.init		= xm8520d_sata0_init,
		.ata_port_info	= &xm8520d_sata_port_info,
	},
	{
		.init		= xm8520d_sata1_init,
		.ata_port_info	= &xm8520d_sata_port_info,
	},
};
#define XM_SATA_IRQ0		93
#define XM_SATA_IRQ1		94
#define XM_SATA_PORTS		2
#else /* CONFIG_XM530_SATA_XM8521DV200 */
static int xm8521dv200_sata_init(struct device *dev, void __iomem *mmio)
{
	void __iomem *phy = __io_address(0x100e2000);

	writel(1, __io_address(SATA_SYS + SATA_SYS_LOCK));
	writel(0, __io_address(SATA_SYS + 0x150));
	udelay(250);
	writel(2, __io_address(SATA_SYS + 0x150));
	writel(1, mmio + SATA_HOST_CTL);
	udelay(250);
	writel(3, __io_address(SATA_SYS + 0x150));
	writel(0x00, phy + 0x014);
	writel(0x20, phy + 0x210);
	writel(0xf6, phy + 0x0e0);
	writel(0x4d, phy + 0x0dc);
	udelay(50);
	writel(7, __io_address(SATA_SYS + 0x150));
	writel(0, mmio + SATA_HOST_CTL);
	writel(0, __io_address(SATA_SYS + SATA_SYS_LOCK));
	writel(0x6f36ff80, mmio + SATA_HOST_CAP);
	writel(1, mmio + SATA_HOST_PI);
	msleep(1);
	return 0;
}

static struct ahci_platform_data xm_sata_pdata[] = {
	{ .init = xm8521dv200_sata_init },
};
#define XM_SATA_IRQ0		46
#define XM_SATA_IRQ1		0
#define XM_SATA_PORTS		1
#endif

static struct resource xm_sata_res[2][2] = {
	{
		DEFINE_RES_MEM(0x50500000, 0x100000),
		DEFINE_RES_IRQ(XM_SATA_IRQ0),
	},
	{
		DEFINE_RES_MEM(0x50600000, 0x100000),
		DEFINE_RES_IRQ(XM_SATA_IRQ1),
	},
};

static struct platform_device xm_sata_dev[2] = {
	{
		.name		= "ahci",
		.id		= 0,
		.resource	= xm_sata_res[0],
		.num_resources	= 2,
		.dev		= {
			.dma_mask		= &xm_sata_dmamask,
			.coherent_dma_mask	= DMA_BIT_MASK(32),
			.platform_data		= &xm_sata_pdata[0],
		},
	},
	{
		.name		= "ahci",
		.id		= 1,
		.resource	= xm_sata_res[1],
		.num_resources	= 2,
		.dev		= {
			.dma_mask		= &xm_sata_dmamask,
			.coherent_dma_mask	= DMA_BIT_MASK(32),
			.platform_data		= &xm_sata_pdata[XM_SATA_PORTS - 1],
		},
	},
};

#ifdef CONFIG_XM530_SATA_XM8521DV200
/*
 * Called by libata: 3 before a link reset (SControl DET=1), 7 before the
 * link is resumed (DET=0), to the port's PHY clock (+0x150 for ahci.0,
 * +0x154 for ahci.1), as the vendor's libata does. Only for the
 * controller's own link: a port multiplier's links are reset through it,
 * and must not stop its PHY.
 */
void xm530_sata_phy_clk(struct ata_link *link, unsigned int val)
{
	const char *name = dev_name(link->ap->host->dev);

	if (!ata_is_host_link(link))
		return;

	if (!strcmp(name, "ahci.0"))
		writel(val, __io_address(SATA_SYS + 0x150));
	else if (!strcmp(name, "ahci.1"))
		writel(val, __io_address(SATA_SYS + 0x154));
}
EXPORT_SYMBOL_GPL(xm530_sata_phy_clk);
#endif

void __init xm530_sata_init(void)
{
	int i;

	for (i = 0; i < XM_SATA_PORTS; i++)
		platform_device_register(&xm_sata_dev[i]);
}
