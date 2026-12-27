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
#include <registers.h>
#include <ms_msys.h>
#include <ms_types.h>
#include <ms_platform.h>
#ifdef CONFIG_CAM_CLK
#include <drv_camclk_Api.h>
#endif
#include <hal_wdt.h>

// #define SGS_WDT_DEBUG 1

#ifdef SGS_WDT_DEBUG
#define wdt_dbg(fmt, ...) printk("[sgs-wdt] " fmt, ##__VA_ARGS__)
#define wdt_err(fmt, ...) printk("[sgs-wdt] " fmt, ##__VA_ARGS__)
#else
#define wdt_dbg(fmt, ...) \
    do                    \
    {                     \
    } while (0)
#define wdt_err(fmt, ...) printk("[sgs-wdt] " fmt, ##__VA_ARGS__)
#endif

#define OPTIONS (WDIOF_SETTIMEOUT | WDIOF_KEEPALIVEPING | WDIOF_MAGICCLOSE | WDIOF_PRETIMEOUT)

#define WATCHDOG_DEFAULT_TIME (10) /* seconds */

static bool start_on_boot = true;
module_param(start_on_boot, bool, 0444);
MODULE_PARM_DESC(start_on_boot, "Start the watchdog at boot; the kernel pings it until /dev/watchdog is opened");

struct sgs_wdt
{
    struct hal_wdt_data     hal_data;
    int                     irq;
    struct device *         dev;
    struct watchdog_device *wdd;
    spinlock_t              lock;
    struct clk *            clk;
    unsigned long           clk_rate;
    int                     opened;
    unsigned int            margin;      /* seconds */
    unsigned int            max_timeout; /* seconds */
    signed long long        last_ping_time;
    dev_t                   dev_t;
    struct device *         wdt_dev;
#ifdef CONFIG_SGS_WATCHDOG_GOV
    struct cdev            cdev;
    struct file_operations ops;
    struct fasync_struct * async_queue;
#endif
};

static struct class *sgs_class;

static u32 wdt_get_clk_rate(struct sgs_wdt *wdt)
{
#ifdef CONFIG_CAM_CLK
    u32 wdt_clk = 0;
#endif
    unsigned long rate = 0;

#ifdef CONFIG_CAM_CLK
    of_property_read_u32_index(wdt->dev.of_node, "camclk", 0, &wdt_clk);
    if (!wdt_clk)
    {
        wdt_dbg("failed to get clk!\n");
    }
    else
    {
        rate = CamClkRateGet(wdt_clk);
    }
#else
    if (IS_ERR(wdt->clk))
    {
        return 0;
    }

    rate = clk_get_rate(wdt->clk);
#endif

    return rate;
}

/* This API will get the WDT clock frequency as much as
 * possible and update it to wdt->clk_rate.
 */
static void wdt_clk_rate_update(struct sgs_wdt *wdt)
{
    wdt->clk_rate = wdt_get_clk_rate(wdt);
    if (wdt->clk_rate == 0)
    {
        wdt->clk_rate = 12000000;
    }

    wdt_dbg("update clock rate: %lu\n", wdt->clk_rate);

    return;
}

static int sgs_wdt_stop(struct watchdog_device *wdd)
{
    struct sgs_wdt *wdt = watchdog_get_drvdata(wdd);

    wdt_dbg("stop\n");

    spin_lock(&wdt->lock);
    if (!wdt->opened)
    {
        goto unlock_out;
    }
    wdt->opened = 0;
    hal_wdt_stop(&wdt->hal_data);
    spin_unlock(&wdt->lock);

    if (!IS_ERR_OR_NULL(wdt->clk) && __clk_is_enabled(wdt->clk))
    {
        clk_disable_unprepare(wdt->clk);
    }

    return 0;

unlock_out:
    spin_unlock(&wdt->lock);
    return 0;
}

static int sgs_wdt_start(struct watchdog_device *wdd)
{
    struct sgs_wdt *wdt = watchdog_get_drvdata(wdd);
    unsigned long   lunch_time;
    int             ret;

    if (!IS_ERR_OR_NULL(wdt->clk))
    {
        ret = clk_prepare_enable(wdt->clk);
        if (ret)
        {
            wdt_err("failed to enable the clock (%d)\n", ret);
            return ret;
        }
    }
    wdt_clk_rate_update(wdt);

    spin_lock(&wdt->lock);

    hal_wdt_stop(&wdt->hal_data);

    lunch_time = (wdt->margin <= wdt->max_timeout) ? wdt->margin : wdt->max_timeout;
    hal_wdt_start(&wdt->hal_data, -1ULL, lunch_time * wdt->clk_rate);

    wdt->opened = 1;

    spin_unlock(&wdt->lock);

    wdt_dbg("start, timeout: %lu\n", lunch_time);

    return 0;
}

static int sgs_wdt_set_timeout(struct watchdog_device *wdd, unsigned int timeout)
{
    unsigned long long time_tick;
    struct sgs_wdt *   wdt = watchdog_get_drvdata(wdd);

    if (timeout < 5)
    {
        timeout = 5;
    }

    if (timeout > wdt->max_timeout)
    {
        time_tick = wdt->clk_rate * (unsigned long long)wdt->max_timeout;
    }
    else
    {
        time_tick = wdt->clk_rate * (unsigned long long)timeout;
    }

    wdt_dbg("set timeout: %d(%#llx)\n", timeout, time_tick);

    spin_lock(&wdt->lock);

    wdt->margin  = timeout;
    wdd->timeout = timeout;

    hal_wdt_set_max(&wdt->hal_data, time_tick);

    spin_unlock(&wdt->lock);

    return 0;
}

static int sgs_wdt_set_pretimeout(struct watchdog_device *wdd, unsigned int timeout)
{
    unsigned long long time_tick;
    struct sgs_wdt *   wdt = watchdog_get_drvdata(wdd);

    time_tick = wdt->clk_rate * (unsigned long long)timeout;

    spin_lock(&wdt->lock);

    wdd->pretimeout = timeout;

    wdt_dbg("set pretimeout: %d(%#llx)\n", timeout, time_tick);

    hal_wdt_set_int(&wdt->hal_data, time_tick);

    spin_unlock(&wdt->lock);

    return 0;
}

static int sgs_wdt_ping(struct watchdog_device *wdd)
{
    struct sgs_wdt *wdt = watchdog_get_drvdata(wdd);

    wdt_dbg("ping, current count:%#llx\n", hal_wdt_get_count(&wdt->hal_data));

    wdt->last_ping_time = jiffies / HZ;
    spin_lock(&wdt->lock);
    hal_wdt_ping(&wdt->hal_data);
    spin_unlock(&wdt->lock);

    return 0;
}

static int sgs_wdt_set_heartbeat(struct watchdog_device *wdd, unsigned int timeout)
{
    struct sgs_wdt *wdt = watchdog_get_drvdata(wdd);

    if (timeout < 1)
    {
        return -EINVAL;
    }

    wdt_dbg("set heartbeat: %u\n", timeout);

    spin_lock(&wdt->lock);
    wdt->last_ping_time = jiffies / HZ;
    hal_wdt_ping(&wdt->hal_data);
    wdd->timeout = timeout;
    spin_unlock(&wdt->lock);

    return 0;
}

#ifdef CONFIG_SGS_WATCHDOG_GOV
static irqreturn_t sgs_wdt_interrupt(int irq, void *dev_id)
{
    struct sgs_wdt *wdt = (struct sgs_wdt *)dev_id;

    if (!wdt->wdd)
    {
        WARN_ONCE(1, "Uninitialized watchdog device raise irq!\n");
        return IRQ_HANDLED;
    }

    watchdog_notify_pretimeout(wdt->wdd);

    return IRQ_HANDLED;
}
#endif

#ifdef CONFIG_HWIP_DEBUG
enum debug_option
{
    SHOW_HELP   = 0b00000001,
    BASIC_STATE = 0b00000010,
    DUMP_REG    = 0b00000100,
};

static int         debug_options;
static const char *help_msg =
    "-----------------------------------\n"
    "| wdt sysfs debug interface usage |\n"
    "-----------------------------------\n"
    "[show wdt debug debug info]:\n"
    "  cat <path>/debug\n"
    "[set wdt debug info options]:\n"
    "  echo 'help'     > <path>/debug # show this help\n"
    "  echo '[-]state' > <path>/debug # disable|enable show state\n"
    "  echo '[-]reg'   > <path>/debug # disable|enable show raw register value\n";

static ssize_t sgs_wdt_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int enable = 1;

    if (NULL == buf)
    {
        return -EINVAL;
    }

    if (buf[0] == '-')
    {
        enable = 0;
        buf++;
    }

    if (!strncmp("help", buf, strlen("help")))
    {
        debug_options |= SHOW_HELP;
    }
    else if (!strncmp("state", buf, strlen("state")))
    {
        if (enable)
        {
            debug_options |= BASIC_STATE;
        }
        else
        {
            debug_options &= ~BASIC_STATE;
        }
    }
    else if (!strncmp("reg", buf, strlen("reg")))
    {
        if (enable)
        {
            debug_options |= DUMP_REG;
        }
        else
        {
            debug_options &= ~DUMP_REG;
        }
    }
    else
    {
        return -EINVAL;
    }

    return n;
}

static ssize_t sgs_wdt_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_wdt *        wdt  = dev_get_drvdata(dev);
    struct watchdog_device *wdd  = wdt->wdd;
    int                     fill = 0;
    unsigned int *          base;
    int                     i;

    if ((!debug_options) || (debug_options & SHOW_HELP))
    {
        debug_options &= ~SHOW_HELP;
        fill += snprintf(buf + fill, PAGE_SIZE - fill, help_msg);
        return fill;
    }

    if (debug_options & BASIC_STATE)
    {
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "------------------------------------------------------------\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "| Driver Keeping State                                     |\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "------------------------------------------------------------\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%#lx\n", "reg_base:", (unsigned long)wdt->hal_data.reg_base);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%lu\n", "clk_rate:", wdt->clk_rate);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%s\n", "opened:", wdt->opened ? "Y" : "N");
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%u\n", "margin:", wdt->margin);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%u\n", "max_timeout:", wdt->max_timeout);
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "------------------------------------------------------------\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "| Framework Keeping State                                  |\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "------------------------------------------------------------\n");
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-22s%u\n", "timeout:", wdd->timeout);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-22s%u\n", "pretimeout:", wdd->pretimeout);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-22s%u\n", "min_timeout:", wdd->min_timeout);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-22s%u\n", "max_timeout:", wdd->max_timeout);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-22s%u\n", "min_hw_heartbeat_ms:", wdd->min_hw_heartbeat_ms);
        fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-22s%u\n", "max_hw_heartbeat_ms:", wdd->max_hw_heartbeat_ms);
        if (wdt->opened)
        {
            fill += snprintf(buf + fill, PAGE_SIZE - fill,
                             "------------------------------------------------------------\n");
            fill += snprintf(buf + fill, PAGE_SIZE - fill,
                             "| Ativity Dog State                                        |\n");
            fill += snprintf(buf + fill, PAGE_SIZE - fill,
                             "------------------------------------------------------------\n");
            fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%lld\n",
                             "last_ping_time:", wdt->last_ping_time - (jiffies / HZ));
            fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%lld\n",
                             "bark_countdown:", wdt->last_ping_time + wdd->pretimeout - (jiffies / HZ));
            fill += snprintf(buf + fill, PAGE_SIZE - fill, "* %-14s%lld\n",
                             "bite_countdown:", wdt->last_ping_time + wdd->timeout - (jiffies / HZ));
        }
    }

    if (debug_options & DUMP_REG)
    {
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "------------------------------------------------------------\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "| Raw Register State                                       |\n");
        fill +=
            snprintf(buf + fill, PAGE_SIZE - fill, "------------------------------------------------------------\n");
        base = (unsigned int *)wdt->hal_data.reg_base;
        for (i = 0; i < 16; i++)
        {
            if ((i == 0) || ((i % 8) == 0))
            {
                fill += snprintf(buf + fill, PAGE_SIZE - fill, "%02x:", i);
            }

            fill += snprintf(buf + fill, PAGE_SIZE - fill, " 0x%04x", *(base + i));

            if (((i + 1) % 8) == 0)
            {
                fill += snprintf(buf + fill, PAGE_SIZE - fill, "\n");
            }
        }
    }

    return fill;
}
static DEVICE_ATTR(debug, 0644, sgs_wdt_debug_show, sgs_wdt_debug_store);
#endif /* CONFIG_HWIP_DEBUG */

static const struct watchdog_info sgs_wdt_ident = {
    .options          = OPTIONS,
    .firmware_version = 0,
    .identity         = "SGS Watchdog",
};

static struct watchdog_ops sgs_wdt_ops = {
    .owner          = THIS_MODULE,
    .start          = sgs_wdt_start,
    .stop           = sgs_wdt_stop,
    .set_timeout    = sgs_wdt_set_timeout,
    .set_pretimeout = sgs_wdt_set_pretimeout,
    .ping           = sgs_wdt_ping,
};

#ifdef CONFIG_SGS_WATCHDOG_GOV
static void sgs_wdt_pretimeout(struct watchdog_device *wdd)
{
    struct sgs_wdt *wdt = watchdog_get_drvdata(wdd);

    wdt_dbg("pretimeout event\n");

    kill_fasync(&wdt->async_queue, SIGIO, POLL_IN);

    return;
}

static struct watchdog_governor sgs_watchdog_gov = {
    .name       = "sgs",
    .pretimeout = sgs_wdt_pretimeout,
};

static int sgs_watchdog_fasync(int fd, struct file *file, int on)
{
    struct sgs_wdt *wdt = container_of(file->f_op, struct sgs_wdt, ops);

    return fasync_helper(fd, file, on, &wdt->async_queue);
}
#endif

static int sgs_wdt_probe(struct platform_device *pdev)
{
    int                     ret = 0;
    struct device *         dev;
    struct sgs_wdt *        wdt;
    struct watchdog_device *wdd;
    int                     started = 0;
    struct resource *       res;

    wdt_dbg("watchdog probe\n");

    dev = &pdev->dev;
    wdt = devm_kzalloc(dev, sizeof(struct sgs_wdt), GFP_KERNEL);
    if (!wdt)
    {
        return -ENOMEM;
    }

    wdd = devm_kzalloc(dev, sizeof(struct watchdog_device), GFP_KERNEL);
    if (!wdd)
    {
        return -ENOMEM;
    }

    spin_lock_init(&wdt->lock);

    wdt->dev    = &pdev->dev;
    wdt->margin = WATCHDOG_DEFAULT_TIME;

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!res)
    {
        wdt_err("failed to get IORESOURCE_MEM\n");
        return -ENODEV;
    }
    wdt->hal_data.reg_base = (void *)IO_ADDRESS(res->start);

    wdt->irq = irq_of_parse_and_map(pdev->dev.of_node, 0);
    if (wdt->irq == 0)
    {
        wdt_err("failed to get interrupts\n");
        return -ENOENT;
    }

    wdt->clk = of_clk_get(wdt->dev->of_node, 0);
    wdt_clk_rate_update(wdt);

    wdd->ops                 = &sgs_wdt_ops;
    wdd->info                = &sgs_wdt_ident;
    wdt->max_timeout         = hal_wdt_get_max_count() / wdt->clk_rate;
    wdd->max_hw_heartbeat_ms = wdt->max_timeout * 1000;
    wdt->wdd                 = wdd;

    platform_set_drvdata(pdev, wdt);
    watchdog_set_nowayout(wdt->wdd, WATCHDOG_NOWAYOUT);
    watchdog_set_drvdata(wdt->wdd, wdt);

    if (sgs_wdt_set_heartbeat(wdd, wdt->margin))
    {
        started = sgs_wdt_set_heartbeat(wdd, WATCHDOG_DEFAULT_TIME);

        if (started == 0)
        {
            wdt_dbg("margin value is out of range, use default value %d instead\n", WATCHDOG_DEFAULT_TIME);
        }
        else
        {
            wdt_dbg("default time value is out of range, cannot start\n");
        }
    }

    if (start_on_boot && !sgs_wdt_start(wdd))
    {
        set_bit(WDOG_HW_RUNNING, &wdd->status);
        dev_info(dev, "started at boot, %u s\n", wdt->margin);
    }

    ret = watchdog_register_device(wdd);
    if (ret)
    {
        wdt_err("failed to register watchdog (%d)\n", ret);
        sgs_wdt_stop(wdd);
        return ret;
    }

    ret = alloc_chrdev_region(&wdt->dev_t, 0, 1, "wdt");
    if (ret)
    {
        wdt_err("failed to alloc watchdog char device (%d)\n", ret);
        goto err;
    }

    if (!sgs_class)
    {
        sgs_class = msys_get_sysfs_class();
    }
    wdt->wdt_dev = device_create(sgs_class, NULL, wdt->dev_t, NULL, "wdt");
    if (IS_ERR(wdt->wdt_dev))
    {
        unregister_chrdev_region(wdt->dev_t, 1);
        ret = -ENODEV;
        goto err;
    }
#ifdef CONFIG_HWIP_DEBUG
    dev_set_drvdata(wdt->wdt_dev, (void *)wdt);
    device_create_file(wdt->wdt_dev, &dev_attr_debug);
#endif

#ifdef CONFIG_SGS_WATCHDOG_GOV
    wdt->ops.owner  = THIS_MODULE;
    wdt->ops.fasync = sgs_watchdog_fasync;
    cdev_init(&wdt->cdev, &wdt->ops);

    ret = cdev_add(&wdt->cdev, MKDEV(MAJOR(wdt->dev_t), MINOR(wdt->dev_t)), 1);
    if (ret)
    {
        wdt_err("failed to create watchdog char device (%d)\n", ret);
        unregister_chrdev_region(wdt->dev_t, 1);
        goto err;
    }

    ret = watchdog_register_governor(&sgs_watchdog_gov);
    if (ret)
    {
        wdt_err("failed to register watchdog governor (%d)\n", ret);
        device_destroy(sgs_class, wdt->dev_t);
        cdev_del(&wdt->cdev);
        unregister_chrdev_region(wdt->dev_t, 1);
        goto err;
    }

    wdd->gov = &sgs_watchdog_gov;

    if (devm_request_irq(dev, wdt->irq, sgs_wdt_interrupt, 0, "WDT Interrupt", wdt))
    {
        wdt_err("failed to register interrupt\n");
        device_destroy(sgs_class, wdt->dev_t);
        cdev_del(&wdt->cdev);
        unregister_chrdev_region(wdt->dev_t, 1);
        watchdog_unregister_governor(&sgs_watchdog_gov);
        ret = -ENOENT;
        goto err;
    }
#endif

    wdt_dbg("base:%p clk_rate:%lu max_timeout:%d, probed\n", wdt->hal_data.reg_base, wdt->clk_rate, wdt->max_timeout);

    return 0;
err:
    watchdog_unregister_device(wdd);
    sgs_wdt_stop(wdd);

    return ret;
}

static int sgs_wdt_remove(struct platform_device *dev)
{
    struct sgs_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("watchdog remove\n");

#ifdef CONFIG_SGS_WATCHDOG_GOV
    watchdog_unregister_governor(&sgs_watchdog_gov);
    cdev_del(&wdt->cdev);
#endif
    device_destroy(sgs_class, wdt->dev_t);
    unregister_chrdev_region(wdt->dev_t, 1);
    watchdog_unregister_device(wdt->wdd);
    sgs_wdt_stop(wdt->wdd);

    return 0;
}

static void sgs_wdt_shutdown(struct platform_device *dev)
{
    struct sgs_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("watchdog shutdown\n");

    sgs_wdt_stop(wdt->wdd);

    return;
}

#ifdef CONFIG_PM_SLEEP

static int no_wdt_suspend = 0;
module_param_named(no_wdt_suspend, no_wdt_suspend, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(no_wdt_suspend, "you can choose: 0(disable), 1(enable)");

static int sgs_wdt_suspend(struct platform_device *dev, pm_message_t state)
{
    struct sgs_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("watchdog suspend, no_wdt_suspend:%d\n", no_wdt_suspend);

    if (wdt->opened == 1)
    {
        if (no_wdt_suspend)
        {
            sgs_wdt_ping(wdt->wdd);
            msys_watchdog_notify(wdt->clk_rate * wdt->margin);
            return 0;
        }

        sgs_wdt_stop(wdt->wdd);
        wdt->opened = 1; // flag is cleared by sgs_wdt_stop, need to be set again for resume
    }

    return 0;
}

static int sgs_wdt_resume(struct platform_device *dev)
{
    struct sgs_wdt *wdt = platform_get_drvdata(dev);

    wdt_dbg("watchdog resume\n");

    /* Restore watchdog state */
    if (wdt->opened == 1)
    {
        if (no_wdt_suspend)
        {
            sgs_wdt_ping(wdt->wdd);
            msys_watchdog_notify(0);
            return 0;
        }

        sgs_wdt_start(wdt->wdd);

        if (wdt->wdd->pretimeout != 0)
        {
            sgs_wdt_set_pretimeout(wdt->wdd, wdt->wdd->pretimeout);
        }
    }

    return 0;
}
#endif /* CONFIG_PM_SLEEP */

static const struct of_device_id sgs_wdt_of_match_table[] = {{.compatible = "sgs,wdt"}, {}};
MODULE_DEVICE_TABLE(of, sgs_wdt_of_match_table);

static struct platform_driver sgs_wdt_driver = {
    .probe    = sgs_wdt_probe,
    .remove   = sgs_wdt_remove,
    .shutdown = sgs_wdt_shutdown,
#ifdef CONFIG_PM_SLEEP
    .suspend = sgs_wdt_suspend,
    .resume  = sgs_wdt_resume,
#endif
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "sgs-wdt",
            .of_match_table = sgs_wdt_of_match_table,
        },
};

module_platform_driver(sgs_wdt_driver);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS Watchdog Device Driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS_MISCDEV(WATCHDOG_MINOR);
MODULE_ALIAS("platform:sgs-wdt");
