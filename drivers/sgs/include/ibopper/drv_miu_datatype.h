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

typedef enum
{
    // for write
    MIU_CLIENTW_NULL       = 0x00,
    MIU_CLIENTW_AESDMA_W   = 0x01,
    MIU_CLIENTW_NET_SGDMA  = 0x02,
    MIU_CLIENTW_MFE_W      = 0x03,
    MIU_CLIENTW_MFE_R      = 0x04,
    MIU_CLIENTW_GE         = 0x05,
    MIU_CLIENTW_AESDMA_R   = 0x06,
    MIU_CLIENTW_USB20_1    = 0x07,
    MIU_CLIENTW_USB20_2    = 0x08,
    MIU_CLIENTW_USB20_3    = 0x09,
    MIU_CLIENTW_SDIO30     = 0x0a,
    MIU_CLIENTW_GMAC0      = 0x0b,
    MIU_CLIENTW_GMAC1      = 0x0c,
    MIU_CLIENTW_CMDQ       = 0x0d,
    MIU_CLIENTW_BACH       = 0x0e,
    MIU_CLIENTW_BIST0      = 0x0f,
    MIU_CLIENTW_MOPS_V     = 0x10,
    MIU_CLIENTW_MOPS_Y     = 0x11,
    MIU_CLIENTW_MOPS_C     = 0x12,
    MIU_CLIENTW_MOPG_Y     = 0x13,
    MIU_CLIENTW_MOPG_C     = 0x14,
    MIU_CLIENTW_WBC        = 0x15,
    MIU_CLIENTW_JPE1       = 0x18,
    MIU_CLIENTW_JPE0       = 0x19,
    MIU_CLIENTW_GOP0       = 0x1a,
    MIU_CLIENTW_GOP1       = 0x1b,
    MIU_CLIENTW_JPD        = 0x1c,
    MIU_CLIENTW_DIP0_R     = 0x1d,
    MIU_CLIENTW_DIP0_W     = 0x1e,
    MIU_CLIENTW_BIST1      = 0x1f,
    MIU_CLIENTW_MIIC0      = 0x20,
    MIU_CLIENTW_MIIC1      = 0x21,
    MIU_CLIENTW_MIIC2      = 0x22,
    MIU_CLIENTW_MIIC3      = 0x23,
    MIU_CLIENTW_MCU51      = 0x24,
    MIU_CLIENTW_URDMA      = 0x25,
    MIU_CLIENTW_BDMA       = 0x26,
    MIU_CLIENTW_BDMA1      = 0x27,
    MIU_CLIENTW_SATA1      = 0x28,
    MIU_CLIENTW_SATA0      = 0x29,
    MIU_CLIENTW_VDEC_R     = 0x2a,
    MIU_CLIENTW_VDEC_W     = 0x2b,
    MIU_CLIENTW_URDMA0     = 0x2c,
    MIU_CLIENTW_URDMA1     = 0x2d,
    MIU_CLIENTW_URDMA2     = 0x2e,
    MIU_CLIENTW_BIST2      = 0x2f,
    MIU_CLIENTW_NORMAL_WAY = 0x70,
    MIU_CLIENTW_IPU        = 0x71,
    MIU_CLIENTW_CPU        = 0x72,
    MIU_CLIENTW_BWLA       = 0x75,

    // for read
    MIU_CLIENTR_MFE_R    = 0x04,
    MIU_CLIENTR_GE       = 0x05,
    MIU_CLIENTR_AESDMA_R = 0x06,
    MIU_CLIENTR_USB20_1  = 0x07,
    MIU_CLIENTR_USB20_2  = 0x08,
    MIU_CLIENTR_USB20_3  = 0x09,
    MIU_CLIENTR_SDIO30   = 0x0a,
    MIU_CLIENTR_GMAC0    = 0x0b,
    MIU_CLIENTR_GMAC1    = 0x0c,
    MIU_CLIENTR_CMDQ     = 0x0d,
    MIU_CLIENTR_BACH     = 0x0e,
    MIU_CLIENTR_BIST0    = 0x0f,
    MIU_CLIENTR_MOPS_V   = 0x10,
    MIU_CLIENTR_MOPS_Y   = 0x11,
    MIU_CLIENTR_MOPS_C   = 0x12,
    MIU_CLIENTR_MOPG_Y   = 0x13,
    MIU_CLIENTR_MOPG_C   = 0x14,
    MIU_CLIENTR_JPE1     = 0x18,
    MIU_CLIENTR_GOP0     = 0x1a,
    MIU_CLIENTR_GOP1     = 0x1b,
    MIU_CLIENTR_JPD      = 0x1c,
    MIU_CLIENTR_DIP0_R   = 0x1d,
    MIU_CLIENTR_BIST1    = 0x1f,
    MIU_CLIENTR_MIIC0    = 0x20,
    MIU_CLIENTR_MIIC1    = 0x21,
    MIU_CLIENTR_MIIC2    = 0x22,
    MIU_CLIENTR_MIIC3    = 0x23,
    MIU_CLIENTR_MCU51    = 0x24,
    MIU_CLIENTR_URDMA    = 0x25,
    MIU_CLIENTR_BDMA     = 0x26,
    MIU_CLIENTR_BDMA1    = 0x27,
    MIU_CLIENTR_SATA1    = 0x28,
    MIU_CLIENTR_SATA0    = 0x29,
    MIU_CLIENTR_VDEC_R   = 0x2a,
    MIU_CLIENTR_URDMA0   = 0x2c,
    MIU_CLIENTR_URDMA1   = 0x2d,
    MIU_CLIENTR_URDMA2   = 0x2e,
    MIU_CLIENTR_BIST2    = 0x2f,
    MIU_CLIENTR_IPU      = 0x71,
    MIU_CLIENTR_CPU      = 0x72,
    MIU_CLIENTR_BWLA     = 0x75,
} miu_client_id;

#if defined(CONFIG_MIU_HW_MMU)
#define MMU_PAGE_SIZE       (0x8000)
#define MMU_PAGE_SIZE_32K   (0x8000)
#define MMU_PAGE_SIZE_64K   (0x10000)
#define MMU_PAGE_SIZE_128K  (0x20000)
#define MMU_PAGE_SIZE_256K  (0x40000)
#define MMU_PAGE_SIZE_512K  (0x80000)
#define MMU_PAGE_SIZE_1024K (0x100000)
#endif // defined(CONFIG_MIU_HW_MMU)

#endif // #ifndef __DRV_MIU_DATATYPE_H__
