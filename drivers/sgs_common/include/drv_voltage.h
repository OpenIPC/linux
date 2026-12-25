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

#ifndef __DRV_VOLTAGE_H__
#define __DRV_VOLTAGE_H__

#define FOREACH_DEMANDER(DEMANDER)             \
    {                                          \
        DEMANDER(VOLTAGE_DEMANDER_CPUFREQ)     \
        DEMANDER(VOLTAGE_DEMANDER_TEMPERATURE) \
        DEMANDER(VOLTAGE_DEMANDER_VENC)        \
        DEMANDER(VOLTAGE_DEMANDER_MIU)         \
        DEMANDER(VOLTAGE_DEMANDER_IPUFREQ)     \
        DEMANDER(VOLTAGE_DEMANDER_USER)        \
        DEMANDER(VOLTAGE_DEMANDER_MAX)         \
    }

/* Notice: Do not delete the redundant '()' otherwise checkpatch.pl will report an error */
#define GENERATE_ENUM(ENUM)     ENUM,
#define GENERATE_STRING(STRING) (#STRING),

typedef enum FOREACH_DEMANDER(GENERATE_ENUM) voltage_demander_e;

struct voltage_core;

struct voltage_core *drv_voltage_get_core(char *name);

int drv_voltage_get(struct voltage_core *core, u32 *mv);
int drv_voltage_set(struct voltage_core *core, u8 demander, u32 mv);
u32 drv_voltage_get_max(struct voltage_core *core);
u32 drv_voltage_get_min(struct voltage_core *core);

#endif
