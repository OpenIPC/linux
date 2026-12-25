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

#ifndef _HAL_IIC_CFG_H_
#define _HAL_IIC_CFG_H_

#ifdef CONFIG_GPIO_SUPPORT
#include <padmux.h>
#endif
#ifdef CONFIG_CAM_CLK
#include <camclk.h>
#endif
#include <iic_os.h>

#define HAL_I2C_SRCLK_72M (0x0)
#define HAL_I2C_SRCLK_54M (0x4)
#define HAL_I2C_SRCLK_12M (0x8)

#define SYSDESC_DEV_NO_DEFINE (0xFFFF)
#define HAL_I2C_DEFAULT_SPEED (200000)

#define I2C_READ_WORD(_reg)        (*(volatile u16 *)(u32)(_reg))
#define I2C_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u32)(_reg)) = (u16)(_val))
#define I2C_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = ((*(volatile u16 *)(u32)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))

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

struct i2c_reg_t
{
#ifndef CONFIG_SYSDESC_SUPPORT
    u64 i2c_bank_base;
#endif

#ifndef CONFIG_CAM_CLK
    u32              clk_num;
    struct reg_t     reg_clkgen;
    struct clk_info *src_clk;
#endif

    struct reg_t reg_padmod;
};

struct hal_i2c_config
{
#ifdef CONFIG_SYSDESC_SUPPORT
    u16 dev_id;
#else
    u8  enable;
    u32 irq;
    u32 speed;
    u32 t_hd_sto;
    u32 t_su_sta;
    u32 t_hd_sta;
    u32 t_su_sto;
    u32 t_su_dat;
    u32 t_hd_dat;
    u32 t_rck_dly;
    u8  output_mode;
    u8  dma_en;
    u32 padmod;
#ifdef CONFIG_CAM_CLK
    u16 camclk_id;
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
    struct i2c_reg_t *pst_reg;
#endif
}; // end of struct i2c_config

#ifndef CONFIG_CAM_CLK
static struct clk_info i2c_src_clk[] = {{72000000, (0 << 2)}, {54000000, (1 << 2)}, {12000000, (2 << 2)}};
#define HAL_I2C_SRC_CLK_SIZE  (sizeof(i2c_src_clk) / sizeof(struct clk_info))
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
// I2C0
struct i2c_reg_t i2c0_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .i2c_bank_base = (BASE_REG_RIU_PA + (0x1114 << 9)),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0x1038 << 9)),
                   .reg_offset = 0x37,
                   .bit_shift  = 0,
                   .bit_mask   = (BIT3 | BIT2 | BIT1 | BIT0)},
    .clk_num    = HAL_I2C_SRC_CLK_SIZE,
    .src_clk    = i2c_src_clk,
#endif

#if !defined(CONFIG_PADMUX_SUPPORT) && !defined(CONFIG_GPIO_SUPPORT)
    .reg_padmod = {.bank_base  = (BASE_REG_RIU_PA + (0x103C << 9)),
                   .reg_offset = 0x6F,
                   .bit_shift  = 0,
                   .bit_mask   = (BIT1 | BIT0)},
#endif
};

// I2C1
struct i2c_reg_t i2c1_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .i2c_bank_base = (BASE_REG_RIU_PA + (0x1115 << 9)),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0x1038 << 9)),
                   .reg_offset = 0x37,
                   .bit_shift  = 8,
                   .bit_mask   = (BIT11 | BIT10 | BIT9 | BIT8)},
    .clk_num    = HAL_I2C_SRC_CLK_SIZE,
    .src_clk    = i2c_src_clk,
#endif

#if !defined(CONFIG_PADMUX_SUPPORT) && !defined(CONFIG_GPIO_SUPPORT)
    .reg_padmod = {.bank_base  = (BASE_REG_RIU_PA + (0x103C << 9)),
                   .reg_offset = 0x53,
                   .bit_shift  = 0,
                   .bit_mask   = (BIT1 | BIT0)},
#endif
};

// I2C2
struct i2c_reg_t i2c2_reg = {
#ifndef CONFIG_SYSDESC_SUPPORT
    .i2c_bank_base = (BASE_REG_RIU_PA + (0x1116 << 9)),
#endif

#ifndef CONFIG_CAM_CLK
    .reg_clkgen = {.bank_base  = (BASE_REG_RIU_PA + (0x1038 << 9)),
                   .reg_offset = 0x37,
                   .bit_shift  = 12,
                   .bit_mask   = (BIT15 | BIT14 | BIT13 | BIT12)},
    .clk_num    = HAL_I2C_SRC_CLK_SIZE,
    .src_clk    = i2c_src_clk,
#endif

#if !defined(CONFIG_PADMUX_SUPPORT) && !defined(CONFIG_GPIO_SUPPORT)
    .reg_padmod = {.bank_base  = (BASE_REG_RIU_PA + (0x103c << 9)),
                   .reg_offset = 0x70,
                   .bit_shift  = 8,
                   .bit_mask   = (BIT10 | BIT9 | BIT8)},
#endif
};

#endif // end of(!CONFIG_SYSDESC_SUPPORT||!CONFIG_CAM_CLK||!CONFIG_PADMUX_SUPPORT)

#if defined(__UBOOT__)
struct i2c_reg_t *hal_i2c_clkcfg[] = {&i2c0_reg, &i2c1_reg, &i2c2_reg};

#elif defined(__RTK_OS__)

const struct hal_i2c_config hal_i2c_cfg_hdl[] = {

    // I2C0
    {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_i2c0
        .dev_id = SYSDESC_DEV_i2c0,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
        .enable = 1,
        .speed = HAL_I2C_DEFAULT_SPEED,
        .irq = INT_IRQ_MIIC,
        .t_hd_sto = 0,
        .t_su_sta = 0,
        .t_hd_sta = 0,
        .t_su_sto = 0,
        .t_su_dat = 0,
        .t_hd_dat = 0,
        .t_rck_dly = 0,
        .output_mode = 2,
        .dma_en = 0,
#ifdef CONFIG_GPIO_SUPPORT
        .padmod = PINMUX_FOR_UNKNOWN_MODE,
#else
        .padmod = 0,
#endif
#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_miic0,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .pst_reg = &i2c0_reg,
#endif
    },

    // I2C1
    {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_i2c1
        .dev_id = SYSDESC_DEV_i2c1,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
        .enable = 1,
        .speed = HAL_I2C_DEFAULT_SPEED,
        .irq = INT_IRQ_MIIC,
        .t_hd_sto = 0,
        .t_su_sta = 0,
        .t_hd_sta = 0,
        .t_su_sto = 0,
        .t_su_dat = 0,
        .t_hd_dat = 0,
        .t_rck_dly = 0,
        .output_mode = 2,
        .dma_en = 0,
#ifdef CONFIG_GPIO_SUPPORT
        .padmod = PINMUX_FOR_UNKNOWN_MODE,
#else
        .padmod = 0,
#endif
#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_miic1,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .pst_reg = &i2c1_reg,
#endif
    },

    // I2C2
    {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_i2c2
        .dev_id = SYSDESC_DEV_i2c2,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
        .enable = 0,
        .speed = HAL_I2C_DEFAULT_SPEED,
        .irq = INT_IRQ_MIIC2,
        .t_hd_sto = 0,
        .t_su_sta = 0,
        .t_hd_sta = 0,
        .t_su_sto = 0,
        .t_su_dat = 0,
        .t_hd_dat = 0,
        .t_rck_dly = 0,
        .output_mode = 2,
        .dma_en = 0,
#ifdef CONFIG_GPIO_SUPPORT
        .padmod = PINMUX_FOR_UNKNOWN_MODE,
#else
        .padmod = 0,
#endif
#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_miic2,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .pst_reg = &i2c2_reg,
#endif
    },

    // I2C3
    {
#ifdef CONFIG_SYSDESC_SUPPORT
#ifdef SYSDESC_DEV_i2c3
        .dev_id = SYSDESC_DEV_i2c3,
#else
        .dev_id = SYSDESC_DEV_NO_DEFINE,
#endif
#else
        .enable = 0,
        .speed = HAL_I2C_DEFAULT_SPEED,
        .irq = INT_IRQ_MIIC3,
        .t_hd_sto = 0,
        .t_su_sta = 0,
        .t_hd_sta = 0,
        .t_su_sto = 0,
        .t_su_dat = 0,
        .t_hd_dat = 0,
        .t_rck_dly = 0,
        .output_mode = 2,
        .dma_en = 0,
#ifdef CONFIG_GPIO_SUPPORT
        .padmod = PINMUX_FOR_UNKNOWN_MODE,
#else
        .padmod = 0,
#endif
#ifdef CONFIG_CAM_CLK
        .camclk_id = CAMCLK_miic3,
#endif
#endif

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
        .pst_reg = &i2c3_reg,
#endif
    },

};

#if !defined(CONFIG_SYSDESC_SUPPORT) || !defined(CONFIG_CAM_CLK) || !defined(CONFIG_PADMUX_SUPPORT)
#define I2C_BUSNUM (sizeof(hal_i2c_cfg_hdl) / (sizeof(struct hal_i2c_config)))
#else
#define I2C_BUSNUM (3)
#endif

#endif //end of __RTK_OS__

#endif //end of _HAL_IIC_CFG_H_

