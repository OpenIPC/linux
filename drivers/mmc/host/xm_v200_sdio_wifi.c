/*
 * SDIO Wi-Fi slot of Xiongmai's V200 series (XM530V200, XM533, XM535)
 * for the arasan driver.
 *
 * On SDIO Wi-Fi boards the vendor's wifi_pdn.ko is the host of the Wi-Fi
 * card's slot (built from sdio0_wifi.c or sdio1_wifi.c). Like their
 * sdioN_sd.ko it cannot be loaded here, as it hands the arasan driver its
 * own kernel's platform data. This module registers the slot with this
 * kernel's arasan_platform_data and brings the card up as wifi_pdn does:
 *
 *  - release the slot's clock, command and data pads (0);
 *  - program the clock phase registers;
 *  - set the controller's clock divider in the system controller for a
 *    card clock of clk MHz, from the PLL that SYS +0x30 selects;
 *  - power the card off through its power pad (value) unless it is off
 *    already, wait, power it on, and mux the six pads to the controller.
 *
 * Parameters: value (power pad as the vendor's: positive is active low,
 * negative active high, 0 for none), phase (clock phase, 0x80), clk (card
 * clock in MHz, 25; 0 leaves the divider alone), slot (controller, 0 or 1;
 * -1 for where the chip's boards have the Wi-Fi) and chip (this build's
 * machine by default).
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <linux/math64.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/mmc/arasan_plat.h>

#include <mach/hardware.h>
#include <mach/platform.h>
#include "arasan.h"

#define XM_PAD(n)		((n) * 4)
#define XM_PADS			1024	/* pad registers in the 4 KiB at GPIO_BASE */
#define XM_SYS_CLK_UNLOCK	0x00
#define XM_SYS_CLK_SEL		0x30

enum xm_wifi_pll {
	XM_PLL_NONE,		/* the clock divider is not known: left alone */
	XM_PLL_FRAC,		/* XM530V200, XM533: control word at +0x0c + 8n */
	XM_PLL_INT,		/* XM535: control word at +0x08 + 8n */
};

struct xm_wifi_slot {
	const char *name;
	int slot;
	resource_size_t base;
	int irq;
	unsigned int pads[6];		/* clock, command, data 0-3 */
	u32 pad_val;			/* their function and drive */
	unsigned int clk_phase_reg;
	unsigned int clk_phase_reg2;	/* also written, with clk_phase2 */
	u32 clk_phase2;
	unsigned int data_phase_reg;	/* four registers from here, or 0 */
	unsigned int off_ms;		/* the card off before power-up */
	unsigned int on_ms;		/* and on before its pads are muxed */
	enum xm_wifi_pll pll;
	unsigned int div_reg;		/* SYS register of the divider */
	u32 div_bits;
};

/*
 * A chip's first entry is where its boards have the Wi-Fi. The XM530V200's
 * slot 0 serves the X2S-WR-BL, slot 1 the X4-WEQ, X6-WEQ and IPG-X6-WEQ2.
 * The XM533's slot 1 and the XM535's slot 0 have no vendor Wi-Fi module:
 * their pads and phase registers are those of the chip's sdioN_sd.ko on that
 * slot, with the vendor's timings, and the clock divider is left alone.
 */
static const struct xm_wifi_slot xm_wifi_slots[] = {
	{	/* wifi_pdn.ko (sdio1_wifi) of an X4-WEQ / X6-WEQ, V5.00.R02 */
		.name = "xm530v200", .slot = 1,
		.base = 0x50200000, .irq = 74,
		.pads = { 84, 85, 80, 81, 82, 83 },
		.pad_val = GPIO_DRIVE_8MA | GPIO_MUX3_EN,
		.clk_phase_reg = 0xc34,
		.data_phase_reg = 0xcb0,
		.off_ms = 2000,
		.pll = XM_PLL_FRAC, .div_reg = 0x34, .div_bits = 0x2900,
	},
	{	/* wifi_pdn.ko (sdio0_wifi) of an X2S-WR-BL, V5.00.R02 */
		.name = "xm530v200", .slot = 0,
		.base = 0x50000000, .irq = 73,
		.pads = { 160, 161, 162, 163, 164, 165 },
		.pad_val = 0x100 | GPIO_MUX1_EN,
		.clk_phase_reg = 0xc30,
		.off_ms = 10, .on_ms = 10,
		/*
		 * 0xb00 as this wifi_pdn.ko writes, not slot 1's 0x2900. Here
		 * bit 8 enables the clock and bit 9 is the only other bit that
		 * latches; 0x2900 leaves bit 9 clear, which the vendor does not
		 * (builder#316, where the SSV6020 then failed -84).
		 */
		.pll = XM_PLL_FRAC, .div_reg = 0x3c, .div_bits = 0xb00,
	},
	{	/* wifi_pdn.ko (sdio0_wifi) of an X3-WQ-B / X3-WR-B, V5.00.R02 */
		.name = "xm533", .slot = 0,
		.base = 0x50000000, .irq = 73,
		.pads = { 160, 161, 162, 163, 164, 165 },
		.pad_val = 0x100 | GPIO_MUX1_EN,
		.clk_phase_reg = 0xc30,
		.off_ms = 10, .on_ms = 10,
		.pll = XM_PLL_FRAC, .div_reg = 0x3c, .div_bits = 0xb00,
	},
	{	/* the XM533's sdio1_sd.ko slot */
		.name = "xm533", .slot = 1,
		.base = 0x50200000, .irq = 74,
		.pads = { 84, 85, 80, 81, 82, 83 },
		.pad_val = GPIO_DRIVE_8MA | GPIO_MUX3_EN,
		.clk_phase_reg = 0xc34,
		.data_phase_reg = 0xcb0,
		.off_ms = 10, .on_ms = 10,
	},
	{	/* wifi_pdn.ko (sdio1_wifi) of an X4C-WER-A (D1), V5.00.R02 */
		.name = "xm535", .slot = 1,
		.base = 0x50200000, .irq = 74,
		.pads = { 84, 85, 80, 81, 82, 83 },
		.pad_val = GPIO_DRIVE_4MA | GPIO_MUX3_EN,
		.clk_phase_reg = 0xc34,
		.clk_phase_reg2 = 0xc3c, .clk_phase2 = 8,
		.data_phase_reg = 0xcb0,
		.off_ms = 2000,
		.pll = XM_PLL_INT, .div_reg = 0x34, .div_bits = 0x2900,
	},
	{	/* the XM535's sdio0_sd.ko slot */
		.name = "xm535", .slot = 0,
		.base = 0x50000000, .irq = 73,
		.pads = { 160, 161, 162, 163, 164, 165 },
		.pad_val = GPIO_DRIVE_4MA | GPIO_MUX1_EN,
		.clk_phase_reg = 0xc30,
		.clk_phase_reg2 = 0xc38, .clk_phase2 = 8,
		.data_phase_reg = 0xca0,
		.off_ms = 2000,
	},
};

static char *chip = CONFIG_XM530_MACHINE_NAME;
static int slot = -1;
static int value;
static int phase = 0x80;
static int clk = 25;
module_param(chip, charp, S_IRUGO);
module_param(slot, int, S_IRUGO);
module_param(value, int, S_IRUGO);
module_param(phase, int, S_IRUGO);
module_param(clk, int, S_IRUGO);
MODULE_PARM_DESC(chip, "xm530v200, xm533 or xm535d1/d2/w1");
MODULE_PARM_DESC(slot, "controller: 0 or 1; -1: where the chip's boards have Wi-Fi");
MODULE_PARM_DESC(value, "card power pad, active low; negative: active high; 0: none");
MODULE_PARM_DESC(phase, "clock phase register value");
MODULE_PARM_DESC(clk, "card clock in MHz; 0: leave the divider alone");

static const struct xm_wifi_slot *xm_wifi;
static void __iomem *xm_pads;
static void __iomem *xm_sys;

static u32 xm_pad_level(bool on)
{
	bool high = value > 0 ? !on : on;

	return GPIO_OUT_EN | (high ? GPIO_OUT_HIGH : GPIO_OUT_LOW);
}

static void __iomem *xm_power_pad(void)
{
	return xm_pads + XM_PAD(value > 0 ? value : -value);
}

static u64 xm_wifi_pll_rate(void)
{
	u32 n = (readl(xm_sys + XM_SYS_CLK_SEL) >> 17) & 3;
	u32 ctl, cfg, d;
	u64 rate;

	switch (xm_wifi->pll) {
	case XM_PLL_FRAC:
		ctl = readl(xm_sys + 0x0c + 8 * n);
		cfg = readl(xm_sys + 0x08 + 8 * n);
		rate = 24000000ULL * (((ctl >> 16) & 0x3ff) + 16) +
		       ((24000000ULL * (ctl & 0xffff)) >> 16);
		rate = div_u64(rate, ((cfg >> 9) & 0x3f) + 1);
		return div_u64(rate, (cfg & 0xf) ? 4 : 2);
	case XM_PLL_INT:
		ctl = readl(xm_sys + 0x08 + 8 * n);
		rate = 24000000ULL * (ctl & 0xfff);
		rate = div_u64(rate, ((ctl >> 24) & 7) + 1);
		rate = div_u64(rate, ((ctl >> 28) & 7) + 1);
		d = (ctl >> 16) & 0x1f;
		return d ? div_u64(rate, d) : rate;
	default:
		return 0;
	}
}

static void xm_wifi_set_clock(void)
{
	const struct xm_wifi_slot *c = xm_wifi;
	u64 rate;
	u32 div;

	if (!clk || c->pll == XM_PLL_NONE)
		return;
	rate = xm_wifi_pll_rate();
	div = div_u64(rate, clk * 1000000);
	div = div ? div - 1 : 0;
	pr_info("xm_v200_sdio_wifi: PLL %lu kHz, divider 0x%x\n",
		(unsigned long)div_u64(rate, 1000), div | c->div_bits);
	writel(1, xm_sys + XM_SYS_CLK_UNLOCK);
	writel(div | c->div_bits, xm_sys + c->div_reg);
	writel(0, xm_sys + XM_SYS_CLK_UNLOCK);
}

static void xm_wifi_powerup(void)
{
	const struct xm_wifi_slot *c = xm_wifi;
	u32 off = xm_pad_level(false);
	int i;

	xm_wifi_set_clock();

	for (i = 0; i < ARRAY_SIZE(c->pads); i++)
		writel(0, xm_pads + XM_PAD(c->pads[i]));
	writel(phase, xm_pads + c->clk_phase_reg);
	if (c->clk_phase_reg2)
		writel(c->clk_phase2, xm_pads + c->clk_phase_reg2);
	if (c->data_phase_reg)
		for (i = 0; i < 4; i++)
			writel(0, xm_pads + c->data_phase_reg + i * 4);

	if (value) {
		/* U-Boot may have left the card off already */
		if ((readl(xm_power_pad()) & (GPIO_OUT_EN | GPIO_OUT_HIGH)) != off) {
			writel(off, xm_power_pad());
			msleep(c->off_ms);
		}
		writel(xm_pad_level(true), xm_power_pad());
		if (c->on_ms)
			msleep(c->on_ms);
	}

	for (i = 0; i < ARRAY_SIZE(c->pads); i++)
		writel(c->pad_val, xm_pads + XM_PAD(c->pads[i]));
}

static struct arasan_platform_data xm_wifi_pdata = {
	.need_poll = 0,
	.need_detect = 0,
	.use_pio = 0,
	.card_irq = 1,
	.auto_cmd12 = 0,
	.sdio_4bit_data = 1,
	.p_powerup = xm_wifi_powerup,
};

static struct platform_device *xm_wifi_device;

static bool xm_slot_taken(int id)
{
	char name[16];
	struct device *dev;

	snprintf(name, sizeof(name), "%s.%d", ARASAN_DRIVER_NAME, id);
	dev = bus_find_device_by_name(&platform_bus_type, NULL, name);
	if (!dev)
		return false;
	put_device(dev);
	return true;
}

static int __init xm_wifi_init(void)
{
	struct resource res[2] = {};
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(xm_wifi_slots); i++) {
		/* xm535 covers the XM535D1, D2 and W1: one pad layout */
		if (strncmp(chip, xm_wifi_slots[i].name,
			    strlen(xm_wifi_slots[i].name)))
			continue;
		if (slot == -1 || slot == xm_wifi_slots[i].slot) {
			xm_wifi = &xm_wifi_slots[i];
			break;
		}
	}
	if (!xm_wifi) {
		pr_err("xm_v200_sdio_wifi: no SDIO slot %d known for chip %s\n",
		       slot, chip);
		return -ENODEV;
	}
	if (value <= -XM_PADS || value >= XM_PADS) {
		pr_err("xm_v200_sdio_wifi: value %d is not a pad\n", value);
		return -EINVAL;
	}
	if (clk < 0 || clk > 200) {
		pr_err("xm_v200_sdio_wifi: clk %d MHz is out of range\n", clk);
		return -EINVAL;
	}

	xm_pads = ioremap(GPIO_BASE, XM_PAD(XM_PADS));
	xm_sys = ioremap(SYS_CTRL_BASE, 0x1000);
	if (!xm_pads || !xm_sys) {
		ret = -ENOMEM;
		goto unmap;
	}

	res[0].name = "sdio_addr";
	res[0].start = xm_wifi->base;
	res[0].end = xm_wifi->base + 0x100000 - 1;
	res[0].flags = IORESOURCE_MEM;
	res[1].name = "sdio_irq";
	res[1].start = xm_wifi->irq;
	res[1].end = xm_wifi->irq;
	res[1].flags = IORESOURCE_IRQ;

	if (xm_slot_taken(xm_wifi->slot)) {
		pr_err("xm_v200_sdio_wifi: slot %d is registered already\n",
		       xm_wifi->slot);
		ret = -EBUSY;
		goto unmap;
	}
	xm_wifi_device = platform_device_alloc(ARASAN_DRIVER_NAME, xm_wifi->slot);
	if (!xm_wifi_device) {
		ret = -ENOMEM;
		goto unmap;
	}
	xm_wifi_device->dev.coherent_dma_mask = DMA_BIT_MASK(32);
	ret = platform_device_add_resources(xm_wifi_device, res, ARRAY_SIZE(res));
	if (!ret)
		ret = platform_device_add_data(xm_wifi_device, &xm_wifi_pdata,
					       sizeof(xm_wifi_pdata));
	if (!ret)
		ret = platform_device_add(xm_wifi_device);
	if (!ret)
		return 0;
	platform_device_put(xm_wifi_device);
unmap:
	if (xm_sys)
		iounmap(xm_sys);
	if (xm_pads)
		iounmap(xm_pads);
	return ret;
}

static void __exit xm_wifi_exit(void)
{
	platform_device_unregister(xm_wifi_device);
	if (value)
		writel(xm_pad_level(false), xm_power_pad());
	iounmap(xm_sys);
	iounmap(xm_pads);
}

module_init(xm_wifi_init);
module_exit(xm_wifi_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("SDIO Wi-Fi slot of the XM530V200, XM533 and XM535 for the arasan driver");
