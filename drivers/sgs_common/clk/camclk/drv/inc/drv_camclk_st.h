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

#ifndef __DRV_CAMCLK_ST_H__
#define __DRV_CAMCLK_ST_H__
#include "hal_camclk_id.h"
#include "hal_camclk.h"
#include "drv_camclk_DataType.h"

// u32 ccf_init_flag;

#define INTEROS_L2R_CCF_INIT       0xF10F0000
#define INTEROS_R2L_CCF_SYNC_START 0xF10FFFFE
#define INTEROS_L2R_CCF_SYNC_DONE  0xF10FFFFF

#define INTEROS_R2L_CLK_SET_EN     0xF10F0001
#define INTEROS_R2L_CLK_SET_RATE   0xF10F0002
#define INTEROS_R2L_CLK_SET_PARENT 0xF10F0003
#define INTEROS_R2L_CLK_GET_EN     0xF10F0004
#define INTEROS_R2L_CLK_GET_RATE   0xF10F0005
#define INTEROS_R2L_CLK_GET_PARENT 0xF10F0006
#define INTEROS_R2L_CLK_GET_ROUND  0xF10F0007

#define INTEROS_L2R_CLK_GET_EN     0xF10F0010
#define INTEROS_L2R_CLK_GET_RATE   0xF10F0011
#define INTEROS_L2R_CLK_GET_PARENT 0xF10F0012
#define INTEROS_L2R_CLK_GET_ROUND  0xF10F0013

typedef enum
{
    DRV_CAMCLK_SHOW_CLK_COM = 0,
    DRV_CAMCLK_SHOW_CLK_ALL,
    DRV_CAMCLK_SHOW_CLK_MAX,
} DrvCamClkShowId_e;

typedef enum
{
    DRV_CAMCLK_SHAREMEM_TOPCURRENT = 0,
    DRV_CAMCLK_SHAREMEM_TYPE,
} DrvCamClkShareMemoryType_e;
typedef struct
{
    u32   u32LockNum;
    void *pMem;
} DrvCamClkGetDosInfo_t;

typedef struct
{
    HalCamClkSrcId_e        u32Id;
    u32                     u32Freq;
    u32                     u32RetFreq;
    HalCamClkSrcId_e        u32ParentId;
    u8                      u8Numerator;
    u8                      u8Denominator;
    CAMCLK_ROUNDRATE_TYPE_e enType;
} DrvCamClkGetRoundRateParent_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    u32              u32Freq;
    u32              u32ParentFreq;
    HalCamClkSrcId_e u32ParentId;
} DrvCamClkSetAdjRoundRate_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    HalCamClkSrcId_e u32ParentId;
} DrvCamClkGetParent_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    HalCamClkSrcId_e u32ParentId[MAX_CLK_SRC_PARENT_NODE_CNT];
    u32              u32ParentCount;
} DrvCamClkGetAllParent_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    HalCamClkSrcId_e u32ParentId;
    u32              u32ParentFreq;
    u8               u8Numerator;
    u8               u8Denominator;
} DrvCamClkSetParent_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    u32              u32Freq;
} DrvCamClkGetRate_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    u8 *             pbEn;
} DrvCamClkGetOnOff_t;
typedef struct
{
    HalCamClkSrcId_e u32Id;
    u8               bEn;
} DrvCamClkSetOnOff_t;
typedef struct
{
    u8  bLess;
    u32 u32diff;
    u32 u32Numerator;
    u32 u32Denominator;
} DrvCamClkRateDiff_t;
#endif
