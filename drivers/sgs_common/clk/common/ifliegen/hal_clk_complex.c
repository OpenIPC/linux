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

#include <cam_os_wrapper.h>
#include <ms_platform.h>
#include <registers.h>
#include <drv_types.h>
#include "hal_clk_complex.h"

u16 lpll_loop_gain[HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX] = {

    16, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_100TO187D5MHZ NO.0
    16, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_50TO100MHZ    NO.1
    16, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_25TO50MHZ     NO.2
    16, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_12D5TO25MHZ   NO.3
};

u16 lpll_loop_div[HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX] = {
    8,  // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_100TO187D5MHZ NO.0
    16, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_50TO100MHZ    NO.1
    32, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_25TO50MHZ     NO.2
    64, // HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_12D5TO25MHZ   NO.3
};

hal_clk_disp_pnl_lpll_tbl_t lpll_setting_tbl[HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX][HAL_CLK_DISP_PNL_LPLL_REG_MAX] = {
    {
        /*
         * HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_100TO187D5MHZ    NO.0
         *
         * {Address,Value}
         */
        {0x103784, 0x0041},
        {0x103780, 0x0a81},
        {0x103782, 0x0420},
        {0x103786, 0x0000},
        {0x103788, 0x0500},
        {0x103794, 0x0003},
        {0x103796, 0x0020},
        {0x103784, 0x0080}, // div8
    },

    {
        /*
         * HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_50TO100MHZ    NO.1
         *
         * {Address,Value}
         */
        {0x103784, 0x0042},
        {0x103780, 0x0a81},
        {0x103782, 0x0420},
        {0x103786, 0x0001},
        {0x103788, 0x0500},
        {0x103794, 0x0003},
        {0x103796, 0x0020},
        {0x103784, 0x0081}, // div16
    },

    {
        /*
         * HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_25TO50MHZ    NO.2
         *
         * {Address,Value}
         */
        {0x103784, 0x0043},
        {0x103780, 0x0a81},
        {0x103782, 0x0420},
        {0x103786, 0x0002},
        {0x103788, 0x0500},
        {0x103794, 0x0003},
        {0x103796, 0x0020},
        {0x103784, 0x0082}, // div32
    },

    {
        /*
         * HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_12D5TO25MHZ    NO.3
         *
         * {Address,Value}
         */
        {0x103784, 0x0083},
        {0x103780, 0x0a81},
        {0x103782, 0x0420},
        {0x103786, 0x0003},
        {0x103788, 0x0500},
        {0x103794, 0x0003},
        {0x103796, 0x0020},
        {0x103784, 0x0083}, // div64
    },
};

/*
 * the less frequency ones should be placed in front of the table
 */
hal_clk_fuart_tbl fuart_synth_out_tbl[]  = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                           {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};
hal_clk_fuart_tbl fuart0_synth_out_tbl[] = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                            {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};
hal_clk_fuart_tbl fuart1_synth_out_tbl[] = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                            {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};
hal_clk_fuart_tbl fuart2_synth_out_tbl[] = {{164571000, 0x1500}, {172800000, 0x1400}, {181895000, 0x1300},
                                            {192000000, 0x1200}, {203294000, 0x1100}, {216000000, 0x1000}};

hal_spipll_table spipll_synth_tbl[] = {
    /* 160MHz ~ 216MHz */
    {104000000, 0x427627, 0x0, 0x2, 0x0, 0x0}, // spipll_104m
    {160000000, 0x159999, 0x0, 0x0, 0x2, 0x0}, // spipll_160m
    {172000000, 0x1417D0, 0x0, 0x0, 0x2, 0x0}, // spipll_172m
    {208000000, 0x213b13, 0x0, 0x0, 0x4, 0x0}, // spipll_208m
    {216000000, 0x200000, 0x0, 0x0, 0x4, 0x0}, // spipll_216m
};

unsigned long venpll_clk_tbl[] = {
    144000000, // venpll_144m
    288000000, // venpll_288m
    352000000, // venpll_352m
    408000000, // venpll_408m
    456000000, // venpll_456m
    504000000, // venpll_504m
    516000000, // venpll_516m
    528000000, // venpll_528m
    552000000, // venpll_552m
    612000000, // venpll_612m
    636000000, // venpll_636m
    672000000  // venpll_672m
};

int hal_clk_cpupll_init(void)
{
    // force on MPLL 216MHz for CPU DVFS
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_71, BIT9);

    return 0;
}

int hal_clk_cpupll_is_enabled(void)
{
    return ((INREG16(BASE_REG_CPUPLL_PA + REG_ID_11) & (BIT8)) == 0x0000);
}

long hal_clk_cpupll_round_rate(unsigned long rate)
{
    if (rate < 100000000)
    {
        return 100000000;
    }
    if (rate > 1400000000)
    {
        return 1400000000;
    }
    return rate;
}

void hal_clk_cpu_dvfs(U32 target_lpf, U32 target_post_div)
{
    U32 current_post_div = 0;
    U32 temp_post_div    = 0;
    U32 current_lpf      = 0;

    current_post_div = INREGMSK16(BASE_REG_CPUPLL_PA + REG_ID_19, 0x000F) + 1;

    if (target_post_div > current_post_div)
    {
        temp_post_div = current_post_div;
        while (temp_post_div != target_post_div)
        {
            temp_post_div = temp_post_div << 1;
            OUTREGMSK16(BASE_REG_CPUPLL_PA + REG_ID_19, temp_post_div - 1, 0x000F);
        }
    }

    current_lpf = INREG16(BASE_REG_CPUPLL_PA + REG_ID_50) + (INREG16(BASE_REG_CPUPLL_PA + REG_ID_51) << 16);
    if (current_lpf == 0)
    {
        current_lpf = (INREG8(BASE_REG_CPUPLL_PA + REG_ID_61) << 16) + INREG16(BASE_REG_CPUPLL_PA + REG_ID_60);
        /*
         * store freq to LPF low
         */
        OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_50, current_lpf & 0xFFFF);
        OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_51, (current_lpf >> 16) & 0xFFFF);
    }

    /*
     * REG_ID_54: reg_lpf_enable = 0
     * REG_ID_57: reg_lpf_update_cnt = 32
     * REG_ID_52: set target freq to LPF high
     * REG_ID_53: set target freq to LPF high
     * REG_ID_58: switch to LPF control
     * REG_ID_59: from low to high
     * REG_ID_54: reg_lpf_enable = 1
     */
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_54, 0x0000);
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_57, 0x000F);
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_52, target_lpf & 0xFFFF);
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_53, (target_lpf >> 16) & 0xFFFF);
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_58, 0x0001);
    SETREG16(BASE_REG_CPUPLL_PA + REG_ID_59, BIT12);
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_54, 0x0001);

    /*
     * polling
     */
    while (!(INREG16(BASE_REG_CPUPLL_PA + REG_ID_5D) & BIT0))
        ;
    /*
     * store freq to LPF low
     */
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_50, target_lpf & 0xFFFF);
    OUTREG16(BASE_REG_CPUPLL_PA + REG_ID_51, (target_lpf >> 16) & 0xFFFF);

    if (target_post_div < current_post_div)
    {
        temp_post_div = current_post_div;
        while (temp_post_div != target_post_div)
        {
            temp_post_div = temp_post_div >> 1;
            OUTREGMSK16(BASE_REG_CPUPLL_PA + REG_ID_19, temp_post_div - 1, 0x000F);
        }
    }
}

int hal_clk_cpupll_set_rate(unsigned long rate)
{
    int ret = 0;

    unsigned int lpf_value;
    unsigned int post_div = 2;

    /*
     * The default of post_div is 2, choose appropriate post_div by CPU clock.
     */
    if (rate >= 800000000)
    {
        post_div = 2;
    }
    else if (rate >= 400000000)
    {
        post_div = 4;
    }
    else if (rate >= 200000000)
    {
        post_div = 8;
    }
    else
    {
        post_div = 16;
    }
    /*
     * Calculate LPF value for DFS
     * LPF_value(5.19) = (432MHz / Ref_clk) * 2^19  =>  it's for post_div=2
     * Ref_clk = CPU_CLK * 2 / 32
     */
    lpf_value = (U32)(CamOsMathDivU64(432000000LLU * 524288, (rate * 2 / 32) * post_div / 2, NULL));

    hal_clk_cpu_dvfs(lpf_value, post_div);

    return ret;
}

long hal_clk_cpupll_recalc_rate(void)
{
    unsigned long rate;
    U32           lpf_value;
    U32           post_div;

    /*
     * get LPF high
     */
    lpf_value = INREG16(BASE_REG_CPUPLL_PA + REG_ID_52) + (INREG16(BASE_REG_CPUPLL_PA + REG_ID_53) << 16);
    post_div  = INREG16(BASE_REG_CPUPLL_PA + REG_ID_19) + 1;

    /*
     * special handling for 1st time aquire after system boot
     */
    if (lpf_value == 0)
    {
        lpf_value = (INREG8(BASE_REG_CPUPLL_PA + REG_ID_61) << 16) + INREG16(BASE_REG_CPUPLL_PA + REG_ID_60);
    }

    /*
     * Calculate LPF value for DFS
     * LPF_value(5.19) = (432MHz / Ref_clk) * 2^19  =>  it's for post_div=2
     * Ref_clk = CPU_CLK * 2 / 32
     */
    rate = (CamOsMathDivU64(432000000LLU * 524288, lpf_value, NULL) * 2 / post_div * 32 / 2);

    return rate;
}

unsigned long hal_clk_cpupll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_cpupll_init();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_cpupll_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_cpupll_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_cpupll_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_cpupll_recalc_rate();
            break;
        case HAL_CLK_COMP_EN:
        case HAL_CLK_COMP_DIS_EN:
            break;
    }
    return ret;
}

unsigned long hal_clk_cpu_cfg(enum hal_clk_cpu type, enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (type)
    {
        case HAL_CLK_CPUPLL:
            ret = hal_clk_cpupll_cfg(args, rate);
            break;
        case HAL_CLK_CPUPLL_37P125:
            break;
    }
    return ret;
}

int hal_clk_venpll_enable(void)
{
    /*
     * reg_ven_pll_pd=0
     */
    CLRREG16(BASE_REG_VENPLL_PA + REG_ID_01, BIT8);
    return 0;
}

int hal_clk_venpll_disable(void)
{
    /*
     * reg_ven_pll_pd=1
     */
    SETREG16(BASE_REG_VENPLL_PA + REG_ID_01, BIT8);
    return 0;
}

int hal_clk_venpll_is_enabled(void)
{
    return ((INREG16(BASE_REG_VENPLL_PA + REG_ID_01) & BIT8) == 0x0000);
}

unsigned long hal_clk_venpll_recalc_rate(void)
{
    int input_div         = 0;
    int output_div        = 0;
    int loop_div_f        = 0;
    int loop_div_s        = 0;
    int recalc_rate       = 0;
    int input_div_arr[2]  = {1, 2};
    int output_div_arr[8] = {2, 3, 4, 5, 1, 1, 1, 1};
    int loop_div_arr[4]   = {1, 2, 4, 8};

    input_div  = INREGMSK16(BASE_REG_VENPLL_PA + REG_ID_02, BIT4 | BIT5) >> 4;
    output_div = INREGMSK16(BASE_REG_VENPLL_PA + REG_ID_03, BIT8 | BIT9 | BIT10) >> 8;
    loop_div_f = INREGMSK16(BASE_REG_VENPLL_PA + REG_ID_02, BIT8 | BIT9 | BIT10) >> 8;
    loop_div_s = INREG8(BASE_REG_VENPLL_PA + REG_ID_03);

    recalc_rate = (24 / input_div_arr[input_div]) * (loop_div_arr[loop_div_f] * loop_div_s) / output_div_arr[output_div]
                  * 1000000;

    return recalc_rate;
}

long hal_clk_venpll_round_rate(unsigned long rate)
{
    int i = 0;
    for (i = 0; i < sizeof(venpll_clk_tbl) / sizeof(venpll_clk_tbl[0]); i++)
    {
        if (rate <= venpll_clk_tbl[i])
        {
            return venpll_clk_tbl[i];
        }
    }
    return 672000000;
}

int hal_clk_venpll_set_rate(unsigned long rate)
{
    int i = 0;
    for (i = 0; i < sizeof(venpll_clk_tbl) / sizeof(venpll_clk_tbl[0]); i++)
    {
        if (rate == venpll_clk_tbl[i])
        {
            const unsigned int input_clk = 24000000;
            /*
             * PLL input-divider control:
             * 2'b00: /1,
             * 2'b01: /2
             */
            const unsigned char input_divreg = 0x1;
            const unsigned char input_div    = 2;
            /*
             * First-Stage loop-divider control
             * 000 for /1,
             * 001 for /2,
             * 010 for /4,
             * 011 for /8
             */
            const unsigned char loop_div_firstreg = 0x1;
            const unsigned char loop_div_first    = 2;
            /*
             * 1XX for /1,
             * 011 for /5,
             * 010 for /4,
             * 001 for /3,
             * 000 for /2
             */
            const unsigned char post_divreg = 0x0;
            const unsigned char post_div    = 0x2;
            const unsigned char output_div  = 0x1;

            CLRREG16(BASE_REG_VENPLL_PA + REG_ID_01, 0xFF);
            CLRREG16(BASE_REG_VENPLL_PA + REG_ID_02, 0x730);

            /*
             * set inputdiv &  loopdivfirst to  0x2
             */
            SETREG16(BASE_REG_VENPLL_PA + REG_ID_02, (input_divreg << 4) | (loop_div_firstreg << 8));

            CLRREG16(BASE_REG_VENPLL_PA + REG_ID_03, 0x7FF);
            /*
             * Targetrate = (InputClk / InputDiv * (LoopDivFirst * LoopSecond)) / PostDiv / OutputDiv
             * compute LoopSecond = Targetrate * PostDiv * OutputDiv * InputDiv / InputClk / LoopDivFirst
             * set  LoopSecond &  postdiv to  0x3
             */
            OUTREG16(BASE_REG_VENPLL_PA + REG_ID_03,
                     (rate * post_div * output_div * input_div / input_clk / loop_div_first) | (post_divreg << 8));
        }
    }

    return 0;
}

unsigned long hal_clk_venpll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_EN:
            ret = hal_clk_venpll_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_venpll_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_venpll_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_venpll_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_venpll_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_venpll_recalc_rate();
        case HAL_CLK_COMP_INIT:
            break;
    }
    return ret;
}

unsigned long hal_clk_riscvpll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

int hal_clk_fuart_synth_init(void)
{
    // disable reset
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT9);

    // set rate to 192M
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_35, 0x1200);

    return 0;
}

int hal_clk_fuart_synth_out_enable(void)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT8);
    return 0;
}

int hal_clk_fuart_synth_out_disable(void)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT8);

    return 0;
}

int hal_clk_fuart_synth_out_is_enabled(void)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_34) & (0x300)) == 0x0300);
}

long hal_clk_fuart_synth_out_round_rate(unsigned long rate)
{
    u16 i;
    for (i = 0; i < sizeof(fuart_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart_synth_out_tbl[i].frequency)
        {
            return fuart_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

int hal_clk_fuart_synth_out_set_rate(unsigned long rate)
{
    u16 i;

    /*
     * synth clk should be (50MHz ~ 133.33MHz), and output clk = synth_clk * 24 / div(default 4),
     * so if not change div, out clk range is 300MHz ~ 800MHz
     */
    if ((rate == 216000000) || (rate == 203294000) || (rate == 192000000) || (rate == 181895000) || (rate == 172800000)
        || (rate == 164571000))
    {
        for (i = 0; i < sizeof(fuart_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
        {
            if (fuart_synth_out_tbl[i].frequency == rate)
            {
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_35, fuart_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        return -1;
    }
    return 0;
}

unsigned long hal_clk_fuart_synth_out_recalc_rate(unsigned long parent_rate)
{
    unsigned long rate;
    int           val = INREG16(BASE_REG_CLKGEN_PA + REG_ID_35);
    switch (val)
    {
        case 0x1500:
            rate = 164571000;
            break;
        case 0x1400:
            rate = 172800000;
            break;
        case 0x1300:
            rate = 181895000;
            break;
        case 0x1200:
            rate = 192000000;
            break;
        case 0x1100:
            rate = 203294000;
            break;
        case 0x1000:
            rate = 216000000;
            break;
        default:
            rate = 0;
            break;
    }
    return rate;
}

unsigned long hal_clk_fuart_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_fuart_synth_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_fuart_synth_out_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_fuart_synth_out_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_fuart_synth_out_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_fuart_synth_out_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_fuart_synth_out_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_fuart_synth_out_recalc_rate(rate);
            break;
    }
    return ret;
}

int hal_clk_fuart0_synth_init(void)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_2D, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_2E, 0x1200);

    return 0;
}

int hal_clk_fuart0_synth_out_enable(void)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_2D, BIT8);

    return 0;
}

int hal_clk_fuart0_synth_out_disable(void)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_2D, BIT8);

    return 0;
}

int hal_clk_fuart0_synth_out_is_enabled(void)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_2D) & (0x300)) == 0x0300);
}

long hal_clk_fuart0_synth_out_round_rate(unsigned long rate)
{
    u16 i;
    for (i = 0; i < sizeof(fuart0_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart0_synth_out_tbl[i].frequency)
        {
            return fuart0_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

int hal_clk_fuart0_synth_out_set_rate(unsigned long rate)
{
    u16 i;

    /*
     * synth clk should be (50MHz ~ 133.33MHz), and output clk = synth_clk * 24 / div(default 4),
     * so if not change div, out clk range is 300MHz ~ 800MHz
     */
    if ((rate == 216000000) || (rate == 203294000) || (rate == 192000000) || (rate == 181895000) || (rate == 172800000)
        || (rate == 164571000))
    {
        for (i = 0; i < sizeof(fuart0_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
        {
            if (fuart0_synth_out_tbl[i].frequency == rate)
            {
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_2E, fuart0_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        return -1;
    }
    return 0;
}

unsigned long hal_clk_fuart0_synth_out_recalc_rate(unsigned long parent_rate)
{
    unsigned long rate;
    int           val = INREG16(BASE_REG_CLKGEN_PA + REG_ID_2E);
    switch (val)
    {
        case 0x1500:
            rate = 164571000;
            break;
        case 0x1400:
            rate = 172800000;
            break;
        case 0x1300:
            rate = 181895000;
            break;
        case 0x1200:
            rate = 192000000;
            break;
        case 0x1100:
            rate = 203294000;
            break;
        case 0x1000:
            rate = 216000000;
            break;
        default:
            rate = 0;
            break;
    }
    return rate;
}

unsigned long hal_clk_fuart0_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_fuart0_synth_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_fuart0_synth_out_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_fuart0_synth_out_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_fuart0_synth_out_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_fuart0_synth_out_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_fuart0_synth_out_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_fuart0_synth_out_recalc_rate(rate);
            break;
    }
    return ret;
}

int hal_clk_fuart1_synth_init(void)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_3A, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_3B, 0x1200);

    return 0;
}

int hal_clk_fuart1_synth_out_enable(void)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_3A, BIT8);

    return 0;
}

int hal_clk_fuart1_synth_out_disable(void)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_3A, BIT8);

    return 0;
}

int hal_clk_fuart1_synth_out_is_enabled(void)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_3A) & (0x300)) == 0x0300);
}

long hal_clk_fuart1_synth_out_round_rate(unsigned long rate)
{
    u16 i;
    for (i = 0; i < sizeof(fuart1_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart1_synth_out_tbl[i].frequency)
        {
            return fuart1_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

int hal_clk_fuart1_synth_out_set_rate(unsigned long rate)
{
    u16 i;

    /*
     * synth clk should be (50MHz ~ 133.33MHz), and output clk = synth_clk * 24 / div(default 4),
     * so if not change div, out clk range is 300MHz ~ 800MHz
     */
    if ((rate == 216000000) || (rate == 203294000) || (rate == 192000000) || (rate == 181895000) || (rate == 172800000)
        || (rate == 164571000))
    {
        for (i = 0; i < sizeof(fuart1_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
        {
            if (fuart1_synth_out_tbl[i].frequency == rate)
            {
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_3B, fuart1_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        return -1;
    }
    return 0;
}

unsigned long hal_clk_fuart1_synth_out_recalc_rate(unsigned long parent_rate)
{
    unsigned long rate;
    int           val = INREG16(BASE_REG_CLKGEN_PA + REG_ID_3B);
    switch (val)
    {
        case 0x1500:
            rate = 164571000;
            break;
        case 0x1400:
            rate = 172800000;
            break;
        case 0x1300:
            rate = 181895000;
            break;
        case 0x1200:
            rate = 192000000;
            break;
        case 0x1100:
            rate = 203294000;
            break;
        case 0x1000:
            rate = 216000000;
            break;
        default:
            rate = 0;
            break;
    }
    return rate;
}

unsigned long hal_clk_fuart1_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_fuart1_synth_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_fuart1_synth_out_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_fuart1_synth_out_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_fuart1_synth_out_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_fuart1_synth_out_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_fuart1_synth_out_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_fuart1_synth_out_recalc_rate(rate);
            break;
    }
    return ret;
}

int hal_clk_fuart2_synth_init(void)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_3D, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_3E, 0x1200);

    return 0;
}

int hal_clk_fuart2_synth_out_enable(void)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_3D, BIT8);

    return 0;
}

int hal_clk_fuart2_synth_out_disable(void)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_3D, BIT8);

    return 0;
}

int hal_clk_fuart2_synth_out_is_enabled(void)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_3D) & (0x300)) == 0x0300);
}

long hal_clk_fuart2_synth_out_round_rate(unsigned long rate)
{
    u16 i;
    for (i = 0; i < sizeof(fuart2_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart2_synth_out_tbl[i].frequency)
        {
            return fuart2_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

int hal_clk_fuart2_synth_out_set_rate(unsigned long rate)
{
    u16 i;

    /*
     * synth clk should be (50MHz ~ 133.33MHz), and output clk = synth_clk * 24 / div(default 4),
     * so if not change div, out clk range is 300MHz ~ 800MHz
     */
    if ((rate == 216000000) || (rate == 203294000) || (rate == 192000000) || (rate == 181895000) || (rate == 172800000)
        || (rate == 164571000))
    {
        for (i = 0; i < sizeof(fuart2_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
        {
            if (fuart2_synth_out_tbl[i].frequency == rate)
            {
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_3E, fuart2_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        return -1;
    }
    return 0;
}

unsigned long hal_clk_fuart2_synth_out_recalc_rate(unsigned long parent_rate)
{
    unsigned long rate;
    switch (parent_rate)
    {
        case 432000000:
            rate = 192000000;
            break;
        case 216000000:
            rate = 96000000;
            break;
        default:
            rate = 192000000;
    }
    return rate;
}

unsigned long hal_clk_fuart2_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_fuart2_synth_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_fuart2_synth_out_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_fuart2_synth_out_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_fuart2_synth_out_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_fuart2_synth_out_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_fuart2_synth_out_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_fuart2_synth_out_recalc_rate(rate);
            break;
    }
    return ret;
}

unsigned long hal_clk_uart_cfg(enum hal_clk_uart type, enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (type)
    {
        case HAL_CLK_FUART:
            ret = hal_clk_fuart_cfg(args, rate);
            break;
        case HAL_CLK_FUART0:
            ret = hal_clk_fuart0_cfg(args, rate);
            break;
        case HAL_CLK_FUART1:
            ret = hal_clk_fuart1_cfg(args, rate);
            break;
        case HAL_CLK_FUART2:
            ret = hal_clk_fuart2_cfg(args, rate);
            break;
        case HAL_CLK_FUART3:
        case HAL_CLK_FUART4:
        case HAL_CLK_FUART5:
        case HAL_CLK_FUART6:
        case HAL_CLK_FUART7:
        case HAL_CLK_FUART8:
            break;
    }
    return ret;
}

int hal_clk_gmacpll_init(void)
{
    /*
     * turn on xtal HV
     */
    OUTREG8(BASE_REG_XTAL_ATOP_PA + REG_ID_19, 0x00);

    return 0;
}

int hal_clk_gmacpll_enable(void)
{
    /*
     * turn on gmacpll, wait around 200us for PLL to be stable
     */
    CLRREG16(BASE_REG_GMACPLLTOP_PA + REG_ID_01, BIT0);
    CamOsUsDelay(200);

    return 0;
}

int hal_clk_gmacpll_disable(void)
{
    SETREG16(BASE_REG_GMACPLLTOP_PA + REG_ID_01, BIT0);
    return 0;
}

int hal_clk_gmacpll_is_enabled(void)
{
    return ((INREG16(BASE_REG_GMACPLLTOP_PA + REG_ID_01) & (BIT0)) == 0x0000);
}

unsigned long hal_clk_gmacpll_recalc_rate(void)
{
    unsigned long ret = 0;

    ret = 0xB2D05E00;

    return ret;
}

unsigned long hal_clk_gmacpll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_gmacpll_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_gmacpll_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_gmacpll_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_gmacpll_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_gmacpll_recalc_rate();
            break;
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

int hal_clk_upll_960m_enable(void)
{
    CLRREG8(BASE_REG_UPLL0_PA + REG_ID_00, BIT1);

    return 0;
}

int hal_clk_upll_960m_disable(void)
{
    SETREG8(BASE_REG_UPLL0_PA + REG_ID_00, BIT1);

    return 0;
}

int hal_clk_upll_960m_is_enabled(void)
{
    return ((INREG16(BASE_REG_UPLL0_PA + REG_ID_00) & (BIT1)) == 0x0000);
}

unsigned long hal_clk_upll_960m_recalc_rate(void)
{
    return 960000000;
}

unsigned long hal_clk_upll_960m_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_EN:
            ret = hal_clk_upll_960m_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_upll_960m_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_upll_960m_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_upll_960m_recalc_rate();
            break;
        case HAL_CLK_COMP_INIT:
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

int hal_clk_upll_480m_enable(void)
{
    SETREG8(BASE_REG_UPLL0_PA + REG_ID_07, BIT4);

    return 0;
}

int hal_clk_upll_480m_disable(void)
{
    CLRREG8(BASE_REG_UPLL0_PA + REG_ID_07, BIT4);

    return 0;
}

int hal_clk_upll_480m_is_enabled(void)
{
    return ((INREG16(BASE_REG_UPLL0_PA + REG_ID_07) & (BIT4)) == 0x0010);
}

unsigned long hal_clk_upll_480m_recalc_rate(void)
{
    return 480000000;
}

unsigned long hal_clk_upll_480m_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_EN:
            ret = hal_clk_upll_480m_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_upll_480m_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_upll_480m_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_upll_480m_recalc_rate();
            break;
        case HAL_CLK_COMP_INIT:
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

int hal_clk_upll_384m_enable(void)
{
    SETREG8(BASE_REG_UPLL0_PA + REG_ID_07, BIT0);

    return 0;
}

int hal_clk_upll_384m_disable(void)
{
    CLRREG8(BASE_REG_UPLL0_PA + REG_ID_07, BIT0);

    return 0;
}

int hal_clk_upll_384m_is_enabled(void)
{
    return ((INREG16(BASE_REG_UPLL0_PA + REG_ID_07) & (BIT0)) == 0x0001);
}

unsigned long hal_clk_upll_384m_recalc_rate(void)
{
    return 384000000;
}

unsigned long hal_clk_upll_384m_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_EN:
            ret = hal_clk_upll_384m_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_upll_384m_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_upll_384m_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_upll_384m_recalc_rate();
            break;
        case HAL_CLK_COMP_INIT:
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

int hal_clk_upll_320m_enable(void)
{
    CLRREG8(BASE_REG_UPLL0_PA + REG_ID_00, BIT5);

    return 0;
}

int hal_clk_upll_320m_disable(void)
{
    SETREG8(BASE_REG_UPLL0_PA + REG_ID_00, BIT5);

    return 0;
}

int hal_clk_upll_320m_is_enabled(void)
{
    return ((INREG16(BASE_REG_UPLL0_PA + REG_ID_00) & (BIT5)) == 0x0000);
}

unsigned long hal_clk_upll_320m_recalc_rate(void)
{
    return 320000000;
}

unsigned long hal_clk_upll_320m_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_EN:
            ret = hal_clk_upll_320m_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_upll_320m_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_upll_320m_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_upll_320m_recalc_rate();
            break;
        case HAL_CLK_COMP_INIT:
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

int hal_clk_upll_48m_enable(void)
{
    CLRREG8(BASE_REG_UPLL0_PA + REG_ID_07, BIT3);

    return 0;
}

int hal_clk_upll_48m_disable(void)
{
    SETREG8(BASE_REG_UPLL0_PA + REG_ID_07, BIT3);

    return 0;
}

int hal_clk_upll_48m_is_enabled(void)
{
    return ((INREG16(BASE_REG_UPLL0_PA + REG_ID_07) & (BIT3)) == 0x0000);
}

unsigned long hal_clk_upll_48m_recalc_rate(void)
{
    return 48000000;
}

unsigned long hal_clk_upll_48m_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_EN:
            ret = hal_clk_upll_48m_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_upll_48m_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_upll_48m_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_upll_48m_recalc_rate();
            break;
        case HAL_CLK_COMP_INIT:
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

unsigned long hal_clk_upll_cfg(enum hal_clk_upll type, enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (type)
    {
        case HAL_CLK_UPLL_960:
            ret = hal_clk_upll_960m_cfg(args, rate);
            break;
        case HAL_CLK_UPLL_480:
            ret = hal_clk_upll_480m_cfg(args, rate);
            break;
        case HAL_CLK_UPLL_384:
            ret = hal_clk_upll_384m_cfg(args, rate);
            break;
        case HAL_CLK_UPLL_320:
            ret = hal_clk_upll_320m_cfg(args, rate);
            break;
        case HAL_CLK_UPLL_48:
            ret = hal_clk_upll_48m_cfg(args, rate);
            break;
        case HAL_CLK_UPLL_20:
            break;
    }
    return ret;
}

int hal_clk_ipupll_init(void)
{
    u16 reg_val;
    reg_val = INREG16(BASE_REG_IPUPLL_PA + REG_ID_11) & (BIT8);
    if (!reg_val)
    {
        // dualos case, ipu may be enable before linux bringup
        return 1;
    }

    /*
     * set ipupll to 800M
     * set synthesizer = 97.88MHz
     */
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_60, 0x1EB8);
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_61, 0x45);

    /*
     * Update IPU frequency synthesizer
     */
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_62, 0x0001);

    /*
     * set pll vco = 1600MHz
     */
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_12, 0x0088);

    return 0;
}

int hal_clk_ipupll_enable(void)
{
    CLRREG16(BASE_REG_IPUPLL_PA + REG_ID_11, BIT8);

    return 0;
}

int hal_clk_ipupll_disable(void)
{
    SETREG16(BASE_REG_IPUPLL_PA + REG_ID_11, BIT8);

    return 0;
}

int hal_clk_ipupll_is_enabled(void)
{
    return ((INREG16(BASE_REG_IPUPLL_PA + REG_ID_11) & (BIT8)) == 0x0000);
}

static int hal_clk_ipupll_set_rate(unsigned long rate)
{
    int ret = 0;
    U32 regset;
    u8  vco_div = 0;

    vco_div = (INREG16(BASE_REG_IPUPLL_PA + REG_ID_12) & (BIT12)) ? 4 : 2;
    regset  = CamOsMathDivU64(432000000LLU * 524288, (vco_div) * ((U32)rate), NULL);

    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_61, (regset & 0xFFFF0000) >> 16);
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_60, (regset & 0xFFFF));

    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_62, 0x01);
    return ret;
}

long hal_clk_ipupll_round_rate(unsigned long rate)
{
    unsigned long round_rate = 0;

    round_rate = rate;

    return round_rate;
}

unsigned long hal_clk_ipupll_recalc_rate(void)
{
    int recalc_rate = 0;
    U32 reglow, reghigh;
    u8  vco_div = 0;

    vco_div = (INREG16(BASE_REG_IPUPLL_PA + REG_ID_12) & (BIT12)) ? 4 : 2;
    reglow  = INREG16(BASE_REG_IPUPLL_PA + REG_ID_60);
    reghigh = INREG16(BASE_REG_IPUPLL_PA + REG_ID_61);
    reghigh = reghigh << 16;

    recalc_rate = CamOsMathDivU64(432000000LLU * 524288, (vco_div) * (reghigh | reglow), NULL);

    return recalc_rate;
}

unsigned long hal_clk_ipupll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_ipupll_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_ipupll_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_ipupll_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_ipupll_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_ipupll_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_ipupll_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_ipupll_recalc_rate();
            break;
    }
    return ret;
}

unsigned long hal_clk_bachpll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

unsigned long hal_clk_isppll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

int hal_clk_sd_1x_p_init(void)
{
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_03, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_1C, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_68, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_69, 0x0040);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6A, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6B, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6C, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6D, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_70, 0x0000);
    OUTREG16(BASE_REG_SDPLL_PA + REG_ID_71, 0xFFFF);

    return 0;
}

int hal_clk_sd_1x_p_enable(void)
{
    CLRREG8(BASE_REG_SDPLL_PA + REG_ID_04, BIT7);

    return 0;
}

int hal_clk_sd_1x_p_disable(void)
{
    SETREG8(BASE_REG_SDPLL_PA + REG_ID_04, BIT7);
    return 0;
}

int hal_clk_sd_1x_p_is_enabled(void)
{
    return ((INREG16(BASE_REG_SDPLL_PA + REG_ID_04) & (BIT7)) == 0x0000);
}

int hal_clk_sd_1x_p_set_rate(unsigned long rate)
{
    int ret = 0;

    /*
     * timing
     */

    /*
     * SDR50 and SDR104
     */
    if (rate == 6)
    {
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_1C, 0x0100);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_68, 0x0001);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6A, 0x0001);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6B, 0x0413);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6D, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_70, 0x0D00);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_71, 0x4000);
    }
    /*
     * DDR50
     */
    else if (rate == 7)
    {
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_1C, 0x0200);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_68, 0x0001);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6A, 0x0001);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6B, 0x0213);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6D, 0x0001);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_70, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_71, 0xFFFF);
    }
    /*
     * HS
     */
    else if (rate == 2)
    {
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_1C, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_68, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6A, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6B, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_6D, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_70, 0x0000);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_71, 0xFFFF);
    }

    /*
     * if freq = 200M
     */
    if (rate == 200000000)
    {
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_04, 0x0000);
        CLRREG8(BASE_REG_SDPLL_PA + REG_ID_05, BIT2 | BIT1 | BIT0);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_19, 0x0021);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_18, 0x3B13);
        SETREG8(BASE_REG_SDPLL_PA + REG_ID_04, BIT4 | BIT1);
        SETREG8(BASE_REG_SDPLL_PA + REG_ID_05, 0);
    }
    /*
     * if freq = 100M
     */
    else if (rate == 100000000)
    {
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_04, 0x0000);
        CLRREG8(BASE_REG_SDPLL_PA + REG_ID_05, BIT2 | BIT1 | BIT0);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_19, 0x0021);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_18, 0x3B13);
        SETREG8(BASE_REG_SDPLL_PA + REG_ID_04, BIT3 | BIT0);
        SETREG8(BASE_REG_SDPLL_PA + REG_ID_05, 0);
    }
    /*
     * if freq = 50M
     */
    else if (rate == 48000000)
    {
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_04, 0x0000);
        CLRREG8(BASE_REG_SDPLL_PA + REG_ID_05, BIT2 | BIT1 | BIT0);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_19, 0x0022);
        OUTREG16(BASE_REG_SDPLL_PA + REG_ID_18, 0x8F5C);
        SETREG8(BASE_REG_SDPLL_PA + REG_ID_04, BIT4 | BIT1);
        SETREG8(BASE_REG_SDPLL_PA + REG_ID_05, 0);
    }

    return ret;
}

long hal_clk_sd_1x_p_round_rate(unsigned long rate)
{
    unsigned long round_rate = 0;
    round_rate               = rate;
    return round_rate;
}

unsigned long hal_clk_sd_1x_p_recalc_rate(void)
{
    u16 clk_val_1  = 0;
    u16 clk_val_2  = 0;
    u16 input_clk  = 0;
    u16 output_clk = 0;
    U8  fb_div_val = 0;
    U8  fb_div     = 0;
    U8  p_div_val  = 0;
    U8  p_div      = 0;

    clk_val_1  = INREG16(BASE_REG_SDPLL_PA + REG_ID_18);
    clk_val_2  = INREG16(BASE_REG_SDPLL_PA + REG_ID_19);
    fb_div_val = INREG8(BASE_REG_SDPLL_PA + REG_ID_04) & (BIT0 | BIT1);
    p_div_val  = INREG8(BASE_REG_SDPLL_PA + REG_ID_05) & (BIT0 | BIT1 | BIT2);

    if (fb_div_val == 0)
    {
        fb_div = 1;
    }
    else
    {
        fb_div = 2 << (fb_div_val - 1);
    }
    if (p_div_val < 2)
    {
        p_div = 2;
    }
    else if (p_div_val == 2)
    {
        p_div = 4;
    }
    else if (p_div_val == 3)
    {
        p_div = 6;
    }
    else if (p_div_val == 4)
    {
        p_div = 8;
    }
    else if (p_div_val == 5)
    {
        p_div = 10;
    }
    else if (p_div_val > 5)
    {
        p_div = 16;
    }
    else
    {
        p_div = 1;
    }
    if ((clk_val_2 == 0x22) && clk_val_1 == 0x8F5C)
    {
        input_clk = 100;
    }
    if ((clk_val_2 == 0x21) && clk_val_1 == 0x3B13)
    {
        input_clk = 104;
    }
    /*
     * output_clk = input_clk * (2 ^ fb_div) / p_div
     */
    output_clk = input_clk * fb_div / p_div;

    return output_clk;
}

unsigned long hal_clk_sdpll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_sd_1x_p_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_sd_1x_p_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_sd_1x_p_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_sd_1x_p_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_sd_1x_p_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_sd_1x_p_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_sd_1x_p_recalc_rate();
            break;
    }
    return ret;
}

static int hal_clk_fcie_1x_p_init(void)
{
    SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_06, BIT0);
    CLRREG8(BASE_REG_EMMCPLL_PA + REG_ID_06, BIT0);

    return 0;
}

static int hal_clk_fcie_1x_p_enable(void)
{
    CLRREG8(BASE_REG_EMMCPLL_PA + REG_ID_04, BIT5);

    return 0;
}

static int hal_clk_fcie_1x_p_disable(void)
{
    /*
     * do not disable for stability reasons
     */
    // SETREG8(GET_REG_ADDR8(BASE_REG_RIU_PA, 0x00141A08), BIT(5));
    return 0;
}

static int hal_clk_fcie_1x_p_is_enabled(void)
{
    return ((INREG16(BASE_REG_EMMCPLL_PA + REG_ID_04) & (BIT5)) == 0x0000);
}

static int hal_clk_fcie_1x_p_set_rate(unsigned long rate)
{
    /*
     * SDR
     */
    if (rate == 3)
    {
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_1C, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_1D, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_20, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_68, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_69, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6B, 0x0000);
        SETREG16(BASE_REG_EMMCPLL_PA + REG_ID_6C, BIT1);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_70, 0x00FF);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_71, 0xFFFF);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_73, 0xFFFF);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_74, 0x80FF);
    }
    /*
     * if bus_timing = HS200
     */
    else
    {
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_03, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_1C, 0x0300);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_1D, 0x0100);
        SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_1D, BIT1);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_20, 0x0600);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_68, 0x0001);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_69, 0x0040);
        /*
         * 4 bit
         */
        if (rate == 2)
            OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6B, 0x0413);
        /*
         * 8 bit
         */
        else if (rate == 4)
            OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6B, 0x0213);
        SETREG16(BASE_REG_EMMCPLL_PA + REG_ID_6C, BIT1);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_70, 0x0103);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_71, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_73, 0xFD00);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_74, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_18, 0x8F5C);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_19, 0x0022);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_07, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_05, 0x0000);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_22, 0x0003);
    }

    return 0;
}

static long hal_clk_fcie_1x_p_round_rate(unsigned long rate)
{
    unsigned long round_rate = 0;

    round_rate = rate;

    return round_rate;
}

static unsigned long hal_clk_fcie_1x_p_recalc_rate(void)
{
    u16 clk_val_1  = 0;
    u16 clk_val_2  = 0;
    u16 input_clk  = 0;
    u16 output_clk = 0;
    U8  fb_div_val = 0;
    U8  fb_div     = 0;
    U8  p_div_val  = 0;
    U8  p_div      = 0;

    /*
     * emmc
     */
    clk_val_1  = INREG16(BASE_REG_EMMCPLL_PA + REG_ID_18);
    clk_val_2  = INREG16(BASE_REG_EMMCPLL_PA + REG_ID_19);
    fb_div_val = INREG8(BASE_REG_EMMCPLL_PA + REG_ID_04) & (BIT0 | BIT1);
    p_div_val  = INREG8(BASE_REG_EMMCPLL_PA + REG_ID_05) & (BIT0 | BIT1 | BIT2);

    if (fb_div_val == 0)
    {
        fb_div = 1;
    }
    else
    {
        fb_div = 2 << (fb_div_val - 1);
    }
    if (p_div_val < 2)
    {
        p_div = 2;
    }
    else if (p_div_val == 2)
    {
        p_div = 4;
    }
    else if (p_div_val == 3)
    {
        p_div = 6;
    }
    else if (p_div_val == 4)
    {
        p_div = 8;
    }
    else if (p_div_val == 5)
    {
        p_div = 10;
    }
    else if (p_div_val > 5)
    {
        p_div = 16;
    }
    if ((clk_val_2 == 0x22) && clk_val_1 == 0x8F5C)
    {
        input_clk = 100;
    }
    if ((clk_val_2 == 0x21) && clk_val_1 == 0x3B13)
    {
        input_clk = 104;
    }
    /*
     * output_clk = input_clk * (2 ^ fb_div) / p_div
     */
    output_clk = input_clk * fb_div / p_div;

    return output_clk;
}

unsigned long hal_clk_emmcpll1_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_fcie_1x_p_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_fcie_1x_p_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_fcie_1x_p_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_fcie_1x_p_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_fcie_1x_p_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_fcie_1x_p_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_fcie_1x_p_recalc_rate();
            break;
    }
    return ret;
}

static int hal_clk_fcie_2x_p_init(void)
{
    SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_06, BIT0);
    CLRREG8(BASE_REG_EMMCPLL_PA + REG_ID_06, BIT0);

    return 0;
}

static int hal_clk_fcie_2x_p_enable(void)
{
    CLRREG8(BASE_REG_EMMCPLL_PA + REG_ID_04, BIT5);

    return 0;
}

static int hal_clk_fcie_2x_p_disable(void)
{
    // SETREG8(GET_REG_ADDR8(BASE_REG_RIU_PA, 0x00141A08), BIT(5));
    return 0;
}

static int hal_clk_fcie_2x_p_is_enabled(void)
{
    return ((INREG16(BASE_REG_EMMCPLL_PA + REG_ID_04) & (BIT5)) == 0x0000);
}

static int hal_clk_fcie_2x_p_set_rate(unsigned long rate)
{
    u16 reg_val = 0;

    /*
     * if bus_timing = HS400
     * set_rate
     */
    SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_03, BIT6);
    SETREG16(BASE_REG_EMMCPLL_PA + REG_ID_1C, BIT8 | BIT9);
    SETREG16(BASE_REG_EMMCPLL_PA + REG_ID_1D, BIT9);
    SETREG16(BASE_REG_EMMCPLL_PA + REG_ID_20, BIT10);
    SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_63, BIT0);
    SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_68, BIT0 | BIT1);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_1D, 0x2600);
    CLRREG8(BASE_REG_EMMCPLL_PA + REG_ID_69, 0xF0);
    SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_69, BIT5 | BIT6);
    if (rate == 2)
    {
        SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_6A, BIT0);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6B, 0x0213);
    }
    else if (rate == 4)
    {
        SETREG8(BASE_REG_EMMCPLL_PA + REG_ID_6A, BIT1);
        OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6B, 0x0110);
    }
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_70, 0x0103);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_71, 0x0000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_73, 0xFD00);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_74, 0x0000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6F, 0x0000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_6F, 0x0003);

    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_18, 0x8F5C);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_19, 0x0022);

    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_05, 0x0000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0x0006);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0x0002);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0x0302);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_33, 0x8000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_02, 0x8000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_01, 0x2004);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_09, 0x0012);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0x13F0);

    /*
     * delay 80us
     */
    CamOsUsDelay(80);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0x13F2);

    /*
     * delay 1us
     */
    CamOsUsDelay(1);
    reg_val = INREG16(BASE_REG_EMMCPLL_PA + REG_ID_33);
    reg_val &= 0x03FF;
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_34, (reg_val - 1) / 2);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_09, 0x0001);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0x00f0);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_02, 0x0000);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_09, 0x0013);
    CLRREG16(BASE_REG_EMMCPLL_PA + REG_ID_30, 0xFF00);
    OUTREG16(BASE_REG_EMMCPLL_PA + REG_ID_02, 0x0000);

    return 0;
}

static long hal_clk_fcie_2x_p_round_rate(unsigned long rate)
{
    unsigned long round_rate = 0;

    round_rate = rate;

    return round_rate;
}

static unsigned long hal_clk_fcie_2x_p_recalc_rate(void)
{
    u16 clk_val_1  = 0;
    u16 clk_val_2  = 0;
    u16 input_clk  = 0;
    u16 output_clk = 0;
    U8  fb_div_val = 0;
    U8  fb_div     = 0;
    U8  p_div_val  = 0;
    U8  p_div      = 0;

    /*
     * emmc
     */
    clk_val_1  = INREG16(BASE_REG_EMMCPLL_PA + REG_ID_18);
    clk_val_2  = INREG16(BASE_REG_EMMCPLL_PA + REG_ID_18);
    fb_div_val = INREG8(BASE_REG_EMMCPLL_PA + REG_ID_04) & (BIT0 | BIT1);
    p_div_val  = INREG8(BASE_REG_EMMCPLL_PA + REG_ID_05) & (BIT0 | BIT1 | BIT2);

    if (fb_div_val == 0)
    {
        fb_div = 1;
    }
    else
    {
        fb_div = 2 << (fb_div_val - 1);
    }
    if (p_div_val < 2)
    {
        p_div = 2;
    }
    else if (p_div_val == 2)
    {
        p_div = 4;
    }
    else if (p_div_val == 3)
    {
        p_div = 6;
    }
    else if (p_div_val == 4)
    {
        p_div = 8;
    }
    else if (p_div_val == 5)
    {
        p_div = 10;
    }
    else if (p_div_val > 5)
    {
        p_div = 16;
    }
    if ((clk_val_2 == 0x22) && clk_val_1 == 0x8F5C)
    {
        input_clk = 100;
    }
    if ((clk_val_2 == 0x21) && clk_val_1 == 0x3B13)
    {
        input_clk = 104;
    }

    /*
     * output_clk = input_clk * (2 ^ fb_div) / p_div
     */
    output_clk = input_clk * fb_div / p_div;

    return output_clk;
}

unsigned long hal_clk_emmcpll2_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_fcie_2x_p_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_fcie_2x_p_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_fcie_2x_p_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_fcie_2x_p_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_fcie_2x_p_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_fcie_2x_p_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_fcie_2x_p_recalc_rate();
            break;
    }
    return ret;
}

unsigned long hal_clk_emmcpll_cfg(enum hal_clk_emmc type, enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (type)
    {
        case HAL_CLK_EMMCPLL1:
            ret = hal_clk_emmcpll1_cfg(args, rate);
            break;
        case HAL_CLK_EMMCPLL2:
            ret = hal_clk_emmcpll2_cfg(args, rate);
            break;
    }
    return ret;
}

static u16 hal_clk_disp_oplf_get_pnl_lpll_gain(u16 idx)
{
    u16 *p_tbl = NULL;

    p_tbl = lpll_loop_gain;

    return (idx < HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX) ? p_tbl[idx] : 1;
}

static u16 hal_clk_disp_oplf_get_pnl_lpll_div(u16 idx)
{
    u16 *p_tbl = NULL;

    p_tbl = lpll_loop_div;

    return (idx < HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX) ? p_tbl[idx] : 1;
}

static void hal_clk_disp_lpll_dump_setting(u16 idx, u8 b_lpll_1)
{
    u16 start_idx;
    u16 end_idx;
    u16 reg_idx;

    start_idx = 0;
    end_idx   = start_idx + HAL_CLK_DISP_PNL_LPLL_REG_NUM;

    if (idx < HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX)
    {
        for (reg_idx = start_idx; reg_idx < end_idx; reg_idx++)
        {
            if (lpll_setting_tbl[idx][reg_idx].address == 0xFFFFFFF)
            {
                // DrvSclOsDelayTask(lpll_setting_tbl[idx][reg_idx].value);
                continue;
            }
            if (b_lpll_1)
            {
                // unsupport disppll1, only support disppll0
            }
            else
            {
                OUTREG16(BASE_REG_RIU_PA + ((lpll_setting_tbl[idx][reg_idx].address) << 1),
                         lpll_setting_tbl[idx][reg_idx].value);
            }
        }
    }
}

static void hal_clk_disp_lpll_set_lpll_set(u32 lpll_set, u8 b_lpll_1)
{
    u16 lpll_set_lo, lpll_set_hi;

    lpll_set_lo = (u16)(lpll_set & 0x0000FFFF);
    lpll_set_hi = (u16)((lpll_set & 0x00FF0000) >> 16);

    if (b_lpll_1)
    {
        // unsupport disppll1, only support disppll0
    }
    else
    {
        OUTREG16(BASE_REG_DISPPLL_PA + REG_ID_48, lpll_set_lo);
        OUTREG16(BASE_REG_DISPPLL_PA + REG_ID_49, lpll_set_hi);
    }
}

static int hal_clk_disp_pll_set_rate(unsigned long rate, u16 disp_path)
{
    u8  ret = 1;
    u16 idx, loop_gain, loop_div;
    u32 dividen, divisor, lpll_set;

    if (IS_DATA_LANE_LESS_9M(rate))
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX;
        ret = 0;
    }
    else if (IS_DATA_LANE_BPS_9M_TO_9_5M(rate))
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX;
    }
    else if (IS_DATA_LANE_BPS_12_5M_TO_25M(rate))
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_12D5TO25MHZ;
    }
    else if (IS_DATA_LANE_BPS_25M_TO_50M(rate))
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_25TO50MHZ;
    }
    else if (IS_DATA_LANE_BPS_50M_TO_100M(rate))
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_50TO100MHZ;
    }
    else if (IS_DATA_LANE_BPS_100M_TO_312_5M(rate))
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_HS_LVDS_CH_100TO312D5MHZ;
    }
    else
    {
        idx = HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX;
        ret = 0;
    }

    if (ret == 0)
    {
        return -1;
    }

    if (idx != HAL_CLK_DISP_PNL_SUPPORTED_LPLL_MAX)
    {
        loop_div  = hal_clk_disp_oplf_get_pnl_lpll_div(idx);
        loop_gain = hal_clk_disp_oplf_get_pnl_lpll_gain(idx);

        dividen  = ((u32)432 * (u32)524288 * (u32)loop_gain);
        divisor  = rate * (u32)loop_div / 1000000;
        lpll_set = dividen / divisor;

        hal_clk_disp_lpll_dump_setting(idx, disp_path);
        hal_clk_disp_lpll_set_lpll_set(lpll_set, disp_path);
    }
    else
    {
        return -1;
    }

    return 0;
}

static int hal_clk_disppll_init(void)
{
    u16 reg_val;
    reg_val = INREG16(BASE_REG_DISPPLL_PA + REG_ID_40);
    if (!(reg_val & 0x8000))
    {
        return 0;
    }

    /*
     * set disppll to 148.5M
     */
    OUTREG16(BASE_REG_DISPPLL_PA + REG_ID_48, 0x8BA3);
    OUTREG8(BASE_REG_DISPPLL_PA + REG_ID_49, 0x2E);

    OUTREG16(BASE_REG_DISPPLL_PA + REG_ID_40, 0x0A81);
    OUTREG16(BASE_REG_DISPPLL_PA + REG_ID_41, 0x0420);
    OUTREG16(BASE_REG_DISPPLL_PA + REG_ID_42, 0x0013);

    return 0;
}

static int hal_clk_disppll_enable(void)
{
    CLRREG16(BASE_REG_DISPPLL_PA + REG_ID_40, BIT15);
    return 0;
}

static int hal_clk_disppll_disable(void)
{
    SETREG16(BASE_REG_DISPPLL_PA + REG_ID_40, BIT15);
    return 0;
}

static int hal_clk_disppll_is_enabled(void)
{
    return ((INREG16(BASE_REG_DISPPLL_PA + REG_ID_40) & (BIT15)) == 0x0000);
}

static int hal_clk_disppll_set_rate(unsigned long rate)
{
    return hal_clk_disp_pll_set_rate(rate, 0);
}

static long hal_clk_disppll_round_rate(unsigned long rate)
{
    unsigned long round_rate = 0;
    round_rate               = rate;
    return round_rate;
}

static unsigned long hal_clk_disppll_recalc_rate(void)
{
    unsigned long recalc_rate = 0;

    return recalc_rate;
}

unsigned long hal_clk_disppll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_disppll_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_disppll_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_disppll_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_disppll_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_disppll_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_disppll_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_disppll_recalc_rate();
            break;
    }
    return ret;
}

unsigned long hal_clk_aupll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

unsigned long hal_clk_rtcpll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

unsigned long hal_clk_mtcmos_cfg(enum hal_clk_mtcmos type, enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

int hal_clk_miupll_is_enabled(void)
{
    return ((INREG16(BASE_REG_MIUPLL_PA + REG_ID_01) & (BIT8)) == 0x0000);
}

unsigned long hal_clk_miupll_recalc_rate(void)
{
    int recalc_rate = 0;
    U32 val         = 0;
    u8  input_div = 0, loop_div1 = 0, output_div = 0, loop_div2 = 0;

    /*
     * vco = 24 / input_div * (1 << loop_div1) * output_div / (loop_div2 + 2)
     *
     * input_div  : [1031, 0x02, ( 5: 4)]
     *     00,01: 1
     *     01,11: 2
     * loop_div1  : [1031, 0x02, ( 9: 8)]
     * output_div : [1031, 0x03, ( 7: 0)]
     * loop_div2  : [1031, 0x03, (10: 8)]
     */
    val       = INREG16(BASE_REG_MIUPLL_PA + REG_ID_02);
    input_div = (((val & (BIT4 | BIT5)) >> 4) & 0x01) == 0 ? 1 : 2;
    loop_div1 = ((val & (BIT8 | BIT9)) >> 8);

    val        = INREG16(BASE_REG_MIUPLL_PA + REG_ID_03);
    output_div = (val & 0xff);
    loop_div2  = (val >> 8);

    recalc_rate = ((24000000 / input_div * (1 << loop_div1) * output_div / (loop_div2 + 2)));

    return recalc_rate;
}

unsigned long hal_clk_miupll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_miupll_is_enabled();
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_miupll_recalc_rate();
            break;
        case HAL_CLK_COMP_INIT:
        case HAL_CLK_COMP_EN:
        case HAL_CLK_COMP_DIS_EN:
        case HAL_CLK_COMP_ROUND:
        case HAL_CLK_COMP_SET_RATE:
            break;
    }
    return ret;
}

int hal_clk_spipll_init(void)
{
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_00, 0xD61C);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_01, 0x003E);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_36, 0x0000);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_32, 0x0001);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_33, 0x0000);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_34, 0x0002);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_35, 0x0000);
    OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_37, 0x0000);

    // power down
    SETREG16(BASE_REG_SPIPLL_PA + REG_ID_36, BIT0);

    return 0;
}

int hal_clk_spipll_enable(void)
{
    CLRREG16(BASE_REG_SPIPLL_PA + REG_ID_36, BIT0);

    return 0;
}

int hal_clk_spipll_disable(void)
{
    SETREG16(BASE_REG_SPIPLL_PA + REG_ID_36, BIT0);

    return 0;
}

int hal_clk_spipll_is_enabled(void)
{
    return ((INREG16(BASE_REG_SPIPLL_PA + REG_ID_36) & (BIT0)) == 0x0000);
}

unsigned long hal_clk_spipll_recalc_rate(void)
{
    unsigned long recalc_rate = 0;
    u32           synth_set;
    u8            loop_div_second = 0;
    u8            post_div_reg    = 0;
    u8            post_div        = 0;

    synth_set       = INREG16(BASE_REG_SPIPLL_PA + REG_ID_00) + (INREG16(BASE_REG_SPIPLL_PA + REG_ID_01) << 16);
    post_div_reg    = INREG8(BASE_REG_SPIPLL_PA + REG_ID_37);
    post_div        = (post_div_reg < 6) ? ((post_div_reg < 2) ? 2 : (post_div_reg * 2)) : 16;
    loop_div_second = INREG8(BASE_REG_SPIPLL_PA + REG_ID_35) / post_div;
    recalc_rate     = CamOsMathDivU64((u64)432000000llu * 524288, synth_set, NULL) * loop_div_second;

    return recalc_rate;
}

long hal_clk_spipll_round_rate(unsigned long rate)
{
    U16 index;
    for (index = 0; index < sizeof(spipll_synth_tbl) / sizeof(hal_spipll_table); index++)
    {
        if (rate <= spipll_synth_tbl[index].frequency)
        {
            return spipll_synth_tbl[index].frequency;
        }
    }
    return 216000000;
}

int hal_clk_spipll_set_rate(unsigned long rate)
{
    U16 index;

    if ((rate == 104000000) || (rate == 160000000) || (rate == 172000000) || (rate == 208000000) || (rate == 216000000))
    {
        for (index = 0; index < sizeof(spipll_synth_tbl) / sizeof(hal_spipll_table); index++)
        {
            if (spipll_synth_tbl[index].frequency == rate)
            {
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_00, spipll_synth_tbl[index].synthesizer & 0xFFFF);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_01, (spipll_synth_tbl[index].synthesizer >> 16) & 0xFF);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_36, 0x0000);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_32, 0x0001);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_33, spipll_synth_tbl[index].input_div_first & 0x3);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_34, spipll_synth_tbl[index].loop_div_first & 0x3);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_35, spipll_synth_tbl[index].loop_div_second & 0xFF);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_37, spipll_synth_tbl[index].post_div);
                OUTREG16(BASE_REG_SPIPLL_PA + REG_ID_31, 0x0001);
            }
        }
    }
    else
    {
        return -1;
    }
    return 0;
}

unsigned long hal_clk_spipll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    unsigned long ret = 0;

    switch (args)
    {
        case HAL_CLK_COMP_INIT:
            ret = hal_clk_spipll_init();
            break;
        case HAL_CLK_COMP_EN:
            ret = hal_clk_spipll_enable();
            break;
        case HAL_CLK_COMP_DIS_EN:
            ret = hal_clk_spipll_disable();
            break;
        case HAL_CLK_COMP_IS_EN:
            ret = hal_clk_spipll_is_enabled();
            break;
        case HAL_CLK_COMP_ROUND:
            ret = hal_clk_spipll_round_rate(rate);
            break;
        case HAL_CLK_COMP_SET_RATE:
            ret = hal_clk_spipll_set_rate(rate);
            break;
        case HAL_CLK_COMP_RECALC_RATE:
            ret = hal_clk_spipll_recalc_rate();
            break;
    }
    return ret;
}

unsigned long hal_clk_qspipll_cfg(enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

unsigned long hal_clk_timer_cfg(enum hal_clk_timer type, enum hal_clk_comp args, unsigned long rate)
{
    return 0;
}

int hal_complex_clk_suspend(void)
{
    return 0;
}

int hal_complex_clk_resume(void)
{
    return 0;
}
