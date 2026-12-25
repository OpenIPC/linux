/*
 * drv_miu_datatype.h - Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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

#include <cam_os_wrapper.h>

// only write
typedef enum
{
    MIU_CLIENTW_NULL          = 0x00,
    MIU_CLIENTW_VENC          = 0x02,
    MIU_CLIENTW_JPE_BITSTREAM = 0x05,
    MIU_CLIENTW_BACH          = 0x06,
    MIU_CLIENTW_AESDMA        = 0x07, /* white */
    MIU_CLIENTW_USB20         = 0x08, /* white */
    MIU_CLIENTW_EMAC          = 0x09, /* white */
    MIU_CLIENTW_URDMA0        = 0x0b, /* white */
    MIU_CLIENTW_BDMA0         = 0x0c, /* white */
    MIU_CLIENTW_BDMA1         = 0x0d, /* white */
    MIU_CLIENTW_BIST          = 0x0f, /* white */
    MIU_CLIENTW_ISP_DMAG_W    = 0x11,
    MIU_CLIENTW_ISP_STA       = 0x14,
    MIU_CLIENTW_DISP_W        = 0x18,
    MIU_CLIENTW_SC0_FRAME     = 0x19,
    MIU_CLIENTW_SC1_FRAME     = 0x1c,
    MIU_CLIENTW_SC2_FRAME     = 0x1d,
    MIU_CLIENTW_SD30          = 0x1e, /* white */
    MIU_CLIENTW_SDIO30        = 0x1f, /* white */
    MIU_CLIENTW_URDMA1        = 0x20, /* white */
    MIU_CLIENTW_URDMA2        = 0x21, /* white */
    MIU_CLIENTW_MIIC2         = 0x23, /* white */
    MIU_CLIENTW_IVE           = 0x27,
    MIU_CLIENTW_MIIC1         = 0x28, /* white */
    MIU_CLIENTW_ISP_3DNR_W    = 0x29,
    MIU_CLIENTW_ISP_TNR_W     = 0x2b,
    MIU_CLIENTW_ISP_ROT_W     = 0x2d,
    MIU_CLIENTW_ISP_IMG       = 0x2e,
    MIU_CLIENTW_CPU           = 0x70, /* white */
    MIU_CLIENTW_IPU           = 0x71,
} miu_clientw_id;

#endif // __DRV_MIU_DATATYPE_H__
