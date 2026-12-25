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

#ifndef __DRV_ADCMP_H__
#define __DRV_ADCMP_H__

#include "drv_types.h"

struct adcmp_bound
{
    u8  channel;
    u8  bound_en;
    u16 lower_bd;
    u16 upper_bd;
};

struct adcmp_config
{
    u8  inje_en;
    u8  inje_mod;
    u8  regu_en;
    u8  regu_mod;
    u8  avg_cnt;
    u32 p_delay;
    u32 n_delay;
    u16 sample_time;
};

struct adcmp_info
{
    u16  ch_data;
    u8   channel;
    u16 *seq_data;
    u16 *dma_data;
};

#if defined(__KERNEL__) || defined(CAM_OS_LINUX_USER)
#define ADCMP_IOC_MAXNR           5
#define ADCMP_IOC_MAGIC           'a'
#define IOCTL_ADCMP_SET_BOUND     _IO(ADCMP_IOC_MAGIC, 0)
#define IOCTL_ADCMP_SET_CONFIG    _IO(ADCMP_IOC_MAGIC, 1)
#define IOCTL_ADCMP_GET_CONFIG    _IO(ADCMP_IOC_MAGIC, 2)
#define IOCTL_ADCMP_CHANNEL_READ  _IO(ADCMP_IOC_MAGIC, 3)
#define IOCTL_ADCMP_SEQUENCE_READ _IO(ADCMP_IOC_MAGIC, 4)
#define IOCTL_ADCMP_DMA_READ      _IO(ADCMP_IOC_MAGIC, 5)
#endif

#if defined(__KERNEL__) || defined(CAM_OS_RTK)
typedef s32 (*adcmp_cb_t)(u8 group);

s32 drv_adcmp_sample_channel(u8 group, u8 channel, u16 *value);
s32 drv_adcmp_sample_sequence(u8 group, u16 *value);
s32 drv_adcmp_get_ref_vol(u8 group, u32 *voltage);
s32 drv_adcmp_set_bound(struct adcmp_bound *adcmp_bd, u8 group);
s32 drv_adcmp_set_config(struct adcmp_config *adcmp_cfg, u8 group);
s32 drv_adcmp_get_config(struct adcmp_config *adcmp_cfg, u8 group);
s32 drv_adcmp_dma_sample_trigger(u8 group);
s32 drv_adcmp_dma_sample_stop(u8 group);
s32 drv_adcmp_dma_sample_data(u8 group, u16 *value);
s32 drv_adcmp_register_callback(u8 group, adcmp_cb_t cb_t);
s32 drv_adcmp_unregister_callback(u8 group, adcmp_cb_t cb_t);
#endif

#endif
