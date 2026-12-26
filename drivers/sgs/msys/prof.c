/*
 * prof.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
#include <linux/kernel.h>
#include <linux/types.h>
#include "ms_platform.h"
#include <drv_types.h>
#include <linux/io.h>
#include "registers.h"
#include <asm/arch_timer.h>
#include <linux/suspend.h>
#include "cam_os_wrapper.h"
#include "prof.h"
#ifdef CONFIG_SGS_DUALOS
#include "cam_inter_os.h"
#endif

#ifdef CONFIG_SGS_DUALOS
#define INTEROS_SC_L2R_BOOTING_TIME_GET 0xF1030000
#define INTEROS_SC_R2L_BOOTING_TIME_GET 0xF1030001
#define LOG_FROM_RTOS_LEN               4096
static int        disable_os_rtos = 0;
static int __init disable_rtos_func(char *str)
{
    disable_os_rtos = simple_strtol(str, NULL, 10);
    return 0;
}
early_param("disable_rtos", disable_rtos_func);
#elif defined(CONFIG_SGS_LIGHTNING)
extern void *g_rtos_timestamp_record;
#endif

#ifndef RECORD_IPL_ADDR
#define RECORD_IPL_ADDR (IMI_VIRT | 0xF000UL) // IPL
#endif
#ifndef RECORD_BL_ADDR
#define RECORD_BL_ADDR (IMI_VIRT | 0xF800UL) // BL
#endif

int g_record_inited = 0;
#ifdef CONFIG_IPL_RECORD_COPY
struct timecrecord tp_record_ipl = {0};
struct timecrecord tp_record_bl  = {0};
#endif
struct timecrecord tp_record_linux = {0};

void recode_timestamp_init(void)
{
    g_record_inited = 0;
}

unsigned int read_timestamp(void)
{
    u64 cycles  = arch_counter_get_cntpct();
    u64 usticks = div64_u64(cycles, 6 /*us_ticks_factor*/);
    return (unsigned int)usticks;
}

void recode_timestamp(int mark, const char *name)
{
    struct timecrecord *tc;

    tc = &tp_record_linux;
    if (!g_record_inited)
    {
        tc->count       = 0;
        g_record_inited = 1;
    }

    if (tc->count < MAX_RECORD)
    {
        tc->tt[tc->count].timestamp_us = read_timestamp();
        tc->tt[tc->count].mark         = mark;
        strncpy(tc->tt[tc->count].name, name, MAX_LANGTH - 1);
        tc->count++;
    }
}
EXPORT_SYMBOL(recode_timestamp);

static int boot_timestamp_print_info(struct timecrecord *ptTimeRec, char *buf, int bufLen)
{
    int i       = 0;
    int str_len = 0;

    if (ptTimeRec && (ptTimeRec->count <= MAX_RECORD) && (ptTimeRec->count > 0))
    {
        for (i = 0; i < ptTimeRec->count; i++)
        {
            ptTimeRec->tt[i].name[MAX_LANGTH - 1] = '\0';

            if (buf && bufLen)
            {
                str_len += scnprintf(buf + str_len, bufLen - str_len, "%03d time:%8u, diff:%8u, %s, %d\n", i,
                                     ptTimeRec->tt[i].timestamp_us,
                                     (ptTimeRec->tt[i].timestamp_us > ptTimeRec->tt[i ? i - 1 : i].timestamp_us)
                                         ? (ptTimeRec->tt[i].timestamp_us - ptTimeRec->tt[i ? i - 1 : i].timestamp_us)
                                         : 0,
                                     ptTimeRec->tt[i].name, ptTimeRec->tt[i].mark);
            }
        }
        if (buf)
        {
            str_len += scnprintf(buf + str_len, bufLen - str_len, "Total cost:%8u(us)\n",
                                 ptTimeRec->tt[ptTimeRec->count - 1].timestamp_us - ptTimeRec->tt[0].timestamp_us);
        }
    }

    return str_len;
}

int recode_show(char *buf)
{
    struct timecrecord *tc;
    int                 str_len = 0;

#ifdef CONFIG_IPL_RECORD_COPY
    tc = &tp_record_ipl;
#else
    tc = (struct timecrecord *)RECORD_IPL_ADDR;
    CamOsMemInvalidate(tc, 4096);
#endif
    if (tc->count <= MAX_RECORD && tc->count > 0)
    {
        str_len += scnprintf(buf + str_len, PAGE_SIZE - str_len, "IPL (%d records)\n", tc->count);
        str_len += boot_timestamp_print_info(tc, buf + str_len, PAGE_SIZE - str_len);
    }

#ifdef CONFIG_IPL_RECORD_COPY
    tc = &tp_record_bl;
#else
    tc = (struct timecrecord *)RECORD_BL_ADDR;
    CamOsMemInvalidate(tc, 4096);
#endif
    if (tc->count <= MAX_RECORD && tc->count > 0)
    {
        str_len += scnprintf(buf + str_len, PAGE_SIZE - str_len, "BL (%d records)\n", tc->count);
        str_len += boot_timestamp_print_info(tc, buf + str_len, PAGE_SIZE - str_len);
    }

#ifdef CONFIG_SGS_PROFILING_TIME_DUALOS
    if (!disable_os_rtos)
    {
        void *va = NULL;
        va       = kzalloc(LOG_FROM_RTOS_LEN, GFP_KERNEL);
        CamOsMemInvalidate(va, LOG_FROM_RTOS_LEN);
        CamInterOsSignal(INTEROS_SC_L2R_BOOTING_TIME_GET, CamOsMemVirtToPhys(va), LOG_FROM_RTOS_LEN, 0, NULL);
        CamOsMemInvalidate(va, LOG_FROM_RTOS_LEN);
        str_len += scnprintf(buf + str_len, PAGE_SIZE - str_len, "%s", (char *)va);
        kfree(va);
    }
#elif defined(CONFIG_SGS_LIGHTNING)
    if (g_rtos_timestamp_record)
    {
        tc = (struct timecrecord *)g_rtos_timestamp_record;
        str_len += scnprintf(buf + str_len, PAGE_SIZE - str_len, "RTOS (%d records)\n", tc->count);
        str_len += boot_timestamp_print_info(tc, buf + str_len, PAGE_SIZE - str_len);
    }
#endif

    tc = &tp_record_linux;
    if (tc->count <= MAX_RECORD && tc->count > 0)
    {
        str_len += scnprintf(buf + str_len, PAGE_SIZE - str_len, "LINUX (%d records)\n", tc->count);
        str_len += boot_timestamp_print_info(tc, buf + str_len, PAGE_SIZE - str_len);
    }

    return str_len;
}

#ifdef CONFIG_SGS_PROFILING_TIME_DUALOS
static u64 boot_timestamp_interos_get_log(u64 arg0, u64 bufPa, u64 bufLen, u64 arg3)
{
    char *              bufVa   = NULL;
    u32                 str_len = 0;
    struct timecrecord *tc      = NULL;

    bufVa = (char *)CamOsMemMap(bufPa, bufLen, TRUE);

    tc = &tp_record_linux;
    if (tc->count <= MAX_RECORD && tc->count > 0)
    {
        str_len += scnprintf(bufVa + str_len, bufLen - str_len, "LINUX (%d records)\n", tc->count);
        str_len += boot_timestamp_print_info(tc, bufVa + str_len, bufLen - str_len);
    }

    CamOsMemFlush(bufVa, CAM_OS_ALIGN_UP(str_len, CamOsGetCacheLineSize()));
    CamOsMemUnmap(bufVa, bufLen);

    return str_len;
}
#endif

#ifdef CONFIG_IPL_RECORD_COPY
static void early_boot_timestamp_copy(void)
{
    struct timecrecord *volatile tc;
    U32 size;

    /*
     * Copy IPL and uboot stage's timestamp data from SRAM section to DRAM before image pipe initial,
     * because some hardware IP use all SRAM section.
     */
    tc   = (struct timecrecord *)RECORD_IPL_ADDR;
    size = tc->count * sizeof(struct timestamp);
    if ((RECORD_BL_ADDR - RECORD_IPL_ADDR) > size)
    {
        memcpy(&tp_record_ipl, tc, size);
    }
    else
    {
        memcpy(&tp_record_ipl, tc, RECORD_BL_ADDR - RECORD_IPL_ADDR);
    }
    memset_io(tc, 0, RECORD_BL_ADDR - RECORD_IPL_ADDR);

    tc   = (struct timecrecord *)RECORD_BL_ADDR;
    size = tc->count * sizeof(struct timestamp);
    if ((RECORD_BL_ADDR - RECORD_IPL_ADDR) > size)
    {
        memcpy(&tp_record_bl, tc, size);
    }
    else
    {
        memcpy(&tp_record_bl, tc, RECORD_BL_ADDR - RECORD_IPL_ADDR);
    }
    memset_io(tc, 0, RECORD_BL_ADDR - RECORD_IPL_ADDR);
}

#ifdef CONFIG_PM_SLEEP
static int boot_timestamp_pm_callback(struct notifier_block *nb, unsigned long action, void *ptr)
{
    switch (action)
    {
        case PM_POST_SUSPEND:
            early_boot_timestamp_copy();
            break;

        default:
            return NOTIFY_DONE;
    }

    return NOTIFY_OK;
}
#endif
#endif

static int __init boot_timestamp_init(void)
{
#ifdef CONFIG_SGS_DUALOS
    if (!disable_os_rtos)
    {
        CamInterOsSignalReg(INTEROS_SC_R2L_BOOTING_TIME_GET, boot_timestamp_interos_get_log, "booting_time");
    }
#endif

#if defined(CONFIG_IPL_RECORD_COPY)
    early_boot_timestamp_copy();
#ifdef CONFIG_PM_SLEEP
    pm_notifier(boot_timestamp_pm_callback, 0);
#endif
#endif
    return 0;
}
late_initcall(boot_timestamp_init);
