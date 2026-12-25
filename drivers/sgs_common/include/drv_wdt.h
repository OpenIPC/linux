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

#ifndef __DRV_WDT_H__
#define __DRV_WDT_H__

typedef void (*drv_wdt_callback)(void *pdata);

void *drv_wdt_get(int wdt_id);
void  drv_wdt_put(void *wdt_handle);
int   drv_wdt_ping(void *wdt_handle);
int   drv_wdt_set_pretimeout(void *wdt_handle, unsigned int timeout);
int   drv_wdt_register_pretimeout_callback(void *wdt_handle, drv_wdt_callback callback, void *pdata);
int   drv_wdt_set_timeout(void *wdt_handle, unsigned int timeout);
int   drv_wdt_start(void *wdt_handle);
int   drv_wdt_stop(void *wdt_handle);

#endif /* __DRV_WDT_H__ */
