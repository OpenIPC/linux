/*
 * Xiongmai XM530/XM550 pad GPIO.
 *
 * The pad controller at 0x10020000 has one 32-bit register per pad, which
 * is both its pin mux and its GPIO (mach/platform.h, and the vendor
 * kmotor.ko, which reads the input level back from bit 13):
 *
 *   bits 1-3   MUX1..MUX3; all clear is plain GPIO
 *   bits 7:6   drive strength
 *   bit 10     output enable
 *   bit 11     output level
 *   bit 12     input enable
 *   bit 13     input level
 *
 * Pad N is GPIO N. A lab XM550 populates pads 0..99; the words after them
 * are control registers. The V200 series has two more banks, so a V200
 * build (CONFIG_XM530_V200) also covers them:
 *  - 128..137, the Ethernet bank: the vendor U-Boot muxes 128..136 to the
 *    MAC and pulses 137 as the PHY reset. Boards with no Ethernet wire it
 *    to the reset key, the speaker amplifier, Wi-Fi and SD power, the
 *    sensor reset and the IR-cut (the X2S-WR-BL's Device.json, Isp.json
 *    and loadpublic; builder#316). Such a board releases the mux itself;
 *  - 160..166, wired to Wi-Fi power, SD power, the reset key, the speaker
 *    amplifier and the IR-cut (vendor Device.json/Isp.json and the XM533's
 *    wifi_pdn.ko; tested on an XM530V200 X4C-WQ-BL).
 * The words between them are not known to be pads and are never handed
 * out. Vendor code writes whole words, so every update
 * here is read-modify-write and leaves the drive strength alone.
 *
 * Two kinds of pad are not ours to hand out:
 *  - one whose MUX bits are set belongs to another function (SD, Ethernet,
 *    I2C, the sensor bus). That is checked at request and again at every
 *    write, because sdio0_sd is a module that muxes its pads when it loads,
 *    possibly after a GPIO was requested;
 *  - one an in-tree driver drives as a plain pad through gpio_write(), with
 *    no MUX bit to show for it: SD card detect, power and write protect
 *    (49, 50, 51, sdio0_sd.c) and the Ethernet PHY reset (59,
 *    stmmac_main.c). Those are reserved outright.
 *
 * There is no GPIO interrupt.
 */

#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/spinlock.h>

#define XM530_PAD_BASE		0x10020000
#ifdef CONFIG_XM530_V200
#define XM530_PADS		167	/* 0..99, 128..137 and 160..166 */
#else
#define XM530_PADS		100
#endif

#define PAD_MUX			(7 << 1)
#define PAD_OUT_EN		(1 << 10)
#define PAD_OUT_HIGH		(1 << 11)
#define PAD_IN_EN		(1 << 12)
#define PAD_IN_LEVEL		(1 << 13)

/* Pads in-tree drivers drive directly, with no MUX bit set. */
static const u8 xm530_reserved_pads[] = { 49, 50, 51, 59 };

static void __iomem *xm530_pads;
static DEFINE_SPINLOCK(xm530_pad_lock);

/* -EBUSY, and nothing written, once the pad has been muxed to something
 * else -- even if it was a plain pad when the GPIO was requested. */
static int xm530_pad_update(unsigned offset, u32 clear, u32 set)
{
	unsigned long flags;
	int ret = 0;
	u32 v;

	spin_lock_irqsave(&xm530_pad_lock, flags);
	v = readl(xm530_pads + offset * 4);
	if (v & PAD_MUX)
		ret = -EBUSY;
	else
		writel((v & ~clear) | set, xm530_pads + offset * 4);
	spin_unlock_irqrestore(&xm530_pad_lock, flags);
	return ret;
}

static bool xm530_is_pad(unsigned offset)
{
	return offset < 100 || (offset >= 128 && offset <= 137) ||
	       offset >= 160;
}

static int xm530_gpio_request(struct gpio_chip *chip, unsigned offset)
{
	int i;

	if (!xm530_is_pad(offset))
		return -ENODEV;
	for (i = 0; i < ARRAY_SIZE(xm530_reserved_pads); i++)
		if (offset == xm530_reserved_pads[i])
			return -EBUSY;
	if (readl(xm530_pads + offset * 4) & PAD_MUX)
		return -EBUSY;
	return 0;
}

static int xm530_gpio_direction_input(struct gpio_chip *chip,
				      unsigned offset)
{
	return xm530_pad_update(offset, PAD_OUT_EN, PAD_IN_EN);
}

static int xm530_gpio_direction_output(struct gpio_chip *chip,
				       unsigned offset, int value)
{
	return xm530_pad_update(offset, PAD_IN_EN | PAD_OUT_HIGH,
				PAD_OUT_EN | (value ? PAD_OUT_HIGH : 0));
}

static int xm530_gpio_get(struct gpio_chip *chip, unsigned offset)
{
	return !!(readl(xm530_pads + offset * 4) & PAD_IN_LEVEL);
}

static void xm530_gpio_set(struct gpio_chip *chip, unsigned offset,
			   int value)
{
	xm530_pad_update(offset, PAD_OUT_HIGH, value ? PAD_OUT_HIGH : 0);
}

static struct gpio_chip xm530_gpio_chip = {
	.label			= "xm530-pads",
	.owner			= THIS_MODULE,
	.request		= xm530_gpio_request,
	.direction_input	= xm530_gpio_direction_input,
	.direction_output	= xm530_gpio_direction_output,
	.get			= xm530_gpio_get,
	.set			= xm530_gpio_set,
	.base			= 0,
	.ngpio			= XM530_PADS,
};

static int __init xm530_gpio_init(void)
{
	int ret;

	xm530_pads = ioremap(XM530_PAD_BASE, XM530_PADS * 4);
	if (!xm530_pads)
		return -ENOMEM;
	ret = gpiochip_add(&xm530_gpio_chip);
	if (ret)
		iounmap(xm530_pads);
	return ret;
}
subsys_initcall(xm530_gpio_init);
