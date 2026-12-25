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
#include <drv_puse.h>
#include <gpio.h>
#include <padmux.h>

#define PADINFO_ENABLE 0

#if PADINFO_ENABLE
#define PAD_PRINT(x, args...) \
    {                         \
        printk(x, ##args);    \
    }
#else
#define PAD_PRINT(x, args...) \
    {                         \
    }
#endif

#define PADINFO_NAME "schematic"

typedef struct
{
    u32 padid;
    u32 mode;
    u32 puse;
} __attribute__((__packed__)) pad_info_t;

typedef struct
{
    u32 group;
    u32 mode;
} __attribute__((__packed__)) mode_info_t;

static int         pad_num = 0;
static pad_info_t *padinfo = NULL;

int drv_padmux_active(void)
{
    return (padinfo) ? 1 : 0;
}
EXPORT_SYMBOL(drv_padmux_active);

int drv_padmux_getpad(int puse)
{
    int i;

    if (MDRV_PUSE_NA == puse)
    {
        return PAD_UNKNOWN;
    }

    for (i = 0; i < pad_num; i++)
    {
        if (padinfo[i].puse == puse)
        {
            return padinfo[i].padid;
        }
    }
    return PAD_UNKNOWN;
}
EXPORT_SYMBOL(drv_padmux_getpad);

int drv_padmux_getmode(int puse)
{
    int i;

    if (MDRV_PUSE_NA == puse)
    {
        return PINMUX_FOR_UNKNOWN_MODE;
    }

    for (i = 0; i < pad_num; i++)
    {
        if (padinfo[i].puse == puse)
        {
            return padinfo[i].mode;
        }
    }
    return PINMUX_FOR_UNKNOWN_MODE;
}
EXPORT_SYMBOL(drv_padmux_getmode);

int drv_padmux_getpuse(int ip_index, int channel_index, int pad_index)
{
    int puse;
    puse = (ip_index) + (channel_index << 8) + (pad_index);
    return puse;
}
EXPORT_SYMBOL(drv_padmux_getpuse);
#ifdef CONFIG_SGS_GPIO
extern int drv_gpio_pad_val_set(u8 gpio_index, u32 pad_mode);
extern int drv_gpio_vol_val_set(u8 group, u32 mode);
static int drv_padmux_dts(struct device_node *np)
{
    int npad;

    npad = of_property_count_elems_of_size(np, PADINFO_NAME, sizeof(pad_info_t));
    if (0 >= npad)
    {
        PAD_PRINT("[%s][%d] invalid dts of padmux.schematic\n", __FUNCTION__, __LINE__);
        return -1;
    }
    padinfo = kmalloc(npad * sizeof(pad_info_t), GFP_KERNEL);
    if (NULL == padinfo)
    {
        PAD_PRINT("[%s][%d] kmalloc fail\n", __FUNCTION__, __LINE__);
        return -1;
    }
    if (of_property_read_u32_array(np, PADINFO_NAME, (u32 *)padinfo, npad * sizeof(pad_info_t) / sizeof(u32)))
    {
        PAD_PRINT("[%s][%d] of_property_read_u32_array fail\n", __FUNCTION__, __LINE__);
        kfree(padinfo);
        padinfo = NULL;
        return -1;
    }
    pad_num = npad;

    {
        int i;
        PAD_PRINT("[%s][%d] *******************************\n", __FUNCTION__, __LINE__);
        for (i = 0; i < pad_num; i++)
        {
            PAD_PRINT("[%s][%d] (PadId, Mode, Puse) = (%d, 0x%02x, 0x%08x)\n", __FUNCTION__, __LINE__, padinfo[i].padid,
                      padinfo[i].mode, padinfo[i].puse);
            drv_gpio_pad_val_set((u8)padinfo[i].padid & 0xFF, padinfo[i].mode);
        }
        PAD_PRINT("[%s][%d] *******************************\n", __FUNCTION__, __LINE__);
    }

    return 0;
}
#else
static int drv_padmux_dts(struct device_node *np)
{
    printk("TODO: [%s][%d]Implement padmux driver in GPIO driver\n", __FUNCTION__, __LINE__);
    return 0;
}
#endif

#ifdef CONFIG_PM
static int drv_padmux_suspend(struct device *dev)
{
    PAD_PRINT("%s\r\n", __FUNCTION__);
    if (padinfo)
    {
        kfree(padinfo);
        padinfo = NULL;
    }
    return 0;
}

static int drv_padmux_resume(struct device *dev)
{
    PAD_PRINT("%s\r\n", __FUNCTION__);
    drv_padmux_dts(dev->of_node);
    return 0;
}
#else
#define drv_padmux_suspend NULL
#define drv_padmux_resume  NULL
#endif

static int drv_padmux_probe(struct platform_device *pdev)
{
    drv_padmux_dts(pdev->dev.of_node);
    return 0;
}

static const struct of_device_id padmux_of_match[] = {
    {.compatible = "sgs,padmux"},
    {},
};

static const struct dev_pm_ops padmux_pm_ops = {
    .suspend_late = drv_padmux_suspend,
    .resume_early = drv_padmux_resume,
};

static struct platform_driver padmux_driver = {
    .driver =
        {
            .name           = "padmux",
            .owner          = THIS_MODULE,
            .of_match_table = padmux_of_match,
            .pm             = &padmux_pm_ops,
        },
    .probe = drv_padmux_probe,
};

static int __init drv_padmux_init(void)
{
    return platform_driver_register(&padmux_driver);
}

static void drv_padmux_exit(void)
{
    platform_driver_unregister(&padmux_driver);
}

postcore_initcall_sync(drv_padmux_init);
module_exit(drv_padmux_exit);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("padmux driver");
MODULE_LICENSE("GPL");
