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
#include <linux/miscdevice.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/proc_fs.h>
#include <ms_msys.h>
#include <registers.h>
#include <ms_types.h>
#include <ms_platform.h>
#include <irqs.h>
#include <drv_timer.h>
#include <hal_timer.h>

#define ERR_TIMER_FIND   1
#define ERR_TIMER_USED   2
#define ERR_TIMER_INT    3
#define ERR_TIMER_BUSY   4
#define ERR_TIMER_NOUSED 5

#define OSC_CLK_12000000 12000000

// #define DRV_TIMER_DEBUG 1
#ifdef DRV_TIMER_DEBUG
#define TIMER_LOG printk
#else
#define TIMER_LOG(fmt, ...)
#endif

struct sgs_timer
{
    struct hal_timer_data hal_data;
    unsigned int          id;
    char                  name[16];
    char                  owner[16];
    unsigned int          irq;           // virtual irq number
    unsigned long long    int_count;     // interrupt count
    bool                  used;          // whether timer is registered
    bool                  started;       // whether timer is started
    unsigned long long    exp_time;      // expire time (ms)
    struct clk *          clk;           // clock struct
    bool                  clk_on_demand; // control clk on demand
    unsigned long long    clk_rate;      // clock rate for this timer
    struct spinlock       lock;
    enum drv_timer_mode   mode; // timer running mode
    void *                pdata;
    drv_timer_callback    callback;
};

static DEFINE_IDR(sgs_timer_idr);

static irqreturn_t timer_common_isr(int irq, void *pdata)
{
    struct sgs_timer *timer_dev = pdata;

    /* Since timers share an identical IRQ, each IRQ will trigger all timer ISRs.
     * It's possible to take 5.46ms in ISRs @ 12MHz due to register access if corresponding clock was disabled.
     * So we skip those timer whose clock was disabled.
     */
    if (timer_dev->clk_on_demand && !__clk_is_enabled(timer_dev->clk))
    {
        return IRQ_HANDLED;
    }

    if (hal_timer_interrupt_status(&timer_dev->hal_data))
    {
        hal_timer_interrupt_clear(&timer_dev->hal_data);

        if (DRV_TIMER_MODE_ONESHOT == timer_dev->mode)
        {
            timer_dev->started = FALSE;
        }

        if (timer_dev->callback)
        {
            timer_dev->callback(timer_dev->pdata); // put the timer id info to callback's pdata
        }
        timer_dev->int_count++;
    }

    return IRQ_HANDLED;
}

static void sgs_timer_free_resource(struct device *dev, struct sgs_timer *timer_dev)
{
    if (NULL == timer_dev)
    {
        return;
    }

    // stop timer and release irq
    if (timer_dev->used)
    {
        if (!IS_ERR_OR_NULL(timer_dev->clk))
        {
            if (!__clk_is_enabled(timer_dev->clk))
            {
                clk_prepare_enable(timer_dev->clk);
            }
        }
        hal_timer_stop(&timer_dev->hal_data);

        if (!IS_ERR_OR_NULL(timer_dev->clk))
        {
            if (timer_dev->clk_on_demand && __clk_is_enabled(timer_dev->clk))
            {
                clk_disable_unprepare(timer_dev->clk);
            }
        }
    }

    if (timer_dev->id >= 0)
    {
        idr_remove(&sgs_timer_idr, timer_dev->id);
    }

    devm_kfree(dev, timer_dev);
}

static unsigned int sgs_timer_get_clk_rate(struct device *dev)
{
    struct clk * clk;
    unsigned int rate = 0;

    clk = of_clk_get(dev->of_node, 0);
    if (IS_ERR_OR_NULL(clk))
    {
        rate = 0;
    }
    else
    {
        rate = (unsigned int)clk_get_rate(clk);
        clk_put(clk);
    }

    if (rate == 0)
    {
        rate = OSC_CLK_12000000;
    }

    return rate;
}

static int sgs_timer_probe(struct platform_device *pdev)
{
    int               ret = 0;
    struct device *   dev;
    struct sgs_timer *timer_dev = NULL;
    struct resource * res       = NULL;

    dev = &pdev->dev;

    timer_dev = devm_kzalloc(dev, sizeof(struct sgs_timer), GFP_KERNEL);
    if (!timer_dev)
    {
        dev_err(dev, "alloc dev failed.\n");
        goto err_out;
    }

    timer_dev->id = idr_alloc(&sgs_timer_idr, timer_dev, 0, 0, GFP_KERNEL);
    if (timer_dev->id < 0)
    {
        goto err_out;
    }
    if (sprintf(timer_dev->name, "timer%d", timer_dev->id) < 0)
    {
        TIMER_LOG(KERN_ERR "%s,line:%d sprintf fail.\n", __FUNCTION__, __LINE__, timer_id);
        return ret;
    }

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!res)
    {
        dev_err(dev, "no memory resource define.\n");
        goto err_out;
    }
    timer_dev->hal_data.reg_base = devm_ioremap_resource(&pdev->dev, res);
    if (IS_ERR(timer_dev->hal_data.reg_base))
    {
        dev_err(dev, "ioremap failed.\n");
        goto err_out;
    }

    spin_lock_init(&timer_dev->lock);

    timer_dev->clk           = of_clk_get(dev->of_node, 0);
    timer_dev->clk_on_demand = of_property_read_bool(dev->of_node, "clock-on-demand");
    timer_dev->clk_rate      = sgs_timer_get_clk_rate(dev);

    ret = platform_get_irq(pdev, 0);
    if (ret < 0)
    {
        dev_err(dev, "no irq resource define\n");
        goto err_out;
    }
    timer_dev->irq = ret;
    if (0 != request_irq(timer_dev->irq, timer_common_isr, IRQF_SHARED, timer_dev->name, timer_dev))
    {
        dev_err(dev, "request irq failed\n");
        goto err_out;
    }

    platform_set_drvdata(pdev, timer_dev);

    pr_debug("reg_base:0x%lx,irq:%u\n", (unsigned long)timer_dev->hal_data.reg_base, (unsigned int)timer_dev->irq);

    return 0;

err_out:
    sgs_timer_free_resource(dev, timer_dev);

    return -1;
}

static int sgs_timer_remove(struct platform_device *pdev)
{
    struct sgs_timer *timer_dev = platform_get_drvdata(pdev);

    free_irq(timer_dev->irq, timer_dev);

    sgs_timer_free_resource(&pdev->dev, timer_dev);

    return 0;
}

static void sgs_timer_shutdown(struct platform_device *dev) {}

#ifdef CONFIG_PM_SLEEP
static int sgs_timer_suspend(struct platform_device *pdev, pm_message_t state)
{
    struct sgs_timer *timer_dev;

    timer_dev = platform_get_drvdata(pdev);
    if (timer_dev->started)
    {
        hal_timer_stop(&timer_dev->hal_data);

        if (!IS_ERR_OR_NULL(timer_dev->clk))
        {
            if (timer_dev->clk_on_demand && __clk_is_enabled(timer_dev->clk))
            {
                clk_disable_unprepare(timer_dev->clk);
            }
        }

        disable_irq(timer_dev->irq);
    }

    return 0;
}

static int sgs_timer_resume(struct platform_device *pdev)
{
    struct sgs_timer * timer_dev;
    unsigned long long expire;

    timer_dev = platform_get_drvdata(pdev);
    if (timer_dev->started)
    {
        enable_irq(timer_dev->irq);

        if (!IS_ERR_OR_NULL(timer_dev->clk))
        {
            if (!__clk_is_enabled(timer_dev->clk))
            {
                clk_prepare_enable(timer_dev->clk);
            }
        }

        expire = timer_dev->exp_time * timer_dev->clk_rate / 1000000;
        hal_timer_start(&timer_dev->hal_data, timer_dev->mode, expire);
        hal_timer_interrupt_enable(&timer_dev->hal_data, 1);
    }

    return 0;
}
#endif

#ifdef CONFIG_HWIP_DEBUG
enum debug_option
{
    SHOW_HELP   = 0b00000001,
    BASIC_STATE = 0b00000010,
    DUMP_REG    = 0b00000100,
};

static struct device *debug_dev;
static dev_t          debug_devt;
static int            debug_options;
static const char *   help_msg =
    "-------------------------------------\n"
    "| timer sysfs debug interface usage |\n"
    "-------------------------------------\n"
    "[show timer debug debug info]:\n"
    "  cat <path>/debug\n"
    "[set timer debug info options]:\n"
    "  echo 'help'     > <path>/debug # show this help\n"
    "  echo '[-]state' > <path>/debug # disable|enable show all timer state\n"
    "  echo '[-]reg'   > <path>/debug # disable|enable show all timer raw register value\n";

static ssize_t timer_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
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

static ssize_t timer_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_timer *timer_dev;
    int               id;
    int               fill = 0;
    int               spline_len;
    int               i;
    unsigned int *    base;

    if ((!debug_options) || (debug_options & SHOW_HELP))
    {
        debug_options &= ~SHOW_HELP;
        fill += sprintf(buf + fill, help_msg);
        return fill;
    }

    if (debug_options & BASIC_STATE)
    {
        spline_len = sprintf(buf + fill, "%-7s %-18s %-10s %-4s %-16s %-7s %-7s %-10s\n", "name", "reg_base",
                             "clk_rate", "used", "owner", "started", "mode", "expire");
        fill += spline_len;

        for (i = 0; i < spline_len; i++)
        {
            fill += sprintf(buf + fill, "*");
        }
        fill += sprintf(buf + fill, "\n");

        idr_for_each_entry(&sgs_timer_idr, timer_dev, id)
        {
            fill += sprintf(buf + fill, "%-7s ", timer_dev->name);
            fill += sprintf(buf + fill, "0x%-16lx ", (unsigned long)timer_dev->hal_data.reg_base);
            fill += sprintf(buf + fill, "%-10llu ", timer_dev->clk_rate);
            fill += sprintf(buf + fill, "%-4s ", timer_dev->used ? "Y" : "N");
            if (timer_dev->used)
            {
                fill += sprintf(buf + fill, "%-16s ", timer_dev->owner);
                fill += sprintf(buf + fill, "%-7s ", timer_dev->started ? "Y" : "N");
                fill += sprintf(buf + fill, "%-7s ", timer_dev->mode ? "ONESHOT" : "RUNLOOP");
            }
            else
            {
                fill += sprintf(buf + fill, "%-16s ", "N/A");
                fill += sprintf(buf + fill, "%-7s ", "N/A");
                fill += sprintf(buf + fill, "%-7s ", "NOUSED");
            }
            if (timer_dev->started)
            {
                fill += sprintf(buf + fill, "%-10llu", timer_dev->exp_time);
            }
            else
            {
                fill += sprintf(buf + fill, "%-10s", "N/A");
            }

            fill += sprintf(buf + fill, "\n");
        }

        for (i = 0; i < spline_len; i++)
        {
            fill += sprintf(buf + fill, "-");
        }
        fill += sprintf(buf + fill, "\n");
    }

    if (debug_options & DUMP_REG)
    {
        idr_for_each_entry(&sgs_timer_idr, timer_dev, id)
        {
            base = (unsigned int *)timer_dev->hal_data.reg_base;
            fill += sprintf(buf + fill, "[%#lx] %s\n", (unsigned long)base, timer_dev->name);
            for (i = 0; i < 16; i++)
            {
                if ((i == 0) || ((i % 8) == 0))
                {
                    fill += sprintf(buf + fill, "%02x:", i);
                }

                fill += sprintf(buf + fill, " 0x%04x", *(base + i));

                if (((i + 1) % 8) == 0)
                {
                    fill += sprintf(buf + fill, "\n");
                }
            }
        }
    }

    return fill;
}
static DEVICE_ATTR(debug, 0644, timer_debug_show, timer_debug_store);
#endif /* CONFIG_HWIP_DEBUG */

static const struct of_device_id sgs_timer_of_match_table[] = {{.compatible = "sgs,timer"}, {}};

MODULE_DEVICE_TABLE(of, sgs_timer_of_match_table);

static struct platform_driver sgs_timer_driver = {
    .probe    = sgs_timer_probe,
    .remove   = sgs_timer_remove,
    .shutdown = sgs_timer_shutdown,
#ifdef CONFIG_PM_SLEEP
    .suspend = sgs_timer_suspend,
    .resume  = sgs_timer_resume,
#endif
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "sgs,timer",
            .of_match_table = sgs_timer_of_match_table,
        },
};

static int __init sgs_timer_init(void)
{
#ifdef CONFIG_HWIP_DEBUG
    alloc_chrdev_region(&debug_devt, 0, 1, "timer");
    debug_dev = device_create(msys_get_sysfs_class(), NULL, debug_devt, NULL, "timer");
    if (IS_ERR(debug_dev))
    {
        printk("[%s] fail to create debug dev\n", __func__);
    }
    else
    {
        device_create_file(debug_dev, &dev_attr_debug);
    }
#endif /* CONFIG_HWIP_DEBUG */
    return platform_driver_register(&sgs_timer_driver);
}
module_init(sgs_timer_init);

static void __exit sgs_timer_exit(void)
{
#ifdef CONFIG_HWIP_DEBUG
    if (debug_dev)
    {
        device_remove_file(debug_dev, &dev_attr_debug);
        device_destroy(msys_get_sysfs_class(), debug_dev->devt);
    }
    unregister_chrdev_region(debug_devt, 1);
#endif
    platform_driver_unregister(&sgs_timer_driver);
}
module_exit(sgs_timer_exit);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("Sgs Timer Device Driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:sgs-timer");

/******************************* Public APIs for other module *************************************/
/**
 * drv_timer_register - try to take an idle timer and request irq
 * @timer_id: The timer id [1,max]
 * @mode: 0-timer counting one time (from 0 to max, then stop)
 *        1-enable timer counting rolled (from 0 to max, then rolled)
 * @callback: Function to be called when the IRQ occurs.
 * @pdata: Private data passed to callback function.
 * return: 0-success, negative value-fail
 *
 * This API can't be used in interrupt context
 */
drv_timer_handle drv_timer_register(unsigned int timer_id, enum drv_timer_mode mode, drv_timer_callback callback,
                                    void *pdata)
{
    drv_timer_handle  ret       = NULL;
    struct sgs_timer *timer_dev = NULL;
    unsigned long     flags;
    timer_dev = idr_find(&sgs_timer_idr, timer_id);

    if (timer_dev)
    {
        spin_lock_irqsave(&timer_dev->lock, flags);
        if (FALSE == timer_dev->used)
        {
            if (sprintf(timer_dev->owner, "%d-%s", current->pid, current->comm) < 0)
            {
                TIMER_LOG(KERN_ERR "%s,line:%d sprintf fail.\n", __FUNCTION__, __LINE__, timer_id);
                return ret;
            }

            timer_dev->used      = TRUE;
            timer_dev->started   = FALSE;
            timer_dev->exp_time  = 0;
            timer_dev->int_count = 0;
            timer_dev->mode      = mode;
            timer_dev->callback  = callback;
            timer_dev->pdata     = pdata;
            ret                  = timer_dev;
        }
        spin_unlock_irqrestore(&timer_dev->lock, flags);
    }
    else
    {
        TIMER_LOG(KERN_ERR "%s,line:%d can't find timer%d.\n", __FUNCTION__, __LINE__, timer_id);
    }

    return ret;
}
EXPORT_SYMBOL(drv_timer_register);

/**
 * drv_timer_unregister - stop timer and free irq
 * @handle: The timer device
 * return: 0-success, negative value-fail
 *
 * This API can't be used in interrupt context
 */
int drv_timer_unregister(drv_timer_handle handle)
{
    int               ret       = 0;
    struct sgs_timer *timer_dev = handle;
    unsigned long     flags;

    if (timer_dev)
    {
        bool do_clk_disable = false;

        spin_lock_irqsave(&timer_dev->lock, flags);
        if (TRUE == timer_dev->used)
        {
            hal_timer_stop(&timer_dev->hal_data);

            if (!IS_ERR_OR_NULL(timer_dev->clk))
            {
                if (timer_dev->clk_on_demand && __clk_is_enabled(timer_dev->clk))
                {
                    do_clk_disable = true;
                }
            }

            timer_dev->used     = FALSE;
            timer_dev->started  = FALSE;
            timer_dev->callback = NULL;
        }
        spin_unlock_irqrestore(&timer_dev->lock, flags);
        // disable clock after releasing lock
        if (do_clk_disable)
        {
            clk_disable_unprepare(timer_dev->clk);
        }
    }
    else
    {
        ret = -ERR_TIMER_FIND;
        TIMER_LOG(KERN_ERR "%s,line:%d can't find timer%d.\n", __FUNCTION__, __LINE__, timer_dev->id);
    }

    return ret;
}
EXPORT_SYMBOL(drv_timer_unregister);

/**
 * drv_timer_start_us - enable the timer and set the expire time
 * @handle: The timer device
 * @exp_time: The timer expire time in us unit
 * return: 0-success, negative value-fail
 *
 * This API can be used in interrupt context
 */
int drv_timer_start_us(drv_timer_handle handle, unsigned long long exp_time)
{
    int                ret       = 0;
    struct sgs_timer * timer_dev = handle;
    unsigned long      flags;
    unsigned long long expire;

    /* Too small expired time with runloop mode may cause interrupt storm. */
    if ((exp_time < 1000) && (timer_dev->mode == DRV_TIMER_MODE_RUNLOOP))
    {
        WARN(1, "timer:%d, too small expired(%lluus) with runloop mode!\n", timer_dev->id, exp_time);
    }

    if (timer_dev)
    {
        spin_lock_irqsave(&timer_dev->lock, flags);
        if (TRUE == timer_dev->used)
        {
            timer_dev->started  = TRUE;
            timer_dev->exp_time = exp_time;

            if (!IS_ERR_OR_NULL(timer_dev->clk))
            {
                if (!__clk_is_enabled(timer_dev->clk))
                {
                    clk_prepare_enable(timer_dev->clk);
                }
            }

            expire = timer_dev->exp_time * timer_dev->clk_rate / 1000000;
            hal_timer_start(&timer_dev->hal_data, timer_dev->mode, expire);
            hal_timer_interrupt_enable(&timer_dev->hal_data, 1);
        }
        else
        {
            ret = -ERR_TIMER_NOUSED;
            TIMER_LOG(KERN_ERR "%s,line:%d %s has not been registered.\n", __FUNCTION__, __LINE__, timer_dev->name);
        }
        spin_unlock_irqrestore(&timer_dev->lock, flags);
    }
    else
    {
        ret = -ERR_TIMER_FIND;
        TIMER_LOG(KERN_ERR "%s,line:%d can't find timer%d.\n", __FUNCTION__, __LINE__, timer_dev->id);
    }

    return ret;
}
EXPORT_SYMBOL(drv_timer_start_us);

/**
 * drv_timer_start - enable the timer and set the expire time
 * @handle: The timer device
 * @exp_time: The timer expire time in ms unit
 * return: 0-success, negative value-fail
 *
 * This API can be used in interrupt context
 */
int drv_timer_start(drv_timer_handle handle, unsigned long long exp_time)
{
    return drv_timer_start_us(handle, exp_time * 1000);
}
EXPORT_SYMBOL(drv_timer_start);

/**
 * drv_timer_stop - stop the timer
 * @handle: The timer device
 * return: 0-success, negative value-fail
 *
 * This API can be used in interrupt context
 */
int drv_timer_stop(drv_timer_handle handle)
{
    int               ret       = 0;
    struct sgs_timer *timer_dev = handle;
    unsigned long     flags;

    if (timer_dev)
    {
        spin_lock_irqsave(&timer_dev->lock, flags);
        if (TRUE == timer_dev->used)
        {
            timer_dev->started = FALSE;

            hal_timer_stop(&timer_dev->hal_data);

            if (!IS_ERR_OR_NULL(timer_dev->clk))
            {
                if (timer_dev->clk_on_demand && __clk_is_enabled(timer_dev->clk))
                {
                    clk_disable_unprepare(timer_dev->clk);
                }
            }
        }
        else
        {
            ret = -ERR_TIMER_NOUSED;
            TIMER_LOG(KERN_ERR "%s,line:%d %s has not been registered.\n", __FUNCTION__, __LINE__, timer_dev->name);
        }
        spin_unlock_irqrestore(&timer_dev->lock, flags);
    }
    else
    {
        ret = -ERR_TIMER_FIND;
        TIMER_LOG(KERN_ERR "%s,line:%d can't find timer%d.\n", __FUNCTION__, __LINE__, timer_dev->id);
    }

    return ret;
}
EXPORT_SYMBOL(drv_timer_stop);

/**
 * drv_timer_get_current - get time (in ms unit) that has passed since timer start running
 * @handle: The timer device
 * @ptime: The time in ms unit
 * return: 0-success, negative value-fail
 *
 * This API can be used in interrupt context
 */
int drv_timer_get_current(drv_timer_handle handle, unsigned long long *ptime)
{
    int                ret       = 0;
    struct sgs_timer * timer_dev = handle;
    unsigned long long timer_count;

    *ptime = 0;

    if (timer_dev)
    {
        if (TRUE == timer_dev->used)
        {
            timer_count = hal_timer_count(&timer_dev->hal_data);
            if (0 != timer_dev->clk_rate)
            {
                *ptime = (timer_count / timer_dev->clk_rate) * 1000;
            }
        }
        else
        {
            ret = -ERR_TIMER_NOUSED;
            TIMER_LOG(KERN_ERR "%s,line:%d %s has not been registered.\n", __FUNCTION__, __LINE__, timer_dev->name);
        }
    }
    else
    {
        ret = -ERR_TIMER_FIND;
        TIMER_LOG(KERN_ERR "%s,line:%d can't find timer%d.\n", __FUNCTION__, __LINE__, timer_dev->id);
    }

    return ret;
}
EXPORT_SYMBOL(drv_timer_get_current);

/**
 * drv_timer_device_count - count the quantity of hardware timers
 * return: the quantity of timers
 */
int drv_timer_device_count(void)
{
    int               id;
    struct sgs_timer *timer_dev;

    idr_for_each_entry(&sgs_timer_idr, timer_dev, id) {}

    return id;
}
EXPORT_SYMBOL(drv_timer_device_count);

/**
 * drv_timer_find_idle - find the first available timer
 * return: the timer id
 */
int drv_timer_find_idle(void)
{
    int               id;
    struct sgs_timer *timer_dev;

    idr_for_each_entry(&sgs_timer_idr, timer_dev, id)
    {
        if (FALSE == timer_dev->used)
        {
            break;
        }
    }

    return id;
}
EXPORT_SYMBOL(drv_timer_find_idle);
/*****************************************************************************************/
