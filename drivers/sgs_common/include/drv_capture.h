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

#ifndef __DRV_CAPTURE_H__
#define __DRV_CAPTURE_H__

#include "drv_types.h"

struct capture_config
{
    u8  group;
    u8  channel;
    u64 timeout;
    u8  cap_edge;
    u8  pul_edge;
    u8  cap_enable;
    u8  pul_enable;
    u16 quad_pul_up;
    u16 quad_pul_dn;
};

struct capture_info
{
    u8  dir;
    u8  group;
    u32 pulse;
    u64 period;
    u64 duty_i;
    u64 duty_d;
    u8  channel;
} __attribute__((packed));

#if defined(__KERNEL__) || defined(CAM_OS_LINUX_USER)
#define CAPTURE_IOC_MAXNR          4
#define CAPTURE_IOC_MAGIC          'c'
#define IOCTL_CAPTURE_SET_CFG_NR   (0)
#define IOCTL_CAPTURE_GET_CFG_NR   (1)
#define IOCTL_CAPTURE_RD_PERIOD_NR (2)
#define IOCTL_CAPTURE_RD_PULSE_NR  (3)
#define IOCTL_CAPTURE_SET_CONFIG   _IOW(CAPTURE_IOC_MAGIC, IOCTL_CAPTURE_SET_CFG_NR, struct capture_config)
#define IOCTL_CAPTURE_GET_CONFIG   _IOW(CAPTURE_IOC_MAGIC, IOCTL_CAPTURE_GET_CFG_NR, struct capture_config)
#define IOCTL_CAPTURE_RD_PERIOD    _IOR(CAPTURE_IOC_MAGIC, IOCTL_CAPTURE_RD_PERIOD_NR, struct capture_config)
#define IOCTL_CAPTURE_RD_PULSE     _IOR(CAPTURE_IOC_MAGIC, IOCTL_CAPTURE_RD_PULSE_NR, struct capture_config)
#endif

#if defined(CAM_OS_RTK)
typedef s32 (*capture_cb_t)(void *);

s32 drv_capture_set_config(struct capture_config *cap_cfg);
s32 drv_capture_get_config(struct capture_config *cap_cfg);
s32 drv_capture_period(struct capture_info *cap_info);
s32 drv_capture_pulse(struct capture_info *cap_info);
s32 drv_capture_pulse_enable(u8 group, u8 channel, u8 enable);
s32 drv_capture_register_callback(u8 group, capture_cb_t cb_t);
s32 drv_capture_unregister_callback(u8 group, capture_cb_t cb_t);
#endif

#endif
