/*
* hal_rtcpwc.h- Sigmastar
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

#ifndef __HAL_RTCPWC_H__
#define __HAL_RTCPWC_H__

#define RTC_DEBUG               1

#define ISO_ACK_RETRY_TIME      20

#if RTC_DEBUG
#define RTC_DBG(fmt, arg...) printk(KERN_INFO fmt, ##arg)
#else
#define RTC_DBG(fmt, arg...)
#endif
#define RTC_ERR(fmt, arg...) printk(KERN_ERR fmt, ##arg)

struct hal_rtcpwc_t {
    u32 rtc_base;
    u32 default_base;
    u8  iso_fail;
    u8  pwc_io4_valid;
    u32 pwc_io4_value;
    u8  pwc_io5_valid;
    u32 pwc_io5_value;
    u8  pwc_alm_valid;
    u32 pwc_alm_value;
    unsigned long alarm_time;
};

extern int hal_rtc_read_time(struct hal_rtcpwc_t *hal, u64 *second);
extern int hal_rtc_set_time(struct hal_rtcpwc_t *hal, u32 seconds);
extern void hal_rtc_alarm_init(struct hal_rtcpwc_t *hal);
extern void hal_rtc_set_alarm(struct hal_rtcpwc_t *hal, unsigned long seconds);
extern u32 hal_rtc_get_rddata(struct hal_rtcpwc_t *hal);

#endif
