/*
 * ip6103_regulator.c- Sgs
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

#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/types.h>
#include <linux/string.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <asm/uaccess.h>
#include <linux/slab.h>
#include <linux/freezer.h>
#include <linux/wait.h>
#include <linux/power_supply.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/regulator/of_regulator.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/debugfs.h>
#include "suspend_info.h"
#include "ip6103.h"

struct IP6103_regulator
{
    int id;

    /* Regulator register address.*/
    u8 en_reg;
    u8 en_bit;

    u8 vout_reg_cache;
    u8 vout_reg;
    u8 vout_mask;
    u8 vout_shift;

    /* chip constraints on regulator behavior */
    int min_uv;
    int max_uv;
    int step_uv;

    int nsteps_reg;
    int nsteps_mask;
    int nsteps_uv;

    /* regulator specific turn-on delay */
    u16 delay;

    /* used by regulator core */
    struct regulator_desc desc;

    /* Device */
    struct device *dev;
};

#define IP6103_PWR_NUM 10

static struct of_regulator_match IP6103_regulator_matches[IP6103_PWR_NUM] = {
    {.name = "ddc0"}, {.name = "cpu_power"}, {.name = "ddc2"}, {.name = "ddc3"}, /*correspond pmic pin name buck4 */
    {.name = "ldo0"}, {.name = "ldo1"},      {.name = "ldo2"}, {.name = "ldo4"}, {.name = "ldo5"}, {.name = "ldo6"},
};

extern int IP6103_write_regs(unsigned int reg, unsigned short num, unsigned int *val);
extern int IP6103_read_regs(unsigned int reg, unsigned short num, unsigned int *val);

static int IP6103_set_voltage(struct regulator_dev *rdev, int min_uv, int max_uv, unsigned *selector)
{
    struct IP6103_regulator *ri   = rdev_get_drvdata(rdev);
    unsigned int             vsel = 0;
    unsigned int             val;

    if (ri == NULL)
    {
        return -1;
    }

    if ((min_uv < ri->min_uv) || (max_uv > ri->max_uv))
        return -EDOM;

    vsel = (min_uv - ri->min_uv + ri->step_uv / 2) / ri->step_uv;

    val = vsel;

    if (IP6103_write_regs(ri->vout_reg, 1, &val))
    {
        dev_err(ri->dev, "Error in writing the Voltage register\n");
        return -EDOM;
    }

    ri->vout_reg_cache = val;

    return 0;
}

static int IP6103_get_voltage(struct regulator_dev *rdev)
{
    struct IP6103_regulator *ri = rdev_get_drvdata(rdev);
    unsigned int             val;
    unsigned int             voltage = 0;

    if (ri == NULL)
    {
        return -1;
    }

    if (IP6103_read_regs(ri->vout_reg, 1, &val))
        return -1;

    voltage = ri->min_uv + val * ri->step_uv;
    if (voltage > ri->max_uv)
        voltage = ri->min_uv + ri->vout_reg_cache * ri->step_uv;

    return voltage;
}

static int IP6103_is_enabled(struct regulator_dev *rdev)
{
    return 1;
}

static struct regulator_ops IP6103_ops = {
    .set_voltage = IP6103_set_voltage,
    .get_voltage = IP6103_get_voltage,
    .is_enabled  = IP6103_is_enabled,
};

#define IP6103_rails(_name) "" #_name

#define IP6103_REG(_id, _en_reg, _en_bit, _vout_reg, _vout_mask, _vout_shift, _min_mv, _max_mv, _step_mv, _nsteps_reg, \
                   _nsteps_mask, _nsteps, _ops, _delay)                                                                \
    {                                                                                                                  \
        .en_reg = _en_reg, .en_bit = _en_bit, .vout_reg = _vout_reg, .vout_mask = _vout_mask,                          \
        .vout_shift = _vout_shift, .min_uv = _min_mv * 1000, .max_uv = _max_mv * 1000, .step_uv = _step_mv * 1000,     \
        .nsteps_reg = _nsteps_reg, .nsteps_mask = _nsteps_mask, .nsteps_uv = _nsteps, .delay = _delay,                 \
        .id   = IP6103_ID_##_id,                                                                                       \
        .desc = {                                                                                                      \
            .name       = IP6103_rails(_id),                                                                           \
            .id         = IP6103_ID_##_id,                                                                             \
            .n_voltages = _nsteps,                                                                                     \
            .ops        = &_ops,                                                                                       \
            .type       = REGULATOR_VOLTAGE,                                                                           \
            .owner      = THIS_MODULE,                                                                                 \
        },                                                                                                             \
    }

static struct IP6103_regulator IP6103_regulator[] = {
    IP6103_REG(ddc0, 0x20, 0, 0x21, 0x3E, 1, 600, 1375, 25, 0x22, 0xC0, 0x1F, IP6103_ops, 500),
    IP6103_REG(cpu_power, 0x20, 1, 0x28, 0x3E, 1, 650, 1375, 12.5, 0x29, 0xC0, 0x1F, IP6103_ops, 500),
    IP6103_REG(ddc2, 0x20, 2, 0x2F, 0x3E, 1, 600, 2175, 25, 0x30, 0xC0, 0x3F, IP6103_ops, 500),
    IP6103_REG(ddc3, 0x20, 3, 0x36, 0x3E, 1, 2200, 3500, 25, 0x37, 0xC0, 0x34, IP6103_ops, 500),
    IP6103_REG(ldo0, 0x40, 0, 0x42, 0x7F, 0, 700, 3400, 25, 0, 0, 0x6C, IP6103_ops, 500),
    IP6103_REG(ldo1, 0x40, 1, 0x44, 0x7F, 0, 700, 3400, 25, 0, 0, 0x6C, IP6103_ops, 500),
    IP6103_REG(ldo2, 0x40, 2, 0x46, 0x7F, 0, 700, 3400, 25, 0, 0, 0x6C, IP6103_ops, 500),
    IP6103_REG(ldo4, 0x40, 4, 0x4A, 0x7F, 0, 700, 3400, 25, 0, 0, 0x6C, IP6103_ops, 500),
    IP6103_REG(ldo5, 0x40, 5, 0x4C, 0x7F, 0, 700, 3400, 25, 0, 0, 0x6C, IP6103_ops, 500),
    IP6103_REG(ldo6, 0x40, 6, 0x4E, 0x7F, 0, 700, 3400, 25, 0, 0, 0x6C, IP6103_ops, 500),
};

static int icp_parse_dt_reg_data(struct platform_device *pdev)
{
    struct of_regulator_match *matches;
    int                        ret, count;
    struct device_node *       np, *regulators;

    matches = IP6103_regulator_matches;
    count   = ARRAY_SIZE(IP6103_regulator_matches);

    np         = pdev->dev.of_node;
    regulators = of_get_child_by_name(np, "regulators");
    if (!regulators)
    {
        dev_err(&pdev->dev, "regulator node not found\n");
        return -1;
    }

    ret = of_regulator_match(&pdev->dev, regulators, matches, count);
    of_node_put(regulators);
    if (ret < 0)
    {
        dev_err(&pdev->dev, "Error parsing regulator init data: %d\n", ret);
        return -1;
    }

    return 0;
}

static int IP6103_regulator_probe(struct platform_device *pdev)
{
    struct IP6103_regulator *ri = NULL;
    struct regulator_dev *   rdev;
    struct regulator_config  config = {};
    int                      i      = 0;

    icp_parse_dt_reg_data(pdev);
    for (i = 0; i < IP6103_PWR_NUM; i++)
    {
        ri            = &IP6103_regulator[i];
        ri->dev       = &pdev->dev;
        ri->desc.name = IP6103_regulator_matches[i].name;

        config.dev         = &pdev->dev;
        config.init_data   = IP6103_regulator_matches[i].init_data;
        config.driver_data = ri;
        config.of_node     = IP6103_regulator_matches[i].of_node;

        if (config.of_node)
        {
            rdev = devm_regulator_register(&pdev->dev, &ri->desc, &config);
        }
        else
        {
            printk("not found %s\n", IP6103_regulator_matches[i].name);
        }
    }

    suspend_info_set_pmic_type(PMIC_IP6103);

    return 0;
}

static int IP6103_regulator_remove(struct platform_device *pdev)
{
    struct regulator_dev *rdev = platform_get_drvdata(pdev);

    regulator_unregister(rdev);
    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int IP6103_regulator_suspend(struct platform_device *dev, pm_message_t state)
{
    return 0;
}

static int IP6103_regulator_resume(struct platform_device *pdev)
{
    return 0;
}

#endif

static const struct of_device_id IP1603_regulator_of_match_table[] = {
    {.compatible = "IP6103-regulator"},
    {},
};

static struct platform_driver IP6103_regulator_driver = {
    .driver =
        {
            .name           = "IP6103-regulator",
            .owner          = THIS_MODULE,
            .of_match_table = of_match_ptr(IP1603_regulator_of_match_table),
        },
    .probe  = IP6103_regulator_probe,
    .remove = IP6103_regulator_remove,
#ifdef CONFIG_PM_SLEEP
    .suspend = IP6103_regulator_suspend,
    .resume  = IP6103_regulator_resume,
#endif

};

static int __init IP6103_regulator_init(void)
{
    return platform_driver_register(&IP6103_regulator_driver);
}
subsys_initcall(IP6103_regulator_init);

static void __exit IP6103_regulator_exit(void)
{
    platform_driver_unregister(&IP6103_regulator_driver);
}
module_exit(IP6103_regulator_exit);

MODULE_DESCRIPTION("IP6103 R5T618 regulator driver");
MODULE_ALIAS("platform:IP6103618-regulator");
MODULE_LICENSE("GPL");
