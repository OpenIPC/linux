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
    // only write
    MIU_CLIENTW_NULL        = 0x00,
    MIU_CLIENTW_ISP_3DNR    = 0x04,
    MIU_CLIENTW_ISP_DMAG0   = 0x05,
    MIU_CLIENTW_ISP_DMAG1   = 0x06,
    MIU_CLIENTW_ISP_STA     = 0x07,
    MIU_CLIENTW_ISP_IMG     = 0x08,
    MIU_CLIENTW_ISP_ROT     = 0x09,
    MIU_CLIENTW_ISP_WDR     = 0x0a,
    MIU_CLIENTW_ISP_IIR     = 0x0b,
    MIU_CLIENTW_ISP_AI      = 0x0c,
    MIU_CLIENTW_ISP_FROT    = 0x0d,
    MIU_CLIENTW_ISP_VIF_STA = 0x0e,
    MIU_CLIENTW_BIST_ISP0   = 0x0f,
    MIU_CLIENTW_VDEC_ROT    = 0x10,
    MIU_CLIENTW_VDEC        = 0x11,
    MIU_CLIENTW_VR2D        = 0x14,
    MIU_CLIENTW_SC_ROT      = 0x17,
    MIU_CLIENTW_SC_WDMA0    = 0x18,
    MIU_CLIENTW_SC_WDMA2    = 0x19,
    MIU_CLIENTW_SC_WDMA3    = 0x1a,
    MIU_CLIENTW_SC_WDMA4    = 0x1b,
    MIU_CLIENTW_SC_WDMA1    = 0x1c,
    MIU_CLIENTW_AI_IPU      = 0x1d,
    MIU_CLIENTW_BACH        = 0x1e,
    MIU_CLIENTW_BIST_SC0    = 0x1f,
    MIU_CLIENTW_JPD         = 0x22,
    MIU_CLIENTW_JPE         = 0x23,
    MIU_CLIENTW_USB20       = 0x26,
    MIU_CLIENTW_GMAC_SGDMA  = 0x27,
    MIU_CLIENTW_GMAC0       = 0x28,
    MIU_CLIENTW_GMAC1       = 0x29,
    MIU_CLIENTW_RIU_RECODER = 0x2e,
    MIU_CLIENTW_BIST_SC1    = 0x2f,
    MIU_CLIENTW_CVS         = 0x30,
    MIU_CLIENTW_LDC         = 0x31,
    MIU_CLIENTW_VGE         = 0x32,
    MIU_CLIENTW_MIIC_TOP    = 0x33,
    MIU_CLIENTW_IVE         = 0x34,
    MIU_CLIENTW_AESDMA      = 0x35,
    MIU_CLIENTW_LOW_SPEED0  = 0x36,
    MIU_CLIENTW_LOW_SPEED1  = 0x37,
    MIU_CLIENTW_BDMA        = 0x38,
    MIU_CLIENTW_BDMA2       = 0x39,
    MIU_CLIENTW_XZ_DECODE   = 0x3a,
    MIU_CLIENTW_XZ_DECODE2  = 0x3b,
    MIU_CLIENTW_SD          = 0x3c,
    MIU_CLIENTW_FCIE        = 0x3d,
    MIU_CLIENTW_BIST_MISC0  = 0x3f,
    MIU_CLIENTW_IPU         = 0x71,
    MIU_CLIENTW_CPU         = 0x72,
    MIU_CLIENTW_VENC        = 0x73,
    MIU_CLIENTW_BWLA        = 0x75,

    // only read
    MIU_CLIENTR_NULL       = 0x00,
    MIU_CLIENTR_CMDQ       = 0x01,
    MIU_CLIENTR_CMDQ1      = 0x02,
    MIU_CLIENTR_ISP0_CMDQ  = 0x03,
    MIU_CLIENTR_ISP_3DNR   = 0x04,
    MIU_CLIENTR_ISP_DMAG0  = 0x05,
    MIU_CLIENTR_ISP_ROT    = 0x09,
    MIU_CLIENTR_ISP_WDR    = 0x0a,
    MIU_CLIENTR_ISP_IIR    = 0x0b,
    MIU_CLIENTR_ISP_AI     = 0x0c,
    MIU_CLIENTR_ISP_FROT   = 0x0d,
    MIU_CLIENTR_ISP_MLOAD  = 0x0e,
    MIU_CLIENTR_BIST_ISP0  = 0x0f,
    MIU_CLIENTR_VDEC_ROT   = 0x10,
    MIU_CLIENTR_VDEC       = 0x11,
    MIU_CLIENTR_VDEC_BBU   = 0x12,
    MIU_CLIENTR_MVOP       = 0x13,
    MIU_CLIENTR_VR2D       = 0x14,
    MIU_CLIENTR_VR2I       = 0x15,
    MIU_CLIENTR_GOP_SC0    = 0x16,
    MIU_CLIENTR_SC_ROT     = 0x17,
    MIU_CLIENTR_SC_RDMA0   = 0x18,
    MIU_CLIENTR_SC_RDMA1   = 0x1c,
    MIU_CLIENTR_AI_IPU     = 0x1d,
    MIU_CLIENTR_BACH       = 0x1e,
    MIU_CLIENTR_BIST_SC0   = 0x1f,
    MIU_CLIENTR_GOP_JPE0   = 0x21,
    MIU_CLIENTR_JPD        = 0x22,
    MIU_CLIENTR_JPE        = 0x23,
    MIU_CLIENTR_USB20      = 0x26,
    MIU_CLIENTR_GMAC0      = 0x28,
    MIU_CLIENTR_GMAC1      = 0x29,
    MIU_CLIENTR_BIST_SC1   = 0x2f,
    MIU_CLIENTR_CVS        = 0x30,
    MIU_CLIENTR_LDC        = 0x31,
    MIU_CLIENTR_VGE        = 0x32,
    MIU_CLIENTR_MIIC_TOP   = 0x33,
    MIU_CLIENTR_IVE        = 0x34,
    MIU_CLIENTR_AESDMA     = 0x35,
    MIU_CLIENTR_LOW_SPEED0 = 0x36,
    MIU_CLIENTR_LOW_SPEED1 = 0x37,
    MIU_CLIENTR_BDMA       = 0x38,
    MIU_CLIENTR_BDMA2      = 0x39,
    MIU_CLIENTR_XZ_DECODE  = 0x3a,
    MIU_CLIENTR_SD         = 0x3c,
    MIU_CLIENTR_FCIE       = 0x3d,
    MIU_CLIENTR_BIST_MISC0 = 0x3f,
    MIU_CLIENTR_IPU        = 0x71,
    MIU_CLIENTR_CPU        = 0x72,
    MIU_CLIENTR_VENC       = 0x73,
    MIU_CLIENTR_BWLA       = 0x75,
} miu_client_id;

#if defined(CONFIG_MIU_HW_MMU)
#define MMU_PAGE_SIZE      (0x8000)
#define MMU_PAGE_SIZE_32K  (0x8000)
#define MMU_PAGE_SIZE_64K  (0x10000)
#define MMU_PAGE_SIZE_128K (0x20000)
#endif // defined(CONFIG_MIU_HW_MMU)

#endif // #ifndef __DRV_MIU_DATATYPE_H__
