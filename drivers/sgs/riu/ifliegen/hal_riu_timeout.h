/*
 * hal_riu_timeout.h- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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

#ifndef _HAL_RIU_TIMEOUT_H_
#define _HAL_RIU_TIMEOUT_H_

#include <cam_os_wrapper.h>

struct hal_riu_timeout_t
{
    u32  num_bank;
    u64 *banks;
};

struct riu_timeout_snapshot_t
{
    u16 bank;
    u16 offset;
};

extern void hal_riu_timeout_enable(struct hal_riu_timeout_t *hal);
extern void hal_riu_timeout_get_snapshot(u64 base, struct riu_timeout_snapshot_t *snapshort);

#endif
