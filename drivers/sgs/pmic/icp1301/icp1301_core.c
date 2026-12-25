/*
 * icp1301_core.c- Sgs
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
#include "icp1301.h"

typedef struct
{
    unsigned int reg;
    unsigned int val;
} icp_reg_val_struct;

struct icp_dev *icp1301_dev;

int icp_write_regs(unsigned int reg, unsigned short num, unsigned int *val)
{
    int i;
    int ret = 0;

    if (icp1301_dev)
    {
        mutex_lock(&icp1301_dev->lock);
        for (i = 0; i < num; i++)
        {
            if (regmap_write(icp1301_dev->regmap, reg + i, val[i]))
            {
                icp_err("%s err\n", __func__);
                ret = -1;
                break;
            }
        }
        mutex_unlock(&icp1301_dev->lock);
    }
    return ret;
}

EXPORT_SYMBOL(icp_write_regs);

int icp_read_regs(unsigned int reg, unsigned short num, unsigned int *val)
{
    int i;
    int ret = 0;

    if (icp1301_dev)
    {
        mutex_lock(&icp1301_dev->lock);
        for (i = 0; i < num; i++)
        {
            if (regmap_read(icp1301_dev->regmap, reg + i, &val[i]))
            {
                icp_err("%s err\n", __func__);
                ret = -1;
                break;
            }
        }
        mutex_unlock(&icp1301_dev->lock);
    }
    return ret;
}
EXPORT_SYMBOL(icp_read_regs);

static int icp1301_pmic_i2c_debug_open(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t icp1301_pmic_i2c_debug_write(struct file *file, const char __user *data, size_t len, loff_t *ppos)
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
        icp_write_regs(reg, 1, &val);
    }
    else if (ret == 1)
    {
        val = 0xcc;
        icp_read_regs(reg, 1, &val);
        printk("[0x%hhx]val=0x%x\n", reg, val);
    }

OUT:
    return len;
}

static ssize_t icp1301_pmic_i2c_debug_read(struct file *filp, char __user *to, size_t len, loff_t *ppos)
{
    unsigned int reg, val;

    printk("reg map: \n");
    for (reg = 0; reg < 0xC0; reg++)
    {
        val = 0xCF;
        icp_read_regs(reg, 1, &val);
        printk("reg 0x%02hhx: 0x%02hhx \n", reg, val);
    }

    return 0;
};

static const struct file_operations icp1301_pmic_i2c_debug_fops = {
    .open  = icp1301_pmic_i2c_debug_open,
    .write = icp1301_pmic_i2c_debug_write,
    .read  = icp1301_pmic_i2c_debug_read,
};

static bool is_volatile_reg(struct device *dev, unsigned int reg)
{
    return true;
}

static const struct regmap_config icp_regmap_config = {
    .reg_bits     = 8,
    .val_bits     = 8,
    .volatile_reg = is_volatile_reg,
    .max_register = ICP1301_MAX_REGISTER,
    .cache_type   = REGCACHE_RBTREE,
};

static int icp_i2c_probe(struct i2c_client *i2c, const struct i2c_device_id *id)
{
    int ret = -ENOMEM;

    icp1301_dev = devm_kzalloc(&i2c->dev, sizeof(*icp1301_dev), GFP_KERNEL);
    if (icp1301_dev == NULL)
    {
        icp_err("icp probe kzalloc error\n");
        goto ERR_EXIT;
    }

    icp1301_dev->dev        = &i2c->dev;
    icp1301_dev->i2c_client = i2c;
    mutex_init(&(icp1301_dev->lock));

    i2c_set_clientdata(i2c, icp1301_dev);
    icp1301_dev->regmap = devm_regmap_init_i2c(i2c, &icp_regmap_config);
    if (IS_ERR(icp1301_dev->regmap))
    {
        ret = PTR_ERR(icp1301_dev->regmap);
        dev_err(&i2c->dev, "regmap initialization failed: %d\n", ret);
        goto FREE_MEM;
    }

    icp1301_dev->read_regs  = icp_read_regs;
    icp1301_dev->write_regs = icp_write_regs;

    debugfs_create_file("pmic_i2c", S_IFREG | S_IRUGO, NULL, NULL, &icp1301_pmic_i2c_debug_fops);
    return 0;
FREE_MEM:
    devm_kfree(&i2c->dev, icp1301_dev);
ERR_EXIT:
    return ret;
}

static int icp_i2c_remove(struct i2c_client *client)
{
    struct icp_dev *icp1301_dev;
    icp1301_dev = i2c_get_clientdata(client);

    if (icp1301_dev)
        kfree(icp1301_dev);

    return 0;
}

static const struct of_device_id icp_of_match[] = {
    {
        .compatible = "ly,icp1301_i2c",
    },
    {},
};

static const struct i2c_device_id icp_i2c_id[] = {{"ICP1301", 0}, {}};

static struct i2c_driver icp_i2c_driver = {
    .driver =
        {
            .name           = "icp1301_i2c",
            .of_match_table = of_match_ptr(icp_of_match),
        },
    .probe    = icp_i2c_probe,
    .remove   = icp_i2c_remove,
    .id_table = icp_i2c_id,
};

static int __init icp_i2c_init(void)
{
    int ret = 0;

    ret = i2c_add_driver(&icp_i2c_driver);

    printk("%s %d ret = %d\n", __func__, __LINE__, ret);

    return ret;
}
/* init early so consumer devices can complete system boot */
subsys_initcall(icp_i2c_init);

MODULE_AUTHOR("laiyuanren");
MODULE_DESCRIPTION("ICP1301 PMIC Driver");
MODULE_LICENSE("GPL");
