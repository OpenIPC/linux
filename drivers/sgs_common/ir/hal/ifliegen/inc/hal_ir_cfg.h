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

#ifndef _HAL_IR_CFG_H_
#define _HAL_IR_CFG_H_

#include <irqs.h>
#include <ir_os.h>
#include <padmux.h>
#include <registers.h>
#ifdef CONFIG_CAMCLK_SUPPORT
#include <camclk.h>
#endif
#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>
#endif

#define HAL_IR_GROUP         1
#define HAL_IR_RC_GROUP      0
#define SYSDESC_DEV_IR_NODEF 0xFFFF

struct hal_ir_reg_res
{
    u64 bank_base;
    u8  reg_offset;
    u8  bit_shift;
    u32 bit_mask;
};

struct hal_ir_reg
{
    u64                   ir_bank_base;
    struct hal_ir_reg_res ir_reg_clkgen;
    struct hal_ir_reg_res ir_reg_padmod;
};

struct hal_ir_config
{
    u8  enable;
    u16 dev_id;
    u32 irq;
    u32 rc_irq;
    u32 pad_mod;
    u32 clk_mod;
};

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAMCLK_SUPPORT) || !defined(CONFIG_GPIO_SUPPORT)
struct hal_ir_reg ir_reg[HAL_IR_GROUP] = {
    {
// IR0

#ifndef CONFIG_SYSDESC_SUPPORT
        .ir_bank_base = (BASE_REG_RIU_PA + (0x3D << 9)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .ir_reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0xE << 9)), .reg_offset = 0x21, .bit_shift = 5, .bit_mask = 0x1E0},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .ir_reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x3F << 9)), .reg_offset = 0x62, .bit_shift = 0, .bit_mask = 0x3},
#endif

    }, // end of ir_reg[0]
};
#endif

struct hal_ir_config ir_cfg[HAL_IR_GROUP] = {
    {
// IR0

#ifdef SYSDESC_DEV_ir0
        .dev_id = SYSDESC_DEV_ir0,
#else
        .dev_id  = SYSDESC_DEV_IR_NODEF,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_mod = CAMCLK_ir,
#else
        .clk_mod = 0,
#endif

#ifdef CONFIG_GPIO_SUPPORT
        .pad_mod = 0xFFFF,
#else
        .pad_mod = 1,
#endif

        .enable = 1,
        .irq    = INT_FIQ_IR,
        .rc_irq = INT_FIQ_IR_RC,
    }, // end of ir_cfg[0]
};

#endif
