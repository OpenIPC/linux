/*
 * nvt-regulator.c - Regulator device driver for Novatek
 * Copyright (C) 2019  Novatek.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 */

#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>
#include <linux/gpio.h>
#include <linux/workqueue.h>
#include <linux/debugfs.h>

#define REQUEST_NAME		"nvtreg"
#define PENDING_MS		(500)

/* Driver private data to store device & regulator device pointer */
struct nvtreg {
	struct device		*dev;
	struct regulator_dev 	*rdev;
	int			uV_High;		/* Voltage High 		*/
	int			uV_Low;			/* Voltage Low 			*/
	int			gpio_offset;		/* GPIO # 			*/
	/* Mutex and work queue for pending GPIO operation when NTK driver is not ready */
	struct mutex 		lock;
	struct delayed_work 	pending_work;
	int			pending;		/* 0: no pending op
							   1: pending op 		*/
	int			pending_value;		/* pending GPIO high/low value 	*/
};

/*
Work Queue function to set GPIO high / low when previous
operation is failed.
*/
static void nvtreg_set_gpio(struct work_struct *work)
{
	struct nvtreg *chip = container_of(work, struct nvtreg, pending_work.work);

	mutex_lock(&chip->lock);

	/* Set the GPIO */
	if (gpio_request(chip->gpio_offset, REQUEST_NAME) == 0) {
		gpio_set_value_cansleep(chip->gpio_offset, chip->pending_value);
		gpio_free(chip->gpio_offset);

		dev_dbg(chip->dev, "%s(): Set pending GPIO to %d\n", __func__, chip->pending_value);

		/* There is no pending task anymore */
		chip->pending = 0;
	/* NTK driver still not ready, try again later */
	} else {
		mod_delayed_work(system_freezable_wq, &chip->pending_work,
				 round_jiffies(msecs_to_jiffies(PENDING_MS)));

		dev_dbg(chip->dev, "%s(): gpio_request() fail!\n", __func__);
	}

	mutex_unlock(&chip->lock);
}

static int nvtreg_ops_set_voltage(struct regulator_dev *rdev, int min_uV, int max_uV, unsigned *selector)
{
	struct nvtreg *chip;
	int val;

	chip = rdev_get_drvdata(rdev);

	if (!chip) {
		pr_err("%s(): Missing driver data!\n", __func__);
		return -ENODEV;
	}

	dev_dbg(chip->dev, "%s(): set voltage to %d ~ %d uV.\n", __func__, min_uV, max_uV);

	/* GPIO output high or low */
	if (((min_uV + max_uV) >> 1) >= ((chip->uV_High + chip->uV_Low) >> 1))
		val = 1;
	else
		val = 0;

	if (gpio_request(chip->gpio_offset, REQUEST_NAME) == 0) {
		gpio_set_value_cansleep(chip->gpio_offset, val);
		gpio_free(chip->gpio_offset);
	} else {
		mutex_lock(&chip->lock);

		if (chip->pending == 1) {
			if (chip->pending_value != val)
				dev_info(chip->dev, "%s(): pending value (%d) != setting value (%d)\n", __func__, chip->pending_value, val);
		} else {
			mod_delayed_work(system_freezable_wq, &chip->pending_work,
					 round_jiffies(msecs_to_jiffies(PENDING_MS)));
			dev_dbg(chip->dev, "%s(): Start delayed work to set GPIO to %d\n", __func__, val);
			chip->pending = 1;
		}

		chip->pending_value = val;

		mutex_unlock(&chip->lock);

		dev_dbg(chip->dev, "%s(): gpio_request() fail!\n", __func__);
	}

	return 0;
}

static int nvtreg_ops_get_voltage(struct regulator_dev *rdev)
{
	struct nvtreg *chip;
	int val;

	chip = rdev_get_drvdata(rdev);
	if (!chip) {
		pr_err("%s(): Missing driver data!\n", __func__);
		return -ENODEV;
	}

	/* Default == (high + low) /2 */
	val = (chip->uV_High + chip->uV_Low) >> 1;

	if (gpio_request(chip->gpio_offset, REQUEST_NAME) == 0) {
		/* Read GPIO pin status */
		if (gpio_get_value_cansleep(chip->gpio_offset) == 1)
			val = chip->uV_High;
		else
			val = chip->uV_Low;

		gpio_free(chip->gpio_offset);
	} else
		dev_dbg(chip->dev, "%s(): gpio_request() fail!\n", __func__);

	dev_dbg(chip->dev, "%s(): voltage = %d uV\n", __func__, val);

	return val;
}

static struct regulator_ops nvtreg_ops = {
	.set_voltage = nvtreg_ops_set_voltage,
	.get_voltage = nvtreg_ops_get_voltage,
};

static struct regulator_desc nvtreg_desc = {
	.name 			= "nvt_regulator",
	.ops 			= &nvtreg_ops,
	.type 			= REGULATOR_VOLTAGE,
	.owner 			= THIS_MODULE,
};

/* Init the regulator */
static int nvtreg_init(struct nvtreg *chip)
{
	int ret = 0;
	struct device *dev;
	u32 val;

	dev = chip->dev;

	if (!dev->of_node)
		return -ENODEV;

	/* Parse Novatek's parameter from device tree */
	if (!of_property_read_u32(dev->of_node, "regulator-gpio", &val)) {
		chip->gpio_offset = val;
		dev_dbg(dev, "%s(): GPIO # = %d\n", __func__, chip->gpio_offset);
	} else {
		dev_err(dev, "Missing \"regulator-gpio\" (GPIO #) in device tree.\n");
		ret = -ENODEV;
	}

	if (!of_property_read_u32(dev->of_node, "regulator-high-microvolt", &val)) {
		chip->uV_High = val;
		dev_dbg(dev, "%s(): high uV = %d\n", __func__, chip->uV_High);
	} else {
		dev_err(dev, "Missing \"regulator-high-microvolt\" in device tree.\n");
		ret = -ENODEV;
	}

	if (!of_property_read_u32(dev->of_node, "regulator-low-microvolt", &val)) {
		chip->uV_Low = val;
		dev_dbg(dev, "%s(): low uV = %d\n", __func__, chip->uV_Low);
	} else {
		dev_err(dev, "Missing \"regulator-low-microvolt\" in device tree.\n");
		ret = -ENODEV;
	}

	return ret;
}

#if defined(CONFIG_REGULATOR_DEBUG) && defined(CONFIG_DEBUG_FS)

static struct dentry		*reg_debug_root		= NULL;
static struct dentry		*reg_debug_devices	= NULL;

/*
Must mount the debugFS first. mount -t debugfs debugfs /sys/kernel/debug
User space can control the voltage via:
	echo 600000 > /sys/kernel/debug/regulator.nvt/microvolts
User space can display voltage via:
	cat /sys/kernel/debug/regulator.nvt/microvolts
*/
static ssize_t voltage_write(struct file * file, const char __user *user_buf, size_t count, loff_t *ppos)
{
	unsigned selector;
	struct nvtreg *chip;
	u32 microV, new_microV;

	chip = (struct nvtreg *)file->private_data;

	if (!chip)
		return count;

	if (kstrtou32_from_user(user_buf, count, 10, &microV) == 0) {
		nvtreg_ops_set_voltage(chip->rdev, microV, microV, &selector);
		new_microV = nvtreg_ops_get_voltage(chip->rdev);
		dev_dbg(chip->dev, "Voltage is now %d uV\n", new_microV);
	} else {
		dev_err(chip->dev, "Input parameter error! must be decimal number.\n");
	}

	return count;
}

static ssize_t voltage_read(struct file * file, char __user *user_buf, size_t count, loff_t *ppos)
{
	struct nvtreg *chip;
	ssize_t len;
	char buf[16];
	u32 microV;

	chip = (struct nvtreg *)file->private_data;

	if (!chip)
		return 0;

	/* Get the microV */
	microV = nvtreg_ops_get_voltage(chip->rdev);
	len = scnprintf(buf, sizeof(buf), "%d\n", microV);

	return simple_read_from_buffer(user_buf, count, ppos, buf, len);
}

static struct file_operations nvtreg_debugfs_ops = {
	.owner	= THIS_MODULE,
	.open	= simple_open,
	.read	= voltage_read,
	.write	= voltage_write,
};

static int nvtreg_debugfs_init(struct nvtreg *chip)
{
	/* Create directory */
	reg_debug_root = debugfs_create_dir("regulator.nvt", NULL);
	if (!reg_debug_root)
		return -ENOENT;

	/* Create file */
	reg_debug_devices = debugfs_create_file("microvolts",
						S_IWUSR | S_IRUSR | S_IRGRP | S_IROTH, /* 0644 */
						reg_debug_root,
						chip,
						&nvtreg_debugfs_ops);
	if (!reg_debug_devices) {
		debugfs_remove(reg_debug_root);
		reg_debug_root = NULL;
		return -ENOENT;
	}

	return 0;
}

static void nvtreg_debugfs_remove(void)
{
	debugfs_remove(reg_debug_root);
	debugfs_remove(reg_debug_devices);
}

#endif

static int nvtreg_remove(struct platform_device *pdev)
{
	struct nvtreg *chip;

	/* Get driver data from platform device (Which was set in nvtreg_probe() function) */
	chip = platform_get_drvdata(pdev);

	mutex_destroy(&chip->lock);

#if defined(CONFIG_REGULATOR_DEBUG) && defined(CONFIG_DEBUG_FS)
	nvtreg_debugfs_remove();
#endif

	return 0;
}

/*
 * I2C driver interface functions
 */
static int nvtreg_probe(struct platform_device *pdev)
{
	struct nvtreg *chip;
	struct regulator_config config = { 0 };

	dev_dbg(&pdev->dev, "%s()\n", __func__);

 	chip = devm_kzalloc(&pdev->dev, sizeof(struct nvtreg), GFP_KERNEL);
	if (!chip) {
		dev_err(&pdev->dev, "Can't allocate memory for driver data\n");
		return -ENOMEM;
	}

	/* Save the driver data in platform device structure */
	platform_set_drvdata(pdev, chip);

	chip->dev = &pdev->dev;

	/* Register regulator */
	config.init_data = of_get_regulator_init_data(&pdev->dev, pdev->dev.of_node, &nvtreg_desc);
	config.dev = &pdev->dev;
	config.driver_data = chip;
	config.of_node = pdev->dev.of_node;

	mutex_init(&chip->lock);
	INIT_DELAYED_WORK(&chip->pending_work, nvtreg_set_gpio);

	chip->rdev = devm_regulator_register(chip->dev, &nvtreg_desc, &config);

	if (!chip->rdev) {
		dev_err(chip->dev, "Register regulator fail!\n");
		return -ENODEV;
	}

	/* Init regulator */
	if (nvtreg_init(chip) < 0) {
		dev_err(chip->dev, "Init regulator fail!\n");
		return -ENODEV;
	}

#if defined(CONFIG_REGULATOR_DEBUG) && defined(CONFIG_DEBUG_FS)
	/* Create file to read / write current voltage */
	if (nvtreg_debugfs_init(chip) < 0)
		dev_err(chip->dev, "Init debugFS fail!\n");
#endif

	return 0;
}

static const struct of_device_id of_nvtreg_match[] = {
	{ .compatible = "nvt,nvt_regulator" },
	{},
};
MODULE_DEVICE_TABLE(of, of_nvtreg_match);

static struct platform_driver nvt_regulator_driver = {
	.driver = {
		.name = "nvt_regulator",
		.of_match_table = of_match_ptr(of_nvtreg_match),
	},
	.probe = nvtreg_probe,
	.remove = nvtreg_remove,
};

module_platform_driver(nvt_regulator_driver);

MODULE_AUTHOR("Chris Hsu <chris_hsu@novatek.com.tw>");
MODULE_DESCRIPTION("Novatek regulator driver");
MODULE_LICENSE("GPL");
