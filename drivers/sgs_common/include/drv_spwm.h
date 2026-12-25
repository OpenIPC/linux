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

#ifndef __DRV_SPWM_H__
#define __DRV_SPWM_H__

#include "drv_types.h"

#if defined(__KERNEL__) || defined(CAM_OS_LINUX_USER)
struct spwm_gp_cfg
{
    u8  mode;
    u8  step;
    u8  index;
    u8  scale;
    u32 group;
    u8  enable;
    u64 period;
    u8  stop_en;
    u8  clamp_en;
    u8  duty_len;
    u64 duty[64];
    u64 clamp_max;
    u64 clamp_min;
    u32 round_num;
} __attribute__((packed));

#define SPWM_IOC_MAXNR 6

#define IOCTL_SPWM_SET_GROUP_CFG_NR (0)
#define IOCTL_SPWM_GET_GROUP_CFG_NR (1)
#define IOCTL_SPWM_UPDATE_PERIOD_NR (2)
#define IOCTL_SPWM_UPDATE_DUTY_NR   (3)
#define IOCTL_SPWM_GROUP_STOP_NR    (4)
#define IOCTL_SPWM_GROUP_ROUND_NR   (5)

#define SPWM_IOC_MAGIC           's'
#define IOCTL_SPWM_SET_GROUP_CFG _IO(SPWM_IOC_MAGIC, IOCTL_SPWM_SET_GROUP_CFG_NR)
#define IOCTL_SPWM_GET_GROUP_CFG _IO(SPWM_IOC_MAGIC, IOCTL_SPWM_GET_GROUP_CFG_NR)
#define IOCTL_SPWM_UPDATE_PERIOD _IO(SPWM_IOC_MAGIC, IOCTL_SPWM_UPDATE_PERIOD_NR)
#define IOCTL_SPWM_UPDATE_DUTY   _IO(SPWM_IOC_MAGIC, IOCTL_SPWM_UPDATE_DUTY_NR)
#define IOCTL_SPWM_GROUP_STOP    _IO(SPWM_IOC_MAGIC, IOCTL_SPWM_GROUP_STOP_NR)
#define IOCTL_SPWM_GROUP_ROUND   _IO(SPWM_IOC_MAGIC, IOCTL_SPWM_GROUP_ROUND_NR)
#endif

#if defined(CAM_OS_RTK)
struct spwm_gp_cfg
{
    u8  mode;
    u8  step;
    u8  scale;
    u32 group;
    u8  enable;
    u64 period;
    u8  clamp_en;
    u8  duty_len;
    u64 duty[64];
    u32 round_num;
    u64 clamp_max;
    u64 clamp_min;
};

s32 drv_spwm_update_period(u32 group, u64 period);
s32 drv_spwm_set_sram_duty(u32 group, u8 index, u64 duty_ns);
s32 drv_spwm_update_duty(u32 group, u8 index, u8 len, u64 *duty_ns);
s32 drv_spwm_set_group_config(struct spwm_gp_cfg *gp_cfg);
s32 drv_spwm_get_group_config(struct spwm_gp_cfg *gp_cfg);
s32 drv_spwm_stop_enable(u32 group, u8 stop_en);
s32 drv_spwm_round_enable(u32 group, u32 round_num);
#endif

#endif
