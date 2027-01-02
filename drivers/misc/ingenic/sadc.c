// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/jz_adc_aux_N (T10 to T31) and /dev/ingenic_adc_aux_N (T40, T41): the
 * inputs of the slow ADC. A read gives the voltage as an int, in millivolts
 * on T10 to T31 and in tenths of them on T40 and T41.
 *
 * Copyright (C) 2012-2022 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/uaccess.h>

#define SADC_ENABLE		0x00	/* 16 bits: one for each input */
#define SADC_ENABLE_SLEEP	BIT(15)
#define SADC_CTRL		0x08	/* masks of the interrupts */
#define SADC_STATUS		0x0c
#define SADC_DATA(n)		(0x10 + 4 * ((n) / 2))
#define SADC_CLKDIV		0x20
#define CLKDIV_MS		GENMASK(31, 16)
#define CLKDIV_US		GENMASK(15, 8)
#define CLKDIV_ADC		GENMASK(7, 0)

#define SADC_INPUTS		8

/* A read does the whole conversion, so on and off have nothing to do. */
#define JZ_ADC_ENABLE		0
#define JZ_ADC_DISABLE		1
#define JZ_ADC_SET_VREF		2	/* unsigned int *, in millivolts */
#define T4X_ADC_ENABLE		_IO('A', 11)
#define T4X_ADC_DISABLE		_IO('A', 22)
#define T4X_ADC_SET_VREF	_IOW('A', 33, unsigned int)

struct sadc_chip {
	const char *name;
	u8 inputs;
	u8 clkdiv;
	unsigned int full_scale;
	unsigned int factor;
};

struct sadc_input {
	struct miscdevice misc;
	struct sadc *sadc;
	char name[20];
};

struct sadc {
	const struct sadc_chip *chip;
	void __iomem *base;
	struct mutex lock;		/* one conversion at a time */
	struct completion done;
	unsigned int vref;
	struct sadc_input input[SADC_INPUTS];
};

static irqreturn_t sadc_interrupt(int irq, void *data)
{
	struct sadc *sadc = data;
	u8 status = readb(sadc->base + SADC_STATUS);

	if (!status)
		return IRQ_NONE;

	writeb(0xff, sadc->base + SADC_CTRL);
	writeb(status, sadc->base + SADC_STATUS);
	complete(&sadc->done);

	return IRQ_HANDLED;
}

static int sadc_convert(struct sadc *sadc, unsigned int n)
{
	unsigned int val;
	long left;

	guard(mutex)(&sadc->lock);

	writeb(0xff, sadc->base + SADC_STATUS);
	reinit_completion(&sadc->done);
	writeb(0xff & ~BIT(n), sadc->base + SADC_CTRL);
	writew(BIT(n), sadc->base + SADC_ENABLE);

	left = wait_for_completion_timeout(&sadc->done, HZ);
	writew(0, sadc->base + SADC_ENABLE);
	if (!left) {
		writeb(0xff, sadc->base + SADC_CTRL);
		return -EIO;
	}

	val = readl(sadc->base + SADC_DATA(n));
	val = (n & 1 ? val >> 16 : val) & 0xfff;

	return val * sadc->vref * sadc->chip->factor / sadc->chip->full_scale;
}

static ssize_t sadc_read(struct file *file, char __user *buf, size_t len,
			 loff_t *off)
{
	struct sadc_input *in = container_of(file->private_data,
					     struct sadc_input, misc);
	int val;

	if (len < sizeof(val))
		return -EINVAL;

	val = sadc_convert(in->sadc, in - in->sadc->input);
	if (val < 0)
		return val;

	return copy_to_user(buf, &val, sizeof(val)) ? -EFAULT : sizeof(val);
}

static long sadc_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct sadc_input *in = container_of(file->private_data,
					     struct sadc_input, misc);
	unsigned int vref;

	switch (cmd) {
	case JZ_ADC_ENABLE:
	case JZ_ADC_DISABLE:
	case T4X_ADC_ENABLE:
	case T4X_ADC_DISABLE:
		return 0;
	case JZ_ADC_SET_VREF:
	case T4X_ADC_SET_VREF:
		if (get_user(vref, (unsigned int __user *)arg))
			return -EFAULT;
		if (vref > 5000)
			return -EINVAL;
		in->sadc->vref = vref;
		return 0;
	}

	return -ENOTTY;
}

static const struct file_operations sadc_fops = {
	.owner = THIS_MODULE,
	.open = nonseekable_open,
	.read = sadc_read,
	.unlocked_ioctl = sadc_ioctl,
};

static int sadc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct sadc *sadc;
	struct clk *clk;
	unsigned int n;
	int irq, ret;

	sadc = devm_kzalloc(dev, sizeof(*sadc), GFP_KERNEL);
	if (!sadc)
		return -ENOMEM;

	sadc->chip = device_get_match_data(dev);
	sadc->vref = 1800;
	mutex_init(&sadc->lock);
	init_completion(&sadc->done);

	sadc->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(sadc->base))
		return PTR_ERR(sadc->base);

	clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "clock\n");

	writew(SADC_ENABLE_SLEEP, sadc->base + SADC_ENABLE);
	writew(0xffff, sadc->base + SADC_CTRL);
	msleep(20);
	writew(0, sadc->base + SADC_ENABLE);
	writel(FIELD_PREP(CLKDIV_MS, 200 - 1) | FIELD_PREP(CLKDIV_US, 2 - 1) |
	       FIELD_PREP(CLKDIV_ADC, sadc->chip->clkdiv - 1),
	       sadc->base + SADC_CLKDIV);

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;
	ret = devm_request_irq(dev, irq, sadc_interrupt, 0, "sadc", sadc);
	if (ret)
		return ret;

	for (n = 0; n < sadc->chip->inputs; n++) {
		struct sadc_input *in = &sadc->input[n];

		in->sadc = sadc;
		snprintf(in->name, sizeof(in->name), "%s%u", sadc->chip->name,
			 n);
		in->misc.minor = MISC_DYNAMIC_MINOR;
		in->misc.name = in->name;
		in->misc.fops = &sadc_fops;
		in->misc.parent = dev;
		ret = misc_register(&in->misc);
		if (ret) {
			while (n--)
				misc_deregister(&sadc->input[n].misc);
			return ret;
		}
	}

	return 0;
}

static const struct sadc_chip sadc_t10 = {
	.name = "jz_adc_aux_",
	.inputs = 8,
	.clkdiv = 12,
	.full_scale = 1024,
	.factor = 1,
};

static const struct sadc_chip sadc_t23 = {
	.name = "jz_adc_aux_",
	.inputs = 1,
	.clkdiv = 12,
	.full_scale = 1024,
	.factor = 1,
};

static const struct sadc_chip sadc_t40 = {
	.name = "ingenic_adc_aux_",
	.inputs = 6,
	.clkdiv = 120,
	.full_scale = 4096,
	.factor = 10,
};

static const struct sadc_chip sadc_t41 = {
	.name = "ingenic_adc_aux_",
	.inputs = 4,
	.clkdiv = 120,
	.full_scale = 4096,
	.factor = 10,
};

static const struct of_device_id sadc_of_match[] = {
	{ .compatible = "ingenic,t10-sadc", .data = &sadc_t10 },
	{ .compatible = "ingenic,t20-sadc", .data = &sadc_t10 },
	{ .compatible = "ingenic,t21-sadc", .data = &sadc_t10 },
	{ .compatible = "ingenic,t30-sadc", .data = &sadc_t10 },
	{ .compatible = "ingenic,t31-sadc", .data = &sadc_t10 },
	{ .compatible = "ingenic,t23-sadc", .data = &sadc_t23 },
	{ .compatible = "ingenic,t40-sadc", .data = &sadc_t40 },
	{ .compatible = "ingenic,t41-sadc", .data = &sadc_t41 },
	{}
};

static struct platform_driver sadc_driver = {
	.probe = sadc_probe,
	.driver = {
		.name = "ingenic-sadc-aux",
		.of_match_table = sadc_of_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(sadc_driver);
