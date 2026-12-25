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
#include <linux/dma-mapping.h>
#include <drv_voltage.h>
#include <cam_inter_os.h>

#define INTEROS_SC_L2R_CORE_VOLTAGE_SET 0xF1020000
#define INTEROS_SC_L2R_CORE_VOLTAGE_GET 0xF1020001

struct voltage_client
{
    const char *name;

    void *        share_virt;
    dma_addr_t    share_phys;
    struct device dev_core;
};

static u8 subsys_registered;

static struct bus_type sgs_voltage_subsys = {
    .name     = "voltage",
    .dev_name = "voltage",
};

static const char *voltage_demander_name[] = FOREACH_DEMANDER(GENERATE_STRING);

static ssize_t show_voltage_current(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8    i;
    int   ret;
    u64   resp;
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    struct voltage_client *client = dev_get_drvdata(dev);

    if (!client)
    {
        str += scnprintf(str, end - str, "%s\n", "get device data error\n");
        return (str - buf);
    }

    strncpy(client->share_virt, client->name, strnlen(client->name, cache_line_size()));

    ret = CamInterOsSignal(INTEROS_SC_L2R_CORE_VOLTAGE_GET, client->share_phys, VOLTAGE_DEMANDER_MAX, 0, &resp);
    if (ret)
    {
        str += scnprintf(str, end - str, "signal to voltage server error %d\n", ret);
        return (str - buf);
    }

    str += scnprintf(str, end - str, "%lld\n", resp);

    for (i = 0; i < VOLTAGE_DEMANDER_MAX; i++)
    {
        ret = CamInterOsSignal(INTEROS_SC_L2R_CORE_VOLTAGE_GET, client->share_phys, i, 0, &resp);
        if (ret)
        {
            str += scnprintf(str, end - str, "signal to voltage server error %d\n", ret);
            return (str - buf);
        }

        if (resp)
        {
            str += scnprintf(str, end - str, "    %-32s%lld\n", voltage_demander_name[i], resp);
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
    int ret;
    u32 mv = 0;

    struct voltage_client *client = dev_get_drvdata(dev);

    if (kstrtou32(buf, 0, &mv))
    {
        return count;
    }

    if (!client)
    {
        pr_err("[VOLTAGE CLIENT] device data is error\n");
        return count;
    }

    strncpy(client->share_virt, client->name, strnlen(client->name, cache_line_size()));

    ret = CamInterOsSignal(INTEROS_SC_L2R_CORE_VOLTAGE_SET, client->share_phys, VOLTAGE_DEMANDER_USER, mv, 0);
    if (ret)
    {
        pr_err("[VOLTAGE CLIENT] signal to voltage server failed %d\n", ret);
    }

    return count;
}
DEVICE_ATTR(voltage_current, 0644, show_voltage_current, store_voltage_current);

static int sgs_voltage_client_probe(struct platform_device *pdev)
{
    int ret;

    struct voltage_client *client;

    client = devm_kzalloc(&pdev->dev, sizeof(struct voltage_client), GFP_KERNEL);
    if (!client)
    {
        pr_err("[VOLTAGE CLIENT] alloc voltage_client failed\n");
        return -ENOMEM;
    }

    client->name = pdev->dev.of_node->name;

    if (!subsys_registered)
    {
        ret = subsys_system_register(&sgs_voltage_subsys, NULL);
        if (ret)
        {
            pr_err("[VOLTAGE CLIENT] register subsys system failed %d\n", ret);
            return ret;
        }
        subsys_registered = 1;
    }

    client->dev_core.kobj.name = client->name;
    client->dev_core.bus       = &sgs_voltage_subsys;

    dev_set_drvdata(&client->dev_core, client);

    ret = device_register(&client->dev_core);
    if (ret)
    {
        pr_err("[VOLTAGE CLIENT] register device failed %d\n", ret);
        return ret;
    }

    device_create_file(&client->dev_core, &dev_attr_voltage_current);

    client->share_virt = dma_alloc_coherent(&pdev->dev, cache_line_size(), &client->share_phys, GFP_KERNEL);

    if (!client->share_virt)
    {
        pr_err("[VOLTAGE CLIENT] alloc share memory failed\n");
        return -ENOMEM;
    }

    return 0;
}

static const struct of_device_id sgs_voltage_client_of_match_table[] = {
    {.compatible = "sgs,regulator-idac"}, {.compatible = "regulator-gpio"}, {}};
MODULE_DEVICE_TABLE(of, sgs_voltage_client_of_match_table);

static struct platform_driver sgs_voltage_client = {
    .probe = sgs_voltage_client_probe,
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "sgs-voltage-client",
            .of_match_table = sgs_voltage_client_of_match_table,
        },
};

module_platform_driver(sgs_voltage_client);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS DualOs Voltage Client");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:sgs-voltage-client");
