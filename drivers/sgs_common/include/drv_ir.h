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

#ifndef _DRV_IR_H_
#define _DRV_IR_H_

#include "drv_types.h"

#if defined(CAM_OS_RTK)
typedef u32 (*ir_decode)(u32);
u64 drv_ir_key_dequeue(u32 group);
s32 drv_ir_config(u32 group, u32 decode_mode, u32 customer_code, ir_decode ir_handle);
#endif

#endif
