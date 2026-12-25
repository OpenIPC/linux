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

#ifndef __DRV_RTCPWC_H__
#define __DRV_RTCPWC_H__

#if defined(CAM_OS_RTK)
#include <time.h>
struct rtc_wkalrm
{
    u8         enabled; /* 0 = alarm disabled, 1 = alarm enabled */
    u8         pending; /* 0 = alarm not pending, 1 = alarm pending */
    struct tm *time;    /* time the alarm is set to */
    u32        mseconds;
};

typedef int (*drv_rtcpwc_callback)(void);

int  drv_rtcpwc_read_time(struct tm *ptime);
int  drv_rtcpwc_set_time(struct tm *ptime);
int  drv_rtcpwc_read_alarm(struct rtc_wkalrm *alarm);
int  drv_rtcpwc_set_alarm(struct rtc_wkalrm *alarm);
void drv_rtcpwc_cb_register(drv_rtcpwc_callback callback);
void drv_rtcpwc_cb_unregister(void);

#endif // CAM_OS_RTK

#endif // __DRV_RTCPWC_H__
