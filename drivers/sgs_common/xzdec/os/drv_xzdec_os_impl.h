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

#ifndef _DRV_XZDEC_OS_IMPL_H_
#define _DRV_XZDEC_OS_IMPL_H_

#if defined(__KERNEL__)

#elif defined(CAM_OS_RTK)
#include <drv_types.h>
#include <drv_bdma.h>
#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <string.h>
#include <drv_sysdesc.h>
#include <device_id.h>

#define XZDEC_RIU_BASE_ADDR 0x1F000000

#define XZDEC_IMPL_USDELAY(x) CamOsUsDelay(x)

#define XZDEC_IMPL_LOG_ERR(fmt, ...)   CamOsPrintf(KERN_ERR fmt, ##__VA_ARGS__)
#define XZDEC_IMPL_LOG_INFO(fmt, ...)  CamOsPrintf(KERN_INFO fmt, ##__VA_ARGS__)
#define XZDEC_IMPL_LOG_DEBUG(fmt, ...) CamOsPrintf(KERN_DEBUG fmt, ##__VA_ARGS__)

#define XZDEC_IMPL_VIRT_TO_PHYS(virt)         CamOsMemVirtToPhys(virt)
#define XZDEC_IMPL_PHYS_TO_MIU(phys)          CamOsMemPhysToMiu(phys)
#define XZDEC_IMPL_MIUPIPE_FLUSH              CamOsMiuPipeFlush()
#define XZDEC_IMPL_MEM_FLUSH(virt, size)      CamOsMemFlush(virt, (size + 0x3f) & ~0x3f)
#define XZDEC_IMPL_MEM_INVALIDATE(virt, size) CamOsMemInvalidate(virt, (size + 0x3f) & ~0x3f)

#define XZDEC_IMPL_IO_ADDRESS(x) (x)
#endif

#endif /* _DRV_XZDEC_OS_IMPL_H_ */
