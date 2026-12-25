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

#include <initcall.h>
#include <cam_inter_os.h>
#include <cam_os_wrapper.h>
#include <drv_voltage.h>
#include <drv_voltage_internal.h>

#define INTEROS_SC_L2R_CORE_VOLTAGE_SET 0xF1020000
#define INTEROS_SC_L2R_CORE_VOLTAGE_GET 0xF1020001

static u64 drv_voltage_server_set(u64 arg0, u64 arg1, u64 arg2, u64 arg3)
{
    int                  ret;
    u32                  share_phys;
    void *               share_virt;
    struct voltage_core *core;

    share_phys = arg1;

    share_virt = CamOsMemMap(share_phys, CamOsGetCacheLineSize(), 0);
    if (!share_virt)
    {
        CamOsPrintf("[VOLTAGE SERVER] memory mapping failed\n");
        return 0;
    }

    core = drv_voltage_get_core((char *)share_virt);
    if (!core)
    {
        CamOsPrintf("[VOLTAGE SERVER] get %s voltage core failed\n", (char *)share_virt);
        goto out;
    }

    ret = drv_voltage_set(core, arg2, arg3);
    if (ret)
    {
        CamOsPrintf("[VOLTAGE SERVER] %s voltage set failed %d\n", (char *)share_virt, ret);
        goto out;
    }

out:
    CamOsMemUnmap(share_virt, CamOsGetCacheLineSize());

    return 0;
}

static u64 drv_voltage_server_get(u64 arg0, u64 arg1, u64 arg2, u64 arg3)
{
    int                  ret;
    u32                  mv = 0;
    u32 *                demander;
    u32                  share_phys;
    void *               share_virt;
    struct voltage_core *core;

    share_phys = arg1;

    share_virt = CamOsMemMap(share_phys, CamOsGetCacheLineSize(), 0);
    if (!share_virt)
    {
        CamOsPrintf("[VOLTAGE SERVER] memory mapping failed\n");
        return 0;
    }

    core = drv_voltage_get_core((char *)share_virt);
    if (!core)
    {
        CamOsPrintf("[VOLTAGE SERVER] get %s voltage core failed\n", (char *)share_virt);
        goto out;
    }

    if (arg2 >= VOLTAGE_DEMANDER_MAX)
    {
        ret = drv_voltage_get(core, &mv);
        if (ret)
        {
            CamOsPrintf("[VOLTAGE SERVER] %s voltage set failed %d\n", (char *)share_virt, ret);
            goto out;
        }
    }
    else
    {
        demander = drv_voltage_demander_get(core);
        if (!demander)
        {
            CamOsPrintf("[VOLTAGE SERVER] %s voltage get demander failed\n", (char *)share_virt);
            goto out;
        }
        mv = demander[arg2];
    }

out:
    CamOsMemUnmap(share_virt, CamOsGetCacheLineSize());

    return mv;
}

static void drv_voltage_server_init(void)
{
    CamInterOsSignalReg(INTEROS_SC_L2R_CORE_VOLTAGE_SET, drv_voltage_server_set, "voltage set");
    CamInterOsSignalReg(INTEROS_SC_L2R_CORE_VOLTAGE_GET, drv_voltage_server_get, "voltage get");
}

rtos_subsys_initcall(drv_voltage_server_init);
