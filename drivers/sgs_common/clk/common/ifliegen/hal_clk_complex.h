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

#ifndef _HAL_COMPLEX_CLK_H_
#define _HAL_COMPLEX_CLK_H_

#ifdef CONFIG_PM_SLEEP
struct hal_clk_pll_info
{
    struct list_head      list;
    const char *          name;
    u8                    enable;
    unsigned long         rate_save;
    const struct clk_ops *pll_ops;
};
#endif

enum hal_clk_comp
{
    HAL_CLK_COMP_INIT,
    HAL_CLK_COMP_EN,
    HAL_CLK_COMP_DIS_EN,
    HAL_CLK_COMP_IS_EN,
    HAL_CLK_COMP_ROUND,
    HAL_CLK_COMP_SET_RATE,
    HAL_CLK_COMP_RECALC_RATE,
};

enum hal_clk_cpu
{
    HAL_CLK_CPUPLL,
    HAL_CLK_CPUPLL_37P125,
};

enum hal_clk_upll
{
    HAL_CLK_UPLL_960,
    HAL_CLK_UPLL_480,
    HAL_CLK_UPLL_384,
    HAL_CLK_UPLL_320,
    HAL_CLK_UPLL_48,
    HAL_CLK_UPLL_20,
};

enum hal_clk_timer
{
    HAL_CLK_TIMER4,
    HAL_CLK_TIMER5,
    HAL_CLK_TIMER6,
    HAL_CLK_TIMER7,
};

enum hal_clk_uart
{
    HAL_CLK_FUART,
    HAL_CLK_FUART0,
    HAL_CLK_FUART1,
    HAL_CLK_FUART2,
    HAL_CLK_FUART3,
    HAL_CLK_FUART4,
    HAL_CLK_FUART5,
    HAL_CLK_FUART6,
    HAL_CLK_FUART7,
    HAL_CLK_FUART8,
};

enum hal_clk_emmc
{
    HAL_CLK_EMMCPLL1,
    HAL_CLK_EMMCPLL2,
};

enum hal_clk_mtcmos
{
    HAL_CLK_LPC2,
    HAL_CLK_USB,
    HAL_CLK_ISP,
};

typedef struct
{
    u32 address;
    u16 value;
} hal_clk_disp_pnl_lpll_tbl_t;

typedef struct
{
    u32 frequency;
    u32 val;
} hal_clk_fuart_tbl;

typedef enum
{
    HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_100TO312D5MHZ,
    HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_50TO100MHZ,
    HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_25TO50MHZ,
    HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_12D5TO25MHZ,
    HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX,
} hal_clk_pnl_lpll_type_e;

typedef struct
{
    u32 frequency;
    u32 synthesizer;
    u8  input_div_first;
    u8  loop_div_first;
    u8  loop_div_second;
    u8  post_div;
} hal_spipll_table;

/*
 * the config is defined to apply control PLL by framework or not
 */

#define HAL_CLK_DISP_PNL_LPLL_REG_NUM (7)
#define HAL_CLK_DISP_PNL_LPLL_REG_MAX (8)

#define HAL_CLK_REG_DISP_LPLL_0_BASE (0x103700UL)
#define HAL_CLK_REG_DISP_LPLL_1_BASE (0x103B00UL)
#define HAL_CLK_REG_DISP_LPLL_1_48_L (HAL_CLK_REG_DISP_LPLL_1_BASE + 0x90)
#define HAL_CLK_REG_DISP_LPLL_1_49_L (HAL_CLK_REG_DISP_LPLL_1_BASE + 0x92)
#define HAL_CLK_REG_DISP_LPLL_0_48_L (HAL_CLK_REG_DISP_LPLL_0_BASE + 0x90)
#define HAL_CLK_REG_DISP_LPLL_0_49_L (HAL_CLK_REG_DISP_LPLL_0_BASE + 0x92)

#define HAL_CLK_DATA_LANE_9MHZ     (9000000)
#define HAL_CLK_DATA_LANE_9_5MHZ   (9500000)
#define HAL_CLK_DATA_LANE_12_5MHZ  (12500000)
#define HAL_CLK_DATA_LANE_25MHZ    (25000000)
#define HAL_CLK_DATA_LANE_50MHZ    (50000000)
#define HAL_CLK_DATA_LANE_100MHZ   (100000000)
#define HAL_CLK_DATA_LANE_187_5MHZ (187500000)
#define HAL_CLK_DATA_LANE_200MHZ   (200000000)
#define HAL_CLK_DATA_LANE_312_5MHZ (312500000)
#define HAL_CLK_DATA_LANE_400MHZ   (400000000)
#define HAL_CLK_DATA_LANE_800MHZ   (800000000)
#define HAL_CLK_DATA_LANE_1500MHZ  (1500000000)

#define IS_DATA_LANE_LESS_9M(bps)            (bps < HAL_CLK_DATA_LANE_9MHZ)
#define IS_DATA_LANE_BPS_9M_TO_9_5M(bps)     ((bps >= HAL_CLK_DATA_LANE_9MHZ) && (bps < HAL_CLK_DATA_LANE_9_5MHZ))
#define IS_DATA_LANE_BPS_12_5M_TO_25M(bps)   ((bps > HAL_CLK_DATA_LANE_12_5MHZ) && (bps <= HAL_CLK_DATA_LANE_25MHZ))
#define IS_DATA_LANE_BPS_25M_TO_50M(bps)     ((bps > HAL_CLK_DATA_LANE_25MHZ) && (bps <= HAL_CLK_DATA_LANE_50MHZ))
#define IS_DATA_LANE_BPS_50M_TO_100M(bps)    ((bps > HAL_CLK_DATA_LANE_50MHZ) && (bps <= HAL_CLK_DATA_LANE_100MHZ))
#define IS_DATA_LANE_BPS_100M_TO_312_5M(bps) ((bps > HAL_CLK_DATA_LANE_100MHZ) && (bps <= HAL_CLK_DATA_LANE_312_5MHZ))

#define HAL_CLK_COMP_NA 0x0000

unsigned long hal_clk_cpu_cfg(enum hal_clk_cpu type, enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_venpll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_riscvpll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_gmacpll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_ipupll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_bachpll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_isppll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_sdpll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_emmcpll_cfg(enum hal_clk_emmc type, enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_disppll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_rtcpll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_aupll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_mtcmos_cfg(enum hal_clk_mtcmos type, enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_spipll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_upll_cfg(enum hal_clk_upll type, enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_timer_cfg(enum hal_clk_timer type, enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_uart_cfg(enum hal_clk_uart type, enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_miupll_cfg(enum hal_clk_comp args, unsigned long rate);
unsigned long hal_clk_qspipll_cfg(enum hal_clk_comp args, unsigned long rate);

int hal_complex_clk_suspend(void);
int hal_complex_clk_resume(void);

#endif
