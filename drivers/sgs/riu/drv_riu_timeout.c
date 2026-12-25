/*
 * drv_riu_timeout.c- Sgs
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

#include <linux/of.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_address.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include "ms_platform.h"
#include <hal_riu_timeout.h>

enum action_t
{
    ACTION_NONE   = 0x00,
    ACTION_PRINT  = 0x01,
    ACTION_BUG_ON = 0x02,
};

struct riu_timeout_t
{
    u8 action;

    struct hal_riu_timeout_t hal;
};

static struct riu_timeout_t riu_timeout;

static irqreturn_t sgs_riu_timeout_interrupt(int irq, void *dev_id)
{
    u64 base = *((u64 *)dev_id);

    struct riu_timeout_snapshot_t snapshot;

    hal_riu_timeout_get_snapshot(base, &snapshot);

    if (riu_timeout.action & ACTION_PRINT)
    {
        pr_alert("xiu timeout at bank 0x%04X offset 0x%02X\n", snapshot.bank, snapshot.offset);
    }
    if (riu_timeout.action & ACTION_BUG_ON)
    {
        BUG();
    }

    return IRQ_HANDLED;
}

static int sgs_riu_timeout_probe(struct platform_device *pdev)
{
    u32    i;
    int    ret;
    u32    num_reg  = 0;
    char **irq_name = 0;

    struct resource res;

    while (of_address_to_resource(pdev->dev.of_node, num_reg, &res) == 0)
    {
        num_reg++;
    }

    riu_timeout.hal.num_bank = num_reg;
    riu_timeout.hal.banks    = devm_kzalloc(&pdev->dev, num_reg * sizeof(u64), GFP_KERNEL);

    irq_name = devm_kzalloc(&pdev->dev, num_reg * sizeof(char *), GFP_KERNEL);

    for (i = 0; i < num_reg; i++)
    {
        ret = of_address_to_resource(pdev->dev.of_node, i, &res);
        if (ret == 0)
        {
            riu_timeout.hal.banks[i] = (u64)IO_ADDRESS(res.start);
        }
        else
        {
            return ret;
        }

        ret = of_irq_get(pdev->dev.of_node, i);
        if (ret <= 0)
        {
            return ret;
        }

        irq_name[i] = devm_kzalloc(&pdev->dev, 32 * sizeof(char), GFP_KERNEL);

        if (snprintf(irq_name[i], 32 * sizeof(char), "riu timeout %d", i) < 0)
        {
            printk(KERN_WARNING "%s set name fail\n", __FUNCTION__);
            irq_name[0] = '\0';
        }

        ret = request_irq(ret, sgs_riu_timeout_interrupt, IRQF_TRIGGER_HIGH, irq_name[i], &riu_timeout.hal.banks[i]);
        if (ret)
        {
            return ret;
        }
    }

    if (of_property_read_bool(pdev->dev.of_node, "print-on"))
    {
        riu_timeout.action = ACTION_PRINT;
    }

    if (of_property_read_bool(pdev->dev.of_node, "bug-on"))
    {
        riu_timeout.action |= ACTION_BUG_ON;
    }

    hal_riu_timeout_enable(&riu_timeout.hal);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int sgs_riu_timeout_resume(struct device *dev)
{
    hal_riu_timeout_enable(&riu_timeout.hal);
    return 0;
}
#else
#define sgs_riu_timeout_resume NULL
#endif

static const struct of_device_id riu_timeout_of_device_id[] = {{
                                                                   .compatible = "sgs,riu-timeout",
                                                               },
                                                               {}};
MODULE_DEVICE_TABLE(of, riu_timeout_of_device_id);

static const struct dev_pm_ops riu_timeout_dev_pm_ops = {
    .resume_noirq = sgs_riu_timeout_resume,
};

static struct platform_driver riu_timeout_platform_driver = {
    .driver =
        {
            .name           = "sgs,riu-timeout",
            .owner          = THIS_MODULE,
            .pm             = &riu_timeout_dev_pm_ops,
            .of_match_table = riu_timeout_of_device_id,
        },
    .probe = sgs_riu_timeout_probe,
};

static int __init sgs_riu_timeout_driver_init(void)
{
    return platform_driver_register(&riu_timeout_platform_driver);
}

core_initcall(sgs_riu_timeout_driver_init);
