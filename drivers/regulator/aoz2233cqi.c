/*
 * aoz2233cqi.c - Regulator device driver for Alpha & Omega AOZ2233CQI PMIC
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
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>
#include <linux/debugfs.h>

/* DEVICE IDs */
#define DEVICE_ID_AOZ2233CQI_01_GND	(0x68 >> 1)
#define DEVICE_ID_AOZ2233CQI_01_OPEN	(0x6A >> 1)
#define DEVICE_ID_AOZ2233CQI_02_GND	(0x6C >> 1)
#define DEVICE_ID_AOZ2233CQI_02_OPEN	(0x6E >> 1)

/* The buffer length for I2C register R/W */
#define I2C_WRITE_BUF_LEN		(2)
#define I2C_READ_BUF_LEN		(1)
/* How many register we can access for this regulator */
#define REG_NUM				(2)
#define REG_CODE			(0)
#define REG_CTRL			(1)
/* Register bit definition */
#define REG_INTERNAL_MODE		(0x80)
#define REG_PROTECT_OFF			(0x10)

/* Maximum output Voltage (uV) */
#define OUT_MICROV_MAX			(1790625)
/* Minimum output Voltage (uV) */
#define OUT_MICROV_MIN			(600000)
/* Output Voltage step(uV) */
#define OUT_MICROV_STEP			(9375)
/* Odd parity bit */
#define ODD_PARITY_BIT			(0x80)

/* Register cache, in case of READ doesn't work or speed up. */
static u8 reg_cache[REG_NUM];

/* Count how many bits in "v" */
static inline u32 bit_counts(u32 v)
{
	unsigned int c; /* c accumulates the total bits set in v */
	for (c=0; v; c++)
	{
		v &= v - 1; /* clear the least significant bit set */
	}
	return c;
}

/* microV to code (including the odd-parity bit) */
static u8 aoz2233cqi_voltage_2_code(struct device *dev, u32 microV)
{
	u32 val;

	dev_dbg(dev, "microV = %d\n", microV);

	if (microV < OUT_MICROV_MIN)
		microV = OUT_MICROV_MIN;
	else if (microV > OUT_MICROV_MAX)
		microV = OUT_MICROV_MAX;

	val = ((microV - OUT_MICROV_MIN) / OUT_MICROV_STEP) & 0x7F;


	/* Must be odd parity */
	if ((bit_counts(val) & 0x1) == 0) {
		val |= ODD_PARITY_BIT;
		dev_dbg(dev, "code = 0x%02X, bit[7] = 1 for odd parity\n", val);
	} else {
		dev_dbg(dev, "code = 0x%02X\n", val);
	}

	return (u8)val;
}

/* Code to micorV */
static inline u32 aoz2233cqi_code_2_voltage(struct device *dev, u8 code)
{
	u32 val;
	val = code & 0x7F;
	return (u32)(OUT_MICROV_MIN + val * OUT_MICROV_STEP);
}

/*
Write one byte to device's register
	@param[in] i2c	i2c client
	@param[in] addr	register address
	@param[in] val	register value
*/
static int aoz2233cqi_i2c_write(struct i2c_client *i2c, u8 addr, u8 val)
{
	int ret;
	u8 wbuf[I2C_WRITE_BUF_LEN];

	if (addr >= REG_NUM)
		return -EINVAL;

	wbuf[0] = addr;
	wbuf[1] = val;

	ret = i2c_master_send(i2c, wbuf, I2C_WRITE_BUF_LEN);
	if (ret < 0) {
		dev_err(&i2c->dev, "Write 0x%02X to register 0x%02X fail!\n", val, addr);
		return ret;
	}

	/* Cache the register value */
	reg_cache[addr] = val;

	return ret;
}

/*
Read one byte from device's register
	@param[in] i2c	i2c client
	@param[in] addr	register address
	@param[in] val	register value return to caller
*/
static int aoz2233cqi_i2c_read(struct i2c_client *i2c, u8 addr, u8 *val)
{
	int ret;
	u8 rbuf[I2C_READ_BUF_LEN];

	if (addr >= REG_NUM)
		return -EINVAL;

	/* Send address */
	rbuf[0] = addr;
	ret = i2c_master_send(i2c, rbuf, I2C_READ_BUF_LEN);
	if (ret < 0) {
		dev_err(&i2c->dev, "Read register 0x%02X fail (W)!\n", addr);
		return ret;
	}

	/* Read value */
	ret = i2c_master_recv(i2c, rbuf, I2C_READ_BUF_LEN);
	if (ret < 0) {
		dev_err(&i2c->dev, "Read register 0x%02X fail (R)!\n", addr);
		return ret;
	}

	/* Cache the register value */
	reg_cache[addr] = rbuf[0];

	/* Return register value */
	*val = rbuf[0];

	return 0;
}

/* Driver private data to store device & regulator device pointer */
struct aoz2233cqi {
	struct device		*dev;
	struct regulator_dev 	*rdev;
};

static int aoz2233cqi_ops_set_voltage(struct regulator_dev *rdev, int min_uV, int max_uV, unsigned *selector)
{
	struct aoz2233cqi *chip;
	struct i2c_client *i2c;
	u8 code_min, code_max;

	chip = rdev_get_drvdata(rdev);
	if (!chip)
		return -ENODEV;

	i2c = to_i2c_client(chip->dev);
	if (!i2c)
		return -ENODEV;

	/* Turn off internal protection */
	aoz2233cqi_i2c_write(i2c, REG_CTRL, reg_cache[REG_CTRL] | REG_PROTECT_OFF);

	/* Change the VOUT */
	code_min = aoz2233cqi_voltage_2_code(chip->dev, min_uV);
	code_max = aoz2233cqi_voltage_2_code(chip->dev, max_uV);
	aoz2233cqi_i2c_write(i2c, REG_CODE, (code_min + code_max) >> 1);

	/* Delay 200 us to wait for stable */
	udelay(200);

	/* Turn on internal protection */
	aoz2233cqi_i2c_write(i2c, REG_CTRL, reg_cache[REG_CTRL]);

	return 0;
}

static int aoz2233cqi_ops_get_voltage(struct regulator_dev *rdev)
{
	struct aoz2233cqi *chip;
	struct i2c_client *i2c;
	u32 voltage;
	u8 code;

	chip = rdev_get_drvdata(rdev);
	if (!chip)
		return -ENODEV;
	i2c = to_i2c_client(chip->dev);
	if (!i2c)
		return -ENODEV;

	if (aoz2233cqi_i2c_read(i2c, REG_CODE, &code) < 0) {
		dev_err(chip->dev, "Get voltage fail!\n");
		return -EIO;
	}
	voltage = aoz2233cqi_code_2_voltage(chip->dev, code);
	dev_dbg(chip->dev, "Voltage = %d uV\n", voltage);

	return voltage;
}

static struct regulator_ops aoz2233cqi_ops = {
	.set_voltage = aoz2233cqi_ops_set_voltage,
	.get_voltage = aoz2233cqi_ops_get_voltage,
};

static struct regulator_desc aoz2233cqi_desc = {
	.name 			= "aoz2233cqi",
	.ops 			= &aoz2233cqi_ops,
	.of_match 		= "core_voltage",	/* Must be the same to the node name of this regulator in device tree 		*/
	.regulators_node 	= "regulator",		/* Must be the same to the parent node name of this regulator in device tree	*/
	.type 			= REGULATOR_VOLTAGE,
	.owner 			= THIS_MODULE,
};

/* Init the regulator */
static int aoz223cqi_init(struct aoz2233cqi *chip)
{
	struct device *dev;
	struct regulator_desc *desc;
	struct device_node *search, *child;
	struct i2c_client *i2c;
	const char *name;
	u32 val;

	dev = chip->dev;
	desc = &aoz2233cqi_desc;

	if (!dev->of_node || !desc->of_match)
		return -ENODEV;

	i2c = to_i2c_client(dev);
	if (!i2c)
		return -ENODEV;

	if (desc->regulators_node)
		search = of_get_child_by_name(dev->of_node,
					      desc->regulators_node);
	else
		search = dev->of_node;

	if (!search) {
		dev_dbg(dev, "Failed to find regulator container node '%s'\n",
			desc->regulators_node);
		return -ENODEV;
	}

	for_each_available_child_of_node(search, child) {
		name = of_get_property(child, "regulator-compatible", NULL);
		if (!name)
			name = child->name;

		if (strcmp(desc->of_match, name) == 0) {
			if (!of_property_read_u32(child, "regulator-initial-microvolt", &val)) {
				/* Set output voltage set to initial */
				aoz2233cqi_i2c_write(i2c, REG_CODE, aoz2233cqi_voltage_2_code(dev, val));
				/* Enable "internal mode" */
				aoz2233cqi_i2c_write(i2c, REG_CTRL, reg_cache[REG_CTRL] | REG_INTERNAL_MODE);

			} else {
				dev_err(&i2c->dev, "Missing \"regulator-initial-microvolt\" (default microV) in device tree.\n");
			}
			break;
		}
	}

	return 0;
}

#if defined(CONFIG_REGULATOR_DEBUG) && defined(CONFIG_DEBUG_FS)

static struct dentry		*reg_debug_root		= NULL;
static struct dentry		*reg_debug_devices	= NULL;

/*
Must mount the debugFS first. Ex: mount -t debugfs debugfs /sys/kernel/debug
User space can control the voltage via:
	echo 600000 > /sys/kernel/debug/regulator.nvt/microvolts
User space can display voltage via:
	cat /sys/kernel/debug/regulator.nvt/microvolts
*/
static ssize_t voltage_write(struct file * file, const char __user *user_buf, size_t count, loff_t *ppos)
{
	unsigned selector;
	struct aoz2233cqi *chip;
	u32 microV, new_microV;

	chip = (struct aoz2233cqi *)file->private_data;

	if (!chip)
		return count;

	if (kstrtou32_from_user(user_buf, count, 10, &microV) == 0) {
		aoz2233cqi_ops_set_voltage(chip->rdev, microV, microV, &selector);
		new_microV = aoz2233cqi_ops_get_voltage(chip->rdev);
		dev_dbg(chip->dev, "Voltage is now %d uV\n", new_microV);
	} else {
		dev_err(chip->dev, "Input parameter error! must be decimal number.\n");
	}

	return count;
}

static ssize_t voltage_read(struct file * file, char __user *user_buf, size_t count, loff_t *ppos)
{
	struct aoz2233cqi *chip;
	ssize_t len;
	char buf[16];
	u32 microV;

	chip = (struct aoz2233cqi *)file->private_data;

	if (!chip)
		return 0;

	/* Get the microV */
	microV = aoz2233cqi_ops_get_voltage(chip->rdev);
	len = scnprintf(buf, sizeof(buf), "%d\n", microV);

	return simple_read_from_buffer(user_buf, count, ppos, buf, len);
}

static struct file_operations aoz2233cqi_debugfs_ops = {
	.owner	= THIS_MODULE,
	.open	= simple_open,
	.read	= voltage_read,
	.write	= voltage_write,
};

static int aoz2233cqi_debugfs_init(struct aoz2233cqi *chip)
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
						&aoz2233cqi_debugfs_ops);
	if (!reg_debug_devices) {
		debugfs_remove(reg_debug_root);
		reg_debug_root = NULL;
		return -ENOENT;
	}

	return 0;
}

static void aoz2233cqi_debugfs_remove(void)
{
	debugfs_remove(reg_debug_root);
	debugfs_remove(reg_debug_devices);
}

#endif

static int aoz2233cqi_i2c_remove(struct i2c_client *i2c)
{
#if defined(CONFIG_REGULATOR_DEBUG) && defined(CONFIG_DEBUG_FS)
	aoz2233cqi_debugfs_remove();
#endif
	return 0;
}

/*
 * I2C driver interface functions
 */
static int aoz2233cqi_i2c_probe(struct i2c_client *i2c, const struct i2c_device_id *id)
{
	struct aoz2233cqi *chip;
	struct regulator_config config = { 0 };

 	chip = devm_kzalloc(&i2c->dev, sizeof(struct aoz2233cqi), GFP_KERNEL);
	if (!chip) {
		dev_err(&i2c->dev, "Can't allocate memory for driver data\n");
		return -ENOMEM;
	}

	chip->dev = &i2c->dev;
	i2c_set_clientdata(i2c, chip);

	/* Read the register value via i2c */
	aoz2233cqi_i2c_read(i2c, REG_CODE, &reg_cache[REG_CODE]);
	dev_info(&i2c->dev, "Register[%d] = 0x%02X\n", REG_CODE, reg_cache[REG_CODE]);

	aoz2233cqi_i2c_read(i2c, REG_CTRL, &reg_cache[REG_CTRL]);
	dev_info(&i2c->dev, "Register[%d] = 0x%02X\n", REG_CTRL, reg_cache[REG_CTRL]);

	/* Register regulator */
	config.init_data = dev_get_platdata(chip->dev);
	config.dev = chip->dev;
	config.driver_data = chip;

	chip->rdev = devm_regulator_register(chip->dev, &aoz2233cqi_desc, &config);

	if (!chip->rdev) {
		dev_err(&i2c->dev, "Register regulator fail!\n");
		return -ENODEV;
	}

	/* Init regulator */
	if (aoz223cqi_init(chip) < 0) {
		dev_err(&i2c->dev, "Init regulator fail!\n");
	}

#if defined(CONFIG_REGULATOR_DEBUG) && defined(CONFIG_DEBUG_FS)
	/* Create file to read / write current voltage */
	if (aoz2233cqi_debugfs_init(chip) < 0)
		dev_err(chip->dev, "Init debugFS fail!\n");
#endif

	return 0;
}

static const struct i2c_device_id aoz2233cqi_i2c_id[] = {
	{"aoz2233cqi-01", DEVICE_ID_AOZ2233CQI_01_GND  },
	{"aoz2233cqi-01", DEVICE_ID_AOZ2233CQI_01_OPEN },
	{"aoz2233cqi-02", DEVICE_ID_AOZ2233CQI_02_GND  },
	{"aoz2233cqi-02", DEVICE_ID_AOZ2233CQI_02_OPEN },
	{},
};
MODULE_DEVICE_TABLE(i2c, aoz2233cqi_i2c_id);

static const struct of_device_id of_aoz2233cqi_match[] = {
	{ .compatible = "aomega,aoz2233cqi" },
	{},
};
MODULE_DEVICE_TABLE(of, of_aoz2233cqi_match);

static struct i2c_driver aoz2233cqi_regulator_driver = {
	.driver = {
		.name = "aoz2233cqi",
		.of_match_table = of_match_ptr(of_aoz2233cqi_match),
	},
	.probe = aoz2233cqi_i2c_probe,
	.remove = aoz2233cqi_i2c_remove,
	.id_table = aoz2233cqi_i2c_id,
};

module_i2c_driver(aoz2233cqi_regulator_driver);

MODULE_AUTHOR("Chris Hsu <chris_hsu@novatek.com.tw>");
MODULE_DESCRIPTION("AOZ2233CQI voltage PMIC driver");
MODULE_LICENSE("GPL");
