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

#ifndef __DRV_TIMER_H__
#define __DRV_TIMER_H__

typedef void (*drv_timer_callback)(void *pdata);
typedef void *drv_timer_handle;

enum drv_timer_mode
{
    DRV_TIMER_MODE_ONESHOT,
    DRV_TIMER_MODE_RUNLOOP,
};

drv_timer_handle drv_timer_register(unsigned int timer_id, enum drv_timer_mode mode, drv_timer_callback callback,
                                    void *pdata);
int              drv_timer_unregister(drv_timer_handle handle);
int              drv_timer_start_us(drv_timer_handle handle, unsigned long long exp_time);
int              drv_timer_start(drv_timer_handle handle, unsigned long long exp_time);
int              drv_timer_stop(drv_timer_handle handle);
int              drv_timer_get_current(drv_timer_handle handle, unsigned long long *ptime);
int              drv_timer_device_count(void);
int              drv_timer_find_idle(void);
#endif //__DRV_TIMER_H__
