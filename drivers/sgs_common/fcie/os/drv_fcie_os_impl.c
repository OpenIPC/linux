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

#include <drv_fcie_os_impl.h>

#if defined(CAM_OS_RTK)
typedef struct
{
    u32 regbase;
    u16 regbanksize;
} __attribute__((__packed__)) reg_desc_t;
#endif

s8 fcie_impl_get_channel_info(u8 fcie_id, ss_phys_addr_t *fcie0_reg, ss_phys_addr_t *fcie3_reg)
{
#if defined(__KERNEL__)
    u32                 fcie_interface;
    struct device_node *np;
    struct resource     resource;

    fcie_interface = -1;

    for_each_compatible_node(np, NULL, "sgs,fcie")
    {
        if (!of_property_read_u32(np, "interface", &fcie_interface) && fcie_interface == fcie_id)
        {
            break;
        }
    }

    if (fcie_interface != fcie_id)
        return -1;

    if (of_address_to_resource(np, 0, &resource))
    {
        CamOsPrintf("Can't get I/O resource regs for FCIE%d\n", fcie_id);
        return -1;
    }

    *fcie0_reg = IO_ADDRESS((unsigned long)resource.start);

    if (of_address_to_resource(np, 1, &resource))
    {
        CamOsPrintf("Can't get I/O resource regs for FCIE%d\n", fcie_id);
        return -1;
    }

    *fcie3_reg = IO_ADDRESS((unsigned long)resource.start);

    return 0;
#elif defined(CAM_OS_RTK)
    int        ret;
    reg_desc_t sRegdesc[2];
    u8         fcie_interface;
    u16        u16Size      = 0;
    u16        u16Remainder = 0;

    ret = MDrv_SysDesc_Read_U8(SYSDESC_DEV_fcie0, SYSDESC_PRO_interface_u8, &fcie_interface);
    if (ret != E_SYS_DESC_PASS)
    {
        FCIE_IMPL_LOG_ERR("fcie: fail to get interface_u8 property from sysdesc\n");
        return -1;
    }

    if (fcie_interface != fcie_id)
        return -1;

    memset(sRegdesc, 0, sizeof(reg_desc_t) * 2);

    ret = MDrv_SysDesc_GetElementCount(SYSDESC_DEV_fcie0, SYSDESC_PRO_reg_u32_u16, &u16Size, &u16Remainder);
    ret = MDrv_SysDesc_Read_MultiTypes(SYSDESC_DEV_fcie0, SYSDESC_PRO_reg_u32_u16, (void *)sRegdesc, sizeof(reg_desc_t),
                                       sizeof(reg_desc_t) * u16Size);

    if (ret != E_SYS_DESC_PASS)
    {
        FCIE_IMPL_LOG_ERR("fcie: fail to get fcie reg_u32_16 property from sysdesc\n");
        return -1;
    }

    *fcie0_reg = (ss_phys_addr_t)sRegdesc[0].regbase;
    *fcie3_reg = (ss_phys_addr_t)sRegdesc[1].regbase;

    return 0;
#endif
}
