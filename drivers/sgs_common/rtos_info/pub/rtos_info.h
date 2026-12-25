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

#ifndef __RTOS_INFO_H__
#define __RTOS_INFO_H__

#include "cam_os_wrapper.h"
#define RTOS_INFO_OFFSET 0x400

#if defined(CAM_OS_RTK)
#include "sys_sys_cache.h"
#define RTOS_INFO_RW_VAR_DECLARE(type, name, init)                                               \
    union                                                                                        \
    {                                                                                            \
        type val;                                                                                \
        char padding[(sizeof(type) + DATA_CACHE_ENTRY_SIZE - 1) & ~(DATA_CACHE_ENTRY_SIZE - 1)]; \
    } name __attribute__((aligned(DATA_CACHE_ENTRY_SIZE))) = {.val = init}
#endif

typedef struct
{
    unsigned long rtosInfoVA;
    unsigned long consoleTxRingBufVA;
    unsigned long consoleTxRingEndVA;
    unsigned long consoleTxRingHeadVA;
    unsigned long consoleTxRingTailVA;
    unsigned long CamInterOsLwNotifyIdL2RVA;
    unsigned long CamInterOsLwNotifyIdR2LVA;
    unsigned long rtosShutdownDoneVA;
    unsigned long rtosTimestampRecordVA;
} RTOS_INFO;

#ifdef CAM_OS_LINUX_KERNEL
unsigned long drv_rtos_info_va_to_pa(unsigned long va);
void *        drv_rtos_info_get_consoleTxRingBuf(void);
void *        drv_rtos_info_get_consoleTxRingEnd(void);
void *        drv_rtos_info_get_consoleTxRingHead(void);
void *        drv_rtos_info_get_consoleTxRingTail(void);
void *        drv_rtos_info_get_CamInterOsLwNotifyIdL2R(void);
void *        drv_rtos_info_get_CamInterOsLwNotifyIdR2L(void);
void *        drv_rtos_info_get_rtosShutdownDone(void);
void *        drv_rtos_info_get_rtosTimestampRecord(void);
#elif defined(CAM_OS_RTK)
void drv_rtos_info_flush(void);
#endif

#endif
