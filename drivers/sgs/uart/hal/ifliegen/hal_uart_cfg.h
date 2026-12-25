/*
 * hal_uart_cfg.h- Sgs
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

#ifndef __HAL_UART_CFG_H__
#define __HAL_UART_CFG_H__

struct select_map
{
    unsigned char select;
    unsigned long uart_base;
};

static struct select_map hal_uart_chiptop_select[] = {
    {
        .select    = 1,
        .uart_base = BASE_REG_RIU_PA + (0x1102 << 9), // fuart
    },
    {
        .select    = 2,
        .uart_base = BASE_REG_RIU_PA + (0x1108 << 9), // uart0
    },
    {
        .select    = 3,
        .uart_base = BASE_REG_RIU_PA + (0x1109 << 9), // uart1
    },
};

#define HAL_UART_CHIPTOP_SELECT_MAX (sizeof(hal_uart_chiptop_select) / sizeof(struct select_map))

struct reg_set
{
    unsigned long  base;
    unsigned short mask;
    unsigned short shift;
};

static struct reg_set hal_uart_chiptop_digmux[] = {
    // reg_uart_sel0
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x53 << 2),
        .mask  = 0xF,
        .shift = 0,
    },
    // reg_uart_sel1
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x53 << 2),
        .mask  = 0xF,
        .shift = 4,
    },
    // reg_uart_sel2
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x53 << 2),
        .mask  = 0xF,
        .shift = 8,
    },
    // ret_uart_sel3
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x53 << 2),
        .mask  = 0xF,
        .shift = 12,
    },
};

#define HAL_UART_CHIPTOP_DIGMUX_NUM (sizeof(hal_uart_chiptop_digmux) / sizeof(struct reg_set))

// force_rx_disable
#define HAL_UART_REG_FORCE_RX_DISABLE ((0x1F000000) + (0x101E << 9) + (0x57 << 2))

// rx_glhrm ctrl PIU_NONPM
#define HAL_RX_GLHRM_NUM_MAX 0x07FF

struct rx_glhrm_ctrl
{
    unsigned long  base;
    unsigned short bypass_mask;
    unsigned short en_mask;
};

static struct rx_glhrm_ctrl hal_rx_glhrm_ctrl[] = {
    // uart0
    {
        .base        = BASE_REG_RIU_PA + (0x1007 << 9) + (0x3A << 2),
        .bypass_mask = 0x1,
        .en_mask     = 0x0100,
    },
    // uart1
    {
        .base        = BASE_REG_RIU_PA + (0x1007 << 9) + (0x3C << 2),
        .bypass_mask = 0x1,
        .en_mask     = 0x0100,

    },
    // fuart
    {
        .base        = BASE_REG_RIU_PA + (0x1007 << 9) + (0x35 << 2),
        .bypass_mask = 0x1,
        .en_mask     = 0x0100,
    },
};

struct rx_glhrm_num
{
    unsigned long  base;
    unsigned short mask;
};

static struct rx_glhrm_num hal_rx_glhrm_num[] = {
    // uart0
    {
        .base = BASE_REG_RIU_PA + (0x1007 << 9) + (0x3B << 2),
        .mask = HAL_RX_GLHRM_NUM_MAX,
    },
    // uart1
    {
        .base = BASE_REG_RIU_PA + (0x1007 << 9) + (0x3D << 2),
        .mask = HAL_RX_GLHRM_NUM_MAX,
    },
    // fuart
    {
        .base = BASE_REG_RIU_PA + (0x1007 << 9) + (0x36 << 2),
        .mask = HAL_RX_GLHRM_NUM_MAX,
    },
};

#endif /* __HAL_UART_CFG_H__ */
