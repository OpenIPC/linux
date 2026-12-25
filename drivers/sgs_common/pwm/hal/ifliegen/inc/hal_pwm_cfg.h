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

#ifndef _HAL_PWM_CFG_H_
#define _HAL_PWM_CFG_H_

#include <irqs.h>
#include <hal_pwm.h>
#include <registers.h>
#ifdef CONFIG_GPIO_SUPPORT
#include <padmux.h>
#endif
#ifdef CONFIG_CAMCLK_SUPPORT
#include <camclk.h>
#endif
#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>
#endif

#define SYSDESC_DEV_PWM_NODEF 0xFFFF

struct hal_pwm_reg_res
{
    u64 bank_base;
    u8  reg_offset;
    u8  bit_shift;
    u32 bit_mask;
};

struct hal_pwm_reg
{
    u64                    bank[2];
    struct hal_pwm_reg_res reg_clkgen;
    struct hal_pwm_reg_res reg_padmod;
};

struct hal_pwm_config
{
#ifdef CONFIG_SYSDESC_SUPPORT
    u16 dev_id;
#else
    u8  enable;
    u32 irq_num;
    u32 group;
    u32 spwm_gp;
    u8  p_idle_sta;
    u8  n_idle_sta;
#endif

#ifdef CONFIG_CAM_CLK
    u8  clk_level;
    u16 camclk_id;
#else
    u8  clk_mod;
    u32 clk_freq;
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
    u16 pad_mux;
#else
    u16 pad_mod;
#endif
#endif
};

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAMCLK_SUPPORT) || !defined(CONFIG_GPIO_SUPPORT)
struct hal_pwm_reg pwm_reg[HAL_PWM_MAX_CHANNEL] = {
    {
// PWM0

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x1019 << 9) + (0x00 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x65, .bit_shift = 0, .bit_mask = 0x3},
#endif

    },

    {
// PWM1

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x1019 << 9) + (0x10 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x65, .bit_shift = 4, .bit_mask = 0x30},
#endif

    },

    {
// PWM2

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x1019 << 9) + (0x20 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x65, .bit_shift = 8, .bit_mask = 0x300},
#endif

    },

    {
// PWM3

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x1019 << 9) + (0x30 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x65, .bit_shift = 12, .bit_mask = 0x3000},
#endif

    },

    {
// PWM4

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101A << 9) + (0x00 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x66, .bit_shift = 0, .bit_mask = 0x3},
#endif

    },

    {
// PWM5

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101A << 9) + (0x10 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x66, .bit_shift = 4, .bit_mask = 0x30},
#endif

    },

    {
// PWM6

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101A << 9) + (0x20 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x66, .bit_shift = 8, .bit_mask = 0x300},
#endif

    },

    {
// PWM7

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101A << 9) + (0x30 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x66, .bit_shift = 12, .bit_mask = 0x3000},
#endif

    },

    {
// PWM8

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101C << 9) + (0x00 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x67, .bit_shift = 0, .bit_mask = 0x3},
#endif

    },

    {
// PWM9

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101C << 9) + (0x10 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x67, .bit_shift = 4, .bit_mask = 0x30},
#endif

    },

    {
// PWM10

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101C << 9) + (0x20 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x74, .bit_shift = 0, .bit_mask = 0x3},
#endif

    },

    {
// PWM11

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x101C << 9) + (0x30 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x45, .bit_shift = 8, .bit_mask = 0x300},
#endif

    },

    {
// PWM12

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x102B << 9) + (0x00 << 2)),
        .bank[1] = (BASE_REG_RIU_PA + (0x101B << 9) + (0x00 << 2)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x6B, .bit_shift = 6, .bit_mask = 0xC0},
#endif

    },

    {
// PWM13

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x102B << 9) + (0x10 << 2)),
        .bank[1] = (BASE_REG_RIU_PA + (0x101B << 9) + (0x03 << 2)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x69, .bit_shift = 13, .bit_mask = 0xE000},
#endif

    },

    {
// PWM14

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x102B << 9) + (0x20 << 2)),
        .bank[1] = (BASE_REG_RIU_PA + (0x101B << 9) + (0x06 << 2)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x6B, .bit_shift = 8, .bit_mask = 0x700},
#endif

    },

    {
// PWM15

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x102B << 9) + (0x30 << 2)),
        .bank[1] = (BASE_REG_RIU_PA + (0x101B << 9) + (0x09 << 2)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x6B, .bit_shift = 11, .bit_mask = 0x3800},
#endif

    },

    {
// PWM16

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x102B << 9) + (0x40 << 2)),
        .bank[1] = (BASE_REG_RIU_PA + (0x101B << 9) + (0x0C << 2)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x68, .bit_shift = 6, .bit_mask = 0x1C0},
#endif

    },

    {
// PWM17

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x102B << 9) + (0x50 << 2)),
        .bank[1] = (BASE_REG_RIU_PA + (0x101B << 9) + (0x0F << 2)),
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0x1038 << 9)), .reg_offset = 0x38, .bit_shift = 8, .bit_mask = 0x1F00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x103C << 9)), .reg_offset = 0x70, .bit_shift = 12, .bit_mask = 0x3000},
#endif

    },

    {
// PWM18(PM)

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x1A << 9) + (0x00 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0xE << 9)), .reg_offset = 0x1C, .bit_shift = 10, .bit_mask = 0x3C00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x3F << 9)), .reg_offset = 0x51, .bit_shift = 0, .bit_mask = 0x3},
#endif

    },

    {
// PWM19(PM)

#ifndef CONFIG_SYSDESC_SUPPORT
        .bank[0] = (BASE_REG_RIU_PA + (0x1A << 9) + (0x10 << 2)),
        .bank[1] = 0,
#endif

#ifndef CONFIG_CAMCLK_SUPPORT
        .reg_clkgen =
            {.bank_base = (BASE_REG_RIU_PA + (0xE << 9)), .reg_offset = 0x1C, .bit_shift = 10, .bit_mask = 0x3C00},
#endif

#ifndef CONFIG_GPIO_SUPPORT
        .reg_padmod =
            {.bank_base = (BASE_REG_RIU_PA + (0x3F << 9)), .reg_offset = 0x51, .bit_shift = 2, .bit_mask = 0xC},
#endif

    },

};
#endif

struct hal_pwm_config pwm_cfg[HAL_PWM_MAX_CHANNEL] = {
    {
// PWM0
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm0
        .dev_id = SYSDESC_DEV_pwm0,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif
#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP0,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM1
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm1
        .dev_id = SYSDESC_DEV_pwm1,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif
#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP0,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM2
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm2
        .dev_id = SYSDESC_DEV_pwm2,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif
#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP0,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM3
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm3
        .dev_id = SYSDESC_DEV_pwm3,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP0,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM4
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm4
        .dev_id = SYSDESC_DEV_pwm4,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP1,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM5
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm5
        .dev_id = SYSDESC_DEV_pwm5,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP1,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM6
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm6
        .dev_id = SYSDESC_DEV_pwm6,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP1,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM7
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm7
        .dev_id = SYSDESC_DEV_pwm7,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP1,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM8
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm8
        .dev_id = SYSDESC_DEV_pwm8,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP2,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM9
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm9
        .dev_id = SYSDESC_DEV_pwm9,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP2,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM10
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm10
        .dev_id = SYSDESC_DEV_pwm10,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP2,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM11
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm11
        .dev_id = SYSDESC_DEV_pwm11,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP2,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM12
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm12
        .dev_id = SYSDESC_DEV_pwm12,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP3,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM13
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm13
        .dev_id = SYSDESC_DEV_pwm13,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP3,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM14
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm14
        .dev_id = SYSDESC_DEV_pwm14,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP3,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM15
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm15
        .dev_id = SYSDESC_DEV_pwm15,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP3,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM16
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm16
        .dev_id = SYSDESC_DEV_pwm16,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP3,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM17
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm17
        .dev_id = SYSDESC_DEV_pwm17,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif

#else
        .enable = 1,
        .irq_num = INT_IRQ_PWM_GROUP3,
        .group = 0,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM18(PM)
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm18
        .dev_id = SYSDESC_DEV_pwm18,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif
#else
        .enable = 1,
        .irq_num = 0xFFFF,
        .group = 0xFFFF,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pm_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

    {
// PWM19(PM)
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pwm19
        .dev_id = SYSDESC_DEV_pwm19,
#else
        .dev_id = SYSDESC_DEV_PWM_NODEF,
#endif
#else
        .enable = 1,
        .irq_num = 0xFFFF,
        .group = 0xFFFF,
        .spwm_gp = 0xFFFF,
        .p_idle_sta = 0,
        .n_idle_sta = 0,
#endif

#ifdef CONFIG_CAMCLK_SUPPORT
        .clk_level = 0,
        .camclk_id = CAMCLK_pm_pwm,
#else
        .clk_mod = 0,
        .clk_freq = 12000000,
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
        .pad_mux = PINMUX_FOR_UNKNOWN_MODE,
#else
        .pad_mod = 0,
#endif
#endif
    },

};

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
#define HAL_PWM_MATCH_NUM (sizeof(pwm_cfg) / (sizeof(struct hal_pwm_config)))
#else
#define HAL_PWM_MATCH_NUM HAL_PWM_MAX_CHANNEL
#endif

#endif
