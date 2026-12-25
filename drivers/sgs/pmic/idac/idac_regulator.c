/*
 * idac_regulator.c- Sgs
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

#include <linux/kernel.h>
#include <linux/vmalloc.h>
#include <linux/of.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/gpio.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/platform_device.h>
#include "registers.h"
#include "ms_platform.h"
#include "cam_os_wrapper.h"
#include "cam_inter_os.h"
#include "drv_dualos.h"
#include "voltage_ctrl.h"
#include "voltage_ctrl_demander.h"
#include "voltage_request_init.h"
#include <linux/mfd/syscon.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>
#include <linux/debugfs.h>

#define VOLCTRL_DEBUG 0

#if VOLCTRL_DEBUG
#define VOLCTRL_DBG(fmt, arg...) printk(KERN_INFO fmt, ##arg)
#else
#define VOLCTRL_DBG(fmt, arg...)
#endif
#define VOLCTRL_ERR(fmt, arg...) printk(KERN_ERR fmt, ##arg)

struct idac_regulator_info
{
    char name[32];
    int  idac_base_voltage;
    int  min_uV;
    int  max_uV;
    int  current_voltage;
    int  gpio;
};

enum
{
    IDAC_CPU_POWER,
    IDAC_CORE_POWER,
};

#define IDAC_PWR_NUM 2

static struct of_regulator_match idac_regulator_matches[IDAC_PWR_NUM] = {
    {.name = "cpu_power"},
    {.name = "core_power"},
};

struct regulator_desc idac_regulator_desc[IDAC_PWR_NUM] = {};

int idac_regulator_set_voltage(struct regulator_dev *rdev, int min_uV, int max_uV, unsigned *selector)
{
    struct idac_regulator_info *idac_regulator_info = rdev_get_drvdata(rdev);
    int                         id                  = rdev->desc->id;
    char *                      name                = NULL;
    int                         idac_base_voltage   = 0;
    int                         mV                  = 0;
    int                         ret                 = -1;

    if (idac_regulator_info == NULL)
    {
        printk("ERR:%s no found  regulator\n", __func__);
        goto err;
    }

    idac_base_voltage = idac_regulator_info->idac_base_voltage;

    if (id == IDAC_CPU_POWER)
    {
        name = "cpu_power";
    }
    else if (id == IDAC_CORE_POWER)
    {
        name = "core_power";
    }
    else
    {
        printk("ERR:%s id is no correspind regulator\n", __func__);
        goto err;
    }

    mV = max_uV / 1000;
    idac_set_voltage(name, idac_base_voltage, mV);

    ret = 0;
err:

    return ret;
}

static int idac_regulator_get_voltage(struct regulator_dev *rdev)
{
    struct idac_regulator_info *idac_regulator_info = rdev_get_drvdata(rdev);
    int                         id                  = rdev->desc->id;
    char *                      name                = NULL;
    int                         idac_base_voltage   = 0;
    int                         current_voltage     = -1;

    if (idac_regulator_info == NULL)
    {
        printk("ERR:%s no found  regulator\n", __func__);
        goto err;
    }

    idac_base_voltage = idac_regulator_info->idac_base_voltage;

    if (id == IDAC_CPU_POWER)
    {
        name = "cpu_power";
    }
    else if (id == IDAC_CORE_POWER)
    {
        name = "core_power";
    }
    else
    {
        printk("ERR:%s id is no correspind regulator\n", __func__);
        goto err;
    }

    if (idac_get_voltage(name, idac_base_voltage, &current_voltage))
    {
        printk("[Core Voltage] %s: voltage get fail (%s)\n", __FUNCTION__, name);
        return -EIO;
    }

    current_voltage = current_voltage * 1000; /*mV -> uV*/
err:

    return current_voltage;
}

static int idac_regulator_is_enabled(struct regulator_dev *rdev)
{
    return 1;
}

static const struct regulator_ops idac_regulator_ops = {
    .set_voltage = idac_regulator_set_voltage,
    .get_voltage = idac_regulator_get_voltage,
    .is_enabled  = idac_regulator_is_enabled,
};

static int icp_parse_dt_reg_data(struct platform_device *pdev)
{
    struct of_regulator_match *matches;
    int                        ret, count;
    struct device_node *       np, *regulators;

    matches = idac_regulator_matches;
    count   = ARRAY_SIZE(idac_regulator_matches);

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

static int idac_get_gpio(int gpio_vid_pin)
{
    char name[10];
    int  ret;

    sprintf(name, "vid%d", gpio_vid_pin);
    printk("%s %d  vid_pin = %d\n", __func__, __LINE__, gpio_vid_pin);

    ret = gpio_request(gpio_vid_pin, (const char *)name);
    if (ret)
        goto voltage_get_gpio_err;
    gpio_export(gpio_vid_pin, 0);
    gpio_direction_input(gpio_vid_pin);

    printk("%s %d  name  = %s\n", __func__, __LINE__, name);
    /* idac - set gpio to analog mode for idac control */
    if (0 != idac_set_gpio_analog_mode(gpio_vid_pin))
        goto voltage_get_gpio_err;

    return 0;

voltage_get_gpio_err:
    return -1;
}

static int sgs_voltage_ctrl_probe(struct platform_device *pdev)
{
    struct device_node *        np                  = pdev->dev.of_node;
    struct regulator_config     regulator_config    = {};
    struct regulator_dev *      rdev                = NULL;
    struct idac_regulator_info *idac_regulator_info = NULL;
    int                         idac_base_voltage   = 0;
    int                         gpio_vid_pin        = 0;
    int                         i                   = 0;
    int                         ret                 = 0;

    idac_regulator_info = devm_kcalloc(&pdev->dev, 1, sizeof(struct idac_regulator_info), GFP_KERNEL);
    if (idac_regulator_info == NULL)
    {
        printk("%s %d: alloc memory fail\n", __func__, __LINE__);
        return -1;
    }

    icp_parse_dt_reg_data(pdev);
    if (0 != of_property_read_u32(np, "base_voltage", &idac_base_voltage))
    {
        printk("[Voltage] %s: base_voltage is null\n", __FUNCTION__);
        goto error;
    }

    if (0 != of_property_read_u32(np, "vid_gpio", &gpio_vid_pin))
    {
        printk("[Voltage] %s: vid_gpio is null\n", __FUNCTION__);
        goto error;
    }

    for (i = 0; i < IDAC_PWR_NUM; i++)
    {
        idac_regulator_info->idac_base_voltage = idac_base_voltage;
        idac_regulator_info->gpio              = gpio_vid_pin;

        idac_regulator_desc[i].type                     = REGULATOR_VOLTAGE;
        idac_regulator_desc[i].owner                    = THIS_MODULE;
        idac_regulator_desc[i].id                       = i;
        idac_regulator_desc[i].name                     = idac_regulator_matches[i].name;
        idac_regulator_desc[i].ops                      = &idac_regulator_ops;
        idac_regulator_desc[i].continuous_voltage_range = true;

        regulator_config.dev          = &pdev->dev;
        regulator_config.init_data    = idac_regulator_matches[i].init_data;
        regulator_config.driver_data  = idac_regulator_info;
        regulator_config.dev->of_node = pdev->dev.of_node;
        regulator_config.of_node      = idac_regulator_matches[i].of_node;

        if (regulator_config.of_node)
        {
            idac_get_gpio(idac_regulator_info->gpio);
            idac_init_one(idac_regulator_desc[i].name);
            rdev = devm_regulator_register(&pdev->dev, &idac_regulator_desc[i], &regulator_config);
        }

        if (IS_ERR(rdev))
        {
            printk("%s %d: fail to register %s regulator\n", __func__, __LINE__, idac_regulator_desc[i].name);
            ret = PTR_ERR(rdev);
            goto error;
        }
    }

    return 0;
error:
    kfree(idac_regulator_info);

    return -1;
}

static const struct of_device_id sgs_voltage_ctrl_of_match_table[] = {{.compatible = "sgs,voltage-idac-regulator"}, {}};
MODULE_DEVICE_TABLE(of, sgs_voltage_ctrl_of_match_table);

static struct platform_driver sgs_voltage_ctrl_driver = {
    .probe = sgs_voltage_ctrl_probe,
    .driver =
        {
            .name           = "sgs,voltage-idac-regulator",
            .owner          = THIS_MODULE,
            .of_match_table = sgs_voltage_ctrl_of_match_table,
        },
};

builtin_platform_driver(sgs_voltage_ctrl_driver);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS Voltage Control Driver");
MODULE_LICENSE("GPL v2");
