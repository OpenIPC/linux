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
    {
        .select    = 4,
        .uart_base = BASE_REG_RIU_PA + (0x110A << 9), // uart2
    },
    {
        .select    = 5,
        .uart_base = BASE_REG_RIU_PA + (0x110B << 9), // uart3
    },
    {
        .select    = 6,
        .uart_base = BASE_REG_RIU_PA + (0x110C << 9), // uart4
    },
    {
        .select    = 7,
        .uart_base = BASE_REG_RIU_PA + (0x110D << 9), // uart5
    },
    {
        .select    = 8,
        .uart_base = BASE_REG_RIU_PA + (0x1140 << 9), // uart6
    },
    {
        .select    = 9,
        .uart_base = BASE_REG_RIU_PA + (0x1142 << 9), // uart7
    },
    {
        .select    = 10,
        .uart_base = BASE_REG_RIU_PA + (0x1144 << 9), // uart8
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
    // reg_uart_sel4
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x54 << 2),
        .mask  = 0xF,
        .shift = 0,
    },
    // reg_uart_sel5
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x54 << 2),
        .mask  = 0xF,
        .shift = 4,
    },
    // reg_uart_sel6
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x54 << 2),
        .mask  = 0xF,
        .shift = 8,
    },
    // reg_uart_sel7
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x54 << 2),
        .mask  = 0xF,
        .shift = 12,
    },
    // reg_uart_sel8
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x55 << 2),
        .mask  = 0xF,
        .shift = 4,
    },
    // reg_uart_sel9
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x55 << 2),
        .mask  = 0xF,
        .shift = 8,
    },
    // reg_uart_sel10
    {
        .base  = BASE_REG_RIU_PA + (0x101E << 9) + (0x55 << 2),
        .mask  = 0xF,
        .shift = 12,
    }};

#define HAL_UART_CHIPTOP_DIGMUX_NUM (sizeof(hal_uart_chiptop_digmux) / sizeof(struct reg_set))

// force_rx_disable
#define HAL_UART_REG_FORCE_RX_DISABLE ((0x1F000000) + (0x101E << 9) + (0x59 << 2))

#endif /* __HAL_UART_CFG_H__ */
