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

#ifndef __MSPI_OS__
#define __MSPI_OS__

#ifdef CAM_OS_RTK
#include <cam_os_wrapper.h>
#include <sys_arm_cache.h>
#include <string.h>
#elif defined(__KERNEL__)
#include <ms_platform.h>
#endif
#include <drv_types.h>
#include <cam_os_wrapper.h>

#define hal_mspi_err(fmt, arg...) CamOsPrintf(KERN_INFO fmt, ##arg)

#define hal_mspi_delay_us(__us) \
    do                          \
    {                           \
        CamOsUsDelay(__us);     \
    } while (0)

#define hal_mspi_cache_flush(_ptr_, _size_)      CamOsMemFlush((void *)_ptr_, (u32)_size_)
#define hal_mspi_cache_invalidate(_ptr_, _size_) CamOsMemInvalidate((void *)_ptr_, (u32)_size_)
#endif