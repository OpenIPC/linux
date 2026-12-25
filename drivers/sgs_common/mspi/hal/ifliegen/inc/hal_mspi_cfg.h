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
#include <camclk_id.h>
#include <gpio.h>

#define HAL_MSPI_TIMEOUT_MS 30000

#define SYSDESC_DEV_NO_DEFINE 0xFFFF

struct clk_info
{
    u32 rate;
    u16 value;
};

struct reg_t
{
    u64 bank_base;
    u8  reg_offset;
    u8  bit_shift;
    u32 bit_mask;
};

struct mspi_reg_t
{
#ifndef CONFIG_SYSDESC_SUPPORT
    u64 bank_base;
#endif

#ifndef CONFIG_CAM_CLK
    struct reg_t reg_clkgen;
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    u8           padmux_num;
    struct reg_t reg_padmod[];
#endif
};

struct mspi_cfg_t
{
#ifndef CONFIG_PADMUX_SUPPORT
    u16 padmod;
#endif
#ifdef CONFIG_SYSDESC_SUPPORT
    u16 dev_id;
#else
    u8   enable;
    u8   cs_num;
    int  irq_num;
    u32  usedma;
    u32  clk_out_mode;
    bool pin_4to3;
#ifdef CONFIG_GPIO_SUPPORT
    u16  pad_mosi;
    u16  cs_ext_num;
    u32  cs_ext[16];
#endif
#ifdef CONFIG_CAM_CLK
    u16  camclk_id;
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
    struct mspi_reg_t *regs;
#endif
};

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)

// mspi0 bank&padmux&clkgen register message
struct mspi_reg_t mspi0_regs = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = 0x1F222000,
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = 0x1F207000,
                   .reg_offset = 0x33,
                   .bit_shift  = 0,
                   .bit_mask   = (BIT4 | BIT3 | BIT2 | BIT1 | BIT0)},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    .padmux_num = 2,
    .reg_padmod =
        {
            [0] = {.bank_base = 0x1F207800, .reg_offset = 0x68, .bit_shift = 0, .bit_mask = (BIT2 | BIT1 | BIT0)},
            [1] = {.bank_base = 0x1F207800, .reg_offset = 0x70, .bit_shift = 4, .bit_mask = (BIT5 | BIT4)},
        },
#endif

};

// mspi1 bank&padmux&clkgen register message
struct mspi_reg_t mspi1_regs = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = 0x1F222200,
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = 0x1F207000,
                   .reg_offset = 0x33,
                   .bit_shift  = 8,
                   .bit_mask   = (BIT12 | BIT11 | BIT10 | BIT9 | BIT8)},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    .padmux_num = 2,
    .reg_padmod = {.bank_base = 0x1F207800, .reg_offset = 0x68, .bit_shift = 3, .bit_mask = (BIT5 | BIT4 | BIT3)},
#endif

};

// mspi2 reg bank&padmux&clkgen register message
struct mspi_reg_t mspi2_regs = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = 0x1F222400,
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = 0x1F207000,
                   .reg_offset = 0x32,
                   .bit_shift  = 8,
                   .bit_mask   = (BIT12 | BIT11 | BIT10 | BIT9 | BIT8)},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    .padmux_num = 2,
    .reg_padmod = {.bank_base = 0x1F207800, .reg_offset = 0x68, .bit_shift = 8, .bit_mask = (BIT10 | BIT9 | BIT8)},
#endif

};

// mspi3 bank&padmux&clkgen register message
struct mspi_reg_t mspi3_regs = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = 0x1F222200,
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = 0x1F207000,
                   .reg_offset = 0x23,
                   .bit_shift  = 0,
                   .bit_mask   = (BIT4 | BIT3 | BIT2 | BIT1 | BIT0)},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    .padmux_num = 2,
    .reg_padmod = {.bank_base = 0x1F207800, .reg_offset = 0x47, .bit_shift = 0, .bit_mask = (BIT2 | BIT1 | BIT0)},
#endif

};

// pm_mspi0 bank&padmux&clkgen register message
struct mspi_reg_t pm_mspi0_regs = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = 0x1F000600,
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen =
        {
            .bank_base  = 0x1F001C00,
            .reg_offset = 0x44,
            .bit_shift  = 0,
            .bit_mask   = (BIT4 | BIT3 | BIT2 | BIT1 | BIT0),
        },
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    .padmux_num = 0,
    .reg_padmod =
        {
            [0] =
                {
                    .bank_base  = 0x1F007E00,
                    .reg_offset = 0x58,
                    .bit_shift  = 10,
                    .bit_mask   = (BIT11 | BIT10),
                },
            [1] =
                {
                    .bank_base  = 0x1F007E00,
                    .reg_offset = 0x58,
                    .bit_shift  = 8,
                    .bit_mask   = (BIT9 | BIT8),
                },
        },
#endif

};
// pm_mspi1 bank&padmux&clkgen register message
struct mspi_reg_t pm_mspi1_regs = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .bank_base = 0x1F000800,
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen =
        {
            .bank_base  = 0x1F001C00,
            .reg_offset = 0x44,
            .bit_shift  = 8,
            .bit_mask   = (BIT12 | BIT11 | BIT10 | BIT9 | BIT8),
        },
#endif

#ifndef CONFIG_PADMUX_SUPPORT
    .padmux_num = 0,
    .reg_padmod =
        {
            [0] =
                {
                    .bank_base  = 0x1F007E00,
                    .reg_offset = 0x58,
                    .bit_shift  = 6,
                    .bit_mask   = (BIT7 | BIT6),
                },
            [1] =
                {
                    .bank_base  = 0x1F007E00,
                    .reg_offset = 0x58,
                    .bit_shift  = 4,
                    .bit_mask   = (BIT5 | BIT4),
                },
        },
#endif

};

#endif

struct mspi_cfg_t mspi_cfg[] = {
    // mspi0 control config
    [0] =
        {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_mspi0
            .dev_id = SYSDESC_DEV_mspi0,
#else
            .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
            .enable = 1,
            .cs_num = 2,
            .irq_num = INT_IRQ_MSPI_0,
            .usedma = 1,
            .clk_out_mode = 0,
            .pin_4to3 = 0,
#ifdef CONFIG_GPIO_SUPPORT
            .cs_ext_num = 0,
            .cs_ext = {PAD_UNKNOWN, PAD_UNKNOWN},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
            .padmod = PINMUX_FOR_SPI0_MODE_2,
#else
            .padmod = 2,
#endif
#endif

#ifdef CONFIG_CAM_CLK
            .camclk_id = CAMCLK_mspi0,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
            .regs = &mspi0_regs,
#endif
        },

    // mspi1 control config
    [1] =
        {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_mspi1
            .dev_id = SYSDESC_DEV_mspi1,
#else
            .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
            .enable = 1,
            .cs_num = 2,
            .irq_num = INT_IRQ_MSPI_1,
            .usedma = 1,
            .clk_out_mode = 0,
            .pin_4to3 = 0,
#ifdef CONFIG_GPIO_SUPPORT
            .cs_ext_num = 0,
            .cs_ext = {PAD_UNKNOWN, PAD_UNKNOWN},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
            .padmod = PINMUX_FOR_SPI1_MODE_1,
#else
            .padmod = 1,
#endif
#endif

#ifdef CONFIG_CAM_CLK
            .camclk_id = CAMCLK_mspi1,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
            .regs = &mspi1_regs,
#endif
        },

    // mspi2 control config
    [2] =
        {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_mspi2
            .dev_id = SYSDESC_DEV_mspi2,
#else
            .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
            .enable = 1,
            .cs_num = 2,
            .irq_num = INT_IRQ_MSPI_2,
            .usedma = 1,
            .clk_out_mode = 0,
            .pin_4to3 = 0,
#ifdef CONFIG_GPIO_SUPPORT
            .cs_ext_num = 0,
            .cs_ext = {PAD_UNKNOWN, PAD_UNKNOWN},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
            .padmod = PINMUX_FOR_SPI2_MODE_1,
#else
            .padmod = 1,
#endif
#endif

#ifdef CONFIG_CAM_CLK
            .camclk_id = CAMCLK_mspi2,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
            .regs = &mspi2_regs,
#endif
        },

    // mspi3 control config
    [3] =
        {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_mspi2
            .dev_id = SYSDESC_DEV_mspi3,
#else
            .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
            .enable = 1,
            .cs_num = 2,
            .irq_num = INT_IRQ_MSPI_3,
            .usedma = 1,
            .clk_out_mode = 0,
            .pin_4to3 = 0,
#ifdef CONFIG_GPIO_SUPPORT
            .cs_ext_num = 0,
            .cs_ext = {PAD_UNKNOWN, PAD_UNKNOWN},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
            .padmod = PINMUX_FOR_SPI3_MODE_1,
#else
            .padmod = 1,
#endif
#endif

#ifdef CONFIG_CAM_CLK
            .camclk_id = CAMCLK_mspi3,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
            .regs = &mspi3_regs,
#endif
        },

    // pm_mspi0 control config
    [4] =
        {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pm_mspi0
            .dev_id = SYSDESC_DEV_pm_mspi0,
#else
            .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
            .enable = 1,
            .cs_num = 2,
            .irq_num = INT_IRQ_PM_MSPI0,
            .usedma = 0,
            .clk_out_mode = 0,
            .pin_4to3 = 0,
#ifdef CONFIG_GPIO_SUPPORT
            .cs_ext_num = 0,
            .cs_ext = {PAD_UNKNOWN, PAD_UNKNOWN},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
            .padmod = PINMUX_FOR_PM_SPI0_MODE_1,
#else
            .padmod = 1,
#endif
#endif

#ifdef CONFIG_CAM_CLK
            .camclk_id = CAMCLK_pm_mspi0,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
            .regs = &pm_mspi0_regs,
#endif
        },

    // pm_mspi1 control config
    [4] =
        {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_pm_mspi1
            .dev_id = SYSDESC_DEV_pm_mspi1,
#else
            .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
            .enable = 1,
            .cs_num = 2,
            .irq_num = INT_IRQ_PM_MSPI1,
            .usedma = 0,
            .clk_out_mode = 0,
            .pin_4to3 = 0,
#ifdef CONFIG_GPIO_SUPPORT
            .cs_ext_num = 0,
            .cs_ext = {PAD_UNKNOWN, PAD_UNKNOWN},
#endif

#ifndef CONFIG_PADMUX_SUPPORT
#ifdef CONFIG_GPIO_SUPPORT
            .padmod = PINMUX_FOR_MSPI1_MODE_1,
#else
            .padmod = 1,
#endif
#endif

#ifdef CONFIG_CAM_CLK
            .camclk_id = CAMCLK_pm_mspi1,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
            .regs = &pm_mspi1_regs,
#endif
        },

};

#define HAL_MSPI_BUS_MAX (sizeof(mspi_cfg) / sizeof(mspi_cfg[0]))

#ifndef CONFIG_CAM_CLK
static struct clk_info spi_src_clk[] = {
    {108000000, (0 << 2)}, {54000000, (1 << 2)}, {12000000, (2 << 2)}, {144000000, (3 << 2)}};
#define HAL_MSPI_SRC_CLK_SIZE (sizeof(spi_src_clk) / sizeof(spi_src_clk[0]))
#endif
