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

enum measure_clk_dev
{
    MEASURE_CLK_TEST = 0,
    MEASURE_CLK_MIU,
    MEASURE_CLK_MCU,
    MEASURE_CLK_IMI,
    MEASURE_CLK_RISC,
    MEASURE_CLK_PCIE0,
    MEASURE_CLK_PCIE1,
    MEASURE_CLK_SPI,
    MEASURE_CLK_NUM,
};

int measure_clk_function(enum measure_clk_dev dev, char *buf);

