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

#include <irqs.h>

struct rtcpwc_reg_res
{
    u64 rtcpwc_bank_base;
};

struct rtcpwc_config
{
    u8  iso_auto_regen;
    u8  pwc_io0_hiz;
    u8  pwc_io2_valid;
    u32 pwc_io2_cmp;
    u32 pwc_io2_vlsel;
    u32 pwc_io2_vhsel;
    u8  pwc_io3_pu;
    u8  pwc_io4_valid;
    u8  pwc_io4_value;
    u8  pwc_io5_valid;
    u8  pwc_io5_value;
    u8  pwc_io5_no_poweroff;
    u8  irq_num;
    s16 offset_count;
    u64 base_time;
};

struct rtcpwc_reg_res rtcpwc_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .rtcpwc_bank_base = 0x1F006800,

#endif
};

struct rtcpwc_config rtcpwc_cfg = {
    .iso_auto_regen = 0,
    .pwc_io0_hiz    = 0,
    .pwc_io2_valid  = 0,
    .pwc_io3_pu     = 0,
    .pwc_io4_valid  = 1,
    .pwc_io4_value  = 3,
    .pwc_io5_valid  = 1,
    .pwc_io5_value  = 3,
    .irq_num        = INT_IRQ_FLAG_POC,
    .offset_count   = 0,
    .base_time      = 0,
};
