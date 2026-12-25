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

#include "hal_sdmmc_base.h"
#if (D_OS == D_OS__LINUX)
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include "drv_sdmmc_lnx.h"
#include "drv_gpio.h"
#elif (D_OS == D_OS__RTK)
#include "drv_sdmmc_rtk.h"
#include "drv_gpio.h"
#endif
#include "gpio.h"
#include "padmux.h"
#include "drv_puse.h"
#include "drv_padmux.h"
#include "hal_sdmmc_timer.h"
#include "hal_sdmmc_platform.h"
#include "hal_sdmmc_platform_pri_config.h"
#include "hal_sdmmc_regs.h"
#include "hal_sdmmc_platform_regs.h"

#if (PADMUX_SET == PADMUX_SET_BY_FUNC)
static U32_T gu32_SDPuse[3][13] = {
    {MDRV_PUSE_SDIO0_PWR, MDRV_PUSE_SDIO0_CDZ, MDRV_PUSE_SDIO0_CLK, MDRV_PUSE_SDIO0_CMD, MDRV_PUSE_SDIO0_D0,
     MDRV_PUSE_SDIO0_D1, MDRV_PUSE_SDIO0_D2, MDRV_PUSE_SDIO0_D3},
    {MDRV_PUSE_SDIO1_PWR, MDRV_PUSE_SDIO1_CDZ, MDRV_PUSE_SDIO1_CLK, MDRV_PUSE_SDIO1_CMD, MDRV_PUSE_SDIO1_D0,
     MDRV_PUSE_SDIO1_D1, MDRV_PUSE_SDIO1_D2, MDRV_PUSE_SDIO1_D3},
    {MDRV_PUSE_EMMC_PWR, MDRV_PUSE_EMMC_RST, MDRV_PUSE_EMMC_CLK, MDRV_PUSE_EMMC_CMD, MDRV_PUSE_EMMC_D0,
     MDRV_PUSE_EMMC_D1, MDRV_PUSE_EMMC_D2, MDRV_PUSE_EMMC_D3, MDRV_PUSE_EMMC_D4, MDRV_PUSE_EMMC_D5, MDRV_PUSE_EMMC_D6,
     MDRV_PUSE_EMMC_D7, MDRV_PUSE_EMMC_RST},
};
extern volatile CardType geCardType[SDMMC_NUM_TOTAL];
#if defined(CONFIG_OF)
extern struct clk *gp_clkSlot[SDMMC_NUM_TOTAL];
#endif

BOOL_T gb_SynPllSSCSwitch[3] = {FALSE, FALSE, FALSE};
U16_T  gu16_SynPllSSCStep    = 0x3B;
U16_T  gu16_SynPllSSCSpan    = 0x4B0;

U8_T Hal_CARD_PadmuxGetting(MMCPadMuxInfo *mmc_PMuxInfo)
{
    U32_T u32_SdPadPin[12];
    U32_T i, j, k;

    if (drv_padmux_active())
    {
        i = mmc_PMuxInfo->u8_ipOrder;

        for (j = 0; j < 12; j++)
        {
            // sd0 pad pin getting
            u32_SdPadPin[j] = drv_padmux_getpad(gu32_SDPuse[i][j]);
            if (u32_SdPadPin[j] == PAD_UNKNOWN)
            {
                if (j == 0 || j == 1)
                    continue;

                pr_err("Fail to get pad(%#x) ip(%#x_%d)  form padmux !\n", gu32_SDPuse[i][j], i, j);
                // may no need to control power by software or no need reset/cdz pin

                break;
            }
        }
        if (j >= 8)
        {
            mmc_PMuxInfo->u32_PinPWR    = u32_SdPadPin[0];
            mmc_PMuxInfo->u32_PinCdzRst = u32_SdPadPin[1];
            mmc_PMuxInfo->u32_PinCLK    = u32_SdPadPin[2];
            mmc_PMuxInfo->u32_PinCMD    = u32_SdPadPin[3];
            for (k = 0; k < 8; k++)
                mmc_PMuxInfo->u32_PinDAT[k] = u32_SdPadPin[4 + k];

            if (j == 12)
                mmc_PMuxInfo->u8_busWidth = 8;
            else
                mmc_PMuxInfo->u8_busWidth = 4;

            mmc_PMuxInfo->u32_Mode = drv_padmux_getmode(gu32_SDPuse[i][2]);

            if (mmc_PMuxInfo->u32_PinPWR != PAD_UNKNOWN)
                mmc_PMuxInfo->u32_PwrMode = drv_padmux_getmode(gu32_SDPuse[i][0]);
            if (mmc_PMuxInfo->u32_PinCdzRst != PAD_UNKNOWN)
                mmc_PMuxInfo->u32_CdzRstMode = drv_padmux_getmode(gu32_SDPuse[i][1]);
            return 0;
        }
        return 1;
    }
    return 1;
}

void Hal_CARD_ConfigSdPad(MMCPadMuxInfo mmc_PMuxInfo)
{
    if (0 != drv_padmux_active())
    {
        drv_gpio_padgroupmode_set(mmc_PMuxInfo.u32_Mode);
    }
}

//***********************************************************************************************************
// PAD Setting for Card Platform
//***********************************************************************************************************
void Hal_CARD_InitPADPin(MMCPadMuxInfo mmc_PMuxInfo)
{
    U8_T i;

    drv_gpio_pull_up(mmc_PMuxInfo.u32_PinCdzRst);

    drv_gpio_pull_up(mmc_PMuxInfo.u32_PinCMD);
    for (i = 0; i < mmc_PMuxInfo.u8_busWidth; i++)
    {
        drv_gpio_pull_up(mmc_PMuxInfo.u32_PinDAT[i]);
    }

    if (geCardType[mmc_PMuxInfo.u8_ipOrder] != CARD_TYPE_EMMC)
        Hal_CARD_PullPADPin(mmc_PMuxInfo, EV_PULLDOWN); // Pull Down
}

void Hal_CARD_PullPADPin(MMCPadMuxInfo mmc_PMuxInfo, PinPullEmType ePinPull)
{
    U8_T i;
    if (geCardType[mmc_PMuxInfo.u8_ipOrder] == CARD_TYPE_EMMC)
        return;

#ifdef FCIE_SD_BOOT_MODE
    if (mmc_PMuxInfo.u32_Mode == PINMUX_FOR_SD_BOOT_MODE_1)
        return;
#endif
    if (ePinPull == EV_PULLDOWN)
    {
        drv_gpio_pad_val_set(mmc_PMuxInfo.u32_PinCLK, PINMUX_FOR_GPIO_MODE);
        drv_gpio_set_low(mmc_PMuxInfo.u32_PinCLK);
        drv_gpio_pad_oen(mmc_PMuxInfo.u32_PinCLK);

        drv_gpio_pad_val_set(mmc_PMuxInfo.u32_PinCMD, PINMUX_FOR_GPIO_MODE);
        drv_gpio_pull_off(mmc_PMuxInfo.u32_PinCMD);
        drv_gpio_set_low(mmc_PMuxInfo.u32_PinCMD);
        drv_gpio_pad_oen(mmc_PMuxInfo.u32_PinCMD);

        for (i = 0; i < mmc_PMuxInfo.u8_busWidth; i++)
        {
            drv_gpio_pad_val_set(mmc_PMuxInfo.u32_PinDAT[i], PINMUX_FOR_GPIO_MODE);
            drv_gpio_pull_off(mmc_PMuxInfo.u32_PinDAT[i]);
            drv_gpio_set_low(mmc_PMuxInfo.u32_PinDAT[i]);
            drv_gpio_pad_oen(mmc_PMuxInfo.u32_PinDAT[i]);
        }
    }
    else if (ePinPull == EV_PULLUP)
    {
        drv_gpio_pad_odn(mmc_PMuxInfo.u32_PinCLK);

        drv_gpio_pull_up(mmc_PMuxInfo.u32_PinCMD);
        drv_gpio_pad_odn(mmc_PMuxInfo.u32_PinCMD);
        for (i = 0; i < mmc_PMuxInfo.u8_busWidth; i++)
        {
            drv_gpio_pull_up(mmc_PMuxInfo.u32_PinDAT[i]);
            drv_gpio_pad_odn(mmc_PMuxInfo.u32_PinDAT[i]);
        }
        drv_gpio_padgroupmode_set(mmc_PMuxInfo.u32_Mode);
    }
}

void Hal_CARD_DrvCtrlPin(MMCPadMuxInfo mmc_PMuxInfo, MMCPinDrv mmc_PinDrv)
{
    U8_T i;

    if (mmc_PinDrv.eDrvClk != DRV_NOSET)
        drv_gpio_drv_set(mmc_PMuxInfo.u32_PinCLK, mmc_PinDrv.eDrvClk);

    if (mmc_PinDrv.eDrvCmd != DRV_NOSET)
        drv_gpio_drv_set(mmc_PMuxInfo.u32_PinCMD, mmc_PinDrv.eDrvCmd);

    if (mmc_PinDrv.eDrvData != DRV_NOSET)
    {
        for (i = 0; i < mmc_PMuxInfo.u8_busWidth; i++)
            drv_gpio_drv_set(mmc_PMuxInfo.u32_PinDAT[i], mmc_PinDrv.eDrvData);
    }
}

void Hal_CARD_ConfigPowerPad(MMCPadMuxInfo mmc_PMuxInfo)
{
    if (mmc_PMuxInfo.u8_ipOrder >= IP_TOTAL)
    {
        pr_err("sdmmc error ! [%s][%d]\n", __FUNCTION__, __LINE__);
        return;
    }

    if ((0 != drv_padmux_active()) && (mmc_PMuxInfo.u32_PinPWR != PAD_UNKNOWN))
    {
        drv_gpio_pad_val_set(mmc_PMuxInfo.u32_PinPWR, mmc_PMuxInfo.u32_PwrMode);
        drv_gpio_pad_oen(mmc_PMuxInfo.u32_PinPWR);
    }

    // Default power off
    Hal_CARD_PowerOff(mmc_PMuxInfo, 0);
}

void Hal_CARD_PowerOff(MMCPadMuxInfo mmc_PMuxInfo, U16_T u16DelayMs)
{
    if (mmc_PMuxInfo.u32_PinPWR != PAD_UNKNOWN)
    {
        if (mmc_PMuxInfo.u32_enPwrHighValid)
            drv_gpio_set_low(mmc_PMuxInfo.u32_PinPWR);
        else
            drv_gpio_set_high(mmc_PMuxInfo.u32_PinPWR);
    }

    Hal_Timer_mSleep(u16DelayMs);
}

void Hal_CARD_PowerOn(MMCPadMuxInfo mmc_PMuxInfo, U16_T u16DelayMs)
{
    if (mmc_PMuxInfo.u32_PinPWR != PAD_UNKNOWN)
    {
        if (mmc_PMuxInfo.u32_enPwrHighValid)
            drv_gpio_set_high(mmc_PMuxInfo.u32_PinPWR);
        else
            drv_gpio_set_low(mmc_PMuxInfo.u32_PinPWR);
    }

    Hal_Timer_mSleep(u16DelayMs);
}

void Hal_CARD_ConfigCdzPad(MMCPadMuxInfo mmc_PMuxInfo)
{
    if (mmc_PMuxInfo.u8_ipOrder >= IP_TOTAL)
    {
        pr_err("sdmmc error ! [%s][%d]\n", __FUNCTION__, __LINE__);
        return;
    }

    if ((0 != drv_padmux_active()) && (mmc_PMuxInfo.u32_PinCdzRst != PAD_UNKNOWN))
    {
        drv_gpio_pad_val_set(mmc_PMuxInfo.u32_PinCdzRst, mmc_PMuxInfo.u32_CdzRstMode);
        drv_gpio_pad_odn(mmc_PMuxInfo.u32_PinCdzRst);
    }
}

BOOL_T Hal_CARD_GetCdzState(MMCPadMuxInfo mmc_PMuxInfo)
{
    U8_T nLv = 1;
    if (mmc_PMuxInfo.u32_PinCdzRst != PAD_UNKNOWN)
    {
        if (drv_gpio_pad_read(mmc_PMuxInfo.u32_PinCdzRst, &nLv) != 0)
        {
            printk("sdmmc error ! [%s][%d]\n", __FUNCTION__, __LINE__);
            return FALSE;
        }
    }

    if (!nLv) // Low Active
        return TRUE;
    else
        return FALSE;
}

U32_T Hal_CARD_CheckCdzMode(MMCPadMuxInfo mmc_PMuxInfo)
{
    if (mmc_PMuxInfo.u32_CdzRstMode == PINMUX_FOR_GPIO_MODE)
        return 0;
    return 1;
}

static void Hal_CARD_SetSpiPLLClock(unsigned long mmcpll, U32_T rate)
{
    unsigned short reg_pdiv, reg_idiv, reg_ldiv_first, reg_ldiv_second;
    unsigned long  vco_clk, clk;
    unsigned long  pdiv, idiv, ldiv, reg_set;

    if (rate > CLK_VCO_MAX / 2)
    {
        pr_err(
            "Request to set spipll clock to %uM, the maximum spipll clock is %uM, finally set spipll clock to %uM!\n",
            rate, CLK_VCO_MAX / 2, CLK_VCO_MAX / 2);
        rate = CLK_VCO_MAX / 2;
    }

    if (rate < CLK_VCO_MIN / 16)
    {
        pr_err(
            "Request to set spipll clock to %uM, the minimum spipll clock is %uM, finally set spipll clock to %uM!\n",
            rate, CLK_VCO_MIN / 16, CLK_VCO_MIN / 16);
        rate = CLK_VCO_MIN / 16;
    }

    reg_idiv        = CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x33)) & 0x03;
    reg_ldiv_first  = CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x34)) & 0x03;
    reg_ldiv_second = CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x35)) & 0xFF;

    for (reg_pdiv = 0; reg_pdiv <= 0x7; reg_pdiv++)
    {
        pdiv = (reg_pdiv == 0 ? 1 : reg_pdiv) * 2 > 10 ? 16 : (reg_pdiv == 0 ? 1 : reg_pdiv) * 2;

        vco_clk = rate * pdiv;
        if (vco_clk < CLK_VCO_MIN || vco_clk > CLK_VCO_MAX)
        {
            continue;
        }

        idiv = 1 << reg_idiv;

        ldiv    = (reg_ldiv_second == 0 ? 1 : reg_ldiv_second) * (1 << reg_ldiv_first);
        reg_set = (524288 * MPLL_CLK * ldiv) / (vco_clk * idiv);

        if (reg_set > 0xFFFFFF)
        {
            continue;
        }

        clk = 524288 * MPLL_CLK / reg_set; // 524288 = 2^19
        if (clk < (CLK_VCO_MIN * idiv / ldiv) || clk > (CLK_VCO_MAX * idiv / ldiv))
        {
            continue;
        }

        CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x00)) = reg_set & 0xFFFF;
        CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x01)) = (reg_set >> 16) & 0xFFFF;
        CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x37)) =
            (CARD_REG(GET_CARD_REG_ADDR(mmcpll, 0x37)) & ~(0x7 << 0)) | (reg_pdiv << 0);
    }
}

void Hal_CARD_SetSSC(IpSelect eIpSel, U32_T u32ClkReg, U32_T u32ClkSet)
{
    // clear
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x0))  = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x1))  = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x5))  = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x6))  = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x33)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x34)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x37)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x38)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x36)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x46)) = 0;

    // set
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x0))  = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x1))  = 0x24;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x5))  = gu16_SynPllSSCStep;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x6))  = gu16_SynPllSSCSpan;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x33)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x34)) = 0x2;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x35)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x37)) = 4;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x38)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x36)) = 0;
    CARD_REG(GET_CARD_REG_ADDR(A_SPI_SYNTHPLL, 0x46)) = 0x2;

    Hal_CARD_SetSpiPLLClock(A_SPI_SYNTHPLL, u32ClkSet / 1000 / 1000);
#if defined(CONFIG_OF)
    clk_set_parent(gp_clkSlot[eIpSel], clk_hw_get_parent_by_index(__clk_get_hw(gp_clkSlot[eIpSel]), 8)->clk);
#else
    CARD_REG_CLRBIT(u32ClkReg, BIT04_T | BIT03_T | BIT02_T);
    CARD_REG_SETBIT(u32ClkReg, BIT05_T);
#endif
}

U32_T Hal_CARD_SetPhase(MMCPadMuxInfo *mmc_PMuxInfo, U32_T u32ClkReg, U32_T u32EightPhaseEn, U32_T u32EightPhaseTx,
                        U32_T u32EightPhaseRx, U32_T u32ClkSet)
{
    U32_T                u32NewClk;
    IpSelect             eIpSel = (IpSelect)mmc_PMuxInfo->u8_ipOrder;
    struct sgs_mmc_priv *priv   = container_of(mmc_PMuxInfo, struct sgs_mmc_priv, mmc_PMuxInfo);

    u32NewClk = u32ClkSet;
    if (eIpSel < IP_TOTAL)
    {
        CARD_REG_CLRBIT(u32ClkReg, BIT13_T | BIT08_T | BIT09_T | BIT10_T | BIT11_T | BIT12_T);

        CARD_REG_CLRBIT(A_CLK_SOURCE_PHASE_REG, u32EightPhaseEn | u32EightPhaseTx | u32EightPhaseRx);

        if (priv->mmc_clkPha.u8_clkPhaEn && u32ClkSet != CLK_6)
        {
            CARD_REG_SETBIT(u32ClkReg,
                            BIT13_T | BIT08_T | priv->mmc_clkPha.eClkPha_TX << 9 | priv->mmc_clkPha.eClkPha_RX << 11);

            if (priv->mmc_clkPha.u8_eightPhaEn)
            {
                CARD_REG_SETBIT(A_CLK_SOURCE_PHASE_REG, u32EightPhaseEn);
                CARD_REG_SETBIT(A_CLK_SOURCE_PHASE_REG, priv->mmc_clkPha.u8_eightPha_TX ? u32EightPhaseTx : 0);
                CARD_REG_SETBIT(A_CLK_SOURCE_PHASE_REG, priv->mmc_clkPha.u8_eightPha_RX ? u32EightPhaseRx : 0);

                u32NewClk = u32ClkSet * 8;
            }
            else
            {
                u32NewClk = u32ClkSet * 4;
            }
        }
    }

    return u32NewClk;
}
#endif
