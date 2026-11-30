/**
	NVT GPIO driver
	To handle NVT GPIO interrupt extender and GPIO driver
	@file gpio-ftgpio010.c
	@ingroup
	@note
	Copyright Novatek Microelectronics Corp. 2019. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
 */

#include <linux/string.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/io.h>
#include <plat/gpio.h>
#include <linux/gpio.h>
#include <linux/slab.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/irqchip/chained_irq.h>
#include <linux/irqdesc.h>
#include <linux/platform_device.h>
#include <linux/delay.h>

#ifdef CONFIG_OF
#include <linux/of_irq.h>
#endif

#define NVT_GPIO010_DEBUG	0
#define NVT_GPIO010_TEST	0

#define NVT_GPIO010_GPIODATAOUT		0x00
#define NVT_GPIO010_GPIODATAIN		0x04
#define NVT_GPIO010_PINDIR			0x08
#define NVT_GPIO010_PINBYPASS		0x0C
#define NVT_GPIO010_GPIODATASET		0x10
#define NVT_GPIO010_GPIODATACLEAR	0x14
#define NVT_GPIO010_PINPULLENABLE	0x18
#define NVT_GPIO010_PINPULLTYPE		0x1C
#define NVT_GPIO010_INTRENABLE		0x20
#define NVT_GPIO010_INTRRAWSTATE	0x24
#define NVT_GPIO010_INTRMASKEDSTATE	0x28
#define NVT_GPIO010_INTRMASK		0x2C
#define NVT_GPIO010_INTRCLEAR		0x30
#define NVT_GPIO010_INTRTRIGGER		0x34
#define NVT_GPIO010_INTRBOTH		0x38
#define NVT_GPIO010_INTRRISENEG		0x3C
#define NVT_GPIO010_BOUNCEENABLE	0x40
#define NVT_GPIO010_BOUNCEPERSCALE	0x44
#define NVT_GPIO010_REVISIONNUM		0x7C

#define	GPIO_VER	"1.0.4"
#define NVT_IRQ_GPIO_EXT_START	256

struct nvt_gpio_chip {
	const char              *name;
	void __iomem            *start_vaddr;
	struct resource         *res;
	unsigned int            irq_base;
	struct irq_chip         irq_chip;
	unsigned int            irq_summary; /* Total IRQ numbers */
	unsigned int            irq_offset;  /* Extended offset */
	unsigned int            int_status;  /* Interrupt status */
	spinlock_t              lock;
	struct gpio_chip        gc;
	struct platform_device  *platform_dev;
	int                     id;
};

/*
 *  set pin as input
 */
static int nvt_gpio_direction_input(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 pin_dir = 0;
	unsigned long flags = 0;

	if (unlikely(gc == NULL)) {
		pr_err("%s fails: gc is NULL\n", __FUNCTION__);
		return -1;
	}

	spin_lock_irqsave(&chip->lock, flags);
	//set input
	pin_dir =
	    (ioread32(chip->start_vaddr + NVT_GPIO010_PINDIR) & (~(1 << pin)));
	iowrite32(pin_dir, chip->start_vaddr + NVT_GPIO010_PINDIR);
	spin_unlock_irqrestore(&chip->lock, flags);

	return 0;
}

/*
 *  set pin as output
 */
static int nvt_gpio_direction_output(struct gpio_chip *gc, unsigned pin, int val)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 pin_dir = 0;
	unsigned long flags = 0;

	if (unlikely(gc == NULL)) {
		pr_err("%s fails: gc is NULL\n", __FUNCTION__);
		return -1;
	}

	spin_lock_irqsave(&chip->lock, flags);
	//set output
	pin_dir =
	    (ioread32(chip->start_vaddr + NVT_GPIO010_PINDIR) | (1 << pin));
	iowrite32(pin_dir, chip->start_vaddr + NVT_GPIO010_PINDIR);
	spin_unlock_irqrestore(&chip->lock, flags);

	if (val != 0)
		iowrite32((1 << pin), chip->start_vaddr + NVT_GPIO010_GPIODATASET);
	else
		iowrite32((1 << pin), chip->start_vaddr + NVT_GPIO010_GPIODATACLEAR);

	return 0;
}

/*
 *  return the level of pin
 */
static int nvt_gpio_direction_get(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 pin_dir = 0;

	pin_dir =(ioread32(chip->start_vaddr + NVT_GPIO010_PINDIR) & (1 << pin));

	if (pin_dir != 0) {
	/* output direction */
		return 0;
	} else {
	/* input direction */
		return 1;
	}
}

/*
 *  return the level of pin
 */
static int nvt_gpio_get_value(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 pin_dir = 0;
	u32 pin_level = 0;

	if (unlikely(gc == NULL)) {
		pr_err("%s fails: gc is NULL\n", __FUNCTION__);
		return -1;
	}

	pin_dir = ioread32(chip->start_vaddr + NVT_GPIO010_PINDIR) & (1 << pin);

	if (pin_dir != 0) {	//output
		pin_level =
		    ioread32(chip->start_vaddr +
			     NVT_GPIO010_GPIODATAOUT) & (1 << pin);
	} else {		//input
		pin_level =
		    ioread32(chip->start_vaddr +
			     NVT_GPIO010_GPIODATAIN) & (1 << pin);

	}

	return pin_level != 0;
}

/*
 *  set output pin level
 */
static void nvt_gpio_set_value(struct gpio_chip *gc, unsigned pin, int val)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);

	if (unlikely(gc == NULL)) {
		pr_err("%s fails: gc is NULL\n", __FUNCTION__);
		return;
	}

	if (val != 0)
		iowrite32((1 << pin), chip->start_vaddr + NVT_GPIO010_GPIODATASET);
	else
		iowrite32((1 << pin), chip->start_vaddr + NVT_GPIO010_GPIODATACLEAR);
}

/*
 *  return GPIO irq, in our platform, all gpio share the same irq number
 */
static int nvt_gpio_to_irq(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);

	return (chip->id * 32) + pin + NVT_IRQ_GPIO_EXT_START;
}

#if 0
static int nvt_set_or_clr(void __iomem * address, const int pin,
			  const u32 condition, const u32 compare)
{
	u32 tmp = ioread32(address);
	u32 pin_offset = (1 << pin);

	if (condition == compare) {
		tmp |= pin_offset;
	} else {
		tmp &= ~pin_offset;
	}

	iowrite32(tmp, address);

	return 0;
}

static int nvt_int_clr(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 int_st = ioread32(chip->start_vaddr + NVT_GPIO010_INTRCLEAR);

	if (unlikely(gc == NULL)) {
		printk("%s fails: gc is NULL\n", __FUNCTION__);
		return -1;
	}

	int_st |= (1 << pin);
	iowrite32(int_st, chip->start_vaddr + NVT_GPIO010_INTRCLEAR);

	return 0;
}

static int nvt_int_setup(struct gpio_chip *gc, unsigned pin,
			const struct gpio_interrupt_mode *mode)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);

	nvt_set_or_clr(chip->start_vaddr + NVT_GPIO010_INTRTRIGGER,
		       pin, mode->trigger_method, GPIO_INT_TRIGGER_LEVEL);

	nvt_set_or_clr(chip->start_vaddr + NVT_GPIO010_INTRBOTH,
		       pin, mode->trigger_edge_nr, GPIO_INT_BOTH_EDGE);

	nvt_set_or_clr(chip->start_vaddr + NVT_GPIO010_INTRRISENEG,
		       pin, mode->trigger_rise_neg, GPIO_INT_FALLING);
	return 0;
}

static int nvt_int_enable(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	int_enable |= (1 << pin);
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	return 0;
}

static int nvt_int_disable(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	int_enable &= (~(1 << pin));
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	return 0;
}

static int nvt_int_check(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 int_status = ioread32(chip->start_vaddr + NVT_GPIO010_INTRRAWSTATE);
	int ret = 0;

	if (int_status & (1 << pin))
		ret = 1;
	return ret;
}

static int nvt_int_mask(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRMASK);

	int_enable |= (1 << pin);
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRMASK);

	return 0;
}

static int nvt_int_unmask(struct gpio_chip *gc, unsigned pin)
{
	struct nvt_gpio_chip *chip = container_of(gc, struct nvt_gpio_chip, gc);
	u32 int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRMASK);

	int_enable &= (~(1 << pin));
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRMASK);

	return 0;
}
#endif

/*
 *  init chip->gc
 */
static void nvt_gpio_setup(struct nvt_gpio_chip *chip)
{
	struct gpio_chip *gc = NULL;

	gc = &chip->gc;

	gc->direction_input = nvt_gpio_direction_input;
	gc->direction_output = nvt_gpio_direction_output;
	gc->get_direction = nvt_gpio_direction_get;
	gc->get = nvt_gpio_get_value;
	gc->set = nvt_gpio_set_value;
	gc->to_irq = nvt_gpio_to_irq;
#if 0
	gc->int_clr = nvt_int_clr;
	gc->int_setup = nvt_int_setup;
	gc->int_enable = nvt_int_enable;
	gc->int_disable = nvt_int_disable;
	gc->int_mask = nvt_int_mask;
	gc->int_unmask = nvt_int_unmask;
	gc->int_check = nvt_int_check;
#endif
	gc->can_sleep = 0;
	gc->base = chip->id * NVT_GPIO_NR_PIN_PER_PORT;
	gc->ngpio = NVT_GPIO_NR_PIN_PER_PORT;
	gc->label = chip->name;
	gc->parent = &chip->platform_dev->dev;
	gc->owner = THIS_MODULE;
}


static void nvt_gpio_irq_enable(struct irq_data *d)
{
	struct nvt_gpio_chip *chip = irq_data_get_irq_chip_data(d);
	unsigned int irq_num = d->irq - chip->irq_offset;
	unsigned long flags = 0;
	u32 int_enable = 0;

	spin_lock_irqsave(&chip->lock, flags);

 	int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	int_enable |= (1 << irq_num);
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	spin_unlock_irqrestore(&chip->lock, flags);

}

static void nvt_gpio_irq_disable(struct irq_data *d)
{
	struct nvt_gpio_chip *chip = irq_data_get_irq_chip_data(d);
	unsigned int irq_num = d->irq - chip->irq_offset;
	unsigned long flags = 0;
	u32 int_enable = 0;

	spin_lock_irqsave(&chip->lock, flags);

 	int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	int_enable &= (~(1 << irq_num));
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRENABLE);

	spin_unlock_irqrestore(&chip->lock, flags);
}


static void nvt_gpio_irq_mask(struct irq_data *d)
{
	struct nvt_gpio_chip *chip = irq_data_get_irq_chip_data(d);
	unsigned int irq_num = d->irq - chip->irq_offset;
	unsigned long flags = 0;
	u32 int_enable = 0;

	spin_lock_irqsave(&chip->lock, flags);

	int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRMASK);
	int_enable |= (1 << irq_num);
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRMASK);

	spin_unlock_irqrestore(&chip->lock, flags);

}

static void nvt_gpio_irq_unmask(struct irq_data *d)
{
	struct nvt_gpio_chip *chip = irq_data_get_irq_chip_data(d);
	unsigned int irq_num = d->irq - chip->irq_offset;
	unsigned long flags = 0;
	u32 int_enable = 0;

	spin_lock_irqsave(&chip->lock, flags);

	int_enable = ioread32(chip->start_vaddr + NVT_GPIO010_INTRMASK);
	int_enable &= (~(1 << irq_num));
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRMASK);

	spin_unlock_irqrestore(&chip->lock, flags);
}

static void nvt_gpio_int_pin_init(struct nvt_gpio_chip *chip, u8 irq_num, u8 type, u8 pol, u8 edge_type)
{
	u32 reg = 0;

	/* To configure the int type (Edge trigger=0 or Level trigger=1) */
	if (type) {
		reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRTRIGGER);
		reg |= (1 << irq_num);
		iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRTRIGGER);
	} else {
		reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRTRIGGER);
		reg &= (~(1 << irq_num));
		iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRTRIGGER);
	}

	/* To configure the polarity (Positive=0 or Negative=1) */
	if (pol) {
		reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRRISENEG);
		reg |= (1 << irq_num);
		iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRRISENEG);
	} else {
		reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRRISENEG);
		reg &= (~(1 << irq_num));
		iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRRISENEG);
	}

	/* To configure the polarity (Both edge) */
	if (edge_type) {
		reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRBOTH);
		reg |= (1 << irq_num);
		iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRBOTH);
	} else {
   		reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRBOTH);
		reg &= (~(1 << irq_num));
		iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRBOTH);
	}

	/* To clear the interrupt status */
	reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRCLEAR);
	reg |= (1 << irq_num);
	iowrite32(reg, chip->start_vaddr + NVT_GPIO010_INTRCLEAR);
}

static u32 nvt_gpio_int_get_status(struct nvt_gpio_chip *chip)
{
 	u32 reg = 0;

	/* To read the interrupt status */
	reg = ioread32(chip->start_vaddr + NVT_GPIO010_INTRMASKEDSTATE);

	return reg;
}

static void nvt_summary_irq_handler(struct irq_desc *desc)
{
	int n = 0;
	struct irq_chip *chip = irq_desc_get_chip(desc);
	struct irq_data *data = irq_desc_get_irq_data(desc);
	struct nvt_gpio_chip *gpio_chip = irq_data_get_irq_handler_data(data);

	/* To read the interrupt status to find which pin is trigger */
	gpio_chip->int_status = nvt_gpio_int_get_status(gpio_chip);

	/* mack irq */
	chained_irq_enter(chip, desc);
	
	/* To find which pin is trigger */
	for (n = 0; n < gpio_chip->irq_summary; n++) {
		if (gpio_chip->int_status & ((u32)1 << n))
			generic_handle_irq(n + gpio_chip->irq_offset);
	}

	/* unmask irq */
	chained_irq_exit(chip, desc);
}


static int nvt_gpio_irq_set_type(struct irq_data *d, unsigned int type)
{
	struct nvt_gpio_chip *chip = irq_data_get_irq_chip_data(d);
	int irq_num = d->irq - chip->irq_offset;
	unsigned long flags = 0;

	switch (type) {
		case IRQ_TYPE_LEVEL_LOW:
			irq_set_handler_locked(d, handle_level_irq);
			spin_lock_irqsave(&chip->lock, flags);
	 		nvt_gpio_int_pin_init(chip, irq_num, 1, 1, 0);
			spin_unlock_irqrestore(&chip->lock, flags);
			dev_info(&chip->platform_dev->dev,	"HWIRQ: %d IRQ: %d ### Level Low ###\n", irq_num, d->irq);
			break;
		case IRQ_TYPE_LEVEL_HIGH:
			irq_set_handler_locked(d, handle_level_irq);
			spin_lock_irqsave(&chip->lock, flags);
			nvt_gpio_int_pin_init(chip, irq_num, 1, 0, 0);
			spin_unlock_irqrestore(&chip->lock, flags);
			dev_info(&chip->platform_dev->dev, "HWIRQ: %d IRQ: %d ### Level Low ###\n", irq_num, d->irq);
			break;
		case IRQ_TYPE_EDGE_FALLING:
			irq_set_handler_locked(d, handle_level_irq);
			spin_lock_irqsave(&chip->lock, flags);
			nvt_gpio_int_pin_init(chip, irq_num, 0, 1, 0);
			spin_unlock_irqrestore(&chip->lock, flags);
			dev_info(&chip->platform_dev->dev, "HWIRQ: %d IRQ: %d ### Level Low ###\n", irq_num, d->irq);
			break;
		case IRQ_TYPE_EDGE_RISING:
			irq_set_handler_locked(d, handle_level_irq);
			spin_lock_irqsave(&chip->lock, flags);
			nvt_gpio_int_pin_init(chip, irq_num, 0, 0, 0);
			spin_unlock_irqrestore(&chip->lock, flags);
			dev_info(&chip->platform_dev->dev, "HWIRQ: %d IRQ: %d ### Level Low ###\n", irq_num, d->irq);
			break;
		default:
			irq_set_handler_locked(d, handle_level_irq);
			spin_lock_irqsave(&chip->lock, flags);
			nvt_gpio_int_pin_init(chip, irq_num, 0, 0, 1);
			spin_unlock_irqrestore(&chip->lock, flags);
			dev_info(&chip->platform_dev->dev, "HWIRQ: %d IRQ: %d ### Level Low ###\n", irq_num, d->irq);
			break;

	}

	return 0;
}

static void nvt_gpio_irq_ack(struct irq_data *d)
{
	struct nvt_gpio_chip *chip = irq_data_get_irq_chip_data(d);
	unsigned int irq_num = d->irq - chip->irq_offset;
	unsigned long flags = 0;
	unsigned int int_enable = 0;

	spin_lock_irqsave(&chip->lock, flags);

	int_enable |= (1 << irq_num);
	iowrite32(int_enable, chip->start_vaddr + NVT_GPIO010_INTRCLEAR);

	spin_unlock_irqrestore(&chip->lock, flags);
}


static int nvt_install_irq_chip(struct nvt_gpio_chip *chip)
{
	int ret = 0;
	u16 n = 0;
	u32 irq_total_num = 32 + chip->irq_offset;

	for (n = chip->irq_offset; n < irq_total_num; n++) {
		irq_set_chip_data(n, chip);
		irq_set_chip_and_handler(n, &chip->irq_chip, handle_edge_irq);
		irq_set_chip(n, &chip->irq_chip);
		irq_set_noprobe(n);
		irq_clear_status_flags(n, IRQ_NOREQUEST);
	}

	irq_set_chained_handler(chip->irq_base, nvt_summary_irq_handler);
	irq_set_handler_data(chip->irq_base, chip);
	return ret;
}


#if NVT_GPIO010_DEBUG
static void dump_info(const struct nvt_gpio_chip *chip)
{
	printk("\n************************************************\n");
	printk("Dump NVT GPIO related info\n");
	printk("chip->name = %s\n", chip->name);
	printk("chip->start_vaddr = %x\n", (unsigned)chip->start_vaddr);
	printk("chip->irq = %d\n", chip->irq);
	printk("gc->can_sleep = %d\n", chip->gc.can_sleep);
	printk("gc->base = %d\n", chip->gc.base);
	printk("gc->ngpio = %d\n", chip->gc.ngpio);
	printk("gc->label = %s\n", chip->gc.label);
	printk("************************************************\n");
}

static void dump_GPIO010_reg(const struct nvt_gpio_chip *chip)
{
	printk("NVT_GPIO010_PINDIR 	== %x\n",
	       ioread32(chip->start_vaddr + NVT_GPIO010_PINDIR));
	printk("NVT_GPIO010_GPIODATAOUT == %x\n",
	       ioread32(chip->start_vaddr + NVT_GPIO010_GPIODATAOUT));
	printk("NVT_GPIO010_GPIODATAIN  == %x\n",
	       ioread32(chip->start_vaddr + NVT_GPIO010_GPIODATAIN));
}
#endif //end of NVT_GPIO010_DEBUG

#if NVT_GPIO010_TEST
static void test_dedicate_gpio_request(struct gpio_chip *gc)
{
	gpio_request(0, "gpio0");
	gpio_request(1, "gpio1");
	gpio_request(2, "gpio2");
	gpio_request(3, "gpio3");
}

static void test_set_dedicate_gpio_high(void)
{
	gpio_direction_output(0, 1);
	gpio_direction_output(1, 1);
	gpio_direction_output(2, 1);
	gpio_direction_output(3, 1);

	if (gpio_get_value(0) == 0) {
		printk("%s fail: gpio 0 fail\n", __FUNCTION__);
	}

	if (gpio_get_value(1) == 0) {
		printk("%s fail: gpio 1 fail\n", __FUNCTION__);
	}

	if (gpio_get_value(2) == 0) {
		printk("%s fail: gpio 2 fail\n", __FUNCTION__);
	}

	if (gpio_get_value(3) == 0) {
		printk("%s fail: gpio 3 fail\n", __FUNCTION__);
	}

	printk("GPIO test output HIGH OK\n");
}

static void test_set_dedicate_gpio_low(void)
{
	gpio_direction_output(0, 0);
	gpio_direction_output(1, 0);
	gpio_direction_output(2, 0);
	gpio_direction_output(3, 0);

	if (gpio_get_value(0) == 1) {
		printk("%s fail: gpio 0 fail\n", __FUNCTION__);
	}

	if (gpio_get_value(1) == 1) {
		printk("%s fail: gpio 1 fail\n", __FUNCTION__);
	}

	if (gpio_get_value(2) == 1) {
		printk("%s fail: gpio 2 fail\n", __FUNCTION__);
	}

	if (gpio_get_value(3) == 1) {
		printk("%s fail: gpio 3 fail\n", __FUNCTION__);
	}

	printk("GPIO test output LOW OK\n");
}

static void test_set_dedicate_gpio_input(void)
{
	gpio_direction_input(0);
	gpio_direction_input(1);
	gpio_direction_input(2);
	gpio_direction_input(3);

	//test input setting should investigate the CKT
}

static irqreturn_t nvt_test_gpio_isr(int irq, void *dev_id)
{
	//if (gpio_interrupt_check(0))
		printk("gpio isr\n");
	//gpio_interrupt_clear(0);

	return IRQ_HANDLED;
}

struct fake_dev {
	int foo;
};

static void test_gpio_interrupt(struct fake_dev *dev)
{
/*
	struct gpio_interrupt_mode mode = {
		.trigger_method = GPIO_INT_TRIGGER_EDGE,
		.trigger_edge_nr = GPIO_INT_SINGLE_EDGE,
		.trigger_rise_neg = GPIO_INT_FALLING
	};
*/

	gpio_direction_input(0);
/*
	gpio_interrupt_enable(0);
	gpio_interrupt_setup(0, &mode);
*/

	if (request_irq
	    (gpio_to_irq(0), nvt_test_gpio_isr, IRQF_SHARED, "gpio-0",
	     dev) < 0) {
		printk("%s fail: request_irq not OK!!\n", __FUNCTION__);
	}
}
#endif //end of NVT_GPIO010_TEST


static int ftgpio010_probe(struct platform_device *pdev)
{
	struct nvt_gpio_chip *chip = NULL;
	struct resource *res = NULL;
	int ret = -1;
	int irq = 0;
#ifdef CONFIG_OF
	//struct device_node *np = pdev->dev.of_node;
	const char *status;
	int statlen;
	u32 *pPinNo, PinNo=0;
	int EPno = -1;
#endif

#ifdef CONFIG_OF
	status = (char *)of_get_property(pdev->dev.of_node, "status", &statlen);
	if (status) {
		if (statlen > 0) {
			if (!strcmp(status, "disabled"))
				return -ENXIO;
		}
	}
#endif /* CONFIG_OF */

	//get the gpio controller's memory I/O, this will be pyhsical address
	if (pdev->resource->flags == IORESOURCE_MEM)
		res = platform_get_resource(pdev, IORESOURCE_MEM, 0);

	if (unlikely(res == NULL)) {
		printk("%s fail: can't get resource\n", __FUNCTION__);
		return -ENXIO;
	}

	/* irq is not implemented for PCIE case yet */
	if (EPno == -1 ) {
		if (unlikely((irq = platform_get_irq(pdev, 0)) < 0)) {
			printk("%s fail: can't get irq\n", __FUNCTION__);
			return irq;
		}
	}

	chip = kzalloc(sizeof(struct nvt_gpio_chip), GFP_KERNEL);
	if (unlikely(chip == NULL)) {
		printk("%s fail: could not allocate memory\n", __FUNCTION__);
		ret = -ENOMEM;
		goto err_alloc;
	}

	//map pyhsical address to virtual address for program use easier
	chip->start_vaddr =
		ioremap_nocache(res->start, (res->end - res->start + 1));
	if (unlikely(chip->start_vaddr == NULL)) {
		printk("%s fail: counld not do ioremap\n", __FUNCTION__);
		ret = -ENOMEM;
		goto err_ioremap;
	}

	chip->name = kstrdup(dev_name(&pdev->dev), GFP_KERNEL);
	if (unlikely(chip->name == NULL)) {
		printk("%s fail: kstrdup not work\n", __FUNCTION__);
		ret = -ENOMEM;
		goto err_kstrdup;
	}

	chip->platform_dev = pdev;

#ifdef CONFIG_OF
	pPinNo = (u32 *)of_get_property(pdev->dev.of_node, "pin_base", NULL);
	PinNo = __be32_to_cpu(*pPinNo);
	chip->id = PinNo/32;
#else
	chip->id = pdev->id;
#endif

	//bind related fields to gpio_chip
	nvt_gpio_setup(chip);

	//bind to platform, for future remove easier
	platform_set_drvdata(pdev, chip);

	ret = gpiochip_add(&chip->gc);
	if (ret) {
		printk("%s fail: gpiochip_add not OK\n", __FUNCTION__);
		goto err_gpioadd;
	}

	/* Basic data structure initialization */
	/* irq structure init. */
	chip->irq_base      		= irq;
	chip->irq_summary       	= 32;	//NVT_GPIO_INT_EXT_TOTAL;
	chip->irq_chip.name     	= pdev->name;
	chip->irq_chip.irq_enable   = nvt_gpio_irq_enable;
	chip->irq_chip.irq_disable  = nvt_gpio_irq_disable;
	chip->irq_chip.irq_mask     = nvt_gpio_irq_mask;
	chip->irq_chip.irq_unmask   = nvt_gpio_irq_unmask;
	chip->irq_chip.irq_set_type = nvt_gpio_irq_set_type;
	chip->irq_chip.irq_ack  	= nvt_gpio_irq_ack;
	chip->irq_offset        	= NVT_IRQ_GPIO_EXT_START + (chip->id * 32);
	chip->int_status        	= 0;

	spin_lock_init(&chip->lock);

	/* only support RC first */
	if (EPno == -1) {
		ret = nvt_install_irq_chip(chip);
		if (ret < 0) {
			goto err_gpioadd;
		}
	}

	printk(KERN_INFO "probe %s OK, at 0x%p, version:%s. \n", chip->name, chip->start_vaddr, GPIO_VER);

#if NVT_GPIO010_DEBUG
	dump_info(chip);
#endif

#if NVT_GPIO010_TEST
	test_dedicate_gpio_request(&chip->gc);
	test_set_dedicate_gpio_high();
#if NVT_GPIO010_DEBUG
	dump_GPIO010_reg(chip);
#endif
	test_set_dedicate_gpio_low();
#if NVT_GPIO010_DEBUG
	dump_GPIO010_reg(chip);
#endif
	test_set_dedicate_gpio_input();
#if NVT_GPIO010_DEBUG
	dump_GPIO010_reg(chip);
#endif
	{
		struct fake_dev dev;
		test_gpio_interrupt(&dev);
	}
#if NVT_GPIO010_DEBUG
	dump_GPIO010_reg(chip);
#endif
#endif //end of NVT_GPIO010_TEST
	return ret;

//god... don't be here... @_@
err_gpioadd:
	kfree(chip->name);
err_kstrdup:
	iounmap(chip->start_vaddr);
err_ioremap:
	release_resource(res);
	kfree(chip);
err_alloc:
	return ret;
}

static int ftgpio010_remove(struct platform_device *pdev)
{
	struct nvt_gpio_chip *chip = platform_get_drvdata(pdev);

	platform_set_drvdata(pdev, NULL);
	iounmap(chip->start_vaddr);
	kfree(chip->name);
	kfree(chip);

	return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id ftgpio_of_ids[] = {
	{.compatible = "faraday,ftgpio010"},
	{},
};

MODULE_DEVICE_TABLE(of, ftgpio_of_ids);
#endif

static struct platform_driver ftgpio010_driver = {
	.probe = ftgpio010_probe,
	.remove = ftgpio010_remove,
	.driver = {
		   .name = "ftgpio010",
		   .owner = THIS_MODULE,
#ifdef CONFIG_OF
		   .of_match_table = of_match_ptr(ftgpio_of_ids),
#endif
		},
};

/******************************************************************************
 * initialization / finalization
 *****************************************************************************/
static int __init ftgpio010_init(void)
{
	return platform_driver_register(&ftgpio010_driver);
}

static void __exit ftgpio010_exit(void)
{
	platform_driver_unregister(&ftgpio010_driver);
}

module_init(ftgpio010_init);
module_exit(ftgpio010_exit);

MODULE_AUTHOR("Mars Cheng <mars_ch@faraday-tech.com>");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.00.000");
