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
 * XM8521DV200: one, at 0x50500000 (IRQ 46), registered with no set-up,
 * as its vendor kernel does (no SATA code but the device, and no SATA
 * module in its firmware).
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
#include <mach/hardware.h>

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

static struct ahci_platform_data xm_sata_pdata[] = {
	{ .init = xm8520d_sata0_init },
	{ .init = xm8520d_sata1_init },
};
#define XM_SATA_IRQ0		93
#define XM_SATA_IRQ1		94
#define XM_SATA_PORTS		2
#else /* CONFIG_XM530_SATA_XM8521DV200 */
static struct ahci_platform_data xm_sata_pdata[] = {
	{ },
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

void __init xm530_sata_init(void)
{
	int i;

	for (i = 0; i < XM_SATA_PORTS; i++)
		platform_device_register(&xm_sata_dev[i]);
}
