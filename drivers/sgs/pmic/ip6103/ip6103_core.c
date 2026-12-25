/*
 * ip6103_core.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 */

#include <linux/init.h>
#include <linux/err.h>
#include <linux/slab.h>
#include <linux/i2c.h>
#include <linux/interrupt.h>
//#include <linux/irq.h>
//#include <linux/irqdomain.h>
#include <linux/mfd/core.h>
#include <linux/regmap.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/bcd.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/debugfs.h>
//#include <linux/moduleparam.h>
#include <linux/gpio.h>
#include <linux/miscdevice.h>
#include <linux/rtc.h>
#include <linux/bcd.h>
#include "ip6103.h"

struct ip6103_dev
{
    struct device *         dev;
    struct i2c_client *     i2c_client;
    struct platform_device *pdev;
    struct mutex            lock;
    struct regmap *         regmap;
    int (*write_regs)(unsigned int, unsigned short, unsigned int *);
    int (*read_regs)(unsigned int, unsigned short, unsigned int *);
};

#define ip6103_err(fmt, args...)  printk(KERN_ERR fmt, ##args)
#define ip6103_info(fmt, args...) printk(KERN_INFO fmt, ##args)

#define IP6103_MAX_REGISTER 0xFE

struct ip6103_dev *ip6103_dev;

int IP6103_write_regs(unsigned int reg, unsigned short num, unsigned int *val)
{
    int i;
    int ret = 0;

    if (ip6103_dev)
    {
        mutex_lock(&ip6103_dev->lock);
        for (i = 0; i < num; i++)
        {
            if (regmap_write(ip6103_dev->regmap, reg + i, val[i]))
            {
                ip6103_err("%s err\n", __func__);
                ret = -1;
                break;
            }
        }
        mutex_unlock(&ip6103_dev->lock);
    }
    return ret;
}

EXPORT_SYMBOL(IP6103_write_regs);

int IP6103_read_regs(unsigned int reg, unsigned short num, unsigned int *val)
{
    int i;
    int ret = 0;

    if (ip6103_dev)
    {
        mutex_lock(&ip6103_dev->lock);
        for (i = 0; i < num; i++)
        {
            if (regmap_read(ip6103_dev->regmap, reg + i, &val[i]))
            {
                ip6103_err("%s err\n", __func__);
                ret = -1;
                break;
            }
        }
        mutex_unlock(&ip6103_dev->lock);
    }
    return ret;
}
EXPORT_SYMBOL(IP6103_read_regs);

static int IP6103_pmic_i2c_debug_open(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t IP6103_pmic_i2c_debug_write(struct file *file, const char __user *data, size_t len, loff_t *ppos)
{
    char         buf[100];
    int          ret = 0;
    u8           u8_reg, u8_val = 0;
    unsigned int reg, val;

    if (copy_from_user(buf, data, len))
    {
        printk("copy_from_user error %s\n", __func__);
        goto OUT;
    }

    ret = sscanf(buf, "%hhx %hhx", &u8_reg, &u8_val);
    if (ret > 2 || ret < 1)
    {
        printk("invalid argument, echo [reg] [val] > reg\n");
        goto OUT;
    }

    reg = u8_reg;
    val = u8_val;

    if (ret == 2)
    {
        IP6103_write_regs(reg, 1, &val);
    }
    else if (ret == 1)
    {
        val = 0xcc;
        IP6103_read_regs(reg, 1, &val);
        printk("[0x%hhx]val=0x%x\n", reg, val);
    }

OUT:
    return len;
}

static ssize_t IP6103_pmic_i2c_debug_read(struct file *filp, char __user *to, size_t len, loff_t *ppos)
{
    unsigned int reg, val;

    printk("reg map: \n");
    for (reg = 0; reg < 0xC0; reg++)
    {
        val = 0xCF;
        IP6103_read_regs(reg, 1, &val);
        printk("reg 0x%02hhx: 0x%02hhx \n", reg, val);
    }

    return 0;
};

static const struct file_operations IP6103_pmic_i2c_debug_ops = {
    .open  = IP6103_pmic_i2c_debug_open,
    .write = IP6103_pmic_i2c_debug_write,
    .read  = IP6103_pmic_i2c_debug_read,
};

static bool is_volatile_reg(struct device *dev, unsigned int reg)
{
    return true;
}

static const struct regmap_config ip6103_regmap_config = {
    .reg_bits     = 8,
    .val_bits     = 8,
    .volatile_reg = is_volatile_reg,
    .max_register = IP6103_MAX_REGISTER,
    .cache_type   = REGCACHE_RBTREE,
};

static int IP6103_probe(struct i2c_client *i2c, const struct i2c_device_id *id)
{
    int ret = -ENOMEM;

    ip6103_dev = devm_kzalloc(&i2c->dev, sizeof(*ip6103_dev), GFP_KERNEL);
    if (ip6103_dev == NULL)
    {
        ip6103_err("icp probe kzalloc error\n");
        goto ERR_EXIT;
    }

    ip6103_dev->dev        = &i2c->dev;
    ip6103_dev->i2c_client = i2c;
    mutex_init(&(ip6103_dev->lock));

    i2c_set_clientdata(i2c, ip6103_dev);
    ip6103_dev->regmap = devm_regmap_init_i2c(i2c, &ip6103_regmap_config);
    if (IS_ERR(ip6103_dev->regmap))
    {
        ret = PTR_ERR(ip6103_dev->regmap);
        dev_err(&i2c->dev, "regmap initialization failed: %d\n", ret);
        goto FREE_MEM;
    }

    ip6103_dev->read_regs  = IP6103_read_regs;
    ip6103_dev->write_regs = IP6103_write_regs;

    debugfs_create_file("pmic_i2c", S_IFREG | S_IRUGO, NULL, NULL, &IP6103_pmic_i2c_debug_ops);

    return 0;
FREE_MEM:
    devm_kfree(&i2c->dev, ip6103_dev);
ERR_EXIT:
    return ret;
}

static int IP6103_remove(struct i2c_client *client)
{
    struct ip6103_dev *ip6103_dev;
    ip6103_dev = i2c_get_clientdata(client);

    if (ip6103_dev)
        kfree(ip6103_dev);

    return 0;
}

static const struct i2c_device_id IP6103_i2c_id[] = {{"IP6103", 0}, {}};

MODULE_DEVICE_TABLE(i2c, IP6103_i2c_id);

static struct i2c_driver IP6103_i2c_driver = {
    .driver =
        {
            .name  = "IP6103",
            .owner = THIS_MODULE,
        },
    .probe  = IP6103_probe,
    .remove = IP6103_remove,

    .id_table = IP6103_i2c_id,
};

static int __init IP6103_init(void)
{
    int ret = 0;
    ret     = i2c_add_driver(&IP6103_i2c_driver);
    if (ret != 0)
        pr_err("Failed to register I2C driver: %d\n", ret);

    return ret;
}
subsys_initcall(IP6103_init);

static void __exit IP6103_exit(void)
{
    i2c_del_driver(&IP6103_i2c_driver);
}

module_exit(IP6103_exit);

MODULE_DESCRIPTION("Elitechip IP6103 PMU driver");
