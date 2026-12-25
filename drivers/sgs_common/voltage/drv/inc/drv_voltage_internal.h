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

#ifndef __DRV_VOLTAGE_CORE_H__
#define __DRV_VOLTAGE_CORE_H__

struct voltage_operations
{
    int (*get)(struct voltage_core *, u32 *mv);
    int (*set)(struct voltage_core *, u32 mv);
};

struct voltage_core
{
    char name[32];
    u32  max_mv;
    u32  min_mv;
    u8   registered;
    u32  demander_voltage[VOLTAGE_DEMANDER_MAX];

    struct voltage_operations *ops;
    struct CamOsListHead_t     list;
};

int  drv_voltage_register(struct voltage_core *core);
u32 *drv_voltage_demander_get(struct voltage_core *core);
int  drv_voltage_sync(struct voltage_core *core);

#endif
