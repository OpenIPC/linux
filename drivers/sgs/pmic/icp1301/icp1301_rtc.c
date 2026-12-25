/*
 * icp1301_rtc.c- Sgs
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
#include "icp1301.h"

extern int icp_write_regs(unsigned int reg, unsigned short num, unsigned int *val);
extern int icp_read_regs(unsigned int reg, unsigned short num, unsigned int *val);

int icp1301_rtc_read_time(struct device *dev, struct rtc_time *rtc_tm)
{
    unsigned int regs[7];
    unsigned int ctrl;

    if (icp_read_regs(ICP1301_REG_RTC_CTRL, 1, &ctrl))
        goto ERR;
    ctrl |= (0x80 | 0x40);
    if (icp_write_regs(ICP1301_REG_RTC_CTRL, 1, &ctrl))
        goto ERR;

    if (icp_read_regs(ICP1301_REG_SECONDS, 7, &regs[0]))
        goto ERR;

    ctrl &= ~(0x80 | 0x40);
    if (icp_write_regs(ICP1301_REG_RTC_CTRL, 1, &ctrl))
        goto ERR;

    rtc_tm->tm_sec   = bcd2bin(regs[0]);
    rtc_tm->tm_min   = bcd2bin(regs[1]);
    rtc_tm->tm_hour  = bcd2bin(regs[2]);
    rtc_tm->tm_mday  = bcd2bin(regs[3]);
    rtc_tm->tm_mon   = bcd2bin(regs[4]) - 1;
    rtc_tm->tm_year  = bcd2bin(regs[5]) + 2000 - 1900;
    rtc_tm->tm_wday  = bcd2bin(regs[6]);
    rtc_tm->tm_yday  = 0;
    rtc_tm->tm_isdst = 0;
    return 0;
ERR:
    return -1;
}

int icp1301_rtc_set_time(struct device *dev, struct rtc_time *rtc_tm)
{
    unsigned int regs[7];
    unsigned int ctrl;

    regs[0] = bin2bcd(rtc_tm->tm_sec);
    regs[1] = bin2bcd(rtc_tm->tm_min);
    regs[2] = bin2bcd(rtc_tm->tm_hour);
    regs[3] = bin2bcd(rtc_tm->tm_mday);
    regs[4] = bin2bcd(rtc_tm->tm_mon + 1);
    regs[5] = bin2bcd(rtc_tm->tm_year % 100);
    regs[6] = bin2bcd(rtc_tm->tm_wday);

    if (icp_read_regs(ICP1301_REG_RTC_CTRL, 1, &ctrl))
        goto ERR;
    ctrl |= 0x01;
    if (icp_write_regs(ICP1301_REG_RTC_CTRL, 1, &ctrl))
        goto ERR;
    if (icp_write_regs(ICP1301_REG_SECONDS, 7, &regs[0]))
        goto ERR;
    ctrl &= ~0x01;
    if (icp_write_regs(ICP1301_REG_RTC_CTRL, 1, &ctrl))
        goto ERR;
    return 0;

ERR:
    return -1;
}

static int icp1301_rtc_read_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
    struct rtc_time *rtc_tm;
    unsigned int     regs[7];

    rtc_tm = &alrm->time;

    if (icp_read_regs(ICP1301_REG_ALARM_SECONDS, 6, &regs[0]))
        goto ERR;

    rtc_tm->tm_sec   = bcd2bin(regs[0]);
    rtc_tm->tm_min   = bcd2bin(regs[1]);
    rtc_tm->tm_hour  = bcd2bin(regs[2]);
    rtc_tm->tm_mday  = bcd2bin(regs[3]);
    rtc_tm->tm_mon   = bcd2bin(regs[4]) - 1;
    rtc_tm->tm_year  = bcd2bin(regs[5]) + 2000 - 1900;
    rtc_tm->tm_wday  = 0;
    rtc_tm->tm_yday  = 0;
    rtc_tm->tm_isdst = 0;

    icp_read_regs(ICP1301_REG_RTC_INT, 1, &regs[0]);
    alrm->enabled = !!(regs[0] & 0x08);
    return 0;

ERR:
    return -1;
}

static int icp1301_rtc_set_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
    struct rtc_time *rtc_tm;

    unsigned int regs[7];

    rtc_tm = &alrm->time;

    regs[0] = bin2bcd(rtc_tm->tm_sec);
    regs[1] = bin2bcd(rtc_tm->tm_min);
    regs[2] = bin2bcd(rtc_tm->tm_hour);
    regs[3] = bin2bcd(rtc_tm->tm_mday);
    regs[4] = bin2bcd(rtc_tm->tm_mon + 1);
    regs[5] = bin2bcd(rtc_tm->tm_year % 100);
    if (icp_write_regs(ICP1301_REG_ALARM_SECONDS, 7, &regs[0]))
        goto ERR;

    if (icp_read_regs(ICP1301_REG_RTC_INT, 1, &regs[0]))
        goto ERR;
    if (alrm->enabled)
        regs[0] |= 0x08;
    else
        regs[0] &= ~0x08;
    icp_write_regs(ICP1301_REG_RTC_INT, 1, &regs[0]);

    return 0;

ERR:
    return -1;
}

static const struct rtc_class_ops ipc_rtc_ops = {
    .read_time  = icp1301_rtc_read_time,
    .set_time   = icp1301_rtc_set_time,
    .read_alarm = icp1301_rtc_read_alarm,
    .set_alarm  = icp1301_rtc_set_alarm,
};

static int icp_rtc_probe(struct platform_device *pdev)
{
    int                ret = 0;
    struct rtc_device *rtc_dev;

    rtc_dev = devm_kzalloc(&pdev->dev, sizeof(struct rtc_device), GFP_KERNEL);

#ifdef CONFIG_PM_SLEEP
    device_set_wakeup_capable(&pdev->dev, true);
    device_wakeup_enable(&pdev->dev);
#endif

    rtc_dev = devm_rtc_device_register(&pdev->dev, dev_name(&pdev->dev), &ipc_rtc_ops, THIS_MODULE);

    if (IS_ERR(rtc_dev))
    {
        ret = PTR_ERR(rtc_dev);
        icp_err("[%s]: unable to register device (err=%d).\n", __func__, ret);
        return ret;
    }

    platform_set_drvdata(pdev, rtc_dev);

    // init rtc
    icp_info("[%s]: hardware initialize\n", __func__);

    return ret;
}

static int icp_rtc_remove(struct platform_device *pdev)
{
    struct rtc_device *rtc_dev = platform_get_drvdata(pdev);

    if (rtc_dev)
        kfree(rtc_dev);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int icp_rtc_suspend(struct platform_device *dev, pm_message_t state)
{
    return 0;
}

static int icp_rtc_resume(struct platform_device *pdev)
{
    struct rtc_device *rtc_dev = platform_get_drvdata(pdev);

    rtc_alarm_irq_enable(rtc_dev, 0);

    return 0;
}
#endif

static const struct of_device_id icp_rtc_of_match_table[] = {{.compatible = "ly,icp1301_rtc"}, {}};

static struct platform_driver icp_rtc_driver = {
    .remove = icp_rtc_remove,
    .probe  = icp_rtc_probe,
    .driver =
        {
            .name           = "icp1301_rtc",
            .of_match_table = of_match_ptr(icp_rtc_of_match_table),
        },
#ifdef CONFIG_PM_SLEEP
    .suspend = icp_rtc_suspend,
    .resume  = icp_rtc_resume,
#endif
};

module_platform_driver(icp_rtc_driver);

MODULE_AUTHOR("laiyuanren");
MODULE_DESCRIPTION("ICP1301 RTC Driver");
MODULE_LICENSE("GPL");
