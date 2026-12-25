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

#ifndef _DRV_FCIE_OS_IMPL_H_
#define _DRV_FCIE_OS_IMPL_H_

#if defined(__KERNEL__)
#include <drv_types.h>
#include <drv_bdma.h>
#include <drv_fcie.h>
#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/slab.h>
#include <linux/kernel.h>

#define FCIE_IMPL_LOG_ERR(fmt, ...)   printk(KERN_ERR fmt, ##__VA_ARGS__)
#define FCIE_IMPL_LOG_INFO(fmt, ...)  printk(KERN_INFO fmt, ##__VA_ARGS__)
#define FCIE_IMPL_LOG_DEBUG(fmt, ...) printk(KERN_DEBUG fmt, ##__VA_ARGS__)

#define FCIE_IMPL_ALLOC(size) kmalloc(size, GFP_KERNEL)
#define FCIE_IMPL_FREE(ptr)   kfree(ptr)

#define FCIE_IMPL_VIRT_TO_PHYS(virt)         CamOsMemVirtToPhys(virt)
#define FCIE_IMPL_PHYS_TO_MIU(phys)          Chip_Phys_to_MIU(phys)
#define FCIE_IMPL_MIUPIPE_FLUSH              Chip_Flush_MIU_Pipe()
#define FCIE_IMPL_MEM_FLUSH(virt, size)      CamOsMemFlush(virt, size)
#define FCIE_IMPL_MEM_INVALIDATE(virt, size) CamOsMemInvalidate(virt, size)

#define FCIE_IMPL_IO_ADDRESS(x) IO_ADDRESS(x)

#define FCIE_IMPL_GET_TIME              ktime_get()
#define FCIE_IMPL_TIME_DIFF(end, start) ktime_ms_delta(end, start)

#elif defined(CAM_OS_RTK)
#include <drv_types.h>
#include <drv_bdma.h>
#include <drv_fcie.h>
#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <string.h>
#include <drv_sysdesc.h>

#define FCIE_IMPL_LOG_ERR(fmt, ...)   CamOsPrintf(KERN_ERR fmt, ##__VA_ARGS__)
#define FCIE_IMPL_LOG_INFO(fmt, ...)  CamOsPrintf(KERN_INFO fmt, ##__VA_ARGS__)
#define FCIE_IMPL_LOG_DEBUG(fmt, ...) CamOsPrintf(KERN_DEBUG fmt, ##__VA_ARGS__)

#define FCIE_IMPL_ALLOC(size) CamOsMemAlloc(size)
#define FCIE_IMPL_FREE(ptr)   CamOsMemRelease(ptr)

#define FCIE_IMPL_VIRT_TO_PHYS(virt)         CamOsMemVirtToPhys(virt)
#define FCIE_IMPL_PHYS_TO_MIU(phys)          CamOsMemPhysToMiu(phys)
#define FCIE_IMPL_MIUPIPE_FLUSH              CamOsMiuPipeFlush()
#define FCIE_IMPL_MEM_FLUSH(virt, size)      CamOsMemFlush(virt, size)
#define FCIE_IMPL_MEM_INVALIDATE(virt, size) CamOsMemInvalidate(virt, size)

#define FCIE_IMPL_IO_ADDRESS(x) (x)

#define FCIE_IMPL_GET_TIME                                           \
    (                                                                \
        {                                                            \
            s64             __time;                                  \
            CamOsTimespec_t Res;                                     \
            CamOsGetTimeOfDay(&Res);                                 \
            __time = ((Res.nSec * 1000) + (Res.nNanoSec / 1000000)); \
            __time;                                                  \
        })
#define FCIE_IMPL_TIME_DIFF(end, start) (((end - start) < 0) ? (-(end - start)) : (end - start))

#endif

s8 fcie_impl_get_channel_info(u8 fcie_id, ss_phys_addr_t *fcie0_reg, ss_phys_addr_t *fcie3_reg);

#endif /* _DRV_FCIE_OS_IMPL_H_ */
