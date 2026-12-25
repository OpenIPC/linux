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

#ifndef _DRV_FSP_QSPI_OS_IMPL_H_
#define _DRV_FSP_QSPI_OS_IMPL_H_

#if defined(__KERNEL__)
#include <drv_types.h>
#include <drv_bdma.h>
#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/slab.h>
#include <linux/kernel.h>
#include <linux/kdebug.h>
#include <linux/notifier.h>
#include <linux/miscdevice.h>
#include <linux/version.h>
#include <linux/device.h>
#include <ms_msys.h>
#ifdef CONFIG_SGS_GPIO
#include <drv_gpio.h>
#include <gpio.h>
#endif
#include <linux/interrupt.h>
#include <linux/of_irq.h>

#define CONFIG_SGS_FSP_QSPI_PROGRAM_SUPPORT
#define CONFIG_FLASH_CACHELINE_SIZE 0x40

#define CONFIG_FSP_QSPI_ERR_MESG_SIZE 0x10000

#define HAL_FSP_WAIT_TIMEOUT_DEF 20000

#define FSP_QSPI_IMPL_LOG_ERR(fmt, ...)   printk(KERN_ERR fmt, ##__VA_ARGS__)
#define FSP_QSPI_IMPL_LOG_INFO(fmt, ...)  printk(KERN_INFO fmt, ##__VA_ARGS__)
#define FSP_QSPI_IMPL_LOG_DEBUG(fmt, ...) printk(KERN_DEBUG fmt, ##__VA_ARGS__)

#define FSP_QSPI_IMPL_ALLOC(size) kzalloc(size, GFP_KERNEL)
#define FSP_QSPI_IMPL_FREE(ptr)   kfree(ptr)

#define FSP_QSPI_IMPL_VIRT_TO_PHYS(virt)                   CamOsMemVirtToPhys(virt)
#define FSP_QSPI_IMPL_PHYS_TO_MIU(phys)                    Chip_Phys_to_MIU(phys)
#define FSP_QSPI_IMPL_MIUPIPE_FLUSH                        Chip_Flush_MIU_Pipe()
#define FSP_QSPI_IMPL_MEM_FLUSH(virt, size)                CamOsMemFlush(virt, (size + 0x3f) & ~0x3f)
#define FSP_QSPI_IMPL_MEM_INVALIDATE(virt, size)           CamOsMemInvalidate(virt, (size + 0x3f) & ~0x3f)
#define FSP_QSPI_IMPL_REQUEST_IRQ(irq, handler, name, dev) CamOsIrqRequest(irq, (CamOsIrqHandler)handler, name, dev)

#define FSP_QSPI_IMPL_CACHE_LINE_ALIGN_UP(x) \
    ((x + (CONFIG_FLASH_CACHELINE_SIZE - 1)) & (~(CONFIG_FLASH_CACHELINE_SIZE - 1)))
#define FSP_QSPI_IMPL_CACHE_LINE_ALIGN_DOWN(x) (x & ~(CONFIG_FLASH_CACHELINE_SIZE - 1))

#define FSP_QSPI_IMPL_IO_ADDRESS(x) IO_ADDRESS(x)

#define FSP_QSPI_IMPL_GET_TIME              ktime_get()
#define FSP_QSPI_IMPL_TIME_DIFF(end, start) ktime_ms_delta(end, start)

#define FSP_QSPI_IMPL_UNUSED_VAR(x) (x = x)

MODULE_LICENSE("GPL");
#elif defined(CAM_OS_RTK)
#include <drv_types.h>
#include <drv_bdma.h>
#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <string.h>
#include <drv_sysdesc.h>
#include <device_id.h>

#define CONFIG_SGS_FSP_QSPI_PROGRAM_SUPPORT

#define HAL_FSP_WAIT_TIMEOUT_DEF 20000

#define FSP_QSPI_IMPL_LOG_ERR(fmt, ...)   CamOsPrintf(KERN_ERR fmt, ##__VA_ARGS__)
#define FSP_QSPI_IMPL_LOG_INFO(fmt, ...)  CamOsPrintf(KERN_INFO fmt, ##__VA_ARGS__)
#define FSP_QSPI_IMPL_LOG_DEBUG(fmt, ...) CamOsPrintf(KERN_DEBUG fmt, ##__VA_ARGS__)

#define FSP_QSPI_IMPL_ALLOC(size) CamOsMemAlloc(size)
#define FSP_QSPI_IMPL_FREE(ptr)   CamOsMemRelease(ptr)

#define FSP_QSPI_IMPL_REQUEST_IRQ(irq, handler, name, dev) CamOsIrqRequest(irq, (CamOsIrqHandler)handler, name, dev)

#define FSP_QSPI_IMPL_VIRT_TO_PHYS(virt)         CamOsMemVirtToPhys(virt)
#define FSP_QSPI_IMPL_PHYS_TO_MIU(phys)          CamOsMemPhysToMiu(phys)
#define FSP_QSPI_IMPL_MIUPIPE_FLUSH              CamOsMiuPipeFlush()
#define FSP_QSPI_IMPL_MEM_FLUSH(virt, size)      CamOsMemFlush(virt, (size + 0x3f) & ~0x3f)
#define FSP_QSPI_IMPL_MEM_INVALIDATE(virt, size) CamOsMemInvalidate(virt, (size + 0x3f) & ~0x3f)

#define FSP_QSPI_IMPL_IO_ADDRESS(x) (x)

#define FSP_QSPI_IMPL_GET_TIME                                       \
    (                                                                \
        {                                                            \
            s64             __time;                                  \
            CamOsTimespec_t Res;                                     \
            CamOsGetTimeOfDay(&Res);                                 \
            __time = ((Res.nSec * 1000) + (Res.nNanoSec / 1000000)); \
            __time;                                                  \
        })
#define FSP_QSPI_IMPL_TIME_DIFF(end, start) (((end - start) < 0) ? (-(end - start)) : (end - start))

#define FSP_QSPI_IMPL_UNUSED_VAR(x) (x = x)

#ifndef EXPORT_SYMBOL_GPL
#define EXPORT_SYMBOL_GPL(system)
#endif

#endif

struct fsp_qspi_bus
{
    u32            engine;
    u32            cs_num;
    u32            dma_enable;
    u32            bdma_interrupt_enable;
    u32            fsp_interrupt_enable;
    u32            irq_num;
    ss_phys_addr_t fsp_base;
    ss_phys_addr_t qspi_base;
    void *         dev;
    void *         fsp_qspi_clk;
    void *         spi_pll_clk;
    void *         spi_nonpm_clk;
};

#define FSP_QSPI_OFFSETOF(TYPE, MEMBER) ((unsigned long)&((TYPE *)0)->MEMBER)

#define FSP_QSPI_IMPL_CONTAINER_OF(ptr, type, member)                   \
    (                                                                   \
        {                                                               \
            const typeof(((type *)0)->member) *__mptr = (ptr);          \
            (type *)((char *)__mptr - FSP_QSPI_OFFSETOF(type, member)); \
        })

s8   fsp_qspi_impl_get_bus_info(u8 bus, struct fsp_qspi_bus *bus_info);
void fsp_qspi_impl_clk_prepare(struct fsp_qspi_bus *bus_info);
void fsp_qspi_impl_clk_unprepare(struct fsp_qspi_bus *bus_info);
void fsp_qspi_impl_set_rate(struct fsp_qspi_bus *bus_info, u32 rate, u8 spi_pll_en);
int  fsp_qspi_impl_long_print(char *str);
u8   fsp_qspi_impl_count_bits(u32 x);

#endif /* _DRV_FSP_QSPI_OS_IMPL_H_ */
