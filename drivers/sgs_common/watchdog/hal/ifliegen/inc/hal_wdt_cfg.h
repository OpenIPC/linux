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

#ifndef __HAL_WDT_CFG_H__
#define __HAL_WDT_CFG_H__
#include <registers.h>
#include <irqs.h>

#define WDT_CFG_DEFAULT_MARGIN 10

struct wdt_cfg
{
    unsigned long reg_base;
    unsigned int  irq;
    int           clk_id;
    unsigned int  clk_rate;
};

struct wdt_cfg wdt_config = {
    .reg_base = BASE_REG_WDT_PA,
    .irq      = INT_FIQ_WDT,
    .clk_id   = -1,
    .clk_rate = 12000000,
};

#endif
