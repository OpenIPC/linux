/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
 *
 */

#include <linux/module.h>
#include <linux/types.h>
#include <linux/of_platform.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>
#include <asm-generic/gpio.h>

#include <cam_os_wrapper.h>
#include <cam_os_util_list.h>
#include <drv_voltage.h>
#include <drv_voltage_internal.h>
#include <hal_idac.h>

struct idac_desc
{
    u32  gpio_pad;
    u32  resistor_ohm;
    u32  base_volt_uv;
    u32 *voltages;
    u32  n_voltages;

    const char *            name;
    struct hal_idac         hal;
    struct platform_device *pdev;
    struct voltage_core     handle;
    struct device           dev_core;
    struct regulator *      regulator;
};

static struct bus_type sgs_voltage_subsys = {
    .name     = "voltage",
    .dev_name = "voltage",
};

static const char *voltage_demander_name[] = FOREACH_DEMANDER(GENERATE_STRING);

static int of_get_idac_config(struct idac_desc *idac)
{
    int ret;

    struct device_node *np = idac->pdev->dev.of_node;

    ret = of_property_read_u32(np, "base-voltage", &idac->base_volt_uv);
    if (ret)
    {
        pr_err("[IDAC] get base-voltage failed %d", ret);
        return ret;
    }

    ret = of_property_read_u32(np, "gpio", &idac->gpio_pad);
    if (ret)
    {
        pr_err("[IDAC] get gpio failed %d\n", ret);
        return ret;
    }

    ret = of_property_read_u32(np, "sample-resistor", &idac->resistor_ohm);
    if (ret)
    {
        pr_err("[IDAC] get sample-resistor failed %d\n", ret);
        return ret;
    }

    return 0;
}

static int sgs_idac_get(struct voltage_core *core, u32 *mv)
{
    struct idac_desc *idac = container_of(core, struct idac_desc, handle);

    *mv = regulator_get_voltage(idac->regulator) / 1000;
    return 0;
}

static int sgs_idac_set(struct voltage_core *core, u32 mv)
{
    struct idac_desc *idac = container_of(core, struct idac_desc, handle);

    return regulator_set_voltage(idac->regulator, mv * 1000, mv * 1000);
}

static struct voltage_operations sgs_idac_ops = {
    .get = sgs_idac_get,
    .set = sgs_idac_set,
};

static int sgs_idac_get_voltage(struct regulator_dev *rdev)
{
    struct idac_desc *idac = rdev_get_drvdata(rdev);

    return hal_idac_get(&idac->hal) * 1000;
}

static int sgs_idac_set_voltage_step_by_step(struct hal_idac *hal, u32 mv)
{
    u8                i;
    u32               current_voltage;
    u32               current_index = 0;
    u32               target_index  = 0;
    struct idac_desc *idac          = CAM_OS_CONTAINER_OF(hal, struct idac_desc, hal);

    current_voltage = hal_idac_get(hal);

    for (i = 0; i < idac->n_voltages; i++)
    {
        if (idac->voltages[i] >= mv)
        {
            target_index = i;
            break;
        }
    }

    for (i = 0; i < idac->n_voltages; i++)
    {
        if (idac->voltages[i] >= current_voltage)
        {
            current_index = i;
            break;
        }
    }

    if (current_index < target_index)
    {
        for (i = current_index + 1; i <= target_index; i++)
        {
            hal_idac_set(hal, idac->voltages[i]);
            CamOsUsDelay(50);
        }
    }
    else
    {
        for (i = current_index - 1; i >= target_index; i--)
        {
            hal_idac_set(hal, idac->voltages[i]);
            CamOsUsDelay(50);
        }
    }

    return 0;
}

static int sgs_idac_set_voltage(struct regulator_dev *rdev, int min_uV, int max_uV, unsigned *selector)
{
    u8  i;
    u32 voltage;

    struct idac_desc *idac = rdev_get_drvdata(rdev);

    for (i = 0; i < idac->n_voltages; i++)
    {
        if (idac->voltages[i] >= (min_uV / 1000))
        {
            if (selector)
            {
                *selector = i;
            }
            voltage = idac->voltages[i];
            sgs_idac_set_voltage_step_by_step(&idac->hal, voltage);
            break;
        }
    }

    return 0;
}

static int sgs_idac_list_voltage(struct regulator_dev *rdev, unsigned selector)
{
    struct idac_desc *idac = rdev_get_drvdata(rdev);
    return idac->voltages[selector] * 1000;
}
static struct regulator_ops sgs_idac_regulator_ops = {
    .get_voltage  = sgs_idac_get_voltage,
    .set_voltage  = sgs_idac_set_voltage,
    .list_voltage = sgs_idac_list_voltage,
};

static ssize_t show_voltage_current(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8    i;
    u32   mv;
    u32 * demander;
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    struct idac_desc *idac = dev_get_drvdata(dev);

    if (!idac)
    {
        str += scnprintf(str, end - str, "%s\n", "get device data error");
        return (str - buf);
    }

    if (!drv_voltage_get(&idac->handle, &mv))
    {
        str += scnprintf(str, end - str, "%d\n", mv);
    }
    else
    {
        str += scnprintf(str, end - str, "get %s voltage failed\n", idac->name);
    }

    demander = drv_voltage_demander_get(&idac->handle);
    if (!demander)
    {
        str += scnprintf(str, end - str, "get %s demander voltage failed\n", idac->name);
    }

    for (i = 0; i < VOLTAGE_DEMANDER_MAX; i++)
    {
        if (demander[i])
        {
            str += scnprintf(str, end - str, "    %-32s%d\n", voltage_demander_name[i], demander[i]);
        }
        else
        {
            str += scnprintf(str, end - str, "    %-32s-\n", voltage_demander_name[i]);
        }
    }

    return (str - buf);
}

static ssize_t store_voltage_current(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    long              mv   = 0;
    struct idac_desc *idac = dev_get_drvdata(dev);

    if (kstrtol(buf, 0, &mv))
    {
        pr_err("[IDAC] invalid input: %s\n", buf);
        return count;
    }

    if (!idac)
    {
        pr_err("[IDAC] device data is error\n");
        return count;
    }

    drv_voltage_set(&idac->handle, VOLTAGE_DEMANDER_USER, mv);

    return count;
}
DEVICE_ATTR(voltage_current, 0644, show_voltage_current, store_voltage_current);

static ssize_t show_voltage_available(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8    i;
    u8    algn = 4;
    char *str  = buf;
    char *end  = buf + PAGE_SIZE;

    struct idac_desc *idac = dev_get_drvdata(dev);

    if (!idac)
    {
        str += scnprintf(str, end - str, "%s\n", "get device data error");
        return (str - buf);
    }

    for (i = 0; i < idac->n_voltages; i++)
    {
        str += scnprintf(str, end - str, "%4d ", idac->voltages[i]);
        if (((i % algn) == (algn - 1)) || (i == (idac->n_voltages - 1)))
        {
            str += scnprintf(str, end - str, "\n");
        }
    }

    return (str - buf);
}
DEVICE_ATTR(voltage_available, 0444, show_voltage_available, NULL);

static u8 subsys_registered;

static int sgs_idac_probe(struct platform_device *pdev)
{
    int ret;
    u32 init_uv;

    struct idac_desc *      idac;
    struct regulator_config config;
    struct regulator_dev *  rdev;
    struct regulator_desc * rdesc;

    idac = devm_kzalloc(&pdev->dev, sizeof(struct idac_desc), GFP_KERNEL);
    if (!idac)
    {
        pr_err("[IDAC] alloc idac_desc failed\n");
        return -ENOMEM;
    }

    idac->pdev = pdev;
    idac->name = pdev->dev.of_node->name;

    memset(&config, 0, sizeof(config));
    config.dev         = &pdev->dev;
    config.of_node     = pdev->dev.of_node;
    config.driver_data = idac;
    config.init_data   = of_get_regulator_init_data(&pdev->dev, pdev->dev.of_node, NULL);

    ret = of_get_idac_config(idac);
    if (ret)
    {
        pr_err("[IDAC] get idac device tree configuration failed %d\n", ret);
        return ret;
    }

    idac->hal.pad          = idac->gpio_pad;
    idac->hal.base_volt_mv = idac->base_volt_uv / 1000;
    idac->hal.resistor_ohm = idac->resistor_ohm;

    ret = gpio_request(idac->gpio_pad, idac->name);
    if (ret)
    {
        pr_err("[IDAC] request gpio %d failed %d\n", idac->gpio_pad, ret);
        return ret;
    }

    ret = gpio_export(idac->gpio_pad, 0);
    if (ret)
    {
        pr_err("[IDAC] export gpio %d failed %d\n", idac->gpio_pad, ret);
        return ret;
    }

    ret = gpio_direction_input(idac->gpio_pad);
    if (ret)
    {
        pr_err("[IDAC] set gpio %d to input failed %d\n", idac->gpio_pad, ret);
        return ret;
    }

    rdesc = devm_kzalloc(&pdev->dev, sizeof(struct regulator_desc), GFP_KERNEL);
    if (!rdesc)
    {
        pr_err("[IDAC] alloc regulator_desc failed\n");
        return -ENOMEM;
    }

    rdesc->name       = idac->name;
    rdesc->owner      = THIS_MODULE;
    rdesc->ops        = &sgs_idac_regulator_ops;
    rdesc->type       = REGULATOR_VOLTAGE;
    rdesc->n_voltages = hal_idac_get_n_volt(&idac->hal);

    idac->voltages = devm_kzalloc(&pdev->dev, rdesc->n_voltages * sizeof(u32), GFP_KERNEL);
    if (!idac->voltages)
    {
        pr_err("[IDAC] alloc volts_list failed\n");
        return -ENOMEM;
    }
    idac->n_voltages = rdesc->n_voltages;

    hal_idac_get_volts(&idac->hal, idac->voltages);

    rdev = devm_regulator_register(&pdev->dev, rdesc, &config);
    if (IS_ERR(rdev))
    {
        ret = PTR_ERR(rdev);
        pr_err("[IDAC] register regulator failed  %d\n", ret);
        return ret;
    }

    idac->regulator = regulator_get(&pdev->dev, idac->name);
    if (!idac->regulator)
    {
        pr_err("[IDAC] get regulator failed\n");
        return -EINVAL;
    }

    hal_idac_init(&idac->hal);

    idac->handle.ops    = &sgs_idac_ops;
    idac->handle.max_mv = rdev->constraints->max_uV / 1000;
    idac->handle.min_mv = rdev->constraints->min_uV / 1000;
    strncpy(idac->handle.name, idac->name, sizeof(idac->handle.name) - 1);
    ret = drv_voltage_register(&idac->handle);
    if (ret)
    {
        pr_err("[IDAC] register voltage core failed %d\n", ret);
        return ret;
    }

    ret = of_property_read_u32(pdev->dev.of_node, "init-voltage", &init_uv);
    if (!ret)
    {
        ret = drv_voltage_set(&idac->handle, VOLTAGE_DEMANDER_USER, init_uv / 1000);
        if (ret)
        {
            pr_err("[IDAC] set initial voltage failed %d\n", ret);
            return ret;
        }
    }

    ret = drv_voltage_sync(&idac->handle);
    if (ret)
    {
        pr_err("[IDAC] synchronize voltage failed %d\n", ret);
        return ret;
    }

    platform_set_drvdata(pdev, idac);

    if (!subsys_registered)
    {
        ret = subsys_system_register(&sgs_voltage_subsys, NULL);
        if (ret)
        {
            pr_err("[IDAC] register subsys system failed %d\n", ret);
            return ret;
        }
        subsys_registered = 1;
    }

    idac->dev_core.kobj.name = idac->name;
    idac->dev_core.bus       = &sgs_voltage_subsys;

    dev_set_drvdata(&idac->dev_core, idac);

    ret = device_register(&idac->dev_core);
    if (ret)
    {
        pr_err("[IDAC] register device failed %d\n", ret);
        return ret;
    }

    device_create_file(&idac->dev_core, &dev_attr_voltage_current);
    device_create_file(&idac->dev_core, &dev_attr_voltage_available);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int sgs_idac_suspend(struct platform_device *pdev, pm_message_t state)
{
    return 0;
}

static int sgs_idac_resume(struct platform_device *pdev)
{
    struct idac_desc *idac;

    idac = platform_get_drvdata(pdev);
    hal_idac_init(&idac->hal);

    return 0;
}
#endif /* CONFIG_PM_SLEEP */

static const struct of_device_id sgs_idac_of_match_table[] = {{.compatible = "sgs,regulator-idac"}, {}};
MODULE_DEVICE_TABLE(of, sgs_idac_of_match_table);

static struct platform_driver sgs_idac_driver = {
    .probe = sgs_idac_probe,
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "sgs-regulator-idac",
            .of_match_table = sgs_idac_of_match_table,
        },
#ifdef CONFIG_PM_SLEEP
    .suspend = sgs_idac_suspend,
    .resume  = sgs_idac_resume,
#endif
};

static int __init sgs_idac_driver_init(void)
{
    return platform_driver_register(&sgs_idac_driver);
}
subsys_initcall(sgs_idac_driver_init);

EXPORT_SYMBOL(drv_voltage_get_core);
EXPORT_SYMBOL(drv_voltage_get);
EXPORT_SYMBOL(drv_voltage_set);
EXPORT_SYMBOL(drv_voltage_sync);
EXPORT_SYMBOL(drv_voltage_get_max);
EXPORT_SYMBOL(drv_voltage_get_min);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS IDAC Regulator Driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:sgs-regulator-idac");
