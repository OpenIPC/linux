/*
 * hal_keypad.c- Sgs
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

#include <ms_platform.h>
#include "hal_keypad.h"
#include "drv_gpio.h"
#include "gpio.h"
#include "drv_puse.h"
#include "drv_padmux.h"
#include "padmux.h"

unsigned long keypad_io_base;

#define REG_KEYPAD_IO_BASE        (keypad_io_base)
#define REG_KEYPAD_PADTOP_IO_BASE (IO_ADDRESS(0x1f000000) + (0x100F00UL << 1))
#define REG_KEYPAD_CLK_IO_BASE    (IO_ADDRESS(0x1f000000) + (0x103800UL << 1))
#define REG_KEYPAD_PINMUX_IO_BASE (IO_ADDRESS(0x1f000000) + (0x103C00UL << 1))

#define REG16(io_base, addr) (*((volatile U16 *)((unsigned long)(io_base) + ((addr) << 2UL))))
#define REG32(io_base, addr) (*((volatile U32 *)((unsigned long)(io_base) + ((addr) << 2UL))))

#define KEYPAD_READ(addr)       (REG16(REG_KEYPAD_IO_BASE, addr))
#define KEYPAD_WRITE(addr, val) (REG16(REG_KEYPAD_IO_BASE, addr) = (val))

#define KEYPAD_READ_32(addr)       (REG32(REG_KEYPAD_IO_BASE, addr))
#define KEYPAD_WRITE_32(addr, val) (REG32(REG_KEYPAD_IO_BASE, addr) = (val))

#define KEYPAD_PADTOP_WRITE(addr, val) (REG32(REG_KEYPAD_PADTOP_IO_BASE, addr) = (val))
#define KEYPAD_PADTOP_READ(addr)       (REG32(REG_KEYPAD_PADTOP_IO_BASE, addr))

#define KEYPAD_CLK_WRITE(addr, val) (REG32(REG_KEYPAD_CLK_IO_BASE, addr) = (val))

#define KEYPAD_PINMUX_MASK 0x1FF0
#define KEYPAD_PINMUX_WRITE(addr, val) \
    (REG16(REG_KEYPAD_PINMUX_IO_BASE, addr) = (REG16(REG_KEYPAD_PINMUX_IO_BASE, addr) & ~KEYPAD_PINMUX_MASK) | val)

U32 gu32_KeypadPuse[7][14] = {
    {MDRV_PUSE_KEYPAD77_MODE1_R6, MDRV_PUSE_KEYPAD77_MODE1_R5, MDRV_PUSE_KEYPAD77_MODE1_R4, MDRV_PUSE_KEYPAD77_MODE1_R3,
     MDRV_PUSE_KEYPAD77_MODE1_R2, MDRV_PUSE_KEYPAD77_MODE1_R1, MDRV_PUSE_KEYPAD77_MODE1_R0, MDRV_PUSE_KEYPAD77_MODE1_S0,
     MDRV_PUSE_KEYPAD77_MODE1_S1, MDRV_PUSE_KEYPAD77_MODE1_S2, MDRV_PUSE_KEYPAD77_MODE1_S3, MDRV_PUSE_KEYPAD77_MODE1_S4,
     MDRV_PUSE_KEYPAD77_MODE1_S5, MDRV_PUSE_KEYPAD77_MODE1_S6},
    {MDRV_PUSE_KEYPAD77_MODE2_R6, MDRV_PUSE_KEYPAD77_MODE2_R5, MDRV_PUSE_KEYPAD77_MODE2_R4, MDRV_PUSE_KEYPAD77_MODE2_R3,
     MDRV_PUSE_KEYPAD77_MODE2_R2, MDRV_PUSE_KEYPAD77_MODE2_R1, MDRV_PUSE_KEYPAD77_MODE2_R0, MDRV_PUSE_KEYPAD77_MODE2_S0,
     MDRV_PUSE_KEYPAD77_MODE2_S1, MDRV_PUSE_KEYPAD77_MODE2_S2, MDRV_PUSE_KEYPAD77_MODE2_S3, MDRV_PUSE_KEYPAD77_MODE2_S4,
     MDRV_PUSE_KEYPAD77_MODE2_S5, MDRV_PUSE_KEYPAD77_MODE2_S6},
    {MDRV_PUSE_KEYPAD66_MODE1_R5, MDRV_PUSE_KEYPAD66_MODE1_R4, MDRV_PUSE_KEYPAD66_MODE1_R3, MDRV_PUSE_KEYPAD66_MODE1_R2,
     MDRV_PUSE_KEYPAD66_MODE1_R1, MDRV_PUSE_KEYPAD66_MODE1_R0, MDRV_PUSE_KEYPAD66_MODE1_S0, MDRV_PUSE_KEYPAD66_MODE1_S1,
     MDRV_PUSE_KEYPAD66_MODE1_S2, MDRV_PUSE_KEYPAD66_MODE1_S3, MDRV_PUSE_KEYPAD66_MODE1_S4,
     MDRV_PUSE_KEYPAD66_MODE1_S5},
    {MDRV_PUSE_KEYPAD55_MODE1_R4, MDRV_PUSE_KEYPAD55_MODE1_R3, MDRV_PUSE_KEYPAD55_MODE1_R2, MDRV_PUSE_KEYPAD55_MODE1_R1,
     MDRV_PUSE_KEYPAD55_MODE1_R0, MDRV_PUSE_KEYPAD55_MODE1_S0, MDRV_PUSE_KEYPAD55_MODE1_S1, MDRV_PUSE_KEYPAD55_MODE1_S2,
     MDRV_PUSE_KEYPAD55_MODE1_S3, MDRV_PUSE_KEYPAD55_MODE1_S4},
    {MDRV_PUSE_KEYPAD55_MODE2_R4, MDRV_PUSE_KEYPAD55_MODE2_R3, MDRV_PUSE_KEYPAD55_MODE2_R2, MDRV_PUSE_KEYPAD55_MODE2_R1,
     MDRV_PUSE_KEYPAD55_MODE2_R0, MDRV_PUSE_KEYPAD55_MODE2_S0, MDRV_PUSE_KEYPAD55_MODE2_S1, MDRV_PUSE_KEYPAD55_MODE2_S2,
     MDRV_PUSE_KEYPAD55_MODE2_S3, MDRV_PUSE_KEYPAD55_MODE2_S4},
    {MDRV_PUSE_KEYPAD44_MODE1_R3, MDRV_PUSE_KEYPAD44_MODE1_R2, MDRV_PUSE_KEYPAD44_MODE1_R1, MDRV_PUSE_KEYPAD44_MODE1_R0,
     MDRV_PUSE_KEYPAD44_MODE1_S0, MDRV_PUSE_KEYPAD44_MODE1_S1, MDRV_PUSE_KEYPAD44_MODE1_S2,
     MDRV_PUSE_KEYPAD44_MODE1_S3},
    {MDRV_PUSE_KEYPAD33_MODE1_R2, MDRV_PUSE_KEYPAD33_MODE1_R1, MDRV_PUSE_KEYPAD33_MODE1_R0, MDRV_PUSE_KEYPAD33_MODE1_S0,
     MDRV_PUSE_KEYPAD33_MODE1_S1, MDRV_PUSE_KEYPAD33_MODE1_S2}};

U32 hal_KeyPad_Gpio_Init(KEYPAD_STANDARD standard)
{
    switch (standard)
    {
        case E_KP_STANDARD_MODE_7x7:
            // read
            drv_gpio_pull_up(PAD_GPIOE_05);
            drv_gpio_pull_up(PAD_GPIOE_06);
            drv_gpio_pull_up(PAD_GPIOE_07);
            drv_gpio_pull_up(PAD_GPIOE_09);
            drv_gpio_pull_up(PAD_GPIOE_10);
            drv_gpio_pull_up(PAD_GPIOE_11);
            drv_gpio_pull_up(PAD_GPIOE_12);
            // scan
            drv_gpio_pull_up(PAD_GPIOE_13);
            drv_gpio_pull_up(PAD_GPIOE_14);
            drv_gpio_pull_up(PAD_GPIOE_15);
            drv_gpio_pull_up(PAD_GPIOE_16);
            drv_gpio_pull_up(PAD_GPIOE_17);
            drv_gpio_pull_up(PAD_GPIOE_18);
            drv_gpio_pull_up(PAD_GPIOE_19);
            break;
        case E_KP_STANDARD_MODE_7x7_2:
            // read
            drv_gpio_pull_up(PAD_GPIOA_12);
            drv_gpio_pull_up(PAD_GPIOA_13);
            drv_gpio_pull_up(PAD_GPIOA_14);
            drv_gpio_pull_up(PAD_GPIOA_15);
            drv_gpio_pull_up(PAD_GPIOA_16);
            drv_gpio_pull_up(PAD_GPIOA_17);
            drv_gpio_pull_up(PAD_GPIOA_18);
            // scan
            drv_gpio_pull_up(PAD_GPIOA_19);
            drv_gpio_pull_up(PAD_GPIOB_00);
            drv_gpio_pull_up(PAD_GPIOB_01);
            drv_gpio_pull_up(PAD_GPIOB_02);
            drv_gpio_pull_up(PAD_GPIOB_03);
            drv_gpio_pull_up(PAD_GPIOB_04);
            drv_gpio_pull_up(PAD_GPIOB_05);
            break;
        case E_KP_STANDARD_MODE_6x6:
            // read
            drv_gpio_pull_up(PAD_GPIOE_06);
            drv_gpio_pull_up(PAD_GPIOE_07);
            drv_gpio_pull_up(PAD_GPIOE_09);
            drv_gpio_pull_up(PAD_GPIOE_10);
            drv_gpio_pull_up(PAD_GPIOE_11);
            drv_gpio_pull_up(PAD_GPIOE_12);
            // scan
            drv_gpio_pull_up(PAD_GPIOE_13);
            drv_gpio_pull_up(PAD_GPIOE_14);
            drv_gpio_pull_up(PAD_GPIOE_15);
            drv_gpio_pull_up(PAD_GPIOE_16);
            drv_gpio_pull_up(PAD_GPIOE_17);
            drv_gpio_pull_up(PAD_GPIOE_18);
            break;
        case E_KP_STANDARD_MODE_5x5:
            // read
            drv_gpio_pull_up(PAD_GPIOE_07);
            drv_gpio_pull_up(PAD_GPIOE_09);
            drv_gpio_pull_up(PAD_GPIOE_10);
            drv_gpio_pull_up(PAD_GPIOE_11);
            drv_gpio_pull_up(PAD_GPIOE_12);
            // scan
            drv_gpio_pull_up(PAD_GPIOE_13);
            drv_gpio_pull_up(PAD_GPIOE_14);
            drv_gpio_pull_up(PAD_GPIOE_15);
            drv_gpio_pull_up(PAD_GPIOE_16);
            drv_gpio_pull_up(PAD_GPIOE_17);
            break;
        case E_KP_STANDARD_MODE_5x5_2:
            // read
            drv_gpio_pull_up(PAD_GPIOE_09);
            drv_gpio_pull_up(PAD_GPIOE_10);
            drv_gpio_pull_up(PAD_GPIOE_11);
            drv_gpio_pull_up(PAD_GPIOE_12);
            drv_gpio_pull_up(PAD_GPIOE_13);
            // scan
            drv_gpio_pull_up(PAD_GPIOE_14);
            drv_gpio_pull_up(PAD_GPIOE_15);
            drv_gpio_pull_up(PAD_GPIOE_16);
            drv_gpio_pull_up(PAD_GPIOE_17);
            drv_gpio_pull_up(PAD_GPIOE_18);
            break;
        case E_KP_STANDARD_MODE_4x4:
            // read
            drv_gpio_pull_up(PAD_GPIOA_18);
            drv_gpio_pull_up(PAD_GPIOA_19);
            drv_gpio_pull_up(PAD_GPIOB_00);
            drv_gpio_pull_up(PAD_GPIOB_01);
            // scan
            drv_gpio_pull_up(PAD_GPIOB_02);
            drv_gpio_pull_up(PAD_GPIOB_03);
            drv_gpio_pull_up(PAD_GPIOB_04);
            drv_gpio_pull_up(PAD_GPIOB_05);
            break;
        case E_KP_STANDARD_MODE_3x3:
            // read
            drv_gpio_pull_up(PAD_GPIOA_12);
            drv_gpio_pull_up(PAD_GPIOA_13);
            drv_gpio_pull_up(PAD_GPIOA_14);
            // scan
            drv_gpio_pull_up(PAD_GPIOA_15);
            drv_gpio_pull_up(PAD_GPIOA_16);
            drv_gpio_pull_up(PAD_GPIOA_17);
            break;
        default:
            return 1;
    }
    return 0;
}

U32 hal_KeyPad_SetColNum(U32 num)
{
    U32 tmp;
    if (num > KEYPAD_MAXCOLNUM)
        return KEYPAD_FAILED;
    else
    {
        tmp = KEYPAD_READ(KEYPAD_KEY_NUM);
        tmp &= ~(KEYPAD_COL);
        tmp |= num;
        KEYPAD_WRITE(KEYPAD_KEY_NUM, tmp);
    }
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetRowNum(U32 num)
{
    U32 tmp;
    if (num > KEYPAD_MAXROWNUM)
        return KEYPAD_FAILED;
    else
    {
        tmp = KEYPAD_READ(KEYPAD_KEY_NUM);
        tmp &= ~(KEYPAD_ROW);
        tmp |= (num << 4);

        KEYPAD_WRITE(KEYPAD_KEY_NUM, tmp);
    }
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetGlhrNum(U32 num)
{
    KEYPAD_WRITE(KEYPAD_GLHRM_NUM, num);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetGlhrEN(U32 num, U32 enable)
{
    U32 Remainder, value, tmp;

    if (num >= KEPYAD_MAXKEYNUM)
        return KEYPAD_FAILED;

    Remainder = num % REGBITNUM;
    value     = num / REGBITNUM;

    if (enable)
    {
        tmp = KEYPAD_READ(KEYPAD_GLHRM_ENABLE0 + value);
        tmp |= BIT(Remainder);
        KEYPAD_WRITE(KEYPAD_GLHRM_ENABLE0 + value, tmp);
    }
    else
    {
        tmp = KEYPAD_READ(KEYPAD_GLHRM_ENABLE0 + value);
        tmp &= ~(BIT(Remainder));
        KEYPAD_WRITE(KEYPAD_GLHRM_ENABLE0 + value, tmp);
    }
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetForce(U32 num, U32 enable)
{
    U32 Remainder, value, tmp;

    if (num >= KEPYAD_MAXKEYNUM_TWOSTATUS)
        return KEYPAD_FAILED;

    Remainder = num % REGBITNUM;
    value     = num / REGBITNUM;

    if (enable)
    {
        tmp = KEYPAD_READ(KEYPAD_FORCE_ENABLE0 + value);
        tmp |= BIT(Remainder);

        KEYPAD_WRITE(KEYPAD_FORCE_ENABLE0 + value, tmp);
    }
    else
    {
        tmp = KEYPAD_READ(KEYPAD_FORCE_ENABLE0 + value);
        tmp &= ~(BIT(Remainder));

        KEYPAD_WRITE(KEYPAD_FORCE_ENABLE0 + value, tmp);
    }
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetMask(U32 num, U32 enable)
{
    U32 Remainder, value, tmp;

    if (num >= KEPYAD_MAXKEYNUM_TWOSTATUS)
        return KEYPAD_FAILED;

    Remainder = num % REGBITNUM;
    value     = num / REGBITNUM;

    if (enable)
    {
        tmp = KEYPAD_READ(KEYPAD_MASK0 + value);
        tmp |= BIT(Remainder);

        KEYPAD_WRITE(KEYPAD_MASK0 + value, tmp);
    }
    else
    {
        tmp = KEYPAD_READ(KEYPAD_MASK0 + value);
        tmp &= ~(BIT(Remainder));

        KEYPAD_WRITE(KEYPAD_MASK0 + value, tmp);
    }
    return KEYPAD_SUCCESS;
}

U32 hal_keypad_pinmux(u32 value)
{
    // standard                    reg_key_mode
    // E_KP_STANDARD_MODE_7x7      0x1<<5
    // E_KP_STANDARD_MODE_4x4      0x1<<7
    // E_KP_STANDARD_MODE_3x3      0x1<<8
    // E_KP_STANDARD_MODE_6x6      0x1<<10
    // E_KP_STANDARD_MODE_5x5      0x1<<11
    switch (value)
    {
        case E_KP_STANDARD_MODE_7x7:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x1 << 5);
            break;
        case E_KP_STANDARD_MODE_7x7_2:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x2 << 5);
            break;
        case E_KP_STANDARD_MODE_6x6:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x1 << 7);
            break;
        case E_KP_STANDARD_MODE_5x5:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x1 << 8);
            break;
        case E_KP_STANDARD_MODE_5x5_2:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x2 << 8);
            break;
        case E_KP_STANDARD_MODE_4x4:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x1 << 10);
            break;
        case E_KP_STANDARD_MODE_3x3:
            KEYPAD_PINMUX_WRITE(KEYPAD_GPIO_PAMUX, 0x1 << 11);
            break;
        default:
            return 1;
    }
    KEYPAD_CLK_WRITE(KEYPAD_CLK_PAMUX, 0); // 0 clock open
    return 0;
}

U32 hal_KeyPad_ClearIrq(void)
{
    KEYPAD_WRITE(KEYPAD_CLEANIRQ, TRUE);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_GetFinal_Stage(U32 stage, U32 *value)
{
    U32 tmp;
    if (stage >= KEYPAD_MAXROWNUM)
    {
        *value = 0;
        return KEYPAD_FAILED;
    }
    tmp    = KEYPAD_READ(KEYPAD_FINAL_STATUS0 + stage);
    *value = tmp;
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_GetRaw_Stage(U32 stage, U32 *value)
{
    U32 tmp;
    if (stage >= KEYPAD_MAXROWNUM)
    {
        *value = 0;
        return KEYPAD_FAILED;
    }
    tmp    = KEYPAD_READ(KEYPAD_RAW_STATUS0 + stage);
    *value = tmp;

    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetRawSel(KEYPAD_RAW_MODE num)
{
    KEYPAD_WRITE(KEYPAD_RAW_SEL, num);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_EnableScan(bool Enable)
{
    if (Enable)
        KEYPAD_WRITE(KEYPAD_SCAN_EN, TRUE);
    else
        KEYPAD_WRITE(KEYPAD_SCAN_EN, FALSE);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_RST(bool Enable)
{
    if (Enable)
        KEYPAD_WRITE(KEYPAD_SW_RST, FALSE);
    else
        KEYPAD_WRITE(KEYPAD_SW_RST, TRUE);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetScanDfs(U32 ScanClk)
{
    KEYPAD_WRITE(KEYPAD_SCAN_DFS_CFG, ScanClk);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_SetGlhrmDfs(U32 GlhClk)
{
    KEYPAD_WRITE(KEYPAD_GLHRM_DFS_CFG, GlhClk);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_ModeSel(KEYPAD_STATUS_MODE mode)
{
    KEYPAD_WRITE(KEYPAD_MODE_SEL, (U32)mode);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_Mode3_sel(KEYPAD_MODE3_SEL mode)
{
    U32 tmp;
    tmp = KEYPAD_READ(KEYPAD_MODE_SEL);
    tmp |= (mode << 4);

    KEYPAD_WRITE(KEYPAD_MODE_SEL, (U32)tmp);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_Get_Mode3_sel(void)
{
    return (KEYPAD_READ(KEYPAD_MODE_SEL) >> 4) & 0xf;
}
U32 hal_KeyPad_Dummy(bool dummy)
{
    KEYPAD_WRITE(KEYPAD_DUMMY, dummy);
    return KEYPAD_SUCCESS;
}

U32 hal_KeyPad_GetTwoStatusFlag(void)
{
    U32 tmp;
    tmp = KEYPAD_READ(KEYPAD_MODE_STATUS_FLAG) & BIT(0);
    return tmp;
}

U32 hal_KeyPad_KEYPAD_ALIGN_NUM(U32 num)
{
    KEYPAD_WRITE(KEYPAD_ALIGN_NUM, num);
    return KEYPAD_SUCCESS;
}

void hal_KeyPad_SetKeypadIOBase(unsigned long io_base)
{
    keypad_io_base = io_base;
}

U32 hal_KeyPad_Enable_Multiple_Key(bool Enable)
{
    if (Enable)
        KEYPAD_PADTOP_WRITE(KEYPAD_ENABLE_MULTIPLE_KEY, KEYPAD_PADTOP_READ(KEYPAD_ENABLE_MULTIPLE_KEY) | 0x00008000);
    else
        KEYPAD_PADTOP_WRITE(KEYPAD_ENABLE_MULTIPLE_KEY, KEYPAD_PADTOP_READ(KEYPAD_ENABLE_MULTIPLE_KEY) & 0x00007FFF);
    return KEYPAD_SUCCESS;
}

void hal_KeyPad_Clear_Force(void)
{
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE0, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE1, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE2, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE3, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE4, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE5, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE6, 0);
    KEYPAD_WRITE(KEYPAD_FORCE_ENABLE7, 0);
}

U32 hal_KeyPad_Get_Padmux(void)
{
    U32 padmux = 0, pad = 0;
    U16 i = 0;
    // get padmux from dtsi
    if (drv_padmux_active())
    {
        for (i = 0; i < sizeof(gu32_KeypadPuse) / sizeof(gu32_KeypadPuse[0]); i++)
        {
            pad = drv_padmux_getpad(gu32_KeypadPuse[i][0]);
            if (pad != PAD_UNKNOWN)
            {
                padmux = drv_padmux_getmode(gu32_KeypadPuse[i][0]);
                break;
            }
        }
    }
    return padmux;
}

U32 hal_KeyPad_Padmux2Standard(U32 padmux)
{
    switch (padmux)
    {
        case PINMUX_FOR_KEY7X7_MODE_1:
            return E_KP_STANDARD_MODE_7x7;
        case PINMUX_FOR_KEY7X7_MODE_2:
            return E_KP_STANDARD_MODE_7x7_2;
        case PINMUX_FOR_KEY6X6_MODE_1:
            return E_KP_STANDARD_MODE_6x6;
        case PINMUX_FOR_KEY5X5_MODE_1:
            return E_KP_STANDARD_MODE_5x5;
        case PINMUX_FOR_KEY5X5_MODE_2:
            return E_KP_STANDARD_MODE_5x5_2;
        case PINMUX_FOR_KEY4X4_MODE_1:
            return E_KP_STANDARD_MODE_4x4;
        case PINMUX_FOR_KEY3X3_MODE_1:
            return E_KP_STANDARD_MODE_3x3;
        default:
            return 0;
    }
    return 0;
}

U32 hal_KeyPad_Gpio_Suspend(U32 standard)
{
    U16 padmux_index, gpio_num, i = 0;
    switch (standard)
    {
        case E_KP_STANDARD_MODE_7x7:
            padmux_index = 0;
            gpio_num     = STANDARD_KEYPADNUM_7 * 2;
            break;
        case E_KP_STANDARD_MODE_7x7_2:
            padmux_index = 1;
            gpio_num     = STANDARD_KEYPADNUM_7 * 2;
            break;
        case E_KP_STANDARD_MODE_6x6:
            padmux_index = 2;
            gpio_num     = STANDARD_KEYPADNUM_6 * 2;
            break;
        case E_KP_STANDARD_MODE_5x5:
            padmux_index = 3;
            gpio_num     = STANDARD_KEYPADNUM_5 * 2;
            break;
        case E_KP_STANDARD_MODE_5x5_2:
            padmux_index = 4;
            gpio_num     = STANDARD_KEYPADNUM_5 * 2;
            break;
        case E_KP_STANDARD_MODE_4x4:
            padmux_index = 5;
            gpio_num     = STANDARD_KEYPADNUM_4 * 2;
            break;
        case E_KP_STANDARD_MODE_3x3:
            padmux_index = 6;
            gpio_num     = STANDARD_KEYPADNUM_3 * 2;
            break;
        default:
            return 1;
    }
    for (i = 0; i < gpio_num; i++)
    {
        U32 pad = drv_padmux_getpad(gu32_KeypadPuse[padmux_index][i]);
        drv_gpio_pad_val_set(pad, PINMUX_FOR_GPIO_MODE);
        drv_gpio_pad_oen(pad);
        drv_gpio_set_low(pad);
    }
    return 0;
}
