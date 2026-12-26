/*
 * drv_miu_datatype.h - Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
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
 */

#ifndef __DRV_MIU_DATATYPE_H__
#define __DRV_MIU_DATATYPE_H__

// only write
typedef enum
{
    MIU_CLIENTW_NULL         = 0x00,
    MIU_CLIENTW_BACH0        = 0x10,
    MIU_CLIENTW_BACH1        = 0x11,
    MIU_CLIENTW_BACH2        = 0x12,
    MIU_CLIENTW_USB0         = 0x13,
    MIU_CLIENTW_USB1         = 0x14,
    MIU_CLIENTW_AESDMA       = 0x15,
    MIU_CLIENTW_IVE          = 0x16,
    MIU_CLIENTW_SC_RWDMA0    = 0x17,
    MIU_CLIENTW_SC_ROT       = 0x18,
    MIU_CLIENTW_RISCV        = 0x1A,
    MIU_CLIENTW_EMAC0        = 0x1B,
    MIU_CLIENTW_EMAC1        = 0x1C,
    MIU_CLIENTW_EMAC2        = 0x1D,
    MIU_CLIENTW_EMAC3        = 0x1E,
    MIU_CLIENTW_BIST_SC1     = 0x1F,
    MIU_CLIENTW_ISP_3DNR     = 0x20,
    MIU_CLIENTW_ISP_DMAG     = 0x21,
    MIU_CLIENTW_ISP_STA      = 0x23,
    MIU_CLIENTW_ISP_IMG      = 0x24,
    MIU_CLIENTW_ISP_MLOAD    = 0x28,
    MIU_CLIENTW_BIST_ISP0    = 0x2F,
    MIU_CLIENTW_BDMA         = 0x30,
    MIU_CLIENTW_BDMA2        = 0x31,
    MIU_CLIENTW_BDMA3        = 0x32,
    MIU_CLIENTW_LOW_SPEED0   = 0x33,
    MIU_CLIENTW_LOW_SPEED1   = 0x34,
    MIU_CLIENTW_LOW_SPEED2   = 0x35,
    MIU_CLIENTW_PMIMI        = 0x36,
    MIU_CLIENTW_GOPUI_DISP0  = 0x37,
    MIU_CLIENTW_MOPS_Y       = 0x38,
    MIU_CLIENTW_MOPS_C       = 0x39,
    MIU_CLIENTW_GE           = 0x3A,
    MIU_CLIENTW_FCIE         = 0x3B,
    MIU_CLIENTW_SD           = 0x3C,
    MIU_CLIENTW_CMDQ         = 0x3D,
    MIU_CLIENTW_RIU_RECORDER = 0x3E,
    MIU_CLIENTW_BIST_SC0     = 0x3F,
    MIU_CLIENTW_NORMAL_WAY   = 0x70,
    MIU_CLIENTW_IPU          = 0x71,
    MIU_CLIENTW_CPU_CA35     = 0x72,
    MIU_CLIENTW_BWLA         = 0x75,
} miu_client_id;

#if defined(CONFIG_MIU_HW_MMU)
#define MMU_PAGE_SIZE      (0x8000)
#define MMU_PAGE_SIZE_32K  (0x8000)
#define MMU_PAGE_SIZE_64K  (0x10000)
#define MMU_PAGE_SIZE_128K (0x20000)
#endif // defined(CONFIG_MIU_HW_MMU)

#endif // #ifndef __DRV_MIU_DATATYPE_H__
