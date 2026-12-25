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

#ifndef __IIC_OS__
#define __IIC_OS__
#if defined(__RTK_OS__)
#include <ms_platform.h>
#include <registers.h>
#include <cam_os_wrapper.h>
#include <drv_types.h>
#include <drv_miu.h>
#include <string.h>
#include <drv_miu_datatype.h>
#include <vm_types.ht>
#elif defined(__KERNEL__)
#include <ms_platform.h>
#include <cam_os_wrapper.h>
#include <drv_types.h>
#include <registers.h>
#include <drv_miu.h>
#include <drv_miu_datatype.h>
#include <linux/i2c.h>
#endif

#ifdef CONFIG_ARM64
#define HAL_I2C_READ_WORD(_reg)        (*(volatile u16 *)(u64)(_reg))
#define HAL_I2C_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u64)(_reg)) = (u16)(_val))
#define HAL_I2C_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u64)(_reg)) = ((*(volatile u16 *)(u64)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))

#define HAL_I2C_WRITE_BYTE(_reg, _val) ((*(volatile unsigned char *)((u64)_reg)) = (u8)(_val))
#define HAL_I2C_READ_BYTE(_reg)        (*(volatile unsigned char *)((u64)_reg))
#else
#define HAL_I2C_READ_WORD(_reg)        (*(volatile u16 *)(u32)(_reg))
#define HAL_I2C_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u32)(_reg)) = (u16)(_val))
#define HAL_I2C_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = ((*(volatile u16 *)(u32)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))

#define HAL_I2C_WRITE_BYTE(_reg, _val) ((*(volatile unsigned char *)((u32)_reg)) = (u8)(_val))
#define HAL_I2C_READ_BYTE(_reg)        (*(volatile unsigned char *)((u32)_reg))
#endif

#define CONFIG_SGS_PM_DMA            1
#define HAL_I2C_PM_RAM_ACCESS_VAL    0x1
#define HAL_I2C_PM_RAM_ACCESS_MASK   0x3
#define HAL_I2C_PM_RAM_ACCESS_BANK   0x1E
#define HAL_I2C_PM_RAM_ACCESS_OFFSET 0x5E

#define I2C_DELAY_N_US(_x) \
    do                     \
    {                      \
        CamOsUsDelay(_x);  \
    } while (0)

#if defined(__RTK_OS__)
#define dmsg_i2c_halerr(fmt, ...)                \
    do                                           \
    {                                            \
        CamOsPrintf("err: " fmt, ##__VA_ARGS__); \
    } while (0)
#elif defined(__KERNEL__)
#define dmsg_i2c_halerr(fmt, ...)           \
    do                                      \
    {                                       \
        printk("err: " fmt, ##__VA_ARGS__); \
    } while (0)
#endif

//#define HAL_I2C_DMSG_ENABLE
#if defined(__RTK_OS__)
#ifdef HAL_I2C_DMSG_ENABLE
#define dmsg_i2c_halwarn(fmt, ...)                \
    do                                            \
    {                                             \
        CamOsPrintf("debug " fmt, ##__VA_ARGS__); \
    } while (0)
#else
#define dmsg_i2c_halwarn(fmt, ...)
#endif
#elif defined(__KERNEL__)
#ifdef HAL_I2C_DMSG_ENABLE
#define dmsg_i2c_halwarn(fmt, ...)           \
    do                                       \
    {                                        \
        printk("debug " fmt, ##__VA_ARGS__); \
    } while (0)
#else
#define dmsg_i2c_halwarn(fmt, ...)
#endif
#endif

#if defined(__RTK_OS__)
static inline u32 hal_i2c_cache_line_size_align(u32 length)
{
    u32 size;

    size = (length + CamOsGetCacheLineSize() - 1) & (~(CamOsGetCacheLineSize() - 1));

    return size;
}
#elif defined(__KERNEL__)
static inline u32 hal_i2c_cache_line_size_align(u32 length)
{
    u32 size;

    size = (length + cache_line_size() - 1) & (~(cache_line_size() - 1));

    return size;
}
#endif

#define hal_i2c_cache_flush(_ptr_, _size_)      CamOsMemFlush((void *)_ptr_, (u32)_size_)
#define hal_i2c_cache_invalidate(_ptr_, _size_) CamOsMemInvalidate((void *)_ptr_, (u32)_size_)

#endif
