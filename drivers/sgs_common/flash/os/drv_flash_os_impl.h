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

#ifndef _DRV_FLASH_OS_IMPL_H_
#define _DRV_FLASH_OS_IMPL_H_

#if defined(__KERNEL__)
#include <drv_types.h>
#include <drv_bdma.h>
#include <ms_platform.h>
#include <cam_os_wrapper.h>
#include <linux/string.h>
#include <linux/module.h>
#include <linux/crc32.h>
#include <linux/version.h>

#define FLASH_IMPL_CRC32(x, y, z) (crc32(~x, y, z) ^ 0xFFFFFFFF)

#define flash_impl_log_err(fmt, ...)   printk(KERN_ERR fmt, ##__VA_ARGS__)
#define flash_impl_log_info(fmt, ...)  printk(KERN_INFO fmt, ##__VA_ARGS__)
#define flash_impl_log_debug(fmt, ...) printk(KERN_DEBUG fmt, ##__VA_ARGS__)

#define FLASH_IMPL_GET_TIME              ktime_get()
#define FLASH_IMPL_TIME_DIFF(end, start) ktime_ms_delta(end, start)

static inline u8 flash_impl_memcmp(u8 *cs, const u8 *ct, u8 size)
{
    return !memcmp((const void *)cs, (const void *)ct, size);
}

static inline void *flash_impl_memcpy(u8 *dst, const u8 *src, u32 size)
{
    return memcpy((void *)dst, (const void *)src, size);
}

static inline void *flash_impl_memset(u8 *s, u32 c, u32 size)
{
    return memset((void *)s, c, size);
}

static inline u32 flash_impl_strcmp(const u8 *cs, const u8 *ct)
{
    return strcmp((const char *)(cs), (const char *)(ct));
}

MODULE_LICENSE("GPL");

#elif defined(CAM_OS_RTK)
#include <drv_types.h>
#include <drv_bdma.h>
#include <ms_platform.h>
#include <cam_os_wrapper.h>
#include <initcall.h>
#include <string.h>
#include <sys_mem.h>
#include <sys_sys_crc.h>
#include <sys_sys_chip.h>
#include <sys_sys_core.h>
#include <sys_sys_console.h>

#define FLASH_IMPL_CRC32(x, y, z) SGS_RTOS_CRC32(y, z, x)

#define flash_impl_log_err(fmt, ...)   CamOsPrintf(KERN_ERR fmt, ##__VA_ARGS__)
#define flash_impl_log_info(fmt, ...)  CamOsPrintf(KERN_INFO fmt, ##__VA_ARGS__)
#define flash_impl_log_debug(fmt, ...) CamOsPrintf(KERN_DEBUG fmt, ##__VA_ARGS__)

#define FLASH_IMPL_GET_TIME                                          \
    (                                                                \
        {                                                            \
            s64             __time;                                  \
            CamOsTimespec_t Res;                                     \
            CamOsGetTimeOfDay(&Res);                                 \
            __time = ((Res.nSec * 1000) + (Res.nNanoSec / 1000000)); \
            __time;                                                  \
        })
#define FLASH_IMPL_TIME_DIFF(end, start) (((end - start) < 0) ? (-(end - start)) : (end - start))

#define __ARG_PLACEHOLDER_1                    0,
#define config_enabled(cfg)                    _config_enabled(cfg)
#define _config_enabled(value)                 __config_enabled(__ARG_PLACEHOLDER_##value)
#define __config_enabled(arg1_or_junk)         ___config_enabled(arg1_or_junk 1, 0)
#define ___config_enabled(__ignored, val, ...) val
#define IS_ENABLED(option)                     (config_enabled(option))

#ifndef EXPORT_SYMBOL_GPL
#define EXPORT_SYMBOL_GPL(system)
#endif

typedef CamOsMutex_t FLASH_IMPL_MUTEX;
#define FLASH_IMPL_MUTEX_INIT(mutex)   CamOsMutexInit(mutex)
#define FLASH_IMPL_MUTEX_DEINIT(mutex) CamOsMutexDestroy(mutex)
#define FLASH_IMPL_MUTEX_LOCK(mutex)   CamOsMutexLock(mutex)
#define FLASH_IMPL_MUTEX_UNLOCK(mutex) CamOsMutexUnlock(mutex)

static inline u8 flash_impl_memcmp(u8 *cs, const u8 *ct, u8 size)
{
    return !memcmp((const void *)cs, (const void *)ct, size);
}

static inline void *flash_impl_memcpy(u8 *dst, const u8 *src, u32 size)
{
    return memcpy((void *)dst, (const void *)src, size);
}

static inline void *flash_impl_memset(u8 *s, u32 c, u32 size)
{
    return memset((void *)s, c, size);
}

static inline u32 flash_impl_strcmp(const u8 *cs, const u8 *ct)
{
    return strcmp((const char *)(cs), (const char *)(ct));
}
#endif

#if defined(CONFIG_SGS_XZDEC)
#define CONFIG_FLASH_XZDEC
#endif

#if defined(CONFIG_SGS_SOC_ECC)
#define CONFIG_FLASH_SOC_ECC
#endif

#if defined(CONFIG_SGS_FLASH_WRITE_BACK)
#define CONFIG_FLASH_WRITE_BACK
#endif

#define CONFIG_ALIGN_BIT         4
#define CONFIG_MIU_ADDR_ALIGN    0x10
#define CONFIG_FLASH_ADDR_ALIGN  0x10
#define CONFIG_FLASH_SIZE_ALIGN  0x10
#define FLASH_CACHE_SIZE         (0x40)
#define FLASH_CACHE_SIZE_MASK    (0x40 - 1)
#define FLASH_IMPL_UNUSED_VAR(x) (x = x)

#define CONFIG_FLASH_ERR_MESG_SIZE 0x10000

typedef enum
{
    FLASH_BOOT_STORAGE_NAND = 0,
    FLASH_BOOT_STORAGE_NOR,
    FLASH_BOOT_STORAGE_OTHER,
} flash_boot_storage;

u8  flash_impl_get_first_bit(u16 x);
u8  flash_impl_count_bits(u32 x);
u32 flash_impl_checksum(u8 *data, u32 size);
u32 flash_impl_get_ipl_size(u8 *buf);
u8  flash_impl_get_boot_storage(void);
u32 flash_impl_bdma_sw_crc32(u8 flag, u32 crc, u32 poly, u8 *buf, u32 size);
int flash_impl_long_print(char *str);

#endif /* _DRV_FLASH_OS_IMPL_H_ */
