/*
 * hal_complex_clk.c- Sigmastar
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
#include <linux/kernel.h>
#include <linux/clkdev.h>
#include <linux/clk-provider.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <ms_platform.h>
#include <registers.h>
#include <reg_clks.h>
#include <hal_complex_clk.h>
#ifdef CONFIG_PM_SLEEP
#include <linux/syscore_ops.h>
#endif

#ifdef CONFIG_PM_SLEEP
static u8 _is_syscore_register = 0;
static LIST_HEAD(hal_pll_init_list);
#endif

static long hal_clk_cpuclk_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    clk_dbg("hal_clk_cpuclk_round_rate = %lu\n", rate);

    if (rate < 100000000)
    {
        return 100000000;
    }
    else if (rate > 1400000000)
    {
        return 1400000000;
    }
    else
    {
        return rate;
    }
}

unsigned long hal_clk_cpuclk_recalc_rate(struct clk_hw *clk_hw, unsigned long parent_rate)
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
        clk_dbg("lpf_value = %u, post_div=%u\n", lpf_value, post_div);
    }

    /*
     * Calculate LPF value for DFS
     * LPF_value(5.19) = (432MHz / Ref_clk) * 2^19  =>  it's for post_div=2
     * Ref_clk = CPU_CLK * 2 / 32
     */
    rate = (div64_u64(432000000llu * 524288, lpf_value) * 2 / post_div * 32 / 2);

    clk_dbg("hal_clk_cpuclk_recalc_rate = %lu, prate=%lu\n", rate, parent_rate);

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

int hal_clk_cpuclk_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    unsigned int lpf_value;
    unsigned int post_div = 2;

    clk_dbg("hal_clk_cpuclk_set_rate = %lu\n", rate);

    /*
     * The default of post_div is 2, choose appropriate post_div by CPU clock.
     */
    if (rate >= 800000000)
        post_div = 2;
    else if (rate >= 400000000)
        post_div = 4;
    else if (rate >= 200000000)
        post_div = 8;
    else
        post_div = 16;

    /*
     * Calculate LPF value for DFS
     * LPF_value(5.19) = (432MHz / Ref_clk) * 2^19  =>  it's for post_div=2
     * Ref_clk = CPU_CLK * 2 / 32
     */
    lpf_value = (U32)(div64_u64(432000000llu * 524288, (rate * 2 / 32) * post_div / 2));

    hal_clk_cpu_dvfs(lpf_value, post_div);

    return ret;
}

int hal_clk_cpuclk_init(struct clk_hw *clk_hw)
{
    return 0;
}

void hal_clk_cpuclk_dvfs_disable(void)
{
    return;
}
EXPORT_SYMBOL(hal_clk_cpuclk_dvfs_disable);

struct clk_ops sstar_cpuclk_ops = {
    .round_rate  = hal_clk_cpuclk_round_rate,
    .recalc_rate = hal_clk_cpuclk_recalc_rate,
    .set_rate    = hal_clk_cpuclk_set_rate,
    .init        = hal_clk_cpuclk_init,
};

static int hal_clk_venpll_enable(struct clk_hw *hw)
{
    /*
     * reg_ven_pll_pd=0
     */
    CLRREG16(BASE_REG_VENPLL_PA + REG_ID_01, BIT8);
    return 0;
}

static void hal_clk_venpll_disable(struct clk_hw *hw)
{
    /*
     * reg_ven_pll_pd=1
     */
    SETREG16(BASE_REG_VENPLL_PA + REG_ID_01, BIT8);
}

static int hal_clk_venpll_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_VENPLL_PA + REG_ID_01) & BIT8) == 0x0000);
}

static unsigned long hal_clk_venpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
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
    clk_dbg("[%s]recalc_rate %d \r\n", __func__, (int)recalc_rate);

    return recalc_rate;
}

static long hal_clk_venpll_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    if (rate <= 240000000)
    {
        return 240000000;
    }
    else if (rate <= 324000000)
    {
        return 324000000;
    }
    else if (rate <= 432000000)
    {
        return 432000000;
    }
    else if (rate <= 510000000)
    {
        return 510000000;
    }
    else if (rate <= 534000000)
    {
        return 534000000;
    }
    else if (rate <= 558000000)
    {
        return 558000000;
    }
    else if (rate <= 606000000)
    {
        return 606000000;
    }
    else
    {
        return 606000000;
    }
}

static int hal_clk_venpll_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    if ((rate == 606000000) || (rate == 558000000) || (rate == 534000000) || (rate == 510000000) || (rate == 432000000)
        || (rate == 324000000) || (rate == 240000000))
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
        const unsigned char loop_div_firstreg = 0x0;
        const unsigned char loop_div_first    = 1;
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
    else
    {
        clk_err("\nunsupported venpll rate %lu\n\n", rate);
        return -1;
    }
    return 0;
}

struct clk_ops sstar_venpll_ops = {
    .enable      = hal_clk_venpll_enable,
    .disable     = hal_clk_venpll_disable,
    .is_enabled  = hal_clk_venpll_is_enabled,
    .round_rate  = hal_clk_venpll_round_rate,
    .recalc_rate = hal_clk_venpll_recalc_rate,
    .set_rate    = hal_clk_venpll_set_rate,
};

static int hal_clk_fuart0_synth_init(struct clk_hw *hw)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_34, 0x1200);

    return 0;
}

static int hal_clk_fuart0_synth_out_enable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT8);
    return 0;
}

static void hal_clk_fuart0_synth_out_disable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT8);
}

static int hal_clk_fuart0_synth_out_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_34) & (0x300)) == 0x0300);
}

static unsigned long hal_clk_fuart0_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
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

static long hal_clk_fuart0_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    U16 i;
    for (i = 0; i < sizeof(fuart0_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart0_synth_out_tbl[i].frequency)
        {
            return fuart0_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

static int hal_clk_fuart0_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    U16 i;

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
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_35, fuart0_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        clk_err("\nunsupported venpll rate %lu\n\n", rate);
        return -1;
    }
    return 0;
}

struct clk_ops sstar_fuart0_synth_out_ops = {
    .init        = hal_clk_fuart0_synth_init,
    .enable      = hal_clk_fuart0_synth_out_enable,
    .disable     = hal_clk_fuart0_synth_out_disable,
    .is_enabled  = hal_clk_fuart0_synth_out_is_enabled,
    .recalc_rate = hal_clk_fuart0_synth_out_recalc_rate,
    .round_rate  = hal_clk_fuart0_synth_out_round_rate,
    .set_rate    = hal_clk_fuart0_synth_out_set_rate,
};

static int hal_clk_fuart1_synth_init(struct clk_hw *hw)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_31, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_31, 0x1200);

    return 0;
}

static int hal_clk_fuart1_synth_out_enable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_31, BIT8);
    return 0;
}

static void hal_clk_fuart1_synth_out_disable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_31, BIT8);
}

static int hal_clk_fuart1_synth_out_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_31) & (0x300)) == 0x0300);
}

static unsigned long hal_clk_fuart1_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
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

static long hal_clk_fuart1_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    U16 i;
    for (i = 0; i < sizeof(fuart1_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart1_synth_out_tbl[i].frequency)
        {
            return fuart1_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

static int hal_clk_fuart1_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    U16 i;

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
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_24, fuart1_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        clk_err("\nunsupported venpll rate %lu\n\n", rate);
        return -1;
    }
    return 0;
}

struct clk_ops sstar_fuart1_synth_out_ops = {
    .init        = hal_clk_fuart1_synth_init,
    .enable      = hal_clk_fuart1_synth_out_enable,
    .disable     = hal_clk_fuart1_synth_out_disable,
    .is_enabled  = hal_clk_fuart1_synth_out_is_enabled,
    .recalc_rate = hal_clk_fuart1_synth_out_recalc_rate,
    .round_rate  = hal_clk_fuart1_synth_out_round_rate,
    .set_rate    = hal_clk_fuart1_synth_out_set_rate,
};

static int hal_clk_fuart2_synth_init(struct clk_hw *hw)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_21, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_21, 0x1200);

    return 0;
}

static int hal_clk_fuart2_synth_out_enable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_21, BIT8);
    return 0;
}

static void hal_clk_fuart2_synth_out_disable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_21, BIT8);
}

static int hal_clk_fuart2_synth_out_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_21) & (0x300)) == 0x0300);
}

static unsigned long hal_clk_fuart2_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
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

static long hal_clk_fuart2_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    U16 i;
    for (i = 0; i < sizeof(fuart2_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart2_synth_out_tbl[i].frequency)
        {
            return fuart2_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

static int hal_clk_fuart2_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    U16 i;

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
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_22, fuart2_synth_out_tbl[i].val);
            }
        }
    }
    else
    {
        clk_err("\nunsupported venpll rate %lu\n\n", rate);
        return -1;
    }
    return 0;
}

struct clk_ops sstar_fuart2_synth_out_ops = {
    .init        = hal_clk_fuart2_synth_init,
    .enable      = hal_clk_fuart2_synth_out_enable,
    .disable     = hal_clk_fuart2_synth_out_disable,
    .is_enabled  = hal_clk_fuart2_synth_out_is_enabled,
    .recalc_rate = hal_clk_fuart2_synth_out_recalc_rate,
    .round_rate  = hal_clk_fuart2_synth_out_round_rate,
    .set_rate    = hal_clk_fuart2_synth_out_set_rate,
};

static int hal_clk_ipupll_init(struct clk_hw *hw)
{
    U16 u16regval;
    u16regval = INREG16(BASE_REG_IPUPLL_PA + REG_ID_11) & (BIT8);
    if (!u16regval)
    {
        // dualos case, ipu may be enable before linux bringup
        clk_err("[%s] ipupll already init, skip\n", __func__);
        return 0;
    }

    /*
     * set ipupll to 720M
     */
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_12, 0x1088);
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_19, 0x01);
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_61, 0x0026);
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_60, 0x6666);

    /*
     * Update IPU frequency synthesizer
     */
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_62, 0x01);
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_14, 0x0000);
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_11, 0x0180);

    return 0;
}

static int hal_clk_ipupll_enable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_IPUPLL_PA + REG_ID_11, BIT8);

    return 0;
}

static void hal_clk_ipupll_disable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_IPUPLL_PA + REG_ID_11, BIT8);
}

static int hal_clk_ipupll_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_IPUPLL_PA + REG_ID_11) & (BIT8)) == 0x0000);
}

void hal_ipu_scaling_freq(IPU_FreqTable_t *pFreqTable)
{
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_12, 0x88);

    // IPU PLL VCO output divider, 0 means "CLKO_CPU=VCO/2", 1 means "CLKO_CPU=VCO/4", DO NOT change it arbitrarily.
    // reg_mipspll_en_post=0x0, It's default setting.
    // reg[103525]#4
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_12, (pFreqTable->outDiv << 8) | 0x88);

    // post divider, 1 means div2, 3 means div4, 7 means div8, f means div16
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_19, pFreqTable->postDiv);

    // IPU frequency synthesizer N.f setting
    // Format: N.f
    // How to setting?
    // According to default IPU PLL loop divider setting, PLL output = 32 x PLL input.
    // The input of IPU frequency synthesizer is 432MHz. (Default).
    // For 1200MHz PLL output, the input of PLL should be (2400/32) 75MHz.
    // The N.f setting is 432/75 x 2^19, the rounding
    OUTREG8(BASE_REG_IPUPLL_PA + REG_ID_61, pFreqTable->high);
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_60, pFreqTable->low | (pFreqTable->mid << 8));
    // Update IPU frequency synthesizer N.f setting
    OUTREG16(BASE_REG_IPUPLL_PA + REG_ID_62, 0x0001);
}

static long hal_clk_ipupll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    int           index      = 0;
    unsigned long round_rate = 0;

    for (index = 0; index < sizeof(stIpuFreqTable) / sizeof(stIpuFreqTable[0]); index++)
    {
        if (rate == stIpuFreqTable[index].freq)
        {
            round_rate = stIpuFreqTable[index].freq;
            break;
        }

        // initial value
        if (round_rate == 0)
        {
            round_rate = stIpuFreqTable[index].freq;
            continue;
        }

        if (rate < stIpuFreqTable[index].freq)
        {
            // found the nearest round up clock
            if (round_rate < rate)
            {
                round_rate = stIpuFreqTable[index].freq;
            }
            else if (round_rate > stIpuFreqTable[index].freq)
            {
                round_rate = stIpuFreqTable[index].freq;
            }
        }
        else
        {
            // found the nearest round down clock
            if (round_rate > rate)
            {
                continue;
            }
            else if (round_rate < stIpuFreqTable[index].freq)
            {
                round_rate = stIpuFreqTable[index].freq;
            }
        }
    }
    clk_dbg("round rate:%lu\n", round_rate);

    return round_rate;
}

static int hal_clk_ipupll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0, index = 0;

    for (index = 0; index < sizeof(stIpuFreqTable) / sizeof(stIpuFreqTable[0]); index++)
    {
        if (rate == stIpuFreqTable[index].freq)
        {
            hal_ipu_scaling_freq(&stIpuFreqTable[index]);
            break;
        }
    }

    if (index == sizeof(stIpuFreqTable) / sizeof(stIpuFreqTable[0]))
    {
        clk_err("\nunsupported ipupll rate %lu\n\n", rate);
    }

    return ret;
}

static unsigned long hal_clk_ipupll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    int           recalc_rate = 0;
    unsigned long clk = 0, vco = 0;
    U32           synth_set = 0, value = 0;
    u8            select_xtal = 0, post_div = 0, output_div = 0, loop_div = 0;

    // out_clk  = vco / post_div / output_div
    // vco      = clk * loop_div
    // clk      = if (select_xtal==1) 24M; else 524288 * 432 / synth_set
    //
    // loop_div   :
    //    if 12[7-6] == 0:
    //        2 * 12[5:0]
    //    else:
    //        2^12[7:6] * 12[5:0]
    //
    // output_div :
    //     (12[12] + 1)
    //
    // post_div   :
    //     18[3:0] + 1
    //
    // synth_set:
    //     60[23:0]

    synth_set   = INREG16(BASE_REG_IPUPLL_PA + REG_ID_60) + (INREG16(BASE_REG_IPUPLL_PA + REG_ID_61) << 16);
    select_xtal = INREG8(BASE_REG_IPUPLL_PA + REG_ID_11) & 0x1;
    output_div  = ((INREG16(BASE_REG_IPUPLL_PA + REG_ID_12) >> 12) + 1);
    post_div    = (INREG8(BASE_REG_IPUPLL_PA + REG_ID_19) & 0xf) + 1;

    value = INREG16(BASE_REG_IPUPLL_PA + REG_ID_12) & 0xFF;
    if ((value >> 6) == 0)
        loop_div = 2 * (value & 0x3F);
    else
        loop_div = (1 << (value >> 6)) * (value & 0x3F);

    if (select_xtal == 1)
        clk = 24000000;
    else
        clk = div64_u64(432000000llu * 524288, synth_set);

    vco         = clk * loop_div;
    recalc_rate = vco / post_div / output_div;

    clk_dbg("[%s]recalc_rate %lu \r\n", __func__, (int)recalc_rate);

    return recalc_rate;
}

struct clk_ops sstar_ipupll_ops = {
    .init        = hal_clk_ipupll_init,
    .enable      = hal_clk_ipupll_enable,
    .disable     = hal_clk_ipupll_disable,
    .is_enabled  = hal_clk_ipupll_is_enabled,
    .set_rate    = hal_clk_ipupll_set_rate,
    .round_rate  = hal_clk_ipupll_round_rate,
    .recalc_rate = hal_clk_ipupll_recalc_rate,
};

int hal_clk_nullclk_init(struct clk_hw *clk_hw)
{
    printk(KERN_DEBUG "%s ops not implemented\r\n", clk_hw_get_name(clk_hw));
    return 0;
}

struct clk_ops sstar_nullclk_ops = {
    .init = hal_clk_nullclk_init,
};

static const struct of_device_id hal_clk_complex_clk_match[] = {
    {
        .name = "CLK_cpu_pll",
        .data = &sstar_cpuclk_ops,
    },
    {
        .name = "CLK_venpll",
        .data = &sstar_venpll_ops,
    },
    {
        .name = "CLK_fuart0_synth_out",
        .data = &sstar_fuart0_synth_out_ops,
    },
    {
        .name = "CLK_fuart1_synth_out",
        .data = &sstar_fuart1_synth_out_ops,
    },
    {
        .name = "CLK_fuart2_synth_out",
        .data = &sstar_fuart2_synth_out_ops,
    },
    {
        .name = "CLK_ipupll_clk",
        .data = &sstar_ipupll_ops,
    },
    {},
};
MODULE_DEVICE_TABLE(of, hal_clk_complex_clk_match);

#ifdef CONFIG_PM_SLEEP
static const struct hal_clk_pll_info hal_clk_pll_match[] = {
    {
        .name = "CLK_fuart0_synth_out",
        .init = hal_clk_fuart0_synth_init,
    },
    {
        .name = "CLK_fuart1_synth_out",
        .init = hal_clk_fuart1_synth_init,
    },
    {
        .name = "CLK_fuart2_synth_out",
        .init = hal_clk_fuart2_synth_init,
    },
};
unsigned long cpu_freq = 0;

static int hal_complex_clk_suspend(void)
{
    return 0;
}

static void hal_complex_clk_resume(void)
{
    struct hal_clk_pll_info *ss_clk;

    list_for_each_entry(ss_clk, &hal_pll_init_list, list)
    {
        ss_clk->init(NULL);
    }

    clk_dbg("hal_complex_clk_resume\n");
}

struct syscore_ops hal_complex_clk_syscore_ops = {
    .suspend = hal_complex_clk_suspend,
    .resume  = hal_complex_clk_resume,
};
#endif

static void __init hal_clk_clk_complex_init(struct device_node *node)
{
    struct clk *               clk;
    struct clk_hw *            clk_hw       = NULL;
    struct clk_init_data       init         = {};
    const char **              parent_names = NULL;
    u32                        i;
    const struct of_device_id *match;
#ifdef CONFIG_PM_SLEEP
    struct hal_clk_pll_info *complex_clk = NULL;
    u8                       index       = 0;
#endif

    clk_dbg(" @ %s ,node_name:%s \r\n", __func__, node->name);

    match  = of_match_node(hal_clk_complex_clk_match, node);
    clk_hw = kzalloc(sizeof(struct clk_hw), GFP_KERNEL);
#ifdef CONFIG_PM_SLEEP
    complex_clk = kzalloc(sizeof(struct hal_clk_pll_info), GFP_KERNEL);
#endif

    if (!clk_hw)
        goto fail;

    clk_hw->init = &init;
    init.name    = node->name;

    if (match && match->data)
        init.ops = match->data;
    else
        init.ops = &sstar_nullclk_ops;

    init.num_parents = of_clk_get_parent_count(node);
    if (init.num_parents < 1)
    {
        clk_err("[%s] %s have no parent\n", __func__, node->name);
        goto fail;
    }
    else
    {
        parent_names = kzalloc(sizeof(char *) * init.num_parents, GFP_KERNEL);
        clk_dbg(" @parent_names 0x%lx \r\n", (long unsigned int)parent_names);
        if (!parent_names)
            goto fail;

        for (i = 0; i < init.num_parents; i++)
        {
            parent_names[i] = of_clk_get_parent_name(node, i);
        }

        init.parent_names = parent_names;
    }
    clk = clk_register(NULL, clk_hw);
    if (IS_ERR(clk))
    {
        clk_err("[%s] Fail to register %s\n", __func__, node->name);
        goto fail;
    }
    else
    {
        clk_dbg("[%s] %s register success\n", __func__, node->name);
    }
    of_clk_add_provider(node, of_clk_src_simple_get, clk);
    clk_register_clkdev(clk, node->name, NULL);

#ifdef CONFIG_PM_SLEEP
    complex_clk->name = node->name;
    for (index = 0; index < (sizeof(hal_clk_pll_match) / sizeof(struct hal_clk_pll_info)); index++)
    {
        if (!strcmp(node->name, hal_clk_pll_match[index].name))
        {
            complex_clk->init = hal_clk_pll_match[index].init;
            INIT_LIST_HEAD(&complex_clk->list);
            list_add(&complex_clk->list, &hal_pll_init_list);
            break;
        }
    }

    if (!_is_syscore_register)
    {
        register_syscore_ops(&hal_complex_clk_syscore_ops);
        _is_syscore_register = 1;
    }
#endif

    kfree(parent_names);
    return;

fail:
    kfree(parent_names);
    kfree(clk_hw);
}

CLK_OF_DECLARE(hal_clk_clk_complex, "sstar,complex-clock", hal_clk_clk_complex_init);
