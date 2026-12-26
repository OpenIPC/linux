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
#include <linux/slab.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/vmalloc.h>
#include <linux/regulator/consumer.h>
#include <linux/platform_device.h>
#include <cam_os_wrapper.h>
#include <cam_os_util_list.h>
#include <drv_voltage.h>
#include <drv_voltage_internal.h>

struct vid_desc
{
    const char *name;

    u32 *voltages;
    u32  n_voltages;

    struct list_head    list;
    struct device_node *node;
    struct voltage_core handle;
    struct device       dev_core;
    struct regulator *  regulator;
};

static struct bus_type sgs_voltage_subsys = {
    .name     = "voltage",
    .dev_name = "voltage",
};

static const char *voltage_demander_name[] = FOREACH_DEMANDER(GENERATE_STRING);

static int sgs_vid_get(struct voltage_core *core, u32 *mv)
{
    struct vid_desc *vid = container_of(core, struct vid_desc, handle);

    if (vid)
    {
        *mv = regulator_get_voltage(vid->regulator) / 1000;
    }
    return 0;
}

static int sgs_vid_set(struct voltage_core *core, u32 mv)
{
    struct vid_desc *vid = container_of(core, struct vid_desc, handle);

    return regulator_set_voltage(vid->regulator, 1000 * mv, 1000 * mv);
}

static ssize_t show_voltage_current(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8    i;
    u32   mv;
    u32 * demander;
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    struct vid_desc *vid = dev_get_drvdata(dev);

    if (!vid)
    {
        str += scnprintf(str, end - str, "%s\n", "get device data error");
        return (str - buf);
    }

    if (!drv_voltage_get(&vid->handle, &mv))
    {
        str += scnprintf(str, end - str, "%d\n", mv);
    }
    else
    {
        str += scnprintf(str, end - str, "get %s voltage failed\n", vid->name);
    }

    demander = drv_voltage_demander_get(&vid->handle);
    if (!demander)
    {
        str += scnprintf(str, end - str, "get %s demander voltage failed\n", vid->name);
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
    long             mv  = 0;
    struct vid_desc *vid = dev_get_drvdata(dev);

    if (kstrtol(buf, 0, &mv))
    {
        pr_err("[VID] invalid input: %s\n", buf);
        return count;
    }

    if (!vid)
    {
        pr_err("[VID] device data is error\n");
        return count;
    }

    drv_voltage_set(&vid->handle, VOLTAGE_DEMANDER_USER, mv);

    return count;
}
DEVICE_ATTR(voltage_current, 0644, show_voltage_current, store_voltage_current);

static ssize_t show_voltage_available(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8    i;
    u8    algn = 4;
    char *str  = buf;
    char *end  = buf + PAGE_SIZE;

    struct vid_desc *vid = dev_get_drvdata(dev);

    if (!vid)
    {
        str += scnprintf(str, end - str, "%s\n", "get device data error");
        return (str - buf);
    }

    for (i = 0; i < vid->n_voltages; i++)
    {
        str += scnprintf(str, end - str, "%4d ", vid->voltages[i]);
        if (((i % algn) == (algn - 1)) || (i == (vid->n_voltages - 1)))
        {
            str += scnprintf(str, end - str, "\n");
        }
    }

    return (str - buf);
}
DEVICE_ATTR(voltage_available, 0444, show_voltage_available, NULL);

static struct voltage_operations sgs_vid_ops = {
    .get = sgs_vid_get,
    .set = sgs_vid_set,
};

static int sgs_vid_init(void)
{
    int                     ret;
    struct device_node *    dn;
    struct platform_device *pdev;

    ret = subsys_system_register(&sgs_voltage_subsys, NULL);
    if (ret)
    {
        pr_err("[VID] register subsys system failed %d\n", ret);
        return ret;
    }

    for_each_compatible_node(dn, NULL, "regulator-gpio")
    {
        u32 i, j;
        u32 voltage;
        u32 init_uv;

        struct vid_desc *vid;

        vid = kzalloc(sizeof(struct vid_desc), GFP_KERNEL);
        if (!vid)
        {
            pr_err("[VID] alloc memory failed\n");
            return -ENOMEM;
        }

        vid->name = dn->name;
        vid->node = dn;
        pdev      = of_find_device_by_node(dn);
        if (!pdev)
        {
            pr_err("[VID] get platform device failed\n");
            return -EINVAL;
        }
        vid->regulator = regulator_get(&pdev->dev, dn->name);
        if (!vid->regulator)
        {
            pr_err("[VID] get regulator failed\n");
            return -EINVAL;
        }

        ret = of_property_count_u32_elems(dn, "states");
        if (ret < 0)
        {
            pr_err("[VID] get states count failed %d\n", ret);
            return ret;
        }

        vid->n_voltages = ret / 2;
        vid->voltages   = kzalloc(sizeof(u32) * ret * 2, GFP_KERNEL);
        if (!vid->voltages)
        {
            pr_err("[VID] alloc voltage list failed\n");
            return -ENOMEM;
        }

        for (i = 0; i < vid->n_voltages; i++)
        {
            ret = of_property_read_u32_index(dn, "states", i * 2, &vid->voltages[i]);
            if (ret)
            {
                pr_err("[VID] get states failed %d\n", ret);
                return ret;
            }
            vid->voltages[i] /= 1000;
        }

        for (i = 0; i < (vid->n_voltages - 1); i++)
        {
            for (j = 0; j < (vid->n_voltages - 1 - i); j++)
            {
                if (vid->voltages[j] > vid->voltages[j + 1])
                {
                    voltage              = vid->voltages[j + 1];
                    vid->voltages[j]     = vid->voltages[j + 1];
                    vid->voltages[j + 1] = voltage;
                }
            }
        }

        vid->handle.ops    = &sgs_vid_ops;
        vid->handle.max_mv = vid->voltages[vid->n_voltages - 1];
        vid->handle.min_mv = vid->voltages[0];
        strncpy(vid->handle.name, vid->name, sizeof(vid->handle.name));
        ret = drv_voltage_register(&vid->handle);
        if (ret)
        {
            pr_err("[VID] register voltage core failed %d\n", ret);
            return ret;
        }

        ret = of_property_read_u32(dn, "init-voltage", &init_uv);
        if (ret)
        {
            ret = of_property_read_u32(dn, "regulator-max-microvolt", &init_uv);
            if (ret)
            {
                pr_err("[VID] get initial voltage failed %d\n", ret);
                return ret;
            }
        }

        ret = drv_voltage_set(&vid->handle, VOLTAGE_DEMANDER_USER, init_uv / 1000);
        if (ret)
        {
            pr_err("[VID] set initial voltage failed %d\n", ret);
            return ret;
        }

        ret = drv_voltage_sync(&vid->handle);
        if (ret)
        {
            pr_err("[VID] synchronize voltage failed %d\n", ret);
            return ret;
        }

        vid->dev_core.kobj.name = dn->name;
        vid->dev_core.bus       = &sgs_voltage_subsys;
        dev_set_drvdata(&vid->dev_core, vid);

        ret = device_register(&vid->dev_core);
        if (ret)
        {
            pr_err("[VID] register device failed %d\n", ret);
            return ret;
        }

        device_create_file(&vid->dev_core, &dev_attr_voltage_current);
        device_create_file(&vid->dev_core, &dev_attr_voltage_available);
    }

    return 0;
}

subsys_initcall(sgs_vid_init);

EXPORT_SYMBOL(drv_voltage_get_core);
EXPORT_SYMBOL(drv_voltage_get);
EXPORT_SYMBOL(drv_voltage_set);
EXPORT_SYMBOL(drv_voltage_sync);
EXPORT_SYMBOL(drv_voltage_get_max);
EXPORT_SYMBOL(drv_voltage_get_min);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS Voltage VID Driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:sgs-voltage-vid");
