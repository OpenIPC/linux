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

#define HAL_CAMCLKTBL_LPLL_C
#include "hal_camclk.h"
#include "drv_camclk_st.h"
#include "drv_camclk.h"
#include "registers.h"
#include "ms_platform.h"
#include "drv_types.h"
#include "hal_clk_complex.h"

CAMCLK_RET_e HalCamClkSetCpupllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pCpupllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_SET_RATE, pCpupllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetCpupllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pCpupllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pCpupllCfg->u32Rate = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetCpupllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pCpupllCfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pCpupllCfg->u32RoundRate = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_RECALC_RATE, pCpupllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkIpupllInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    Ret = hal_clk_ipupll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetIpupllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pIpupllCfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pIpupllCfg->bEn)
    {
        hal_clk_ipupll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_ipupll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetIpupllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pIpupllCfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pIpupllCfg->bEn = hal_clk_ipupll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetIpupllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pIpupllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pIpupllCfg->u32Rate = hal_clk_ipupll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetIpupllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pIpupllCfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pIpupllCfg->u32RoundRate = hal_clk_ipupll_cfg(HAL_CLK_COMP_ROUND, pIpupllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetIpupllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pIpupllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    hal_clk_ipupll_cfg(HAL_CLK_COMP_SET_RATE, pIpupllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkDisppllInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    Ret = hal_clk_disppll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (Ret)
    {
        CamOsPrintf("[%s] disppll already init, skip\n", __func__);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkSetDisppllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pDisppllCfg = pCfg;
    CAMCLK_RET_e             Ret         = CAMCLK_RET_OK;

    if (pDisppllCfg->bEn)
    {
        hal_clk_disppll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_disppll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetDisppllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pDisppllCfg = pCfg;
    CAMCLK_RET_e             Ret         = CAMCLK_RET_OK;

    pDisppllCfg->bEn = hal_clk_disppll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetDisppllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pDisppllCfg = pCfg;
    CAMCLK_RET_e               Ret         = CAMCLK_RET_OK;

    pDisppllCfg->u32Rate = (u32)hal_clk_disppll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetDisppllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pDisppllCfg = pCfg;
    CAMCLK_RET_e                    Ret         = CAMCLK_RET_OK;

    pDisppllCfg->u32RoundRate = hal_clk_disppll_cfg(HAL_CLK_COMP_ROUND, pDisppllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetDisppllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pDisppllCfg = pCfg;
    CAMCLK_RET_e               Ret         = CAMCLK_RET_OK;

    if (hal_clk_disppll_cfg(HAL_CLK_COMP_SET_RATE, pDisppllCfg->u32Rate))
    {
        Ret = CAMCLK_RET_RATEERR;
    }
    return Ret;
}

CAMCLK_RET_e HalCamClkSetUpll960mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    if (pUpllCfg->bEn)
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll960mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    pUpllCfg->bEn = hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll960mRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pUpllCfg = pCfg;
    CAMCLK_RET_e               Ret      = CAMCLK_RET_OK;

    pUpllCfg->u32Rate = hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetUpll480mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    if (pUpllCfg->bEn)
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll480mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    pUpllCfg->bEn = hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll480mRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pUpllCfg = pCfg;
    CAMCLK_RET_e               Ret      = CAMCLK_RET_OK;

    pUpllCfg->u32Rate = hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetUpll384mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    if (pUpllCfg->bEn)
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll384mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    pUpllCfg->bEn = hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll384mRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pUpllCfg = pCfg;
    CAMCLK_RET_e               Ret      = CAMCLK_RET_OK;

    pUpllCfg->u32Rate = hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetUpll320mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    if (pUpllCfg->bEn)
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll320mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    pUpllCfg->bEn = hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll320mRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pUpllCfg = pCfg;
    CAMCLK_RET_e               Ret      = CAMCLK_RET_OK;

    pUpllCfg->u32Rate = hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetUpll48mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    if (pUpllCfg->bEn)
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll48mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    pUpllCfg->bEn = hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll48mRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pUpllCfg = pCfg;
    CAMCLK_RET_e               Ret      = CAMCLK_RET_OK;

    pUpllCfg->u32Rate = hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetUpll20mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    if (pUpllCfg->bEn)
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll20mOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pUpllCfg = pCfg;
    CAMCLK_RET_e             Ret      = CAMCLK_RET_OK;

    pUpllCfg->bEn = hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetUpll20mRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pUpllCfg = pCfg;
    CAMCLK_RET_e               Ret      = CAMCLK_RET_OK;

    pUpllCfg->u32Rate = hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetPmtimer4OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer4Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    if (pPmtimer4Cfg->bEn)
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER4, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER4, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetPmtimer4OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer4Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    pPmtimer4Cfg->bEn = hal_clk_timer_cfg(HAL_CLK_TIMER4, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkSetPmtimer5OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer5Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    if (pPmtimer5Cfg->bEn)
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER5, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER5, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetPmtimer5OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer5Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    pPmtimer5Cfg->bEn = hal_clk_timer_cfg(HAL_CLK_TIMER5, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkSetPmtimer6OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer6Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    if (pPmtimer6Cfg->bEn)
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER6, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER6, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetPmtimer6OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer6Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    pPmtimer6Cfg->bEn = hal_clk_timer_cfg(HAL_CLK_TIMER6, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkSetPmtimer7OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer7Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    if (pPmtimer7Cfg->bEn)
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER7, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_timer_cfg(HAL_CLK_TIMER7, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetPmtimer7OnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pPmtimer7Cfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    pPmtimer7Cfg->bEn = hal_clk_timer_cfg(HAL_CLK_TIMER7, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkFuartSynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuartSynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuartCfg = pCfg;
    CAMCLK_RET_e             Ret       = CAMCLK_RET_OK;

    if (pFuartCfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuartSynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuartCfg = pCfg;
    CAMCLK_RET_e             Ret       = CAMCLK_RET_OK;

    pFuartCfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuartSynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuartCfg = pCfg;
    CAMCLK_RET_e               Ret       = CAMCLK_RET_OK;

    pFuartCfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_RECALC_RATE, pFuartCfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuartSynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuartCfg = pCfg;
    CAMCLK_RET_e                    Ret       = CAMCLK_RET_OK;

    pFuartCfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_ROUND, pFuartCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuartSynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuartCfg = pCfg;
    CAMCLK_RET_e               Ret       = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_SET_RATE, pFuartCfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuartCfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart0SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart0SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart0Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart0Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart0SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart0Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart0Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart0SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart0Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart0Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_RECALC_RATE, pFuart0Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart0SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart0Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart0Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_ROUND, pFuart0Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart0SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart0Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_SET_RATE, pFuart0Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart0Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart1SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart1SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart1Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart1Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart1SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart1Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart1Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart1SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart1Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart1Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_RECALC_RATE, pFuart1Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart1SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart1Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart1Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_ROUND, pFuart1Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart1SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart1Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_SET_RATE, pFuart1Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart1Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart2SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart2SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart2Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart2Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart2SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart2Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart2Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart2SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart2Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart2Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_RECALC_RATE, pFuart2Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart2SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart2Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart2Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_ROUND, pFuart2Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart2SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart2Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_SET_RATE, pFuart2Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart2Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart3SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart3SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart3Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart3Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart3SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart3Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart3Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart3SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart3Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart3Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_RECALC_RATE, pFuart3Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart3SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart3Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart3Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_ROUND, pFuart3Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart3SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart3Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_SET_RATE, pFuart3Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart3Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart4SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart4SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart4Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart4Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart4SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart4Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart4Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart4SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart4Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart4Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_RECALC_RATE, pFuart4Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart4SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart4Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart4Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_ROUND, pFuart4Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart4SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart4Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_SET_RATE, pFuart4Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart4Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart5SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart5SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart5Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart5Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart5SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart5Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart5Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart5SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart5Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart5Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_RECALC_RATE, pFuart5Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart5SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart5Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart5Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_ROUND, pFuart5Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart5SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart5Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_SET_RATE, pFuart5Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart5Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart6SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart6SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart6Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart6Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart6SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart6Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart6Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart6SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart6Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart6Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_RECALC_RATE, pFuart6Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart6SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart6Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart6Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_ROUND, pFuart6Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart6SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart6Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_SET_RATE, pFuart6Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart6Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkFuart7SynthOutInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart7SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart7Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pFuart7Cfg->bEn)
    {
        hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart7SynthOutOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pFuart7Cfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pFuart7Cfg->bEn = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart7SynthOutRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pFuart7Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pFuart7Cfg->u32Rate = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_RECALC_RATE, pFuart7Cfg->u32ParentRate);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetFuart7SynthOutRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pFuart7Cfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pFuart7Cfg->u32RoundRate = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_ROUND, pFuart7Cfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetFuart7SynthOutRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pFuart7Cfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_SET_RATE, pFuart7Cfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported fuart synth out rate %u\n", pFuart7Cfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkSetVenpllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pVenpllCfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pVenpllCfg->bEn)
    {
        hal_clk_venpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_venpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetVenpllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pVenpllCfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pVenpllCfg->bEn = hal_clk_venpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetVenpllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pVenpllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pVenpllCfg->u32Rate = hal_clk_venpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkGetVenpllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pVenpllCfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pVenpllCfg->u32RoundRate = hal_clk_venpll_cfg(HAL_CLK_COMP_ROUND, pVenpllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetVenpllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pVenpllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    Ret = hal_clk_venpll_cfg(HAL_CLK_COMP_SET_RATE, pVenpllCfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported venpll rate %u\n", pVenpllCfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkSetRiscvpllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pRiscvpllCfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    if (pRiscvpllCfg->bEn)
    {
        hal_clk_riscvpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_riscvpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetRiscvpllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pRiscvpllCfg = pCfg;
    CAMCLK_RET_e             Ret          = CAMCLK_RET_OK;

    pRiscvpllCfg->bEn = hal_clk_riscvpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
    return Ret;
}

CAMCLK_RET_e HalCamClkGetRiscvpllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pRiscvpllCfg = pCfg;
    CAMCLK_RET_e               Ret          = CAMCLK_RET_OK;

    pRiscvpllCfg->u32Rate = hal_clk_riscvpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetRiscvpllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pRiscvpllCfg = pCfg;
    CAMCLK_RET_e                    Ret          = CAMCLK_RET_OK;

    pRiscvpllCfg->u32RoundRate = hal_clk_riscvpll_cfg(HAL_CLK_COMP_ROUND, pRiscvpllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetRiscvpllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pRiscvpllCfg = pCfg;
    CAMCLK_RET_e               Ret          = CAMCLK_RET_OK;

    Ret = hal_clk_riscvpll_cfg(HAL_CLK_COMP_SET_RATE, pRiscvpllCfg->u32Rate);
    if (Ret)
    {
        CamOsPrintf("unsupported venpll rate %u\n", pRiscvpllCfg->u32Rate);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkBachpllInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    Ret = hal_clk_bachpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetBachpllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pBachpllCfg = pCfg;
    CAMCLK_RET_e             Ret         = CAMCLK_RET_OK;

    if (pBachpllCfg->bEn)
    {
        hal_clk_bachpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_bachpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetBachpllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pBachpllCfg = pCfg;
    CAMCLK_RET_e             Ret         = CAMCLK_RET_OK;

    pBachpllCfg->bEn = hal_clk_bachpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetBachpllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pBachpllCfg = pCfg;
    CAMCLK_RET_e               Ret         = CAMCLK_RET_OK;

    pBachpllCfg->u32Rate = hal_clk_bachpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetBachpllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pBachpllCfg = pCfg;
    CAMCLK_RET_e                    Ret         = CAMCLK_RET_OK;

    pBachpllCfg->u32RoundRate = hal_clk_bachpll_cfg(HAL_CLK_COMP_ROUND, pBachpllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetBachpllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pBachpllCfg = pCfg;
    CAMCLK_RET_e               Ret         = CAMCLK_RET_OK;

    hal_clk_bachpll_cfg(HAL_CLK_COMP_SET_RATE, pBachpllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkIsppllInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    Ret = hal_clk_isppll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetIsppllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pIsppllCfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    if (pIsppllCfg->bEn)
    {
        hal_clk_isppll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_isppll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetIsppllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pIsppllCfg = pCfg;
    CAMCLK_RET_e             Ret        = CAMCLK_RET_OK;

    pIsppllCfg->bEn = hal_clk_isppll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetIsppllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pIsppllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    pIsppllCfg->u32Rate = hal_clk_isppll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetIsppllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pIsppllCfg = pCfg;
    CAMCLK_RET_e                    Ret        = CAMCLK_RET_OK;

    pIsppllCfg->u32RoundRate = hal_clk_isppll_cfg(HAL_CLK_COMP_ROUND, pIsppllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetIsppllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pIsppllCfg = pCfg;
    CAMCLK_RET_e               Ret        = CAMCLK_RET_OK;

    hal_clk_isppll_cfg(HAL_CLK_COMP_SET_RATE, pIsppllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkAupllInit(void *pCfg)
{
    CAMCLK_RET_e Ret = CAMCLK_RET_OK;

    Ret = hal_clk_aupll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetAupllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pAupllCfg = pCfg;
    CAMCLK_RET_e             Ret       = CAMCLK_RET_OK;

    if (pAupllCfg->bEn)
    {
        hal_clk_aupll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    }
    else
    {
        hal_clk_aupll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
    }

    return Ret;
}

CAMCLK_RET_e HalCamClkGetAupllOnOff(void *pCfg)
{
    HalCamClkComplexOnOff_t *pAupllCfg = pCfg;
    CAMCLK_RET_e             Ret       = CAMCLK_RET_OK;

    pAupllCfg->bEn = hal_clk_aupll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetAupllRate(void *pCfg)
{
    HalCamClkGetComplexRate_t *pAupllCfg = pCfg;
    CAMCLK_RET_e               Ret       = CAMCLK_RET_OK;

    pAupllCfg->u32Rate = hal_clk_aupll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return Ret;
}

CAMCLK_RET_e HalCamClkGetAupllRoundRate(void *pCfg)
{
    HalCamClkGetComplexRoundRate_t *pAupllCfg = pCfg;
    CAMCLK_RET_e                    Ret       = CAMCLK_RET_OK;

    pAupllCfg->u32RoundRate = hal_clk_aupll_cfg(HAL_CLK_COMP_ROUND, pAupllCfg->u32Rate);

    return Ret;
}

CAMCLK_RET_e HalCamClkSetAupllRate(void *pCfg)
{
    HalCamClkSetComplexRate_t *pAupllCfg = pCfg;
    CAMCLK_RET_e               Ret       = CAMCLK_RET_OK;

    hal_clk_aupll_cfg(HAL_CLK_COMP_SET_RATE, pAupllCfg->u32Rate);

    return Ret;
}

HalCamClkAdjOps_t gCpuOps = {0, 0, HalCamClkSetCpupllRate, HalCamClkGetCpupllRate, HalCamClkGetCpupllRoundRate, 0, 0};
HalCamClkAdjOps_t gIpupllOps   = {HalCamClkIpupllInit,         0,
                                HalCamClkSetIpupllRate,      HalCamClkGetIpupllRate,
                                HalCamClkGetIpupllRoundRate, HalCamClkSetIpupllOnOff,
                                HalCamClkGetIpupllOnOff};
HalCamClkAdjOps_t gDisppllOps  = {HalCamClkDisppllInit,         0,
                                 HalCamClkSetDisppllRate,      HalCamClkGetDisppllRate,
                                 HalCamClkGetDisppllRoundRate, HalCamClkSetDisppllOnOff,
                                 HalCamClkGetDisppllOnOff};
HalCamClkAdjOps_t gUpll960mOps = {
    0, 0, 0, HalCamClkGetUpll960mRate, 0, HalCamClkSetUpll960mOnOff, HalCamClkGetUpll960mOnOff};
HalCamClkAdjOps_t gUpll480mOps = {
    0, 0, 0, HalCamClkGetUpll480mRate, 0, HalCamClkSetUpll480mOnOff, HalCamClkGetUpll480mOnOff};
HalCamClkAdjOps_t gUpll384mOps = {
    0, 0, 0, HalCamClkGetUpll384mRate, 0, HalCamClkSetUpll384mOnOff, HalCamClkGetUpll384mOnOff};
HalCamClkAdjOps_t gUpll320mOps = {
    0, 0, 0, HalCamClkGetUpll320mRate, 0, HalCamClkSetUpll320mOnOff, HalCamClkGetUpll320mOnOff};
HalCamClkAdjOps_t gUpll48mOps = {
    0, 0, 0, HalCamClkGetUpll48mRate, 0, HalCamClkSetUpll48mOnOff, HalCamClkGetUpll48mOnOff};
HalCamClkAdjOps_t gUpll20mOps = {
    0, 0, 0, HalCamClkGetUpll20mRate, 0, HalCamClkSetUpll20mOnOff, HalCamClkGetUpll20mOnOff};
HalCamClkAdjOps_t gFuartSythOutOps  = {HalCamClkFuartSynthOutInit,         0,
                                      HalCamClkSetFuartSynthOutRate,      HalCamClkGetFuartSynthOutRate,
                                      HalCamClkGetFuartSynthOutRoundRate, HalCamClkSetFuartSynthOutOnOff,
                                      HalCamClkGetFuartSynthOutOnOff};
HalCamClkAdjOps_t gFuart0SythOutOps = {HalCamClkFuart0SynthOutInit,         0,
                                       HalCamClkSetFuart0SynthOutRate,      HalCamClkGetFuart0SynthOutRate,
                                       HalCamClkGetFuart0SynthOutRoundRate, HalCamClkSetFuart0SynthOutOnOff,
                                       HalCamClkGetFuart0SynthOutOnOff};
HalCamClkAdjOps_t gFuart1SythOutOps = {HalCamClkFuart1SynthOutInit,         0,
                                       HalCamClkSetFuart1SynthOutRate,      HalCamClkGetFuart1SynthOutRate,
                                       HalCamClkGetFuart1SynthOutRoundRate, HalCamClkSetFuart1SynthOutOnOff,
                                       HalCamClkGetFuart1SynthOutOnOff};
HalCamClkAdjOps_t gFuart2SythOutOps = {HalCamClkFuart2SynthOutInit,         0,
                                       HalCamClkSetFuart2SynthOutRate,      HalCamClkGetFuart2SynthOutRate,
                                       HalCamClkGetFuart2SynthOutRoundRate, HalCamClkSetFuart2SynthOutOnOff,
                                       HalCamClkGetFuart2SynthOutOnOff};
HalCamClkAdjOps_t gFuart3SythOutOps = {HalCamClkFuart3SynthOutInit,         0,
                                       HalCamClkSetFuart3SynthOutRate,      HalCamClkGetFuart3SynthOutRate,
                                       HalCamClkGetFuart3SynthOutRoundRate, HalCamClkSetFuart3SynthOutOnOff,
                                       HalCamClkGetFuart3SynthOutOnOff};
HalCamClkAdjOps_t gFuart4SythOutOps = {HalCamClkFuart4SynthOutInit,         0,
                                       HalCamClkSetFuart4SynthOutRate,      HalCamClkGetFuart4SynthOutRate,
                                       HalCamClkGetFuart4SynthOutRoundRate, HalCamClkSetFuart4SynthOutOnOff,
                                       HalCamClkGetFuart4SynthOutOnOff};
HalCamClkAdjOps_t gFuart5SythOutOps = {HalCamClkFuart5SynthOutInit,         0,
                                       HalCamClkSetFuart5SynthOutRate,      HalCamClkGetFuart5SynthOutRate,
                                       HalCamClkGetFuart5SynthOutRoundRate, HalCamClkSetFuart5SynthOutOnOff,
                                       HalCamClkGetFuart5SynthOutOnOff};
HalCamClkAdjOps_t gFuart6SythOutOps = {HalCamClkFuart6SynthOutInit,         0,
                                       HalCamClkSetFuart6SynthOutRate,      HalCamClkGetFuart6SynthOutRate,
                                       HalCamClkGetFuart6SynthOutRoundRate, HalCamClkSetFuart6SynthOutOnOff,
                                       HalCamClkGetFuart6SynthOutOnOff};
HalCamClkAdjOps_t gFuart7SythOutOps = {HalCamClkFuart7SynthOutInit,         0,
                                       HalCamClkSetFuart7SynthOutRate,      HalCamClkGetFuart7SynthOutRate,
                                       HalCamClkGetFuart7SynthOutRoundRate, HalCamClkSetFuart7SynthOutOnOff,
                                       HalCamClkGetFuart7SynthOutOnOff};
HalCamClkAdjOps_t gPmtimer4Ops      = {0, 0, 0, 0, 0, HalCamClkSetPmtimer4OnOff, HalCamClkGetPmtimer4OnOff};
HalCamClkAdjOps_t gPmtimer5Ops      = {0, 0, 0, 0, 0, HalCamClkSetPmtimer5OnOff, HalCamClkGetPmtimer5OnOff};
HalCamClkAdjOps_t gPmtimer6Ops      = {0, 0, 0, 0, 0, HalCamClkSetPmtimer6OnOff, HalCamClkGetPmtimer6OnOff};
HalCamClkAdjOps_t gPmtimer7Ops      = {0, 0, 0, 0, 0, HalCamClkSetPmtimer7OnOff, HalCamClkGetPmtimer7OnOff};
HalCamClkAdjOps_t gVenpllOps        = {0,
                                0,
                                HalCamClkSetVenpllRate,
                                HalCamClkGetVenpllRate,
                                HalCamClkGetVenpllRoundRate,
                                HalCamClkSetVenpllOnOff,
                                HalCamClkGetVenpllOnOff};
HalCamClkAdjOps_t gRiscvpllOps      = {0,
                                  0,
                                  HalCamClkSetRiscvpllRate,
                                  HalCamClkGetRiscvpllRate,
                                  HalCamClkGetRiscvpllRoundRate,
                                  HalCamClkSetRiscvpllOnOff,
                                  HalCamClkGetRiscvpllOnOff};
HalCamClkAdjOps_t gBachpllOps       = {HalCamClkBachpllInit,         0,
                                 HalCamClkSetBachpllRate,      HalCamClkGetBachpllRate,
                                 HalCamClkGetBachpllRoundRate, HalCamClkSetBachpllOnOff,
                                 HalCamClkGetBachpllOnOff};
HalCamClkAdjOps_t gIsppllOps        = {HalCamClkIsppllInit,         0,
                                HalCamClkSetIsppllRate,      HalCamClkGetIsppllRate,
                                HalCamClkGetIsppllRoundRate, HalCamClkSetIsppllOnOff,
                                HalCamClkGetIsppllOnOff};
HalCamClkAdjOps_t gAupllOps         = {HalCamClkAupllInit,         0,
                               HalCamClkSetAupllRate,      HalCamClkGetAupllRate,
                               HalCamClkGetAupllRoundRate, HalCamClkSetAupllOnOff,
                               HalCamClkGetAupllOnOff};
HalCamClkAdjOps_t gTodoOps          = {0, 0, 0, 0, 0, 0, 0};

#undef HAL_CAMCLKTBL_LPLL_C
