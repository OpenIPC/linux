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

#include <cam_os_wrapper.h>
#include <cam_os_util.h>
#include <cam_os_util_list.h>
#include <drv_voltage.h>
#include <drv_voltage_internal.h>

static CAM_OS_LIST_HEAD(voltage_core_header);

struct voltage_core *drv_voltage_get_core(char *name)
{
    struct voltage_core *core;

    CAM_OS_LIST_FOR_EACH_ENTRY(core, &voltage_core_header, list)
    {
        if (!CamOsStrncmp(name, core->name, sizeof(core->name)))
        {
            return core;
        }
    }
    return 0;
}

int drv_voltage_register(struct voltage_core *core)
{
    if (drv_voltage_get_core(core->name))
    {
        return CAM_OS_PARAM_ERR;
    }

    core->registered = 1;
    CAM_OS_LIST_ADD_TAIL(&core->list, &voltage_core_header);

    return CAM_OS_OK;
}

int drv_voltage_sync(struct voltage_core *core)
{
    u8  demander;
    u32 max_mv = 0;

    if (!core)
    {
        return CAM_OS_PARAM_ERR;
    }

    if (!core->registered)
    {
        return CAM_OS_FAIL;
    }

    for (demander = 0; demander < VOLTAGE_DEMANDER_MAX; demander++)
    {
        if (demander == VOLTAGE_DEMANDER_USER)
        {
            continue;
        }

        if (core->demander_voltage[demander] > max_mv)
        {
            max_mv = core->demander_voltage[demander];
        }
    }

    if (max_mv && core->ops->set)
    {
        return core->ops->set(core, max_mv);
    }

    return CAM_OS_OK;
}

int drv_voltage_set(struct voltage_core *core, u8 demander, u32 mv)
{
    if (!core)
    {
        return CAM_OS_PARAM_ERR;
    }

    if (!core->registered)
    {
        return CAM_OS_FAIL;
    }

    core->demander_voltage[demander] = mv;

    if (demander == VOLTAGE_DEMANDER_USER)
    {
        if (core->ops->set)
        {
            return core->ops->set(core, mv);
        }
        return CAM_OS_FAIL;
    }
    return drv_voltage_sync(core);
}

int drv_voltage_get(struct voltage_core *core, u32 *mv)
{
    if (!core)
    {
        return CAM_OS_PARAM_ERR;
    }

    if (!core->registered)
    {
        return CAM_OS_FAIL;
    }

    if (core->ops->get)
    {
        return core->ops->get(core, mv);
    }

    return CAM_OS_FAIL;
}

u32 *drv_voltage_demander_get(struct voltage_core *core)
{
    if (core)
    {
        return core->demander_voltage;
    }
    return 0;
}

u32 drv_voltage_get_max(struct voltage_core *core)
{
    return core->max_mv;
}

u32 drv_voltage_get_min(struct voltage_core *core)
{
    return core->min_mv;
}
