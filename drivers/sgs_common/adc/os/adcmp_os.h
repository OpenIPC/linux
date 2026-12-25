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

#ifndef _ADCMP_OS_H_
#define _ADCMP_OS_H_

#if defined(__KERNEL__)
#include <linux/cache.h>
#endif
#include <string.h>
#include <cam_os_wrapper.h>

#define ADCMP_DBG 0
#if ADCMP_DBG
#define adcmp_dbg(fmt, ...) CamOsPrintf("[%s]: " fmt, __func__, ##__VA_ARGS__);
#define adcmp_err(fmt, ...) CamOsPrintf("[%s]: " fmt, __func__, ##__VA_ARGS__);
#else
#define adcmp_dbg(fmt, ...)
#define adcmp_err(fmt, ...) CamOsPrintf("[%s]: " fmt, __func__, ##__VA_ARGS__);
#endif

static inline u32 hal_adcmp_cache_line_size_align(u32 length)
{
    u32 size = 0;

#if defined(__KERNEL__)
    size = (length + cache_line_size() - 1) & (~(cache_line_size() - 1));
#elif defined(CAM_OS_RTK)
    size = (length + CamOsGetCacheLineSize() - 1) & (~(CamOsGetCacheLineSize() - 1));
#endif
    return size;
}

static inline u8 hal_adcmp_chip_revision(void)
{
    u32 version;

    version = CamOsChipRevision();

    if (version > 1)
    {
        version = 1;
    }
    else
    {
        version = 0;
    }

    return (u8)version;
}

#define HAL_ADCMP_DELAY(_x)                       CamOsUsDelay(_x)
#define HAL_ADCMP_CACHE_INVALIDATE(_ptr_, _size_) CamOsMemInvalidate((void *)_ptr_, (u32)_size_)

#endif
