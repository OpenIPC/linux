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

static int hal_clk_pm_timer4_enable(struct clk_hw *hw)
{
    SETREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT0);

    return 0;
}

static void hal_clk_pm_timer4_disable(struct clk_hw *hw)
{
    CLRREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT0);
}

struct clk_ops sstar_pm_timer4_ops = {
    .enable  = hal_clk_pm_timer4_enable,
    .disable = hal_clk_pm_timer4_disable,
};

static int hal_clk_pm_timer5_enable(struct clk_hw *hw)
{
    SETREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT1);

    return 0;
}

static void hal_clk_pm_timer5_disable(struct clk_hw *hw)
{
    CLRREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT1);
}

struct clk_ops sstar_pm_timer5_ops = {
    .enable  = hal_clk_pm_timer5_enable,
    .disable = hal_clk_pm_timer5_disable,
};

static int hal_clk_pm_timer6_enable(struct clk_hw *hw)
{
    SETREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT2);

    return 0;
}

static void hal_clk_pm_timer6_disable(struct clk_hw *hw)
{
    CLRREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT2);
}

struct clk_ops sstar_pm_timer6_ops = {
    .enable  = hal_clk_pm_timer6_enable,
    .disable = hal_clk_pm_timer6_disable,
};

static int hal_clk_pm_timer7_enable(struct clk_hw *hw)
{
    SETREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT3);

    return 0;
}

static void hal_clk_pm_timer7_disable(struct clk_hw *hw)
{
    CLRREG8(BASE_REG_PMSLEEP_PA + REG_ID_33, BIT3);
}

struct clk_ops sstar_pm_timer7_ops = {
    .enable  = hal_clk_pm_timer7_enable,
    .disable = hal_clk_pm_timer7_disable,
};

static int hal_clk_fuart_synth_init(struct clk_hw *hw)
{
    /*
     * disable reset
     */
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_35, 0x1200);

    return 0;
}

static int hal_clk_fuart_synth_out_enable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT8);
    return 0;
}

static void hal_clk_fuart_synth_out_disable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_34, BIT8);
}

static int hal_clk_fuart_synth_out_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_34) & (0x300)) == 0x0300);
}

static unsigned long hal_clk_fuart_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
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

static long hal_clk_fuart_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    U16 i;
    for (i = 0; i < sizeof(fuart_synth_out_tbl) / sizeof(hal_clk_fuart_tbl); i++)
    {
        if (rate <= fuart_synth_out_tbl[i].frequency)
        {
            return fuart_synth_out_tbl[i].frequency;
        }
    }
    return 216000000;
}

static int hal_clk_fuart_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    U16 i;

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
        clk_err("\nunsupported venpll rate %lu\n\n", rate);
        return -1;
    }
    return 0;
}

struct clk_ops sstar_fuart_synth_out_ops = {
    .init        = hal_clk_fuart_synth_init,
    .enable      = hal_clk_fuart_synth_out_enable,
    .disable     = hal_clk_fuart_synth_out_disable,
    .is_enabled  = hal_clk_fuart_synth_out_is_enabled,
    .recalc_rate = hal_clk_fuart_synth_out_recalc_rate,
    .round_rate  = hal_clk_fuart_synth_out_round_rate,
    .set_rate    = hal_clk_fuart_synth_out_set_rate,
};

static int hal_clk_fuart0_synth_init(struct clk_hw *hw)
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

static int hal_clk_fuart0_synth_out_enable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_2D, BIT8);
    return 0;
}

static void hal_clk_fuart0_synth_out_disable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_2D, BIT8);
}

static int hal_clk_fuart0_synth_out_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_2D) & (0x300)) == 0x0300);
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
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_2E, fuart0_synth_out_tbl[i].val);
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
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_3A, BIT9);

    /*
     * set rate to 192M
     */
    OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_3B, 0x1200);

    return 0;
}

static int hal_clk_fuart1_synth_out_enable(struct clk_hw *hw)
{
    SETREG16(BASE_REG_CLKGEN_PA + REG_ID_3A, BIT8);
    return 0;
}

static void hal_clk_fuart1_synth_out_disable(struct clk_hw *hw)
{
    CLRREG16(BASE_REG_CLKGEN_PA + REG_ID_3A, BIT8);
}

static int hal_clk_fuart1_synth_out_is_enabled(struct clk_hw *hw)
{
    return ((INREG16(BASE_REG_CLKGEN_PA + REG_ID_3A) & (0x300)) == 0x0300);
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
                OUTREG16(BASE_REG_CLKGEN_PA + REG_ID_3B, fuart1_synth_out_tbl[i].val);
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
        .name = "CLK_pm_timer4",
        .data = &sstar_pm_timer4_ops,
    },
    {
        .name = "CLK_pm_timer5",
        .data = &sstar_pm_timer5_ops,
    },
    {
        .name = "CLK_pm_timer6",
        .data = &sstar_pm_timer6_ops,
    },
    {
        .name = "CLK_pm_timer7",
        .data = &sstar_pm_timer7_ops,
    },
    {
        .name = "CLK_fuart_synth_out",
        .data = &sstar_fuart_synth_out_ops,
    },
    {
        .name = "CLK_fuart0_synth_out",
        .data = &sstar_fuart0_synth_out_ops,
    },
    {
        .name = "CLK_fuart1_synth_out",
        .data = &sstar_fuart1_synth_out_ops,
    },
    {},
};
MODULE_DEVICE_TABLE(of, hal_clk_complex_clk_match);

#ifdef CONFIG_PM_SLEEP
static const struct hal_clk_pll_info hal_clk_pll_match[] = {};

static int hal_complex_clk_suspend(void)
{
    clk_dbg("hal_complex_clk_suspend\n");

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
