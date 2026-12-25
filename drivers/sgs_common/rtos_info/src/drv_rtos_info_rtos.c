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

#include "rtos_info.h"
#include "sys_sys_ringbuf.h"
#include "initcall.h"
#ifdef CONFIG_BOOT_TIMESTAMP_SUPPORT
#include "sys_sys_boot_timestamp.h"
extern struct timecrecord tp_record_rtos;
#endif

#if defined(CONFIG_CONSOLE_BUFFER_MODE_SUPPORT)
extern SSRtosRingBuf_t ConsoleTxRingBuf;
#endif
#ifdef  CONFIG_LW_NOTIFY_SUPPORT
extern u32 gCamInterOsLwNotifyIdL2R;
extern u32 gCamInterOsLwNotifyIdR2L;
#endif
#ifdef CONFIG_LIGHTNING_SUPPORT
extern bool bRtosShutdownDone;
#endif

RTOS_INFO gstRtosInfo __attribute__((section(".rtos_info"))) = {
    .rtosInfoVA = (unsigned long)&gstRtosInfo,

#if defined(CONFIG_CONSOLE_BUFFER_MODE_SUPPORT)
    .consoleTxRingBufVA = (unsigned long)&(ConsoleTxRingBuf.buf),
    .consoleTxRingEndVA = (unsigned long)&(ConsoleTxRingBuf.end),
    .consoleTxRingHeadVA = (unsigned long)&(ConsoleTxRingBuf.head),
    .consoleTxRingTailVA = (unsigned long)&(ConsoleTxRingBuf.tail),
#else
    .consoleTxRingBufVA = 0,
    .consoleTxRingEndVA = 0,
    .consoleTxRingHeadVA = 0,
    .consoleTxRingTailVA = 0,
#endif

#ifdef  CONFIG_LW_NOTIFY_SUPPORT
    .CamInterOsLwNotifyIdL2RVA = (unsigned long)&gCamInterOsLwNotifyIdL2R,
    .CamInterOsLwNotifyIdR2LVA = (unsigned long)&gCamInterOsLwNotifyIdR2L,
#else
    .CamInterOsLwNotifyIdL2RVA = 0,
    .CamInterOsLwNotifyIdR2LVA = 0,
#endif

#ifdef CONFIG_LIGHTNING_SUPPORT
    .rtosShutdownDoneVA = (unsigned long)&bRtosShutdownDone,
#else
    .rtosShutdownDoneVA = 0,
#endif
#ifdef CONFIG_BOOT_TIMESTAMP_SUPPORT
    .rtosTimestampRecordVA = (unsigned long)&tp_record_rtos,
#else
    .rtosTimestampRecordVA = 0,
#endif
};

void drv_rtos_info_flush(void)
{
#if defined(CONFIG_CONSOLE_BUFFER_MODE_SUPPORT)
    CamOsMemFlush(&ConsoleTxRingBuf, DATA_CACHE_ENTRY_SIZE);
    CamOsMemFlush(ConsoleTxRingBuf.buf, ConsoleTxRingBuf.end);
#endif
#ifdef CONFIG_LIGHTNING_SUPPORT
    CamOsMemFlush(&bRtosShutdownDone, DATA_CACHE_ENTRY_SIZE);
#endif
#ifdef CONFIG_BOOT_TIMESTAMP_SUPPORT
    CamOsMemFlush(&tp_record_rtos, CAM_OS_ALIGN_UP(sizeof(struct timecrecord), DATA_CACHE_ENTRY_SIZE));
#endif
}

static void _drv_rtos_info_init(void)
{
    CamOsMemFlush(&gstRtosInfo, CAM_OS_ALIGN_UP(sizeof(RTOS_INFO), DATA_CACHE_ENTRY_SIZE));
#ifdef CONFIG_LIGHTNING_SUPPORT
    CamOsMemFlush(&bRtosShutdownDone, DATA_CACHE_ENTRY_SIZE);
#endif
}
premain_2nd_initcall(_drv_rtos_info_init);
