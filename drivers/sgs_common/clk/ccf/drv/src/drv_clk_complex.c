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

#include <linux/kernel.h>
#include <linux/clkdev.h>
#include <linux/clk-provider.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/version.h>
#include <hal_clk_complex.h>
#ifdef CONFIG_PM_SLEEP
#include <linux/syscore_ops.h>
#endif

#ifdef CONFIG_PM_SLEEP
static u8 _is_syscore_register = 0;

static LIST_HEAD(drv_pll_init_list);
#endif

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_cpupll_init(struct clk_hw *clk_hw)
{
    int ret = 0;

    hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return ret;
}
#else
static void drv_clk_cpupll_init(struct clk_hw *clk_hw)
{
    hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_cpupll_is_enabled(struct clk_hw *hw)
{
    int ret = 0;

    ret = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);

    return ret;
}

static long drv_clk_cpupll_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_cpupll_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    pr_debug("[%s] = %lu\n", __func__, rate);

    ret = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_SET_RATE, rate);

    return ret;
}

static unsigned long drv_clk_cpupll_recalc_rate(struct clk_hw *clk_hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_cpu_cfg(HAL_CLK_CPUPLL, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu\n", __func__, rate);

    return rate;
}

struct clk_ops sgs_cpupll_ops = {
    .init        = drv_clk_cpupll_init,
    .is_enabled  = drv_clk_cpupll_is_enabled,
    .round_rate  = drv_clk_cpupll_round_rate,
    .set_rate    = drv_clk_cpupll_set_rate,
    .recalc_rate = drv_clk_cpupll_recalc_rate,
};

static int drv_clk_cpupll_37p125m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_cpu_cfg(HAL_CLK_CPUPLL_37P125, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_cpupll_37p125m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_cpu_cfg(HAL_CLK_CPUPLL_37P125, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_cpupll_37p125m_ops = {
    .is_enabled  = drv_clk_cpupll_37p125m_is_enabled,
    .recalc_rate = drv_clk_cpupll_37p125m_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_ipupll_init(struct clk_hw *hw)
{
    int ret = 0;

    ret = hal_clk_ipupll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (ret)
    {
        // dualos case, ipu may be enable before linux bringup
        pr_err("[%s] ipupll already init, skip\n", __func__);
    }
    return 0;
}
#else
static void drv_clk_ipupll_init(struct clk_hw *hw)
{
    int ret = 0;

    ret = hal_clk_ipupll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (ret)
    {
        // dualos case, ipu may be enable before linux bringup
        pr_err("[%s] ipupll already init, skip\n", __func__);
    }
}
#endif

static int drv_clk_ipupll_enable(struct clk_hw *hw)
{
    hal_clk_ipupll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_ipupll_disable(struct clk_hw *hw)
{
    hal_clk_ipupll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_ipupll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_ipupll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_ipupll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_ipupll_cfg(HAL_CLK_COMP_ROUND, rate);

    pr_debug("[%s] = %lu\n", __func__, round_rate);

    return round_rate;
}

static int drv_clk_ipupll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_ipupll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported ipupll rate %lu\n\n", rate);
    }
    return ret;
}

static unsigned long drv_clk_ipupll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_ipupll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_ipupll_ops = {
    .init        = drv_clk_ipupll_init,
    .enable      = drv_clk_ipupll_enable,
    .disable     = drv_clk_ipupll_disable,
    .is_enabled  = drv_clk_ipupll_is_enabled,
    .set_rate    = drv_clk_ipupll_set_rate,
    .round_rate  = drv_clk_ipupll_round_rate,
    .recalc_rate = drv_clk_ipupll_recalc_rate,
};

static int drv_clk_miupll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_miupll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_miupll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_miupll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_miupll_ops = {
    .is_enabled  = drv_clk_miupll_is_enabled,
    .recalc_rate = drv_clk_miupll_recalc_rate,
};

static int drv_clk_upll_960m_enable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_upll_960m_disable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_upll_960m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_upll_960m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_960, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_upll_960m_ops = {
    .enable      = drv_clk_upll_960m_enable,
    .disable     = drv_clk_upll_960m_disable,
    .is_enabled  = drv_clk_upll_960m_is_enabled,
    .recalc_rate = drv_clk_upll_960m_recalc_rate,
};

static int drv_clk_upll_480m_enable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_upll_480m_disable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_upll_480m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_upll_480m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_480, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_upll_480m_ops = {
    .enable      = drv_clk_upll_480m_enable,
    .disable     = drv_clk_upll_480m_disable,
    .is_enabled  = drv_clk_upll_480m_is_enabled,
    .recalc_rate = drv_clk_upll_480m_recalc_rate,
};

static int drv_clk_upll_384m_enable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_upll_384m_disable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_upll_384m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_upll_384m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_384, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_upll_384m_ops = {
    .enable      = drv_clk_upll_384m_enable,
    .disable     = drv_clk_upll_384m_disable,
    .is_enabled  = drv_clk_upll_384m_is_enabled,
    .recalc_rate = drv_clk_upll_384m_recalc_rate,
};

static int drv_clk_upll_320m_enable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_upll_320m_disable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_upll_320m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_upll_320m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_320, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_upll_320m_ops = {
    .enable      = drv_clk_upll_320m_enable,
    .disable     = drv_clk_upll_320m_disable,
    .is_enabled  = drv_clk_upll_320m_is_enabled,
    .recalc_rate = drv_clk_upll_320m_recalc_rate,
};

static int drv_clk_upll_48m_enable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_upll_48m_disable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_upll_48m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_upll_48m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_48, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_upll_48m_ops = {
    .enable      = drv_clk_upll_48m_enable,
    .disable     = drv_clk_upll_48m_disable,
    .is_enabled  = drv_clk_upll_48m_is_enabled,
    .recalc_rate = drv_clk_upll_48m_recalc_rate,
};

static int drv_clk_upll_20m_enable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_upll_20m_disable(struct clk_hw *hw)
{
    hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_upll_20m_is_enabled(struct clk_hw *hw)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_upll_20m_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return hal_clk_upll_cfg(HAL_CLK_UPLL_20, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_upll_20m_ops = {
    .enable      = drv_clk_upll_20m_enable,
    .disable     = drv_clk_upll_20m_disable,
    .is_enabled  = drv_clk_upll_20m_is_enabled,
    .recalc_rate = drv_clk_upll_20m_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_disppll_init(struct clk_hw *hw)
{
    int ret;

    ret = hal_clk_disppll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (ret)
    {
        pr_err("[%s] disppll already init, skip\n", __func__);
    }
    return 0;
}
#else
static void drv_clk_disppll_init(struct clk_hw *hw)
{
    int ret;

    ret = hal_clk_disppll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (ret)
    {
        pr_err("[%s] disppll already init, skip\n", __func__);
    }
}
#endif

static int drv_clk_disppll_enable(struct clk_hw *hw)
{
    hal_clk_disppll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    return 0;
}

static void drv_clk_disppll_disable(struct clk_hw *hw)
{
    hal_clk_disppll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_disppll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_disppll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_disppll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_disppll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_disppll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_disppll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("[%s] fail to set rate: %ld\n", __func__, rate);
    }

    return ret;
}

static unsigned long drv_clk_disppll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_disppll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return recalc_rate;
}

struct clk_ops sgs_disppll_ops = {
    .init        = drv_clk_disppll_init,
    .enable      = drv_clk_disppll_enable,
    .disable     = drv_clk_disppll_disable,
    .is_enabled  = drv_clk_disppll_is_enabled,
    .round_rate  = drv_clk_disppll_round_rate,
    .set_rate    = drv_clk_disppll_set_rate,
    .recalc_rate = drv_clk_disppll_recalc_rate,
};

static int drv_clk_rtcpll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_rtcpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_rtcpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    int recalc_rate = hal_clk_rtcpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return recalc_rate;
}

struct clk_ops sgs_rtcpll_ops = {
    .is_enabled  = drv_clk_rtcpll_is_enabled,
    .recalc_rate = drv_clk_rtcpll_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_spipll_init(struct clk_hw *hw)
{
    hal_clk_spipll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_spipll_init(struct clk_hw *hw)
{
    hal_clk_spipll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_spipll_enable(struct clk_hw *hw)
{
    hal_clk_spipll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_spipll_disable(struct clk_hw *hw)
{
    hal_clk_spipll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_spipll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_spipll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_spipll_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_spipll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_spipll_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_spipll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported spipll rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_spipll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_spipll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_spipll_ops = {
    .init        = drv_clk_spipll_init,
    .enable      = drv_clk_spipll_enable,
    .disable     = drv_clk_spipll_disable,
    .is_enabled  = drv_clk_spipll_is_enabled,
    .round_rate  = drv_clk_spipll_round_rate,
    .set_rate    = drv_clk_spipll_set_rate,
    .recalc_rate = drv_clk_spipll_recalc_rate,
};

static int drv_clk_pm_timer4_enable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER4, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static int drv_clk_pm_timer4_is_enabled(struct clk_hw *hw)
{
    return hal_clk_timer_cfg(HAL_CLK_TIMER4, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static void drv_clk_pm_timer4_disable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER4, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_pm_timer4_ops = {
    .enable     = drv_clk_pm_timer4_enable,
    .is_enabled = drv_clk_pm_timer4_is_enabled,
    .disable    = drv_clk_pm_timer4_disable,
};

static int drv_clk_pm_timer5_enable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER5, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static int drv_clk_pm_timer5_is_enabled(struct clk_hw *hw)
{
    return hal_clk_timer_cfg(HAL_CLK_TIMER5, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static void drv_clk_pm_timer5_disable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER5, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_pm_timer5_ops = {
    .enable     = drv_clk_pm_timer5_enable,
    .is_enabled = drv_clk_pm_timer5_is_enabled,
    .disable    = drv_clk_pm_timer5_disable,
};

static int drv_clk_pm_timer6_enable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER6, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static int drv_clk_pm_timer6_is_enabled(struct clk_hw *hw)
{
    return hal_clk_timer_cfg(HAL_CLK_TIMER6, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static void drv_clk_pm_timer6_disable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER6, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_pm_timer6_ops = {
    .enable     = drv_clk_pm_timer6_enable,
    .is_enabled = drv_clk_pm_timer6_is_enabled,
    .disable    = drv_clk_pm_timer6_disable,
};

static int drv_clk_pm_timer7_enable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER7, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static int drv_clk_pm_timer7_is_enabled(struct clk_hw *hw)
{
    return hal_clk_timer_cfg(HAL_CLK_TIMER7, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static void drv_clk_pm_timer7_disable(struct clk_hw *hw)
{
    hal_clk_timer_cfg(HAL_CLK_TIMER7, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_pm_timer7_ops = {
    .enable     = drv_clk_pm_timer7_enable,
    .is_enabled = drv_clk_pm_timer7_is_enabled,
    .disable    = drv_clk_pm_timer7_disable,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    int round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart_synth_out_ops = {
    .init        = drv_clk_fuart_synth_init,
    .enable      = drv_clk_fuart_synth_out_enable,
    .disable     = drv_clk_fuart_synth_out_disable,
    .is_enabled  = drv_clk_fuart_synth_out_is_enabled,
    .round_rate  = drv_clk_fuart_synth_out_round_rate,
    .set_rate    = drv_clk_fuart_synth_out_set_rate,
    .recalc_rate = drv_clk_fuart_synth_out_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart0_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart0_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart0_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart0_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart0_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart0_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    int round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart0_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart0_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART0, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart0_synth_out_ops = {
    .init        = drv_clk_fuart0_synth_init,
    .enable      = drv_clk_fuart0_synth_out_enable,
    .disable     = drv_clk_fuart0_synth_out_disable,
    .is_enabled  = drv_clk_fuart0_synth_out_is_enabled,
    .set_rate    = drv_clk_fuart0_synth_out_set_rate,
    .recalc_rate = drv_clk_fuart0_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart0_synth_out_round_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart1_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart1_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart1_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart1_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart1_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart1_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart1_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart1_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART1, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart1_synth_out_ops = {
    .init        = drv_clk_fuart1_synth_init,
    .enable      = drv_clk_fuart1_synth_out_enable,
    .disable     = drv_clk_fuart1_synth_out_disable,
    .is_enabled  = drv_clk_fuart1_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart1_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart1_synth_out_round_rate,
    .set_rate    = drv_clk_fuart1_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart2_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart2_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart2_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart2_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart2_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart2_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart2_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart2_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART2, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart2_synth_out_ops = {
    .init        = drv_clk_fuart2_synth_init,
    .enable      = drv_clk_fuart2_synth_out_enable,
    .disable     = drv_clk_fuart2_synth_out_disable,
    .is_enabled  = drv_clk_fuart2_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart2_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart2_synth_out_round_rate,
    .set_rate    = drv_clk_fuart2_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart3_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart3_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart3_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart3_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart3_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart3_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart3_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart3_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART3, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart3_synth_out_ops = {
    .init        = drv_clk_fuart3_synth_init,
    .enable      = drv_clk_fuart3_synth_out_enable,
    .disable     = drv_clk_fuart3_synth_out_disable,
    .is_enabled  = drv_clk_fuart3_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart3_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart3_synth_out_round_rate,
    .set_rate    = drv_clk_fuart3_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart4_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart4_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart4_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart4_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart4_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart4_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart4_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart4_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART4, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart4_synth_out_ops = {
    .init        = drv_clk_fuart4_synth_init,
    .enable      = drv_clk_fuart4_synth_out_enable,
    .disable     = drv_clk_fuart4_synth_out_disable,
    .is_enabled  = drv_clk_fuart4_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart4_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart4_synth_out_round_rate,
    .set_rate    = drv_clk_fuart4_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart5_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart5_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart5_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart5_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart5_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart5_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart5_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart5_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART5, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart5_synth_out_ops = {
    .init        = drv_clk_fuart5_synth_init,
    .enable      = drv_clk_fuart5_synth_out_enable,
    .disable     = drv_clk_fuart5_synth_out_disable,
    .is_enabled  = drv_clk_fuart5_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart5_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart5_synth_out_round_rate,
    .set_rate    = drv_clk_fuart5_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart6_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart6_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart6_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart6_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart6_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart6_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart6_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart6_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART6, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart6_synth_out_ops = {
    .init        = drv_clk_fuart6_synth_init,
    .enable      = drv_clk_fuart6_synth_out_enable,
    .disable     = drv_clk_fuart6_synth_out_disable,
    .is_enabled  = drv_clk_fuart6_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart6_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart6_synth_out_round_rate,
    .set_rate    = drv_clk_fuart6_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart7_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart7_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart7_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart7_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart7_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart7_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart7_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart0 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart7_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART7, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart7_synth_out_ops = {
    .init        = drv_clk_fuart7_synth_init,
    .enable      = drv_clk_fuart7_synth_out_enable,
    .disable     = drv_clk_fuart7_synth_out_disable,
    .is_enabled  = drv_clk_fuart7_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart7_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart7_synth_out_round_rate,
    .set_rate    = drv_clk_fuart7_synth_out_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_fuart8_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_fuart8_synth_init(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_fuart8_synth_out_enable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_fuart8_synth_out_disable(struct clk_hw *hw)
{
    hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_fuart8_synth_out_is_enabled(struct clk_hw *hw)
{
    return hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_fuart8_synth_out_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_fuart8_synth_out_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported fuart8 synth out rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_fuart8_synth_out_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long rate;

    rate = hal_clk_uart_cfg(HAL_CLK_FUART8, HAL_CLK_COMP_RECALC_RATE, parent_rate);

    return rate;
}

struct clk_ops sgs_fuart8_synth_out_ops = {
    .init        = drv_clk_fuart8_synth_init,
    .enable      = drv_clk_fuart8_synth_out_enable,
    .disable     = drv_clk_fuart8_synth_out_disable,
    .is_enabled  = drv_clk_fuart8_synth_out_is_enabled,
    .recalc_rate = drv_clk_fuart8_synth_out_recalc_rate,
    .round_rate  = drv_clk_fuart8_synth_out_round_rate,
    .set_rate    = drv_clk_fuart8_synth_out_set_rate,
};

static int drv_clk_venpll_enable(struct clk_hw *hw)
{
    hal_clk_venpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_venpll_disable(struct clk_hw *hw)
{
    hal_clk_venpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_venpll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_venpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_venpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    int recalc_rate = 0;

    recalc_rate = hal_clk_venpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s]recalc_rate %d \r\n", __func__, (int)recalc_rate);

    return recalc_rate;
}

static long drv_clk_venpll_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_venpll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_venpll_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_venpll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("\nunsupported venpll rate %lu\n\n", rate);
    }

    return ret;
}

struct clk_ops sgs_venpll_ops = {
    .enable      = drv_clk_venpll_enable,
    .disable     = drv_clk_venpll_disable,
    .is_enabled  = drv_clk_venpll_is_enabled,
    .round_rate  = drv_clk_venpll_round_rate,
    .recalc_rate = drv_clk_venpll_recalc_rate,
    .set_rate    = drv_clk_venpll_set_rate,
};

static int drv_clk_riscvpll_enable(struct clk_hw *hw)
{
    hal_clk_riscvpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_riscvpll_disable(struct clk_hw *hw)
{
    hal_clk_riscvpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_riscvpll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_riscvpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_riscvpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    int recalc_rate = 0;

    recalc_rate = hal_clk_riscvpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return recalc_rate;
}

static long drv_clk_riscvpll_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_riscvpll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_riscvpll_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_riscvpll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("\nunsupported venpll rate %lu\n\n", rate);
    }

    return ret;
}

struct clk_ops sgs_riscvpll_ops = {
    .enable      = drv_clk_riscvpll_enable,
    .disable     = drv_clk_riscvpll_disable,
    .is_enabled  = drv_clk_riscvpll_is_enabled,
    .round_rate  = drv_clk_riscvpll_round_rate,
    .recalc_rate = drv_clk_riscvpll_recalc_rate,
    .set_rate    = drv_clk_riscvpll_set_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_gmacpll_init(struct clk_hw *hw)
{
    hal_clk_gmacpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_gmacpll_init(struct clk_hw *hw)
{
    hal_clk_gmacpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_gmacpll_enable(struct clk_hw *hw)
{
    hal_clk_gmacpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_gmacpll_disable(struct clk_hw *hw)
{
    hal_clk_gmacpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_gmacpll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_gmacpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static unsigned long drv_clk_gmacpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long ret = 0;

    ret = hal_clk_gmacpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return ret;
}

struct clk_ops sgs_gmacpll_ops = {
    .init        = drv_clk_gmacpll_init,
    .enable      = drv_clk_gmacpll_enable,
    .disable     = drv_clk_gmacpll_disable,
    .is_enabled  = drv_clk_gmacpll_is_enabled,
    .recalc_rate = drv_clk_gmacpll_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_bachpll_init(struct clk_hw *hw)
{
    hal_clk_bachpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_bachpll_init(struct clk_hw *hw)
{
    hal_clk_bachpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_bachpll_enable(struct clk_hw *hw)
{
    hal_clk_bachpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    return 0;
}

static void drv_clk_bachpll_disable(struct clk_hw *hw)
{
    hal_clk_bachpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_bachpll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_bachpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_bachpll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_bachpll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    return ret;
}

static long drv_clk_bachpll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_bachpll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static unsigned long drv_clk_bachpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long ret = 0;

    ret = hal_clk_bachpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return ret;
}

struct clk_ops sgs_bachpll_ops = {
    .init        = drv_clk_bachpll_init,
    .enable      = drv_clk_bachpll_enable,
    .disable     = drv_clk_bachpll_disable,
    .is_enabled  = drv_clk_bachpll_is_enabled,
    .set_rate    = drv_clk_bachpll_set_rate,
    .round_rate  = drv_clk_bachpll_round_rate,
    .recalc_rate = drv_clk_bachpll_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_isppll_init(struct clk_hw *hw)
{
    int ret = 0;

    ret = hal_clk_isppll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (ret)
    {
        // dualos case, isp may be enable before linux bringup
        pr_err("[%s] isppll already init, skip\n", __func__);
    }
    return 0;
}
#else
static void drv_clk_isppll_init(struct clk_hw *hw)
{
    int ret = 0;

    ret = hal_clk_isppll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    if (ret)
    {
        // dualos case, isp may be enable before linux bringup
        pr_err("[%s] isppll already init, skip\n", __func__);
    }
}
#endif

static int drv_clk_isppll_enable(struct clk_hw *hw)
{
    hal_clk_isppll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_isppll_disable(struct clk_hw *hw)
{
    hal_clk_isppll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_isppll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_isppll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_isppll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_isppll_cfg(HAL_CLK_COMP_ROUND, rate);

    pr_debug("[%s] = %lu\n", __func__, round_rate);

    return round_rate;
}

static int drv_clk_isppll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_isppll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported isppll rate %lu\n\n", rate);
    }
    return ret;
}

static unsigned long drv_clk_isppll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_isppll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_isppll_ops = {
    .init        = drv_clk_isppll_init,
    .enable      = drv_clk_isppll_enable,
    .disable     = drv_clk_isppll_disable,
    .is_enabled  = drv_clk_isppll_is_enabled,
    .set_rate    = drv_clk_isppll_set_rate,
    .round_rate  = drv_clk_isppll_round_rate,
    .recalc_rate = drv_clk_isppll_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_sdpll_init(struct clk_hw *hw)
{
    hal_clk_sdpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_sdpll_init(struct clk_hw *hw)
{
    hal_clk_sdpll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_sdpll_enable(struct clk_hw *hw)
{
    hal_clk_sdpll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_sdpll_disable(struct clk_hw *hw)
{
    hal_clk_sdpll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_sdpll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_sdpll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_sdpll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_sdpll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_sdpll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_sdpll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    return ret;
}

static unsigned long drv_clk_sdpll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_sdpll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_sdpll_ops = {
    .init        = drv_clk_sdpll_init,
    .enable      = drv_clk_sdpll_enable,
    .disable     = drv_clk_sdpll_disable,
    .is_enabled  = drv_clk_sdpll_is_enabled,
    .set_rate    = drv_clk_sdpll_set_rate,
    .round_rate  = drv_clk_sdpll_round_rate,
    .recalc_rate = drv_clk_sdpll_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_emmcpll1_init(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_emmcpll1_init(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_emmcpll1_enable(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_emmcpll1_disable(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_emmcpll1_is_enabled(struct clk_hw *hw)
{
    return hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_emmcpll1_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_emmcpll1_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_SET_RATE, rate);

    return ret;
}

static unsigned long drv_clk_emmcpll1_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL1, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_emmcpll1_ops = {
    .init        = drv_clk_emmcpll1_init,
    .enable      = drv_clk_emmcpll1_enable,
    .disable     = drv_clk_emmcpll1_disable,
    .is_enabled  = drv_clk_emmcpll1_is_enabled,
    .set_rate    = drv_clk_emmcpll1_set_rate,
    .round_rate  = drv_clk_emmcpll1_round_rate,
    .recalc_rate = drv_clk_emmcpll1_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_emmcpll2_init(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_emmcpll2_init(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_emmcpll2_enable(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_emmcpll2_disable(struct clk_hw *hw)
{
    hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_emmcpll2_is_enabled(struct clk_hw *hw)
{
    return hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_emmcpll2_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_emmcpll2_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_SET_RATE, rate);

    return ret;
}

static unsigned long drv_clk_emmcpll2_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_emmcpll_cfg(HAL_CLK_EMMCPLL2, HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_emmcpll2_ops = {
    .init        = drv_clk_emmcpll2_init,
    .enable      = drv_clk_emmcpll2_enable,
    .disable     = drv_clk_emmcpll2_disable,
    .is_enabled  = drv_clk_emmcpll2_is_enabled,
    .set_rate    = drv_clk_emmcpll2_set_rate,
    .round_rate  = drv_clk_emmcpll2_round_rate,
    .recalc_rate = drv_clk_emmcpll2_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_aupll_init(struct clk_hw *hw)
{
    int ret = 0;

    ret = hal_clk_aupll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return ret;
}
#else
static void drv_clk_aupll_init(struct clk_hw *hw)
{
    hal_clk_aupll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_aupll_enable(struct clk_hw *hw)
{
    hal_clk_aupll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);
    return 0;
}

static void drv_clk_aupll_disable(struct clk_hw *hw)
{
    hal_clk_aupll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_aupll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_aupll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_aupll_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = 0;

    ret = hal_clk_aupll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    return ret;
}

static long drv_clk_aupll_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    long round_rate = 0;

    round_rate = hal_clk_aupll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static unsigned long drv_clk_aupll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long ret = 0;

    ret = hal_clk_aupll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    return ret;
}

struct clk_ops sgs_aupll_ops = {
    .init        = drv_clk_aupll_init,
    .enable      = drv_clk_aupll_enable,
    .disable     = drv_clk_aupll_disable,
    .is_enabled  = drv_clk_aupll_is_enabled,
    .set_rate    = drv_clk_aupll_set_rate,
    .round_rate  = drv_clk_aupll_round_rate,
    .recalc_rate = drv_clk_aupll_recalc_rate,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_qspipll_init(struct clk_hw *hw)
{
    hal_clk_qspipll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);

    return 0;
}
#else
static void drv_clk_qspipll_init(struct clk_hw *hw)
{
    hal_clk_qspipll_cfg(HAL_CLK_COMP_INIT, HAL_CLK_COMP_NA);
}
#endif

static int drv_clk_qspipll_enable(struct clk_hw *hw)
{
    hal_clk_qspipll_cfg(HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_qspipll_disable(struct clk_hw *hw)
{
    hal_clk_qspipll_cfg(HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

static int drv_clk_qspipll_is_enabled(struct clk_hw *hw)
{
    return hal_clk_qspipll_cfg(HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

static long drv_clk_qspipll_round_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long round_rate = 0;

    round_rate = hal_clk_qspipll_cfg(HAL_CLK_COMP_ROUND, rate);

    return round_rate;
}

static int drv_clk_qspipll_set_rate(struct clk_hw *clk_hw, unsigned long rate, unsigned long parent_rate)
{
    int ret = hal_clk_qspipll_cfg(HAL_CLK_COMP_SET_RATE, rate);

    if (ret)
    {
        pr_err("unsupported spipll rate %lu\n", rate);
    }

    return ret;
}

static unsigned long drv_clk_qspipll_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    unsigned long recalc_rate = 0;

    recalc_rate = hal_clk_qspipll_cfg(HAL_CLK_COMP_RECALC_RATE, HAL_CLK_COMP_NA);

    pr_debug("[%s] = %lu \r\n", __func__, recalc_rate);

    return recalc_rate;
}

struct clk_ops sgs_qspipll_ops = {
    .init        = drv_clk_qspipll_init,
    .enable      = drv_clk_qspipll_enable,
    .disable     = drv_clk_qspipll_disable,
    .is_enabled  = drv_clk_qspipll_is_enabled,
    .round_rate  = drv_clk_qspipll_round_rate,
    .set_rate    = drv_clk_qspipll_set_rate,
    .recalc_rate = drv_clk_qspipll_recalc_rate,
};

static int drv_clk_mtcmos_lpc2_enable(struct clk_hw *hw)
{
    hal_clk_mtcmos_cfg(HAL_CLK_LPC2, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_mtcmos_lpc2_disable(struct clk_hw *hw)
{
    hal_clk_mtcmos_cfg(HAL_CLK_LPC2, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_mtcmos_lpc2_ops = {
    .enable  = drv_clk_mtcmos_lpc2_enable,
    .disable = drv_clk_mtcmos_lpc2_disable,
};

static int drv_clk_mtcmos_usb_enable(struct clk_hw *hw)
{
    hal_clk_mtcmos_cfg(HAL_CLK_USB, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    return 0;
}

static void drv_clk_mtcmos_usb_disable(struct clk_hw *hw)
{
    hal_clk_mtcmos_cfg(HAL_CLK_USB, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_mtcmos_usb_ops = {
    .enable  = drv_clk_mtcmos_usb_enable,
    .disable = drv_clk_mtcmos_usb_disable,
};

static int drv_clk_mtcmos_isp_enable(struct clk_hw *hw)
{
    int ret;

    ret = hal_clk_mtcmos_cfg(HAL_CLK_ISP, HAL_CLK_COMP_EN, HAL_CLK_COMP_NA);

    if (ret)
    {
        pr_debug("[%s] clk_mtcmos_isp already enabled!\n", __FUNCTION__);
    }

    return 0;
}

static void drv_clk_mtcmos_isp_disable(struct clk_hw *hw)
{
    int ret;

    ret = hal_clk_mtcmos_cfg(HAL_CLK_ISP, HAL_CLK_COMP_DIS_EN, HAL_CLK_COMP_NA);

    if (ret)
    {
        pr_debug("[%s] clk_mtcmos_isp already disabled!\n", __FUNCTION__);
    }
}

static int drv_clk_mtcmos_isp_is_enabled(struct clk_hw *hw)
{
    return hal_clk_mtcmos_cfg(HAL_CLK_ISP, HAL_CLK_COMP_IS_EN, HAL_CLK_COMP_NA);
}

struct clk_ops sgs_mtcmos_isp_ops = {
    .enable     = drv_clk_mtcmos_isp_enable,
    .disable    = drv_clk_mtcmos_isp_disable,
    .is_enabled = drv_clk_mtcmos_isp_is_enabled,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int drv_clk_nullclk_init(struct clk_hw *clk_hw)
{
    pr_info(KERN_DEBUG "%s ops not implemented\r\n", clk_hw_get_name(clk_hw));
    return 0;
}
#else
static void drv_clk_nullclk_init(struct clk_hw *clk_hw)
{
    pr_info(KERN_DEBUG "%s ops not implemented\r\n", clk_hw_get_name(clk_hw));
}
#endif

struct clk_ops sgs_nullclk_ops = {
    .init = drv_clk_nullclk_init,
};

static const struct of_device_id drv_clk_complex_match[] = {
    {
        .name = "CLK_cpu_pll",
        .data = &sgs_cpupll_ops,
    },
    {
        .name = "CLK_cpupll_37p125m",
        .data = &sgs_cpupll_37p125m_ops,
    },
    {
        .name = "CLK_ipupll_clk",
        .data = &sgs_ipupll_ops,
    },
    {
        .name = "CLK_miupll_clk",
        .data = &sgs_miupll_ops,
    },
    {
        .name = "CLK_rtcpll_clk",
        .data = &sgs_rtcpll_ops,
    },
    {
        .name = "CLK_upll_960m",
        .data = &sgs_upll_960m_ops,
    },
    {
        .name = "CLK_upll_480m",
        .data = &sgs_upll_480m_ops,
    },
    {
        .name = "CLK_upll_384m",
        .data = &sgs_upll_384m_ops,
    },
    {
        .name = "CLK_upll_320m",
        .data = &sgs_upll_320m_ops,
    },
    {
        .name = "CLK_upll_48m",
        .data = &sgs_upll_48m_ops,
    },
    {
        .name = "CLK_upll_20m",
        .data = &sgs_upll_20m_ops,
    },
    {
        .name = "CLK_disppll_clk",
        .data = &sgs_disppll_ops,
    },
    {
        .name = "CLK_spi_synth_pll",
        .data = &sgs_spipll_ops,
    },
    {
        .name = "CLK_pm_timer4",
        .data = &sgs_pm_timer4_ops,
    },
    {
        .name = "CLK_pm_timer5",
        .data = &sgs_pm_timer5_ops,
    },
    {
        .name = "CLK_pm_timer6",
        .data = &sgs_pm_timer6_ops,
    },
    {
        .name = "CLK_pm_timer7",
        .data = &sgs_pm_timer7_ops,
    },
    {
        .name = "CLK_fuart_synth_out",
        .data = &sgs_fuart_synth_out_ops,
    },
    {
        .name = "CLK_fuart0_synth_out",
        .data = &sgs_fuart0_synth_out_ops,
    },
    {
        .name = "CLK_fuart1_synth_out",
        .data = &sgs_fuart1_synth_out_ops,
    },
    {
        .name = "CLK_fuart2_synth_out",
        .data = &sgs_fuart2_synth_out_ops,
    },
    {
        .name = "CLK_fuart3_synth_out",
        .data = &sgs_fuart3_synth_out_ops,
    },
    {
        .name = "CLK_fuart4_synth_out",
        .data = &sgs_fuart4_synth_out_ops,
    },
    {
        .name = "CLK_fuart5_synth_out",
        .data = &sgs_fuart5_synth_out_ops,
    },
    {
        .name = "CLK_fuart6_synth_out",
        .data = &sgs_fuart6_synth_out_ops,
    },
    {
        .name = "CLK_fuart7_synth_out",
        .data = &sgs_fuart7_synth_out_ops,
    },
    {
        .name = "CLK_fuart8_synth_out",
        .data = &sgs_fuart8_synth_out_ops,
    },
    {
        .name = "CLK_venpll_clk",
        .data = &sgs_venpll_ops,
    },
    {
        .name = "CLK_riscvpll_clk",
        .data = &sgs_riscvpll_ops,
    },
    {
        .name = "CLK_gmacpll_top",
        .data = &sgs_gmacpll_ops,
    },
    {
        .name = "CLK_bachpll_384m",
        .data = &sgs_bachpll_ops,
    },
    {
        .name = "CLK_isppll_clk",
        .data = &sgs_isppll_ops,
    },
    {
        .name = "CLK_sd_1x_p",
        .data = &sgs_sdpll_ops,
    },
    {
        .name = "CLK_fcie_1x_p",
        .data = &sgs_emmcpll1_ops,
    },
    {
        .name = "CLK_fcie_2x_p",
        .data = &sgs_emmcpll2_ops,
    },
    {
        .name = "CLK_disppll_clk",
        .data = &sgs_disppll_ops,
    },
    {
        .name = "CLK_aupll_384m",
        .data = &sgs_aupll_ops,
    },
    {
        .name = "CLK_qspi_synth_pll",
        .data = &sgs_qspipll_ops,
    },
    {
        .name = "CLK_mtcmos_lpc2",
        .data = &sgs_mtcmos_lpc2_ops,
    },
    {
        .name = "CLK_mtcmos_usb",
        .data = &sgs_mtcmos_usb_ops,
    },
    {
        .name = "CLK_mtcmos_isp",
        .data = &sgs_mtcmos_isp_ops,
    },
    {},
};
MODULE_DEVICE_TABLE(of, drv_clk_complex_match);

#ifdef CONFIG_PM_SLEEP
static int drv_clk_complex_suspend(void)
{
    struct hal_clk_pll_info *ss_clk;

    list_for_each_entry(ss_clk, &drv_pll_init_list, list)
    {
        if (ss_clk->pll_ops->is_enabled)
        {
            ss_clk->enable = ss_clk->pll_ops->is_enabled(NULL);
        }
        if (ss_clk->pll_ops->set_rate)
        {
            ss_clk->rate_save = ss_clk->pll_ops->recalc_rate(NULL, 0);
        }
    }

    hal_complex_clk_suspend();

    pr_info("drv_clk_complex_suspend\n");

    return 0;
}

static void drv_clk_complex_resume(void)
{
    struct hal_clk_pll_info *ss_clk;
    unsigned long            round_rate = 0;

    hal_complex_clk_resume();

    list_for_each_entry(ss_clk, &drv_pll_init_list, list)
    {
        // ss_clk->pll_ops->init(NULL);
        if (ss_clk->pll_ops->enable && ss_clk->enable)
        {
            ss_clk->pll_ops->enable(NULL);
        }
        if (ss_clk->pll_ops->disable && !ss_clk->enable)
        {
            ss_clk->pll_ops->disable(NULL);
        }
        if (ss_clk->pll_ops->set_rate)
        {
            if (ss_clk->pll_ops->round_rate)
            {
                round_rate = ss_clk->pll_ops->round_rate(NULL, ss_clk->rate_save, 0);
            }
            else
            {
                round_rate = ss_clk->rate_save;
            }
            ss_clk->pll_ops->set_rate(NULL, round_rate, 0);
        }
    }

    pr_info("drv_clk_complex_resume\n");
}

struct syscore_ops drv_clk_complex_syscore_ops = {
    .suspend = drv_clk_complex_suspend,
    .resume  = drv_clk_complex_resume,
};
#endif

static void __init drv_clk_complex_init(struct device_node *node)
{
    struct clk *               clk;
    struct clk_hw *            clk_hw       = NULL;
    struct clk_init_data       init         = {};
    const char **              parent_names = NULL;
    u32                        i;
    const struct of_device_id *match;
    u32                        ignore = 0;
#ifdef CONFIG_PM_SLEEP
    struct hal_clk_pll_info *complex_clk = NULL;
#endif

    pr_debug(" @ %s ,node_name:%s \r\n", __func__, node->name);

    match  = of_match_node(drv_clk_complex_match, node);
    clk_hw = kzalloc(sizeof(struct clk_hw), GFP_KERNEL);
#ifdef CONFIG_PM_SLEEP
    complex_clk = kzalloc(sizeof(struct hal_clk_pll_info), GFP_KERNEL);
    if (!complex_clk)
    {
        goto fail;
    }
#endif

    if (!clk_hw)
    {
        goto fail;
    }

    if (!of_property_read_u32(node, "ignore", &ignore))
    {
        if (ignore)
        {
            pr_debug("<%s> ignore gate clock\n", node->name);
            init.flags = CLK_IGNORE_UNUSED;
        }
    }
    init.flags |= CLK_GET_RATE_NOCACHE;

    clk_hw->init = &init;
    init.name    = node->name;

    if (match && match->data)
    {
        init.ops = match->data;
    }
    else
    {
        init.ops = &sgs_nullclk_ops;
    }

    init.num_parents = of_clk_get_parent_count(node);
    if (init.num_parents < 1)
    {
        pr_err("[%s] %s have no parent\n", __func__, node->name);
        goto fail;
    }
    else
    {
        parent_names = kzalloc(sizeof(char *) * init.num_parents, GFP_KERNEL);
        pr_debug(" @parent_names 0x%lx \r\n", (long unsigned int)parent_names);
        if (!parent_names)
        {
            goto fail;
        }

        for (i = 0; i < init.num_parents; i++)
        {
            parent_names[i] = of_clk_get_parent_name(node, i);
        }

        init.parent_names = parent_names;
    }
    clk = clk_register(NULL, clk_hw);
    if (IS_ERR(clk))
    {
        pr_err("[%s] Fail to register %s\n", __func__, node->name);
        goto fail;
    }
    else
    {
        pr_debug("[%s] %s register success\n", __func__, node->name);
    }
    of_clk_add_provider(node, of_clk_src_simple_get, clk);
    clk_register_clkdev(clk, node->name, NULL);

#ifdef CONFIG_PM_SLEEP
    if (!of_property_read_bool(node, "str-ignore"))
    {
        complex_clk->name    = node->name;
        complex_clk->pll_ops = init.ops;
        list_add_tail(&complex_clk->list, &drv_pll_init_list);
    }
    else
    {
        kfree(complex_clk);
        complex_clk = NULL;
    }
    if (!_is_syscore_register)
    {
        register_syscore_ops(&drv_clk_complex_syscore_ops);
        _is_syscore_register = 1;
    }
#endif

    kfree(parent_names);
    return;

fail:
    kfree(parent_names);
    kfree(clk_hw);
#ifdef CONFIG_PM_SLEEP
    kfree(complex_clk);
#endif
}

CLK_OF_DECLARE(drv_clk_complex, "sgs,complex-clock", drv_clk_complex_init);
