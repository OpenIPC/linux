/*
 * hal_complex_clk.h- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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

#ifndef _HAL_COMPLEX_CLK_H_
#define _HAL_COMPLEX_CLK_H_

#define CLK_DEBUG 0

#if CLK_DEBUG
#define clk_dbg(fmt, arg...) printk(KERN_INFO fmt, ##arg)
#else
#define clk_dbg(fmt, arg...)
#endif
#define clk_err(fmt, arg...) printk(KERN_ERR fmt, ##arg)

#ifdef CONFIG_PM_SLEEP
typedef int (*pll_init)(struct clk_hw *hw);
struct hal_clk_pll_info
{
    struct list_head list;
    pll_init         init;
    const char *     name;
};
#endif

typedef struct
{
    U32 frequency;
    U32 val;
} hal_clk_fuart_tbl;

typedef struct
{
    unsigned char high;
    unsigned char mid;
    unsigned char low;
    unsigned char outDiv;
    unsigned char postDiv;
    unsigned long freq;
} IPU_FreqTable_t;

/*
 * the less frequency ones should be placed in front of the table
 */
hal_clk_fuart_tbl fuart0_synth_out_tbl[] = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                            {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};
hal_clk_fuart_tbl fuart1_synth_out_tbl[] = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                            {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};
hal_clk_fuart_tbl fuart2_synth_out_tbl[] = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                            {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};

IPU_FreqTable_t stIpuFreqTable[] = {
    /* 800MHz ~ 300MHz */
    {0x45, 0x1e, 0xb8, 0x00, 0x01, 800000000}, {0x27, 0x7f, 0x44, 0x10, 0x01, 700000000},
    {0x2E, 0x14, 0x7b, 0x10, 0x01, 600000000}, {0x37, 0x4b, 0xc6, 0x10, 0x01, 500000088},
    {0x45, 0x1e, 0xb8, 0x10, 0x01, 400000024}, {0x2E, 0x14, 0x7b, 0x00, 0x07, 300000000},
};

#endif
