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

#ifndef __DRV_BDMA_OS_IMPL_H__
#define __DRV_BDMA_OS_IMPL_H__

#include <drv_types.h>
#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <registers.h>

#if defined(CAM_OS_LINUX_KERNEL)
#include <linux/miscdevice.h>
#include <linux/interrupt.h>
#include <linux/of.h>
#include <linux/version.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/device.h>
#include <ms_msys.h>
#ifdef CONFIG_OPTEE
#include <linux/arm-smccc.h>
#include <sgs_smc.h>
#endif
#elif defined(CAM_OS_RTK)
#include <string.h>
#include <drv_sysdesc.h>
#endif

#define BDMA_IMPL_SEMAPHORE_INIT(x, v) CamOsTsemInit(x, v)
#define BDMA_IMPL_SEMAPHORE_DEINIT(x)  CamOsTsemDeinit(x)
#define BDMA_IMPL_SEMAPHORE_DOWN(x)    CamOsTsemDown(x)
#define BDMA_IMPL_SEMAPHORE_UP(x)      CamOsTsemUp(x)

#if defined(CAM_OS_LINUX_KERNEL)
typedef irqreturn_t bdma_impl_irqreturn_t;
#define BDMA_IMPL_IRQ_HANDLED                          IRQ_HANDLED
#define BDMA_IMPL_REQUEST_IRQ(irq, handler, name, dev) request_irq(irq, handler, IRQF_SHARED, name, dev)
#define BDMA_IMPL_FREE_IRQ(irq, dev)                   free_irq(irq, dev)
#define BDMA_IMPL_GET_TIME                             ktime_get()
#define BDMA_IMPL_TIME_DIFF(end, start)                ktime_ms_delta(end, start)
#elif defined(CAM_OS_RTK)
typedef void bdma_impl_irqreturn_t;
#define BDMA_IMPL_IRQ_HANDLED
#define BDMA_IMPL_REQUEST_IRQ(irq, handler, name, dev) CamOsIrqRequest(irq, (CamOsIrqHandler)handler, name, dev)
#define BDMA_IMPL_FREE_IRQ(irq, dev)                   CamOsIrqFree(irq, dev)
#define BDMA_IMPL_GET_TIME                                           \
    (                                                                \
        {                                                            \
            s64             __time;                                  \
            CamOsTimespec_t Res;                                     \
            CamOsGetTimeOfDay(&Res);                                 \
            __time = ((Res.nSec * 1000) + (Res.nNanoSec / 1000000)); \
            __time;                                                  \
        })
#define BDMA_IMPL_TIME_DIFF(end, start) (((end - start) < 0) ? (-(end - start)) : (end - start))
#ifndef EXPORT_SYMBOL_GPL
#define EXPORT_SYMBOL_GPL(x)
#endif
#endif

s8 bdma_impl_get_channel_info(u8 channel, ss_phys_addr_t *reg, u32 *irq);

#endif // __DRV_BDMA_OS_IMPL_H__
