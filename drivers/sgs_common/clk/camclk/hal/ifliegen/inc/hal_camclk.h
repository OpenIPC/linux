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

#ifndef __HAL_CAMCLK_H__
#define __HAL_CAMCLK_H__

#include "cam_os_wrapper.h"
#include "ms_platform.h"
#include "hal_camclk_id.h"
#include "drv_camclk_DataType.h"
#include <sys_arm_cache.h>

#define MAX_CLK_SRC_PARENT_NODE_CNT 32
typedef enum
{
    HAL_CAMCLK_TYPE_FIXED = 0,
    HAL_CAMCLK_TYPE_FIXED_FACTOR,
    HAL_CAMCLK_TYPE_COMPLEX,
    HAL_CAMCLK_TYPE_COMPOSITE,
    HAL_CAMCLK_TYPE_MAX
} HalCamClkType_e;

typedef struct
{
    CAMCLK_RET_e (*PfnSetAdjInit)(void *pCfg);
    CAMCLK_RET_e (*PfnSetAdjDeInit)(void *pCfg);
    CAMCLK_RET_e (*PfnSetAdjRate)(void *pCfg);
    CAMCLK_RET_e (*PfnGetAdjRate)(void *pCfg);
    CAMCLK_RET_e (*PfnGetAdjRoundRate)(void *pCfg);
    CAMCLK_RET_e (*PfnSetAdjOnOff)(void *pCfg);
    CAMCLK_RET_e (*PfnGetAdjOnOff)(void *pCfg);
} HalCamClkAdjOps_t;

typedef struct
{
    u32 u32Freq;
} HalCamClkFixedClk_t;

typedef struct
{
    HalCamClkSrcId_e eParent;
    u16              u16Div;
    u8               u8Mult;
} HalCamClkFixedFactorClk_t;

typedef struct
{
    HalCamClkSrcId_e   eParent;
    HalCamClkAdjOps_t *ptOps;
    u8                 u8StrIgnore;
} HalCamClkComplexClk_t;

typedef struct
{
    u8  u8parent[MAX_CLK_SRC_PARENT_NODE_CNT];
    u32 u32Reg;
    u16 u16Gated;
    u16 u16Glitch;
    u8  u8SelectWidth;
    u8  u8SelectShift;
    u32 u32RegDfs;
    u8  u8SelectShiftDfs;
    u8  u8SelectWidthDfs;
    u8  u8auto;
    u8  u8StrIgnore;
} HalCamClkCompositeClt_t;

typedef struct __attribute__((packed))
{
    u8 u8RefCnt __attribute__((aligned(DATA_CACHE_ENTRY_SIZE))); // be enable
} HalCamClkTopClk_t;

typedef struct
{
    u16 u16Id;
    u8  u8ClkType;
    union
    {
        HalCamClkCompositeClt_t   stComposite;
        HalCamClkComplexClk_t     stComplex;
        HalCamClkFixedFactorClk_t stFixedFac;
        HalCamClkFixedClk_t       stFixed;
    } attribute;
} HalCamClkNode_t;

typedef struct
{
    u32 enable;
    u32 rate;
    u32 parent_index;
    u32 parent_count;
    u32 round_rate;
} hal_clk_info;

typedef struct
{
    u16 u16Id;
    u8  u8OdShift;
    u8  u8NonOdShift;
    u32 u32OdRate;
    u32 u32NonOdRate;
} HalCamClkOdInfo_t;

typedef struct
{
    u32 u32Rate;
    u32 u32ParentRate;
} HalCamClkSetComplexRate_t;

typedef struct
{
    u32 u32Rate;
    u32 u32ParentRate;
} HalCamClkGetComplexRate_t;

typedef struct
{
    u32 u32Rate;
    u32 u32RoundRate;
} HalCamClkGetComplexRoundRate_t;

typedef struct
{
    u8 bEn;
} HalCamClkComplexOnOff_t;

#define CAMCLK_IO_ADDRESS(x) IO_ADDRESS(x)

#define RIU_READ_2BYTE(addr)       (*(volatile unsigned short *)CAMCLK_IO_ADDRESS(addr))
#define RIU_WRITE_2BYTE(addr, val) (*(volatile unsigned short *)CAMCLK_IO_ADDRESS(addr) = (u16)(val))

#define R2BYTE(reg)          RIU_READ_2BYTE((reg))
#define R2BYTEMSK(reg, mask) ((RIU_READ_2BYTE((reg)) & mask))

#define W2BYTE(reg, val)          RIU_WRITE_2BYTE((reg), val)
#define W2BYTEMSK(reg, val, mask) RIU_WRITE_2BYTE((reg), (RIU_READ_2BYTE((reg)) & ~(mask)) | ((val) & (mask)))

#define ASCII_COLOR_RED    "\033[1;31m"
#define ASCII_COLOR_WHITE  "\033[1;37m"
#define ASCII_COLOR_YELLOW "\033[1;33m"
#define ASCII_COLOR_BLUE   "\033[1;36m"
#define ASCII_COLOR_GREEN  "\033[1;32m"
#define ASCII_COLOR_END    "\033[0m"
extern u32 gCAMCLKDbgLvl;

typedef enum
{
    CAMCLK_DBG_NONE = 0,
    CAMCLK_DBG_LVL0 = 0x1,
    CAMCLK_DBG_LVL1 = 0x2,
    CAMCLK_DBG_LVL2 = 0x4,
    CAMCLK_DBG_LVL3 = 0x8,
    CAMCLK_DBG_LVL4 = 0x10,
} DrvCAMCLKDbgLvl_e;

#define CAMCLK_DEBUG              (gCAMCLKDbgLvl)
#define CAMCLK_DEBUG_DEFAULT      KERN_DEBUG
#define CAMCLKERR(fmt, _args...)  CamOsPrintf(ASCII_COLOR_RED fmt ASCII_COLOR_END, ##_args)
#define CAMCLKWARN(fmt, _args...) CamOsPrintf(CAMCLK_DEBUG_DEFAULT fmt, ##_args)
#define CAMCLKINFO(fmt, _args...) \
    ((CAMCLK_DEBUG & CAMCLK_DBG_LVL0) ? CamOsPrintf(CAMCLK_DEBUG_DEFAULT fmt, ##_args) : CAMCLK_DEBUG)
#define CAMCLKDBGERR(fmt, args...) \
    ((CAMCLK_DEBUG & CAMCLK_DBG_LVL1) ? CamOsPrintf(CAMCLK_DEBUG_DEFAULT fmt, ##args) : CAMCLK_DEBUG)
#define CAMCLKDBG(fmt, args...) \
    ((CAMCLK_DEBUG & CAMCLK_DBG_LVL2) ? CamOsPrintf(CAMCLK_DEBUG_DEFAULT fmt, ##args) : CAMCLK_DEBUG)
#define CAMCLKREGDUMP(fmt, args...) \
    ((CAMCLK_DEBUG & CAMCLK_DBG_LVL3) ? CamOsPrintf(CAMCLK_DEBUG_DEFAULT fmt, ##args) : CAMCLK_DEBUG)
#define CAMCLKOSDBG(fmt, args...) \
    ((CAMCLK_DEBUG & CAMCLK_DBG_LVL4) ? CamOsPrintf(ASCII_COLOR_YELLOW fmt ASCII_COLOR_END, ##args) : CAMCLK_DEBUG)

const extern HalCamClkNode_t   gCamClkSrcNode[HAL_CAMCLK_SRC_Id_MAX];
const extern HalCamClkOdInfo_t gCamClkOdInfo[HAL_CAMCLK_SRC_Id_MAX];
extern HalCamClkTopClk_t *     gCamClkTopCurrent;
extern u16                     gu16HandlerCnt;
extern struct CamOsListHead_t  gstClkListHead;
extern struct CamOsListHead_t  ccfsyncListHead;
extern u32                     gu32TotalSyncCnt;
extern CamOsMemCache_t         gstPoolCfg;
#if defined(CONFIG_POWER_MANAG_SUPPORT)
extern struct CamOsListHead_t ClkSTRListHead;
#endif

#endif
