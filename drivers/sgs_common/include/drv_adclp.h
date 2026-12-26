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

#ifndef __DRV_ADCLP_H__
#define __DRV_ADCLP_H__

#include "drv_types.h"

enum adclp_vdd_type
{
    ADCLP_VDD_CPU = 0,
    ADCLP_VDD_DLA,
    ADCLP_VDD_MIU,
    ADCLP_VDD_CORE,
    ADCLP_VDD_NODIE,
    ADCLP_VSS,
};

#if defined(__KERNEL__) || defined(CAM_OS_LINUX_USER)
struct adclp_bound
{
    u16 upper_bound;
    u16 lower_bound;
};

#define ADCLP_IOC_MAXNR        2
#define ADCLP_IOC_MAGIC        'a'
#define IOCTL_ADCLP_SET_BOUND  _IO(ADCLP_IOC_MAGIC, 0)
#define IOCTL_ADCLP_READ_VALUE _IO(ADCLP_IOC_MAGIC, 1)
#define IOCTL_ADCLP_VDD_TYPE   _IO(ADCLP_IOC_MAGIC, 2)
#endif

#if defined(__KERNEL__) || defined(CAM_OS_RTK)
typedef s32 (*adclp_cb_t)(u8 channel);

s32 drv_adclp_enable(u8 channel, u8 enable);
s32 drv_adclp_set_bound(u8 channel, u16 upper_bound, u16 lower_bound);
s32 drv_adclp_vdd_data(u8 channel, u16 *data, enum adclp_vdd_type type);
s32 drv_adclp_sample_data(u8 channel, u16 *data);
s32 drv_adclp_register_callback(u8 channel, adclp_cb_t cb_t);
s32 drv_adclp_unregister_callback(u8 channel, adclp_cb_t cb_t);
#endif

#endif
