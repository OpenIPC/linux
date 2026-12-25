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

#include <drv_bdma_os_impl.h>
#include <drv_bdma.h>

#if defined(CAM_OS_RTK)
static const char *bdma_impl_get_sysdesc_id(u8 channel)
{
    switch (channel)
    {
#ifdef SYSDESC_DEV_bdma0
        case 0:
            return SYSDESC_DEV_bdma0;
#endif
#ifdef SYSDESC_DEV_bdma1
        case 1:
            return SYSDESC_DEV_bdma1;
#endif
#ifdef SYSDESC_DEV_bdma2
        case 2:
            return SYSDESC_DEV_bdma2;
#endif
#ifdef SYSDESC_DEV_bdma3
        case 3:
            return SYSDESC_DEV_bdma3;
#endif
#ifdef SYSDESC_DEV_bdma4
        case 4:
            return SYSDESC_DEV_bdma4;
#endif
#ifdef SYSDESC_DEV_bdma5
        case 5:
            return SYSDESC_DEV_bdma5;
#endif
#ifdef SYSDESC_DEV_bdma6
        case 6:
            return SYSDESC_DEV_bdma6;
#endif
#ifdef SYSDESC_DEV_bdma7
        case 7:
            return SYSDESC_DEV_bdma7;
#endif
#ifdef SYSDESC_DEV_bdma8
        case 8:
            return SYSDESC_DEV_bdma8;
#endif
#ifdef SYSDESC_DEV_bdma9
        case 9:
            return SYSDESC_DEV_bdma9;
#endif
#ifdef SYSDESC_DEV_bdma10
        case 10:
            return SYSDESC_DEV_bdma10;
#endif
#ifdef SYSDESC_DEV_bdma11
        case 11:
            return SYSDESC_DEV_bdma11;
#endif
        default:
            return NULL;
    }
}
#endif

s8 bdma_impl_get_channel_info(u8 channel, ss_phys_addr_t *reg, u32 *irq)
{
#if defined(__KERNEL__)
    u32                 irq_num = 0;
    char                compatible[16];
    struct resource     resource;
    struct device_node *dev_node = NULL;

    CamOsSnprintf(compatible, sizeof(compatible), "sgs,bdma%d", channel);

    dev_node = of_find_compatible_node(NULL, NULL, compatible);
    if (!dev_node)
    {
        return -1;
    }

    /* Register interrupt handler */
    irq_num = irq_of_parse_and_map(dev_node, 0);
    if (!irq_num)
    {
        CamOsPrintf("[BDMA] irq_of_parse_and_map [%d] Fail\n", irq_num);
        return -1;
    }

    *irq = irq_num;

    if (of_address_to_resource(dev_node, 0, &resource))
    {
        CamOsPrintf("Can't get I/O resource regs for BDMA%d\n", channel);
        return -1;
    }

    *reg = IO_ADDRESS((unsigned long)resource.start);

    return 0;
#elif defined(CAM_OS_RTK)
    u8  irq_num = 0;
    u32 reg_tmp = 0;

    if (channel >= BDMA_CH_NUM)
    {
        return -1;
    }

    if (MDrv_SysDesc_Read_U32(bdma_impl_get_sysdesc_id(channel), SYSDESC_PRO_regs_u32, &reg_tmp) != E_SYS_DESC_PASS)
    {
        CamOsPrintf(KERN_EMERG "[%s] Failed to get reg base for BDMA channel(%d)\r\n", __FUNCTION__, channel);
        return -1;
    }

    *reg = reg_tmp;

    if (MDrv_SysDesc_Read_U8(bdma_impl_get_sysdesc_id(channel), SYSDESC_PRO_interrupts_u8, &irq_num) != E_SYS_DESC_PASS)
    {
        CamOsPrintf(KERN_EMERG "[%s] Failed to get interrupt num for BDMA channel(%d)\r\n", __FUNCTION__, channel);
        return -1;
    }

    *irq = irq_num;

    return 0;
#endif
}