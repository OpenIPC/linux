/*
 * ip6103_rtc.c- Sgs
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

#include <linux/init.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/gpio.h>
#include <linux/rtc.h>
#include <linux/bcd.h>
#include "ip6103.h"

extern int IP6103_write_regs(unsigned int reg, unsigned short num, unsigned int *val);
extern int IP6103_read_regs(unsigned int reg, unsigned short num, unsigned int *val);

int IP61031301_rtc_read_time(struct device *dev, struct rtc_time *rtc_tm)
{
    unsigned int regs[7];

    if (IP6103_read_regs(IP6103_RTC_SEC, 7, &regs[0]))
        goto ERR;

    rtc_tm->tm_sec   = regs[0];
    rtc_tm->tm_min   = regs[1];
    rtc_tm->tm_hour  = regs[2];
    rtc_tm->tm_mday  = regs[3];
    rtc_tm->tm_mon   = regs[4] - 1;
    rtc_tm->tm_year  = regs[5] + 2000 - 1900;
    rtc_tm->tm_wday  = regs[6];
    rtc_tm->tm_yday  = 0;
    rtc_tm->tm_isdst = 0;
    return 0;
ERR:
    return -1;
}

int IP61031301_rtc_set_time(struct device *dev, struct rtc_time *rtc_tm)
{
    unsigned int regs[7];

    regs[0] = rtc_tm->tm_sec;
    regs[1] = rtc_tm->tm_min;
    regs[2] = rtc_tm->tm_hour;
    regs[3] = rtc_tm->tm_mday;
    regs[4] = rtc_tm->tm_mon + 1;
    regs[5] = rtc_tm->tm_year % 100;
    regs[6] = rtc_tm->tm_wday;

    if (IP6103_write_regs(IP6103_RTC_SEC, 7, &regs[0]))
        goto ERR;

    return 0;
ERR:
    return -1;
}

static int IP61031301_rtc_read_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
    struct rtc_time *rtc_tm;
    unsigned int     regs[7];

    rtc_tm = &alrm->time;

    if (IP6103_read_regs(IP6103_RTC_SEC_ALM, 7, &regs[0]))
        goto ERR;

    rtc_tm->tm_sec   = regs[0];
    rtc_tm->tm_min   = regs[1];
    rtc_tm->tm_hour  = regs[2];
    rtc_tm->tm_mday  = regs[3];
    rtc_tm->tm_mon   = regs[4] - 1;
    rtc_tm->tm_year  = regs[5] + 2000 - 1900;
    rtc_tm->tm_wday  = regs[6];
    rtc_tm->tm_yday  = 0;
    rtc_tm->tm_isdst = 0;

    return 0;

ERR:
    return -1;
}

static int IP61031301_rtc_set_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
    struct rtc_time *rtc_tm;
    unsigned int     regs[7];

    rtc_tm  = &alrm->time;
    regs[0] = rtc_tm->tm_sec;
    regs[1] = rtc_tm->tm_min;
    regs[2] = rtc_tm->tm_hour;
    regs[3] = rtc_tm->tm_mday;
    regs[4] = rtc_tm->tm_mon + 1;
    regs[5] = rtc_tm->tm_year % 100;
    regs[6] = rtc_tm->tm_wday;

    if (IP6103_write_regs(IP6103_RTC_SEC_ALM, 7, &regs[0]))
        goto ERR;

    return 0;
ERR:
    return -1;
}

static const struct rtc_class_ops ipc_rtc_ops = {
    .read_time  = IP61031301_rtc_read_time,
    .set_time   = IP61031301_rtc_set_time,
    .read_alarm = IP61031301_rtc_read_alarm,
    .set_alarm  = IP61031301_rtc_set_alarm,
};

static int IP6103_rtc_probe(struct platform_device *pdev)
{
    int                ret = 0;
    struct rtc_device *rtc_dev;

    dump_stack();
    rtc_dev = devm_kzalloc(&pdev->dev, sizeof(struct rtc_device), GFP_KERNEL);

#ifdef CONFIG_PM_SLEEP
    device_set_wakeup_capable(&pdev->dev, true);
    device_wakeup_enable(&pdev->dev);
#endif

    rtc_dev = devm_rtc_device_register(&pdev->dev, dev_name(&pdev->dev), &ipc_rtc_ops, THIS_MODULE);

    if (IS_ERR(rtc_dev))
    {
        ret = PTR_ERR(rtc_dev);
        printk("[%s]: unable to register device (err=%d).\n", __func__, ret);
        return ret;
    }

    platform_set_drvdata(pdev, rtc_dev);

    // init rtc
    printk("[%s]: hardware initialize\n", __func__);

    return ret;
}

static int IP6103_rtc_remove(struct platform_device *pdev)
{
    struct rtc_device *rtc_dev = platform_get_drvdata(pdev);

    if (rtc_dev)
        kfree(rtc_dev);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int IP6103_rtc_suspend(struct platform_device *dev, pm_message_t state)
{
    return 0;
}

static int IP6103_rtc_resume(struct platform_device *pdev)
{
    struct rtc_device *rtc_dev = platform_get_drvdata(pdev);

    rtc_alarm_irq_enable(rtc_dev, 0);

    return 0;
}
#endif

static const struct of_device_id IP6103_rtc_of_match_table[] = {{.compatible = "IP6103-rtc"}, {}};

static struct platform_driver IP6103_rtc_driver = {
    .remove = IP6103_rtc_remove,
    .probe  = IP6103_rtc_probe,
    .driver =
        {
            .name           = "IP6103-rtc",
            .of_match_table = of_match_ptr(IP6103_rtc_of_match_table),
        },
#ifdef CONFIG_PM_SLEEP
    .suspend = IP6103_rtc_suspend,
    .resume  = IP6103_rtc_resume,
#endif
};

module_platform_driver(IP6103_rtc_driver);

MODULE_DESCRIPTION("IP6103 RTC driver");
MODULE_ALIAS("platform:IP6103618-rtc");
MODULE_LICENSE("GPL");
