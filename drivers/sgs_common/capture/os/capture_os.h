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

#ifndef _CAPTURE_OS_H_
#define _CAPTURE_OS_H_

#include <cam_os_wrapper.h>

#define CAPTURE_DBG 0
#if CAPTURE_DBG
#define capture_dbg(fmt, ...) CamOsPrintf("[%s]: " fmt, __func__, ##__VA_ARGS__);
#define capture_err(fmt, ...) CamOsPrintf("[%s]: " fmt, __func__, ##__VA_ARGS__);
#else
#define capture_dbg(x, args...)
#define capture_err(fmt, ...) CamOsPrintf("[%s]: " fmt, __func__, ##__VA_ARGS__);
#endif

#define HAL_CAPTURE_UDELAY(_x) CamOsUsDelay(_x)

#endif
