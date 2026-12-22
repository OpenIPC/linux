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

#define RTC_DEBUG               0

#define ISO_ACK_RETRY_TIME      50

#if RTC_DEBUG
#define RTC_DBG(fmt, arg...) printk("[%s] "fmt, __FUNCTION__, ##arg)
#else
#define RTC_DBG(fmt, arg...)
#endif
#define RTC_ERR(fmt, arg...) printk(KERN_ERR fmt, ##arg)

struct hal_rtcpwc_t {
    u32 rtc_base;
    u32 default_base;
    u32 iso_fail;
    u8  iso_auto_regen;
    u8  pwc_io0_hiz;
    u8  pwc_io2_valid;
    u32 pwc_io2_cmp;
    u32 pwc_io2_vlsel;
    u32 pwc_io2_vhsel;
    u8  pwc_io3_pu;
    u8  pwc_io4_valid;
    u32 pwc_io4_value;
    u8  pwc_io5_valid;
    u32 pwc_io5_value;
    u8  pwc_alm_enable;
    u8  pwc_alm_init_on;
    unsigned long alarm_time;
};

enum hal_rtc_wakeup{
    RTC_IO0_WAKEUP    = 1,
    RTC_IO1_WAKEUP    = 2,
    RTC_IO2_WAKEUP    = 3,
    RTC_IO3_WAKEUP    = 4,
    RTC_ALARM_WAKEUP  = 6,
    RTC_WAKEUP_MAX    = 7,
};

enum hal_rtc_event{
    RTC_IO0_STATE    = 1,
    RTC_IO1_STATE    = 2,
    RTC_IO2_STATE    = 3,
    RTC_IO3_STATE    = 4,
    RTC_STATE_MAX    = 5,
};

extern void hal_rtc_init(struct hal_rtcpwc_t *hal);
extern int hal_rtc_read_time(struct hal_rtcpwc_t *hal, unsigned long *second);
extern int hal_rtc_set_time(struct hal_rtcpwc_t *hal, u32 seconds);
extern void hal_rtc_set_alarm(struct hal_rtcpwc_t *hal, unsigned long seconds);
extern u32 hal_rtc_get_rddata(struct hal_rtcpwc_t *hal);
extern u32 hal_rtc_get_alarm_int(struct hal_rtcpwc_t *hal);
extern void hal_rtc_clear_alarm_int(struct hal_rtcpwc_t *hal);
extern void hal_rtc_power_off(struct hal_rtcpwc_t *hal);
extern void hal_rtc_alarm_enable(struct hal_rtcpwc_t *hal, u8 enable);
extern void hal_rtc_get_alarm(struct hal_rtcpwc_t *hal, unsigned long *seconds);
extern void hal_rtc_interrupt(struct hal_rtcpwc_t *hal);
extern u16 hal_rtc_get_sw2(struct hal_rtcpwc_t *hal);
extern void hal_rtc_set_sw2(struct hal_rtcpwc_t *hal, u16 val);
extern u16 hal_rtc_get_sw3(struct hal_rtcpwc_t *hal);
extern void hal_rtc_set_sw3(struct hal_rtcpwc_t *hal, u16 val);
extern char* hal_rtc_get_wakeup_name(struct hal_rtcpwc_t *hal);
extern u16 hal_rtc_get_wakeup_value(struct hal_rtcpwc_t *hal);
extern u16 hal_rtc_get_event_state(struct hal_rtcpwc_t *hal);
extern char** hal_rtc_get_event_name(struct hal_rtcpwc_t *hal);

#endif
