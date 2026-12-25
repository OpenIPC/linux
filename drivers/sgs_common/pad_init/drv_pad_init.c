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
#include <linux/moduleparam.h>
#include <linux/init.h>
#include <linux/sched.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <drv_types.h>
#include <drv_pad_init.h>
#include <drv_gpio.h>
#include <gpio.h>

#define PAD_INIT_DEBUG 0

#if PAD_INIT_DEBUG
#define pad_print(x, args...) \
    {                         \
        printk(x, ##args);    \
    }
#else
#define pad_print(x, args...) \
    {                         \
    }
#endif

#define PAD_INIT_NAME "schematic"

typedef struct
{
    u32 pad_index;
    u32 direction;
    u32 level_sta;
    u32 pull_sta;
    u32 drv_level;
} pad_init_info;

static u16            npad       = 0;
static pad_init_info *p_pad_init = NULL;

int drv_pad_init_active(void)
{
    return (p_pad_init) ? 1 : 0;
}
EXPORT_SYMBOL(drv_pad_init_active);

static int drv_pad_init_dts(void)
{
    u16 i = 0;
    pad_print("[%s][%d] *******************************\n", __FUNCTION__, __LINE__);
    for (i = 0; i < npad; i++)
    {
        pad_print("[%s][%d] (Pad_index, Direction, Level_State, Pull_State, Driving_Level) = (%d, %d, %d, %d, %d)\n",
                  __FUNCTION__, __LINE__, p_pad_init[i].pad_index, p_pad_init[i].direction, p_pad_init[i].level_sta,
                  p_pad_init[i].pull_sta, p_pad_init[i].drv_level);

        if (p_pad_init[i].direction == GPIO_DIR_OUT)
        {
            drv_gpio_pad_set((u8)p_pad_init[i].pad_index);
            if (p_pad_init[i].level_sta == GPIO_LEVEL_HIGH)
            {
                drv_gpio_set_high((u8)p_pad_init[i].pad_index);
            }
            else if (p_pad_init[i].level_sta == GPIO_LEVEL_LOW)
            {
                drv_gpio_set_low((u8)p_pad_init[i].pad_index);
            }
            else
            {
                drv_gpio_pad_oen((u8)p_pad_init[i].pad_index);
                pad_print("PAD%d is not set direction in pad_init\n", p_pad_init[i].pad_index);
            }
        }
        else if (p_pad_init[i].direction == GPIO_DIR_IN)
        {
            drv_gpio_pad_set((u8)p_pad_init[i].pad_index);
            drv_gpio_pad_odn((u8)p_pad_init[i].pad_index);
        }
        else
        {
            pad_print("PAD%d is not set to gpio mode\n", p_pad_init[i].pad_index);
        }

        if (p_pad_init[i].pull_sta == PAD_HIZ)
        {
            drv_gpio_pull_off((u8)p_pad_init[i].pad_index);
        }
        else if (p_pad_init[i].pull_sta == PAD_PULL_UP)
        {
            drv_gpio_pull_up((u8)p_pad_init[i].pad_index);
        }
        else if (p_pad_init[i].pull_sta == PAD_PULL_DOWN)
        {
            drv_gpio_pull_down((u8)p_pad_init[i].pad_index);
        }
        else
        {
            pad_print("PAD%d is in the default pull state\n", p_pad_init[i].pad_index);
        }

        if (p_pad_init[i].drv_level != PAD_DRV_DEFAULT)
        {
            drv_gpio_drv_set((u8)p_pad_init[i].pad_index, (u8)p_pad_init[i].drv_level);
        }
        else
        {
            pad_print("PAD%d is in the default driving level\n", p_pad_init[i].pad_index);
        }
    }
    pad_print("[%s][%d] *******************************\n", __FUNCTION__, __LINE__);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int drv_pad_init_suspend(struct device *dev)
{
    pad_print("%s\r\n", __FUNCTION__);
    return 0;
}

static int drv_pad_init_resume(struct device *dev)
{
    pad_print("%s\r\n", __FUNCTION__);
    drv_pad_init_dts();
    return 0;
}
#else
#define drv_pad_init_suspend NULL
#define drv_pad_init_resume  NULL
#endif

static int drv_pad_init_probe(struct platform_device *pdev)
{
    int ret   = 0;
    u16 n_pad = 0;

    ret = of_property_count_elems_of_size(pdev->dev.of_node, PAD_INIT_NAME, sizeof(pad_init_info));
    if (0 >= ret)
    {
        pad_print("[%s][%d] invalid dts of pad_init.schematic\n", __FUNCTION__, __LINE__);
        return -1;
    }

    n_pad = ret & 0xffff;

    p_pad_init = kmalloc(n_pad * sizeof(pad_init_info), GFP_KERNEL);
    if (NULL == p_pad_init)
    {
        pad_print("[%s][%d] kmalloc fail\n", __FUNCTION__, __LINE__);
        return -1;
    }

    ret = of_property_read_u32_array(pdev->dev.of_node, PAD_INIT_NAME, (u32 *)p_pad_init,
                                     n_pad * sizeof(pad_init_info) / sizeof(u32));
    if (ret)
    {
        pad_print("[%s][%d] of_property_read_u8_array fail\n", __FUNCTION__, __LINE__);
        kfree(p_pad_init);
        p_pad_init = NULL;
        return -1;
    }

    npad = n_pad;
    drv_pad_init_dts();
    return 0;
}

static int drv_pad_init_remove(struct platform_device *pdev)
{
    if (p_pad_init)
    {
        kfree(p_pad_init);
        p_pad_init = NULL;
    }
    return 0;
}

static const struct of_device_id pad_init_of_match[] = {
    {.compatible = "sgs,pad-init"},
    {},
};

static const struct dev_pm_ops pad_init_pm_ops = {
    .suspend_late = drv_pad_init_suspend,
    .resume_early = drv_pad_init_resume,
};

static struct platform_driver pad_init_driver = {
    .driver =
        {
            .name           = "pad_init",
            .owner          = THIS_MODULE,
            .of_match_table = pad_init_of_match,
            .pm             = &pad_init_pm_ops,
        },
    .probe  = drv_pad_init_probe,
    .remove = drv_pad_init_remove,
};

static int __init pad_init_init(void)
{
    return platform_driver_register(&pad_init_driver);
}

static void pad_init_exit(void)
{
    platform_driver_unregister(&pad_init_driver);
}

postcore_initcall_sync(pad_init_init);
module_exit(pad_init_exit);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("pad_init driver");
MODULE_LICENSE("GPL");
