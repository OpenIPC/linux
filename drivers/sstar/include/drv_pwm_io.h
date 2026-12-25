/*
 * drv_pwm_io.h- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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
#ifndef __DRV_PWM_IO__
#define __DRV_PWM_IO__

#include <cam_os_wrapper.h>

struct pwm_ch_cfg
{
    u8  enable;
    u32 channel;
    u32 period;
    u32 duty;
    u32 shift;
    u32 polarity;
};

struct pwm_gp_cfg
{
    u8  enable;
    u8  stop_en;
    u32 group;
    u32 period;
    u32 duty;
    u32 shift;
    u32 polarity;
    u32 ronud_num;
};

#define PWM_IOC_MAXNR 4

#define IOCTL_PWM_CHANNEL_CFG_NR (0)
#define IOCTL_PWM_GROUP_CFG_NR   (1)
#define IOCTL_PWM_GROUP_STOP_NR  (2)
#define IOCTL_PWM_GROUP_ROUND_NR (3)

#define PWM_IOC_MAGIC         'p'
#define IOCTL_PWM_CHANNEL_CFG _IO(PWM_IOC_MAGIC, IOCTL_PWM_CHANNEL_CFG_NR)
#define IOCTL_PWM_GROUP_CFG   _IO(PWM_IOC_MAGIC, IOCTL_PWM_GROUP_CFG_NR)
#define IOCTL_PWM_GROUP_STOP  _IO(PWM_IOC_MAGIC, IOCTL_PWM_GROUP_STOP_NR)
#define IOCTL_PWM_GROUP_ROUND _IO(PWM_IOC_MAGIC, IOCTL_PWM_GROUP_ROUND_NR)

#endif
