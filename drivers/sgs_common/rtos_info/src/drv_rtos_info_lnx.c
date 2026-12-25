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
#include "linux/init.h"
#include "linux/kernel.h"
#include "prof.h"

unsigned long g_rtos_addr = 0;

#define RTOS_INFO_PA (g_rtos_addr + RTOS_INFO_OFFSET)

#define declare_drv_rtos_info_get_func(member, type)                  \
    void *drv_rtos_info_get_##member(void)                            \
    {                                                                 \
        RTOS_INFO *   pRtosInfo = NULL;                               \
        unsigned long pa        = 0;                                  \
        static void * ret       = NULL;                               \
                                                                      \
        if (ret)                                                      \
            return ret;                                               \
                                                                      \
        pRtosInfo = _drv_rtos_info_get_rtos_info();                   \
        if (!pRtosInfo)                                               \
            return NULL;                                              \
                                                                      \
        pa = drv_rtos_info_va_to_pa(pRtosInfo->member##VA);           \
        if (pa < g_rtos_addr)                                         \
        {                                                             \
            printk(KERN_EMERG                                         \
                   "%s: something wrong. VA = 0x%08lX"                \
                   ", PA = 0x%08lX, g_rtos_addr = 0x%08lX\n",         \
                   __func__, pRtosInfo->member##VA, pa, g_rtos_addr); \
            return NULL;                                              \
        }                                                             \
                                                                      \
        ret = CamOsMemMap(pa, sizeof(type), 0);                       \
        if (!ret)                                                     \
        {                                                             \
            printk(KERN_EMERG "%s: CamOsMemMap Fail.\n", __func__);   \
            return NULL;                                              \
        }                                                             \
        return ret;                                                   \
    }

static int __init _get_rtos_addr(char *param)
{
    unsigned int tmp = 0;
    if (get_option(&param, &tmp))
        g_rtos_addr = tmp;

    return 0;
}
early_param("rtos_addr", _get_rtos_addr);

static RTOS_INFO *_drv_rtos_info_get_rtos_info(void)
{
    static RTOS_INFO *pRtosInfo = NULL;

    if (!pRtosInfo)
    {
        pRtosInfo = (RTOS_INFO *)CamOsMemMap(RTOS_INFO_PA, sizeof(RTOS_INFO), 0);
        if (!pRtosInfo)
        {
            printk(KERN_EMERG "%s: Fail to map Rtos info\n", __func__);
            return NULL;
        }
    }
    return pRtosInfo;
}

/* Turn a RTOS' VA to PA
 * @param va[in] A Rtos' virtual address
 * @return Physicall address
 */
unsigned long drv_rtos_info_va_to_pa(unsigned long va)
{
    RTOS_INFO *pRtosInfo = _drv_rtos_info_get_rtos_info();

    if (!pRtosInfo)
        return 0;

    return RTOS_INFO_PA + va - pRtosInfo->rtosInfoVA;
}

declare_drv_rtos_info_get_func(consoleTxRingBuf, u8 *);
declare_drv_rtos_info_get_func(consoleTxRingEnd, u32);
declare_drv_rtos_info_get_func(consoleTxRingHead, u32);
declare_drv_rtos_info_get_func(consoleTxRingTail, u32);
declare_drv_rtos_info_get_func(CamInterOsLwNotifyIdL2R, u32);
declare_drv_rtos_info_get_func(CamInterOsLwNotifyIdR2L, u32);
declare_drv_rtos_info_get_func(rtosShutdownDone, bool);
declare_drv_rtos_info_get_func(rtosTimestampRecord, struct timecrecord);
