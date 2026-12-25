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

#include "cam_os_wrapper.h"

#ifndef __DRV_LW_NOTIFY_H__
#define __DRV_LW_NOTIFY_H__

#define LW_NOTIFY_IPI_RTOS_2_LINUX 10
#define LW_NOTIFY_IPI_LINUX_2_RTOS 11
#define LW_NOTIFY_ID_READY         -1
#define RTOS_CORE_ID               1

enum
{
    LW_NOTIFY_RTOS_SHUTDOWN_ID = 0,
    LW_NOTIFY_RTOS_SHUTDOWN_FORCE_ID,
    LW_NOTIFY_RTOS_LINUX_READY_ID,
    LW_NOTIFY_RTOS_MAX_ID
};

enum
{
    LW_NOTIFY_LINUX_LIGHTNING_ID = 0,
    LW_NOTIFY_LINUX_MAX_ID
};

typedef struct
{
    struct CamOsListHead_t link_list_node;
    u32                    id;
    char                   name[16];
    void (*func)(void);
} CamInterOsLwNotifyList_t;

u8   CamInterOsLwNotifyReg(u32 id, void (*func)(void), const char *name);
u8   CamInterOsLwNotifyDereg(u32 id);
u8   CamInterOsLwNotify(u32 id, u32 timeout_ms);
void drv_lw_notify_handler(void);

#endif
