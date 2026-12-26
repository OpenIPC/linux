/*
 * mdrv_wdt.c- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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
#include <linux/timer.h>
#include <linux/miscdevice.h>
#include <linux/watchdog.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/clk.h>
#include <linux/uaccess.h>
#include <linux/io.h>
#include <linux/cpufreq.h>
#include <linux/slab.h>
#include <linux/err.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/clk-provider.h>
#include <linux/cdev.h>
#include <linux/fs.h>
#include <watchdog_pretimeout.h>
#ifdef CONFIG_SS_DUALOS
#include <drv_dualos.h>
#include <cam_inter_os.h>
#endif
#include <drv_camclk_Api.h>
#include <registers.h>
#include <ms_msys.h>
#include <ms_types.h>
#include <ms_platform.h>
#include <mdrv_wdt.h>

// #define OPEN_WDT_DEBUG

#ifdef OPEN_WDT_DEBUG // switch printk
#define wdt_dbg printk
#else
#define wdt_dbg(...)
#endif
#define wdt_err                      printk
#define OPTIONS                      (WDIOF_SETTIMEOUT | WDIOF_KEEPALIVEPING | WDIOF_PRETIMEOUT | WDIOF_MAGICCLOSE)
#define CONFIG_WATCHDOG_DEFAULT_TIME (10) /* seconds */

static bool start_on_boot = true;
module_param(start_on_boot, bool, 0444);
MODULE_PARM_DESC(start_on_boot, "Start the watchdog at boot; the kernel pings it until /dev/watchdog is opened");

struct sstar_wdt
{
    u32                     irq;
    struct device *         dev;
    struct watchdog_device *wdd;
    spinlock_t              lock;
    u32                     clock;
    phys_addr_t             reg_base;
#ifdef CONFIG_PM_SLEEP
    u8 opened;
#endif
    unsigned int margin;      /* seconds */
    unsigned int max_timeout; /* seconds */
#ifdef CONFIG_SSTAR_WATCHDOG_GOV
    dev_t                  dev_t;
    struct cdev            cdev;
    struct device *        wdt_dev;
    struct file_operations ops;
    struct fasync_struct * async_queue;
#endif
};

#ifdef CONFIG_SSTAR_WATCHDOG_GOV
static struct class *sstar_class;
#endif

#ifdef CONFIG_SS_DUALOS
static int        wdt_disable_rtos = 0;
static int __init wdt_disable_rtos_func(char *str)
{
    wdt_disable_rtos = simple_strtol(str, NULL, 10);
    return 0;
}
early_param("disable_rtos", wdt_disable_rtos_func);
static int write_riu_via_rtos(u32 addr, u16 val)
{
    rtkinfo_t *rtk = NULL;

    rtk = get_rtkinfo();
    if (rtk)
    {
        snprintf(rtk->sbox, sizeof(rtk->sbox), "regset 0x%08X 0x%04X", (u32)addr, val);
        CamInterOsSignal(INTEROS_SC_L2R_RTK_CLI, 0, 0, 0, NULL);
    }
    else
    {
        pr_warn("[WatchDog] Get RTOS handle fail\n");
    }

    return 0;
}
#endif

static u32 __sstar_wdt_get_clk_rate(struct sstar_wdt *wdt)
{
#ifdef CONFIG_CAM_CLK
    u32 WdtClk = 0;
#else
    struct clk *   clk;
    struct clk_hw *clk_hw;
#endif
    u8  i;
    u8  num;
    u32 rate = 0;
    u32 pare_rate;

#ifdef CONFIG_CAM_CLK
    of_property_read_u32_index(wdt->dev.of_node, "camclk", 0, &(WdtClk));
    if (!WdtClk)
    {
        printk(KERN_DEBUG "[%s] Fail to get clk!\n", __func__);
    }
    else
    {
        rate = CamClkRateGet(WdtClk);
    }
#else
    clk = of_clk_get(wdt->dev->of_node, 0);
    if (IS_ERR(clk))
    {
        return 0;
    }

    num = clk_hw_get_num_parents(__clk_get_hw(clk));
    for (i = 0; i < num; i++)
    {
        clk_hw    = clk_hw_get_parent_by_index(__clk_get_hw(clk), i);
        pare_rate = (u32)clk_get_rate(clk_hw->clk);
        if (i == 0)
        {
            rate = pare_rate;
        }
        else
        {
            rate = min(rate, pare_rate);
        }
    }

    if (clk_set_rate(clk, rate))
    {
        rate = 0;
    }

    clk_put(clk);
#endif
    return rate;
}

static void check_osc_clk(struct sstar_wdt *wdt)
{
    wdt->clock = __sstar_wdt_get_clk_rate(wdt);
    if (wdt->clock == 0)
    {
        wdt->clock = OSC_CLK_12000000;
        wdt_dbg("clk=%d\n", wdt->clock);
    }
}

static void __sstar_wdt_stop(struct sstar_wdt *wdt)
{
    wdt_dbg("[WatchDog] stop watchdog\n");
    OUTREG16(wdt->reg_base + WDT_WDT_CLR, 0);
    OUTREG16(wdt->reg_base + WDT_MAX_PRD_H, 0x0000);
    OUTREG16(wdt->reg_base + WDT_MAX_PRD_L, 0x0000);
}

static int sstar_wdt_stop(struct watchdog_device *wdd)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    spin_lock(&wdt->lock);
    __sstar_wdt_stop(wdt);
#ifdef CONFIG_PM_SLEEP
    wdt->opened = 0;
#endif
    spin_unlock(&wdt->lock);

    return 0;
}

static void __sstar_wdt_start(struct sstar_wdt *wdt, u32 launch_time)
{
    wdt_dbg("[WatchDog] start watchdog\n");

    OUTREG16(wdt->reg_base + WDT_INTR_PERIOD, 0xFFFF);

    OUTREG16(wdt->reg_base + WDT_WDT_CLR, CLEAR_WDT);
    if (launch_time > wdt->max_timeout)
    {
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_H, (((wdt->clock * wdt->max_timeout) >> 16) & 0xFFFF));
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_L, ((wdt->clock * wdt->max_timeout) & 0xFFFF));
    }
    else
    {
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_H, (((wdt->clock * launch_time) >> 16) & 0xFFFF));
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_L, ((wdt->clock * launch_time) & 0xFFFF));
    }
}

static int sstar_wdt_start(struct watchdog_device *wdd)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    spin_lock(&wdt->lock);

    __sstar_wdt_stop(wdt);
    __sstar_wdt_start(wdt, wdt->margin);

#ifdef CONFIG_PM_SLEEP
    wdt->opened = 1;
#endif
    spin_unlock(&wdt->lock);
    return 0;
}

static int sstar_wdt_set_timeout(struct watchdog_device *wdd, unsigned int timeout)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    wdt_dbg("[WatchDog] set watchdog timeout to %d\n", timeout);
    if (timeout < 5)
        timeout = 5;

    spin_lock(&wdt->lock);
    wdt->margin  = timeout;
    wdd->timeout = timeout;
    if (timeout > wdt->max_timeout)
    {
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_H, (((wdt->clock * wdt->max_timeout) >> 16) & 0xFFFF));
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_L, ((wdt->clock * wdt->max_timeout) & 0xFFFF));
    }
    else
    {
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_H, (((wdt->clock * wdt->margin) >> 16) & 0xFFFF));
        OUTREG16(wdt->reg_base + WDT_MAX_PRD_L, ((wdt->clock * wdt->margin) & 0xFFFF));
    }
    spin_unlock(&wdt->lock);

    return 0;
}

static int sstar_wdt_set_pretimeout(struct watchdog_device *wdd, unsigned int timeout)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    wdt_dbg("[WatchDog] set watchdog pretimeout to %d\n", timeout);

    spin_lock(&wdt->lock);
    wdd->pretimeout = timeout;
    OUTREG16(wdt->reg_base + WDT_INTR_PERIOD, (((wdt->clock * timeout) >> 16) & 0xFFFF));
    spin_unlock(&wdt->lock);

    return 0;
}

static int sstar_wdt_ping(struct watchdog_device *wdd)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    /* Ping the WDT */
#ifdef CONFIG_SS_DUALOS
    if (!wdt_disable_rtos)
    {
        // write_riu_via_rtos(BASE_REG_WDT_PA + WDT_MAX_PRD_H, (((g_u32Clock*tmr_margin)>>16) & 0xFFFF));
        // write_riu_via_rtos(BASE_REG_WDT_PA + WDT_MAX_PRD_L, ((g_u32Clock*tmr_margin) & 0xFFFF));
        write_riu_via_rtos(BASE_REG_WDT_PA + WDT_WDT_CLR, CLEAR_WDT);
        spin_lock(&wdt->lock);
    }
    else
#endif
    {
        spin_lock(&wdt->lock);
        // OUTREG16(BASE_REG_WDT_PA + WDT_MAX_PRD_H, (((g_u32Clock*tmr_margin)>>16) & 0xFFFF));
        // OUTREG16(BASE_REG_WDT_PA + WDT_MAX_PRD_L, ((g_u32Clock*tmr_margin) & 0xFFFF));
        OUTREG16(wdt->reg_base + WDT_WDT_CLR, CLEAR_WDT);
    }

    spin_unlock(&wdt->lock);
    wdt_dbg("[WatchDog] watchdog ping margin %d\n", wdt->margin);

    return 0;
}

static int sstar_wdt_set_heartbeat(struct watchdog_device *wdd, unsigned int timeout)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    if (timeout < 1)
        return -EINVAL;

    wdt_dbg("[WatchDog] set watchdog heartbeat\n");

    OUTREG16(wdt->reg_base + WDT_WDT_CLR, CLEAR_WDT);

    wdd->timeout = timeout;

    return 0;
}

static irqreturn_t sstar_wdt_interrupt(int irq, void *dev_id)
{
    struct sstar_wdt *wdt = (struct sstar_wdt *)dev_id;

    watchdog_notify_pretimeout(wdt->wdd);

    return IRQ_HANDLED;
}

static const struct watchdog_info sstar_wdt_ident = {
    .options          = OPTIONS,
    .firmware_version = 0,
    .identity         = "SSTAR Watchdog",
};

static struct watchdog_ops sstar_wdt_ops = {
    .owner          = THIS_MODULE,
    .start          = sstar_wdt_start,
    .stop           = sstar_wdt_stop,
    .set_timeout    = sstar_wdt_set_timeout,
    .set_pretimeout = sstar_wdt_set_pretimeout,
    .ping           = sstar_wdt_ping,
};

#ifdef CONFIG_SSTAR_WATCHDOG_GOV
static void sstar_wdt_pretimeout(struct watchdog_device *wdd)
{
    struct sstar_wdt *wdt = watchdog_get_drvdata(wdd);

    wdt_dbg("sstar watchdog%d: pretimeout event\n", wdd->id);
    kill_fasync(&wdt->async_queue, SIGIO, POLL_IN);
}

static struct watchdog_governor sstar_watchdog_gov = {
    .name       = "sstar",
    .pretimeout = sstar_wdt_pretimeout,
};

static int sstar_watchdog_fasync(int fd, struct file *file, int on)
{
    struct sstar_wdt *wdt = container_of(file->f_op, struct sstar_wdt, ops);

    return fasync_helper(fd, file, on, &wdt->async_queue);
}

#endif

static int sstar_wdt_probe(struct platform_device *pdev)
{
    int                     ret = 0;
    struct device *         dev;
    struct sstar_wdt *      wdt;
    struct watchdog_device *wdd;
    int                     started = 0;
    struct resource *       res;

    wdt_dbg("[WatchDog] watchdog probe enter\n");

    dev = &pdev->dev;
    wdt = devm_kzalloc(dev, sizeof(struct sstar_wdt), GFP_KERNEL);
    if (!wdt)
        return -ENOMEM;

    wdd = devm_kzalloc(dev, sizeof(struct watchdog_device), GFP_KERNEL);
    if (!wdd)
        return -ENOMEM;

    spin_lock_init(&wdt->lock);

    wdt->dev    = &pdev->dev;
    wdt->margin = CONFIG_WATCHDOG_DEFAULT_TIME;
    wdt->wdd    = wdd;

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!res)
    {
        wdt_err("[WatchDog] failed to get IORESOURCE_MEM\n");
        return -ENODEV;
    }
    wdt->reg_base = res->start;

    wdt->irq = irq_of_parse_and_map(pdev->dev.of_node, 0);
    if (wdt->irq == 0)
    {
        wdt_err("[WatchDog] fail to get interrupts\n");
        return -ENOENT;
    }

    if (devm_request_irq(dev, wdt->irq, sstar_wdt_interrupt, 0, "WDT Interrupt", wdt))
    {
        wdt_err("[WatchDog] fail to register interrupt\n");
        return -ENOENT;
    }

    check_osc_clk(wdt);
    wdd->ops                 = &sstar_wdt_ops;
    wdd->info                = &sstar_wdt_ident;
    wdt->max_timeout         = U32_MAX / wdt->clock;
    wdd->max_hw_heartbeat_ms = wdt->max_timeout * 1000;

    platform_set_drvdata(pdev, wdt);
    watchdog_set_drvdata(wdt->wdd, wdt);

    if (sstar_wdt_set_heartbeat(wdd, wdt->margin))
    {
        started = sstar_wdt_set_heartbeat(wdd, CONFIG_WATCHDOG_DEFAULT_TIME);

        if (started == 0)
            wdt_dbg("[WatchDog] margin value out of range default %d used\n", CONFIG_WATCHDOG_DEFAULT_TIME);
        else
            wdt_dbg("default timer value is out of range cannot start\n");
    }

    if (start_on_boot)
    {
        sstar_wdt_start(wdd);
        set_bit(WDOG_HW_RUNNING, &wdd->status);
        dev_info(dev, "started at boot, %u s\n", wdt->margin);
    }

    ret = watchdog_register_device(wdd);
    if (ret)
    {
        wdt_err("[WatchDog] cannot register watchdog (%d)\n", ret);
        sstar_wdt_stop(wdd);
        return ret;
    }

#ifdef CONFIG_SSTAR_WATCHDOG_GOV
    ret = alloc_chrdev_region(&wdt->dev_t, 0, 1, "wdt");
    if (ret)
    {
        wdt_err("[WatchDog] cannot alloc watchdog char device (%d)\n", ret);
        goto err;
    }

    wdt->ops.owner  = THIS_MODULE;
    wdt->ops.fasync = sstar_watchdog_fasync;
    cdev_init(&wdt->cdev, &wdt->ops);

    ret = cdev_add(&wdt->cdev, MKDEV(MAJOR(wdt->dev_t), MINOR(wdt->dev_t)), 1);
    if (ret)
    {
        wdt_err("[WatchDog] create watchdog char device fail (%d)\n", ret);
        unregister_chrdev_region(wdt->dev_t, 1);
        goto err;
    }

    if (!sstar_class)
    {
        sstar_class = msys_get_sysfs_class();
    }

    wdt->wdt_dev = device_create(sstar_class, NULL, wdt->dev_t, NULL, "wdt");
    if (IS_ERR(wdt->wdt_dev))
    {
        wdt_err("[WatchDog] create watchdog char device fail (%d)\n", ret);
        cdev_del(&wdt->cdev);
        unregister_chrdev_region(wdt->dev_t, 1);
        ret = -ENODEV;
        goto err;
    }

    ret = watchdog_register_governor(&sstar_watchdog_gov);
    if (ret)
    {
        wdt_err("[WatchDog] cannot register watchdog governor (%d)\n", ret);
        device_destroy(sstar_class, wdt->dev_t);
        cdev_del(&wdt->cdev);
        unregister_chrdev_region(wdt->dev_t, 1);
        goto err;
    }

    wdd->gov = &sstar_watchdog_gov;

#endif

    return 0;

#ifdef CONFIG_SSTAR_WATCHDOG_GOV
err:
    watchdog_unregister_device(wdd);
    sstar_wdt_stop(wdd);

    return ret;
#endif
}

static int sstar_wdt_remove(struct platform_device *dev)
{
    struct sstar_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("[WatchDog] watchdog remove\n");
    sstar_wdt_stop(wdt->wdd);
#ifdef CONFIG_SSTAR_WATCHDOG_GOV
    watchdog_unregister_governor(&sstar_watchdog_gov);
    device_destroy(sstar_class, wdt->dev_t);
    cdev_del(&wdt->cdev);
    unregister_chrdev_region(wdt->dev_t, 1);
#endif
    watchdog_unregister_device(wdt->wdd);

    return 0;
}

static void sstar_wdt_shutdown(struct platform_device *dev)
{
    struct sstar_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("[WatchDog] watchdog shutdown\n");

    sstar_wdt_stop(wdt->wdd);
}

#ifdef CONFIG_PM_SLEEP
static int sstar_wdt_suspend(struct platform_device *dev, pm_message_t state)
{
    struct sstar_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("[WatchDog] watchdog suspend\n");
    if (wdt->opened == 1)
    {
        sstar_wdt_stop(wdt->wdd);
        wdt->opened = 1; // flag is clear by sstar_wdt_stop, need to be set again for resume
    }
    return 0;
}

static int sstar_wdt_resume(struct platform_device *dev)
{
    struct sstar_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("[WatchDog] watchdog resume\n");
    /* Restore watchdog state. */
    if (wdt->opened == 1)
    {
        sstar_wdt_start(wdt->wdd);
    }
    return 0;
}
#else
#define sstar_wdt_suspend NULL
#define sstar_wdt_resume  NULL
#endif /* CONFIG_PM_SLEEP */

static const struct of_device_id sstar_wdt_of_match_table[] = {{.compatible = "sstar,wdt"}, {}};
MODULE_DEVICE_TABLE(of, sstar_wdt_of_match_table);

static struct platform_driver sstar_wdt_driver = {
    .probe    = sstar_wdt_probe,
    .remove   = sstar_wdt_remove,
    .shutdown = sstar_wdt_shutdown,
#ifdef CONFIG_PM_SLEEP
    .suspend = sstar_wdt_suspend,
    .resume  = sstar_wdt_resume,
#endif
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "sstar-wdt",
            .of_match_table = sstar_wdt_of_match_table,
        },
};

module_platform_driver(sstar_wdt_driver);

MODULE_AUTHOR("SSTAR");
MODULE_DESCRIPTION("SSTAR Watchdog Device Driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS_MISCDEV(WATCHDOG_MINOR);
MODULE_ALIAS("platform:sstar-wdt");
