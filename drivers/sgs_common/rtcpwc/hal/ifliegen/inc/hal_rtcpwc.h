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

#ifndef __HAL_RTCPWC_H__
#define __HAL_RTCPWC_H__

#define ISO_ACK_RETRY_TIME 50

struct hal_shadow
{
    u8  is_vaild;
    u32 value;
};

struct hal_fail_count
{
    u32 iso_fail;
    u32 read_fail;
    u32 clock_fail;
};

typedef struct
{
    u16 cmd0; // offset:0x00
    u16 cmd1; // offset:0x01
} suspend_rtc_info;

struct hal_rtcpwc_t
{
    /*
     * input parameters for hal driver
     */
    unsigned long rtc_base;
    u32           default_base;
    u8            iso_auto_regen;
    s16           offset_count;

    /*
     * output parameters for hal driver
     */
    struct hal_fail_count fail_count;

    /*
     * local parameters don't modify !!!
     */
    u8                default_state;
    u8                alm_inited;
    struct hal_shadow sw0;
    struct hal_shadow sw3;
    struct hal_shadow base_time;
    suspend_rtc_info  rtc_suspend_info;
};

enum HAL_RTCPWC_RET
{
    HAL_RTCPWC_SUCCESS,
    HAL_RTCPWC_DESC_DISABLE,
    HAL_RTCPWC_ALARM_ERR,
    HAL_RTCPWC_NO_INIT,
    HAL_RTCPWC_OFFSET_ERR,
};

extern void hal_rtc_init(struct hal_rtcpwc_t *hal);
extern int  hal_rtc_read_time(struct hal_rtcpwc_t *hal, u32 *seconds);
extern int  hal_rtc_set_time(struct hal_rtcpwc_t *hal, u32 seconds);
extern void hal_rtc_set_alarm_and_enable(struct hal_rtcpwc_t *hal, u32 seconds);
extern u32  hal_rtc_get_alarm_int(struct hal_rtcpwc_t *hal);
extern void hal_rtc_clear_alarm_int(struct hal_rtcpwc_t *hal);
extern void hal_rtc_alarm_enable(struct hal_rtcpwc_t *hal, u8 enable);
extern u8   hal_rtc_get_alarm_enable(struct hal_rtcpwc_t *hal);
extern void hal_rtc_get_alarm(struct hal_rtcpwc_t *hal, u32 *seconds);
extern void hal_rtc_interrupt(struct hal_rtcpwc_t *hal);
extern s16  hal_rtc_get_offset(struct hal_rtcpwc_t *hal);
extern void hal_rtc_set_offset(struct hal_rtcpwc_t *hal, s16 offset);
extern u32  hal_rtc_get_sw3(struct hal_rtcpwc_t *hal);
extern void hal_rtc_set_sw3(struct hal_rtcpwc_t *hal, u32 val);
extern void hal_rtc_suspend(struct hal_rtcpwc_t *hal);
extern void hal_rtc_resume(struct hal_rtcpwc_t *hal);

#endif
