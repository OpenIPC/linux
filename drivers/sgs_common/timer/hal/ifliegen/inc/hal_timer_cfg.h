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

#ifndef __HAL_TIMER_CFG_H__
#define __HAL_TIMER_CFG_H__
#include <registers.h>
#include <irqs.h>

#define TIMER_CFG_DEV_COUNT 3

struct timer_cfg
{
    int           id;
    unsigned long reg_base;
    unsigned int  irq;
    int           clk_id;
    unsigned int  clk_rate;
};

struct timer_cfg timer_configs[TIMER_CFG_DEV_COUNT] = {
    [0] =
        {
            .reg_base = TIMER0_BASE_REG,
            .irq      = INT_IRQ_TIMER0,
            .clk_id   = -1,
            .clk_rate = 200000000,
        },
    [1] =
        {
            .reg_base = TIMER1_BASE_REG,
            .irq      = INT_IRQ_TIMER1,
            .clk_id   = -1,
            .clk_rate = 200000000,
        },
    [2] =
        {
            .reg_base = TIMER2_BASE_REG,
            .irq      = INT_IRQ_TIMER2,
            .clk_id   = -1,
            .clk_rate = 200000000,
        },
};

#endif
