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

#ifndef _HAL_ADCLP_CFG_H_
#define _HAL_ADCLP_CFG_H_

#include <irqs.h>
#ifdef CONFIG_GPIO_SUPPORT
#include <padmux.h>
#endif
#ifdef CONFIG_CAM_CLK
#include <camclk.h>
#endif
#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>
#endif
#include <registers.h>
#include <hal_adclp.h>

#define SYSDESC_DEV_NO_DEFINE NULL

struct reg_t
{
    u64 bank_base;
    u8  reg_offset;
    u8  bit_shift;
    u32 bit_mask;
};

struct adclp_reg_t
{
#ifndef CONFIG_SYSDESC_SUPPORT
    u64 bank_base;
#endif

#ifndef CONFIG_CAM_CLK
    struct reg_t reg_clkgen;
#endif
}; // end of struct adclp_reg_t

struct hal_adclp_config
{
    u8 chan;

#ifdef CONFIG_SYSDESC_SUPPORT
    char *dev_id;
#else
    u8  enable;
    u8  int_en;
    u32 irq_num;
    u32 ref_vol;
    u16 upper_bound;
    u16 lower_bound;
#endif

#ifdef CONFIG_CAM_CLK
    u16 camclk_id;
#else
    u8  clk_mod;
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
    struct adclp_reg_t *adclp_reg;
#endif
}; // end of struct adclp_config

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
struct adclp_reg_t adclp0_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = BASE_REG_RIU_PA + (0x14 << 9),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0xE << 9)),
                   .reg_offset = 0x22,
                   .bit_shift  = 5,
                   .bit_mask   = (BIT8 | BIT7 | BIT6 | BIT5)},
#endif
};

struct adclp_reg_t adclp1_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = BASE_REG_RIU_PA + (0x14 << 9),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0xE << 9)),
                   .reg_offset = 0x22,
                   .bit_shift  = 5,
                   .bit_mask   = (BIT8 | BIT7 | BIT6 | BIT5)},
#endif
};

struct adclp_reg_t adclp2_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = BASE_REG_RIU_PA + (0x14 << 9),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0xE << 9)),
                   .reg_offset = 0x22,
                   .bit_shift  = 5,
                   .bit_mask   = (BIT8 | BIT7 | BIT6 | BIT5)},
#endif
};

struct adclp_reg_t adclp3_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = BASE_REG_RIU_PA + (0x14 << 9),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0xE << 9)),
                   .reg_offset = 0x22,
                   .bit_shift  = 5,
                   .bit_mask   = (BIT8 | BIT7 | BIT6 | BIT5)},
#endif
};

struct adclp_reg_t adclp4_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = BASE_REG_RIU_PA + (0x14 << 9),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0xE << 9)),
                   .reg_offset = 0x22,
                   .bit_shift  = 5,
                   .bit_mask   = (BIT8 | BIT7 | BIT6 | BIT5)},
#endif
};

#endif

const struct hal_adclp_config hal_adclp_cfg_hdl[] = {

    // adclp0
    {
        .chan = 0,

#ifdef CONFIG_SYSDESC_SUPPORT

#ifdef SYSDESC_DEV_adclp0
        .dev_id = SYSDESC_DEV_adclp0,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif

#else
        .enable = 1,
        .int_en = 1,
        .irq_num = INT_IRQ_KEYPAD,
        .ref_vol = 3300,
        .upper_bound = 0x3FF,
        .lower_bound = 0,
#endif

#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_sar,
#else
        .clk_mod = 0,
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .adclp_reg = &adclp0_reg,
#endif
    },

    // adclp1
    {
        .chan = 1,

#ifdef CONFIG_SYSDESC_SUPPORT

#ifdef SYSDESC_DEV_adclp1
        .dev_id = SYSDESC_DEV_adclp1,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif

#else
        .enable = 1,
        .int_en = 1,
        .irq_num = INT_IRQ_KEYPAD,
        .ref_vol = 3300,
        .upper_bound = 0x3FF,
        .lower_bound = 0,
#endif

#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_sar,
#else
        .clk_mod = 0,
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .adclp_reg = &adclp1_reg,
#endif
    },

    // adclp2
    {
        .chan = 2,

#ifdef CONFIG_SYSDESC_SUPPORT

#ifdef SYSDESC_DEV_adclp2
        .dev_id = SYSDESC_DEV_adclp2,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif

#else
        .enable = 1,
        .int_en = 1,
        .irq_num = INT_IRQ_KEYPAD,
        .ref_vol = 3300,
        .upper_bound = 0x3FF,
        .lower_bound = 0,
#endif

#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_sar,
#else
        .clk_mod = 0,
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .adclp_reg = &adclp2_reg,
#endif
    },

    // adclp3
    {
        .chan = 3,

#ifdef CONFIG_SYSDESC_SUPPORT

#ifdef SYSDESC_DEV_adclp3
        .dev_id = SYSDESC_DEV_adclp3,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif

#else
        .enable = 1,
        .int_en = 1,
        .irq_num = INT_IRQ_KEYPAD,
        .ref_vol = 3300,
        .upper_bound = 0x3FF,
        .lower_bound = 0,
#endif

#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_sar,
#else
        .clk_mod = 0,
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .adclp_reg = &adclp3_reg,
#endif
    },

};

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
#define HAL_ADCLP_CHANNEL (sizeof(hal_adclp_cfg_hdl) / (sizeof(struct hal_adclp_config)))
#else
#define HAL_ADCLP_CHANNEL (4)
#endif

#endif
