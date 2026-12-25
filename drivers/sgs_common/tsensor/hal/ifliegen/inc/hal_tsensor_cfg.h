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

#ifndef __HAL_TIMER_CFG_H__
#define __HAL_TIMER_CFG_H__
#include <registers.h>

#define PMSAR_BASE_REG   GET_REG_ADDR(BASE_REG_PMSAR_PA, 0x00)
#define PMSLEEP_BASE_REG GET_REG_ADDR(BASE_REG_PMSLEEP_PA, 0x00)
#define OTP_BASE_REG     GET_REG_ADDR(BASE_REG_OTP3_PA, 0x00)

#endif /* __HAL_TIMER_CFG_H__ */
