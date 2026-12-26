/*
 * drv_remote_os_ctrl_test.c - Sgs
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

#include <linux/init.h>
#include <linux/printk.h>
#include <linux/cpumask.h>
#include <linux/smp.h>
#include <linux/random.h>
#include "drv_lw_notify.h"
#include "drv_remote_os_ctrl.h"
#include "cam_os_wrapper.h"

#define CORE_NUM   2
#define TEST_ROUND 5

static void _drv_remote_os_ctrl_test_thread_func(void *pUserdata)
{
    int *pnArg = (s32 *)pUserdata;
    int  i = 0, pass_cnt = 0;

    for (i = 0; i < TEST_ROUND; i++)
    {
        if (smp_processor_id() == *pnArg)
            pass_cnt++;
        CamOsMsSleep(30);
    }
    printk("%s affinity to Core%d, result: %d/%d %s\n", __func__, *pnArg, pass_cnt, TEST_ROUND,
           (TEST_ROUND - pass_cnt) ? "FAIL" : "OK");
}

static int _drv_remote_os_ctrl_test_init(void)
{
    int                nCoreId;
    CamOsThread        TaskHandle[CORE_NUM];
    CamOsThreadAttrb_t tAttr = {0};
    s32                nTaskArg[CORE_NUM];
    u32                nAffinity[CORE_NUM];
    u32                random = 0;

    get_random_bytes(&random, sizeof(random));
    CamOsMsSleep(random & 0xFF);

    printk("%s\n", __func__);

    CamInterOsLwNotify(LW_NOTIFY_RTOS_SHUTDOWN_ID, 10);
    drv_remote_os_ctrl_handle_shutdowned_rtos(50);

    CamOsMsSleep(100);

    tAttr.nPriority  = 50;
    tAttr.nStackSize = 0;

    for (nCoreId = 0; nCoreId < CORE_NUM; nCoreId++)
    {
        if (cpu_online(nCoreId))
        {
            CamOsPrintf("core %d is online\n", nCoreId);
            nTaskArg[nCoreId]  = nCoreId;
            nAffinity[nCoreId] = 1 << nCoreId;
            CamOsThreadCreate(&TaskHandle[nCoreId], &tAttr, (void *)_drv_remote_os_ctrl_test_thread_func,
                              (void *)&nTaskArg[nCoreId]);
            CamOsThreadSetAffinity(TaskHandle[nCoreId], (const CamOsCpuMask_t *)&nAffinity[nCoreId]);
        }
    }

    CamOsMsSleep(350);

    for (nCoreId = 0; nCoreId < CORE_NUM; nCoreId++)
    {
        if (cpu_online(nCoreId))
        {
            CamOsThreadJoin(TaskHandle[nCoreId]);
            CamOsPrintf("Test core %d finished\n", nCoreId);
        }
    }

    return 0;
}
fs_initcall(_drv_remote_os_ctrl_test_init);
