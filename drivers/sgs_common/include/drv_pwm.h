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

#ifndef __DRV_PWM_H__
#define __DRV_PWM_H__

#include "drv_types.h"

#if defined(__KERNEL__) || defined(CAM_OS_LINUX_USER)
struct pwm_ch_cfg
{
    u64 duty;
    u64 shift;
    u64 period;
    u8  enable;
    u32 channel;
    u32 polarity;

#ifdef CONFIG_SGS_PWM_DDT
    u64 p_ddt;
    u64 n_ddt;
    u8  ddt_en;
#endif
};

struct pwm_gp_cfg
{
    u64 duty;
    u64 shift;
    u32 group;
    u64 period;
    u8  enable;
    u8  stop_en;
    u32 polarity;
    u32 round_num;
};

#define PWM_IOC_MAXNR 6

#define IOCTL_PWM_SET_CHAN_CFG_NR  (0)
#define IOCTL_PWM_GET_CHAN_CFG_NR  (1)
#define IOCTL_PWM_SET_GROUP_CFG_NR (2)
#define IOCTL_PWM_GET_GROUP_CFG_NR (3)
#define IOCTL_PWM_GROUP_STOP_NR    (4)
#define IOCTL_PWM_GROUP_ROUND_NR   (5)

#define PWM_IOC_MAGIC           'p'
#define IOCTL_PWM_SET_CHAN_CFG  _IO(PWM_IOC_MAGIC, IOCTL_PWM_SET_CHAN_CFG_NR)
#define IOCTL_PWM_GET_CHAN_CFG  _IO(PWM_IOC_MAGIC, IOCTL_PWM_GET_CHAN_CFG_NR)
#define IOCTL_PWM_SET_GROUP_CFG _IO(PWM_IOC_MAGIC, IOCTL_PWM_SET_GROUP_CFG_NR)
#define IOCTL_PWM_GET_GROUP_CFG _IO(PWM_IOC_MAGIC, IOCTL_PWM_GET_GROUP_CFG_NR)
#define IOCTL_PWM_GROUP_STOP    _IO(PWM_IOC_MAGIC, IOCTL_PWM_GROUP_STOP_NR)
#define IOCTL_PWM_GROUP_ROUND   _IO(PWM_IOC_MAGIC, IOCTL_PWM_GROUP_ROUND_NR)
#endif

#if defined(CAM_OS_RTK)
struct pwm_ch_cfg
{
    u64 duty;
    u64 shift;
    u8  polar;
    u64 period;
    u32 channel;
};

struct pwm_gp_cfg
{
    u64 duty;
    u64 shift;
    u8  polar;
    u32 group;
    u64 period;
};

struct pwm_device
{
    u32 group;
    u32 channel;
};

s32 drv_pwm_set_period(u32 channel, u64 period, u8 sync);
s32 drv_pwm_set_duty(u32 channel, u64 duty, u8 sync);
s32 drv_pwm_set_shift(u32 channel, u64 shift, u8 sync);
s32 drv_pwm_set_polarity(u32 channel, u64 polar, u8 sync);
s32 drv_pwm_set_chan_config(struct pwm_ch_cfg *pwm_ch);
s32 drv_pwm_get_chan_config(struct pwm_ch_cfg *pwm_ch);
s32 drv_pwm_channel_enable(u32 channel, u8 enable);
s32 drv_pwm_set_group_config(struct pwm_gp_cfg *pwm_gp);
s32 drv_pwm_get_group_config(struct pwm_gp_cfg *pwm_gp);
s32 drv_pwm_group_enable(u32 group, u8 enable);
s32 drv_pwm_stop_enable(u32 group, u8 stop_en);
s32 drv_pwm_update_enable(u32 grou);
s32 drv_pwm_round_enable(u32 group, u32 round_num);
#ifdef CONFIG_SGS_PWM_DDT
s32 drv_pwm_set_deadtime(u32 channel, u64 p_ddt, u64 n_ddt);
s32 drv_pwm_ddt_enable(u32 channel, u8 enable);
s32 drv_pwm_ddt_break(u32 channel, u8 break_pol, u8 enable);
#endif
#endif

#if defined(__KERNEL__) || defined(CAM_OS_RTK)
struct pwm_common_state
{
    u64 duty;
    u64 period;
    u8  enabled;
    u8  polarity;
};

enum pwm_common_args
{
    COMMON_PWM_ALL,
    COMMON_PWM_PERIOD,
    COMMON_PWM_DUTY,
    COMMON_PWM_POLAR,
    COMMON_PWM_ONOFF,
    COMMON_PWM_SYNC_ONOFF,
};

void *drv_pwm_common_request(s32 channel);
void  drv_pwm_common_free(void *pwm_handle);
s32   drv_pwm_common_config(void *pwm_handle, enum pwm_common_args args, struct pwm_common_state *common_state);
#endif

#endif
