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
#include <linux/of_address.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/rational.h>
#ifdef CONFIG_PM_SLEEP
#include <linux/syscore_ops.h>
#endif
#include <drv_types.h>
#include "drv_clk.h"
#include <drv_clock.h>

#ifdef CONFIG_PM_SLEEP
static u8 _is_syscore_register = 0;
LIST_HEAD(drv_clk_str_list);
#endif

static inline u32 drv_clk_readl(u32 __iomem *reg)
{
#if IS_ENABLED(CONFIG_PPC)
    return ioread32be(reg);
#else
    return readl(reg);
#endif
}

static inline void drv_clk_writel(u32 val, u32 __iomem *reg)
{
#if IS_ENABLED(CONFIG_PPC)
    iowrite32be(val, reg);
#else
    writel(val, reg);
#endif
}

static u8 drv_clk_mux_get_parent(struct clk_hw *hw)
{
    struct clk_mux_info *mux         = to_clk_mux_info(hw);
    s32                  num_parents = clk_hw_get_num_parents(hw);
    u32                  val;

    val = drv_clk_readl(mux->reg) >> mux->shift;
    val &= mux->mask;

    if (val >= num_parents)
    {
        return -EINVAL;
    }

    if (mux->glitch)
    {
        if (!(drv_clk_readl(mux->reg) & (1 << mux->glitch)))
        {
            val = mux->mask + 1;
        }
    }

    return val;
}

static int drv_clk_mux_set_parent(struct clk_hw *hw, u8 index)
{
    struct clk_mux_info *mux   = to_clk_mux_info(hw);
    unsigned long        flags = 0;
    u32                  val;

    if (mux->table)
    {
        index = mux->table[index];
    }
    else
    {
        if (mux->flags & CLK_MUX_INDEX_BIT)
        {
            index = (1 << ffs(index));
        }

        if (mux->flags & CLK_MUX_INDEX_ONE)
        {
            index++;
        }
    }

    if (mux->lock)
    {
        spin_lock_irqsave(mux->lock, flags);
    }
    else
    {
        __acquire(mux->lock);
    }

    if (mux->flags & CLK_MUX_HIWORD_MASK)
    {
        val = mux->mask << (mux->shift + 16);
    }
    else
    {
        val = drv_clk_readl(mux->reg);
        val &= ~(mux->mask << mux->shift);
    }

    /* switch to glitch-free mux(set 0) */
    if (mux->glitch)
    {
        val &= ~(1 << mux->glitch);
        drv_clk_writel(val, mux->reg);
    }

    if (index <= mux->mask)
    {
        val |= index << mux->shift;
        drv_clk_writel(val, mux->reg);

        /* switch back to original mux(set 1) */
        if (mux->glitch)
        {
            val |= 1 << mux->glitch;
            drv_clk_writel(val, mux->reg);
        }
    }
    if (mux->lock)
    {
        spin_unlock_irqrestore(mux->lock, flags);
    }

    return 0;
}

static unsigned long drv_clk_mux_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    return parent_rate;
}

struct clk_ops drv_clk_mux_ops = {
    .get_parent     = drv_clk_mux_get_parent,
    .set_parent     = drv_clk_mux_set_parent,
    .determine_rate = __clk_mux_determine_rate,
    .recalc_rate    = drv_clk_mux_recalc_rate,
};

int clk_dfs_set_config(struct clk_dfs_divider *dd)
{
    u32           val   = 0;
    u64           scale = 0;
    unsigned long flags = 0;

    u8 m  = dd->dfs_num;
    u8 n  = dd->dfs_den;
    scale = (1 << dd->width) * m;
    m     = DIV_ROUND_UP(scale, n);

    m--;
    n--;

    if (dd->lock)
    {
        spin_lock_irqsave(dd->lock, flags);
    }
    else
    {
        __acquire(dd->lock);
    }
    val = drv_clk_readl(dd->reg);
    val &= ~dd->mask;
    val |= (1 << dd->enable);
    val |= (m << dd->shift);

    drv_clk_writel(val, dd->reg);

    if (dd->lock)
    {
        spin_unlock_irqrestore(dd->lock, flags);
    }
    else
    {
        __release(dd->lock);
    }
    dd->dfs_num = m + 1;
    dd->dfs_den = n + 1;
    return 0;
}

int drv_clk_dfs_clr_cfg(struct clk_dfs_divider *dfs_div)
{
    unsigned long flags = 0;
    u32           val;

    if (dfs_div->lock)
    {
        spin_lock_irqsave(dfs_div->lock, flags);
    }
    else
    {
        __acquire(dfs_div->lock);
    }

    val = drv_clk_readl(dfs_div->reg);
    val &= ~(dfs_div->mask | ((1 << dfs_div->enable)));
    drv_clk_writel(val, dfs_div->reg);

    if (dfs_div->lock)
    {
        spin_unlock_irqrestore(dfs_div->lock, flags);
    }
    else
    {
        __release(dfs_div->lock);
    }

    return 0;
}

static unsigned long drv_clk_dfs_recalc_rate(struct clk_hw *hw, unsigned long parent_rate)
{
    struct clk_dfs_divider *dfs_div = to_clk_dfs_div(hw);
    unsigned long           flags   = 0;
    unsigned long           m, n;
    u32                     val;
    u64                     ret;

    if (dfs_div->lock)
    {
        spin_lock_irqsave(dfs_div->lock, flags);
    }
    else
    {
        __acquire(dfs_div->lock);
    }

    val = drv_clk_readl(dfs_div->reg);

    if (dfs_div->lock)
    {
        spin_unlock_irqrestore(dfs_div->lock, flags);
    }
    else
    {
        __release(dfs_div->lock);
    }

    m = ((val & dfs_div->mask) >> dfs_div->shift) + 1;
    n = 1 << dfs_div->width;

    if (!n || !m || !(val & (1 << dfs_div->enable)))
    {
        return parent_rate;
    }

    ret = (u64)parent_rate * m;
    do_div(ret, n);
    pr_debug("%s, dfs, m:%lu, n:%lu, ret:%llu\n", __FUNCTION__, m, n, ret);

    return ret;
}

static void drv_clk_dfs_approx(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate, unsigned long *m,
                               unsigned long *n)
{
    struct clk_dfs_divider *dfs_div = to_clk_dfs_div(hw);
    u64                     scale;
    unsigned long           tmp_m, tmp_n;

    *n = 1 << dfs_div->width;
    if (rate >= *parent_rate)
    {
        *m = 1 << dfs_div->width;
        return;
    }
    rational_best_approximation(*parent_rate, rate, GENMASK(dfs_div->width - 0, 0), GENMASK(dfs_div->width - 1, 0),
                                &tmp_m, &tmp_n);
    scale = (u64)(*n) * tmp_n;
    *m    = DIV_ROUND_UP(scale, tmp_m);
    pr_debug("%s %d r:%lu, p:%lu, tm:%lu, tn:%lu, m:%lu, n:%lu\n", __func__, __LINE__, rate, *parent_rate, tmp_m, tmp_n,
             *m, *n);
}

static long drv_clk_dfs_round_rate(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate)
{
    unsigned long m, n;
    u64           ret;

    if (!rate || (!clk_hw_can_set_rate_parent(hw) && rate >= *parent_rate))
    {
        return *parent_rate;
    }

    drv_clk_dfs_approx(hw, rate, parent_rate, &m, &n);

    ret = (u64)*parent_rate * m;
    do_div(ret, n);
    pr_debug("%s %d , dfs, m:%lu, n:%lu, ret:%llu\n", __func__, __LINE__, m, n, ret);

    return ret;
}

static int drv_clk_dfs_set_rate(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate)
{
    struct clk_dfs_divider *dfs_div = to_clk_dfs_div(hw);
    unsigned long           flags   = 0;
    unsigned long           m, n;
    u32                     val;

    drv_clk_dfs_approx(hw, rate, &parent_rate, &m, &n);

    // dfs is zero based, so it start with zero
    m--;
    n--;

    if (dfs_div->lock)
    {
        spin_lock_irqsave(dfs_div->lock, flags);
    }
    else
    {
        __acquire(dfs_div->lock);
    }

    val = drv_clk_readl(dfs_div->reg);
    val &= ~dfs_div->mask;
    val |= (1 << dfs_div->enable);
    val |= (m << dfs_div->shift);
    pr_debug("%s %d r:%lu, p:%lu, m:%lu, n:%lu, val:%d\n", __func__, __LINE__, rate, parent_rate, m, n, val);
    if (m == n)
    {
        drv_clk_writel(drv_clk_readl(dfs_div->reg) & ~(dfs_div->mask | (1 << dfs_div->enable)), dfs_div->reg);
    }
    else
    {
        drv_clk_writel(val, dfs_div->reg);
    }

    if (dfs_div->lock)
    {
        spin_unlock_irqrestore(dfs_div->lock, flags);
    }
    else
    {
        __release(dfs_div->lock);
    }

    dfs_div->dfs_num = m + 1;
    dfs_div->dfs_den = n + 1;
    return 0;
}

const struct clk_ops drv_clk_dfs_divider_ops = {
    .recalc_rate = drv_clk_dfs_recalc_rate,
    .round_rate  = drv_clk_dfs_round_rate,
    .set_rate    = drv_clk_dfs_set_rate,
};

#ifdef CONFIG_PM_SLEEP
static int drv_clk_mux_suspend(void)
{
    struct clk_str_info *clk_str;

    /* keep parent index for restoring clocks in resume */
    list_for_each_entry(clk_str, &drv_clk_str_list, list)
    {
        /* clock already disabled, not need to restore it in resume */
        if (clk_str->gate)
        {
            clk_str->enable = clk_gate_ops.is_enabled(&clk_str->gate->hw);
        }
        if (clk_str->mux)
        {
            clk_str->parent_save = drv_clk_mux_ops.get_parent(&clk_str->mux->hw);
        }
    }
    // pr_debug("drv_clk_mux_suspend\n");

    return 0;
}

static void drv_clk_mux_resume(void)
{
    struct clk_str_info *clk_str;

    /* restore auto-enable clocks in list */
    list_for_each_entry(clk_str, &drv_clk_str_list, list)
    {
        if (clk_str->gate)
        {
            if (clk_str->enable)
            {
                clk_gate_ops.enable(&clk_str->gate->hw);
            }
            else
            {
                clk_gate_ops.disable(&clk_str->gate->hw);
            }
        }
        if (clk_str->mux)
        {
            drv_clk_mux_ops.set_parent(&clk_str->mux->hw, clk_str->parent_save);
        }
    }

    // pr_debug("drv_clk_mux_resume\n");
}

struct syscore_ops drv_clk_mux_syscore_ops = {
    .suspend = drv_clk_mux_suspend,
    .resume  = drv_clk_mux_resume,
};
#endif

static void __init drv_clk_composite_init(struct device_node *node)
{
    const char *            clk_name = node->name;
    int                     num_parents;
    const char **           parent_names;
    struct clk_mux_info *   mux  = NULL;
    struct clk_gate *       gate = NULL;
    struct clk_dfs_divider *div  = NULL;
    void __iomem *          reg, *reg1 = NULL;
    u32 i, mux_shift, mux_width, mux_glitch, div_width, div_shift, bit_idx, auto_enable, ignore, gate_flag, propagate;
    struct clk * clk;
    unsigned int flag = 0;
    u32          od_shift, nonod_shift;
#ifdef CONFIG_PM_SLEEP
    struct clk_str_info *clk_str = NULL;
#endif

    num_parents = of_clk_get_parent_count(node);
    if (num_parents < 0)
    {
        num_parents = 0;
    }

    parent_names = kzalloc((sizeof(char *) * num_parents), GFP_KERNEL);
    mux          = kzalloc(sizeof(*mux), GFP_KERNEL);
    gate         = kzalloc(sizeof(*gate), GFP_KERNEL);
    div          = kzalloc(sizeof(*div), GFP_KERNEL);
#ifdef CONFIG_PM_SLEEP
    clk_str = kzalloc(sizeof(*clk_str), GFP_KERNEL);
    if (!clk_str)
    {
        pr_err("<%s> allocate mem fail\n", clk_name);
        goto fail;
    }
#endif

    if (!parent_names || !mux || !gate)
    {
        pr_err("<%s> allocate mem fail\n", clk_name);
        goto fail;
    }

    reg = of_iomap(node, 0);
    if (!reg)
    {
        pr_err("<%s> map region fail\n", clk_name);
        goto fail;
    }

    reg1 = of_iomap(node, 1);
    if (!reg)
    {
        pr_err("<%s> map region div fail\n", clk_name);
    }

    for (i = 0; i < num_parents; i++)
    {
        parent_names[i] = of_clk_get_parent_name(node, i);
    }

    mux->reg  = reg;
    gate->reg = reg;
    if (div)
    {
        div->reg = reg1;
    }

    if (!of_property_read_u32(node, "gate-enable", &gate_flag))
    {
        if (gate_flag)
        {
            pr_debug("<%s> gate flag of CLK_GATE_SET_TO_DISABLE is not set\n", clk_name);
            gate->flags = 0;
        }
        else
        {
            gate->flags = CLK_GATE_SET_TO_DISABLE;
        }
    }
    else
    {
        gate->flags = CLK_GATE_SET_TO_DISABLE;
    }

    // remove ignore_unused flag when all drivers use clk framework, so some clks will be gated
    //  flag = CLK_GET_RATE_NOCACHE | CLK_IGNORE_UNUSED;

    if (!of_property_read_u32(node, "ignore", &ignore))
    {
        if (ignore)
        {
            pr_debug("<%s> ignore gate clock\n", clk_name);
            flag = CLK_IGNORE_UNUSED;
        }
    }
    if (!of_property_read_u32(node, "propagate", &propagate))
    {
        if (propagate)
        {
            pr_debug("<%s> propagate rate change to parent\n", clk_name);
            flag |= CLK_SET_RATE_PARENT;
        }
    }
    if (of_property_read_u32(node, "mux-shift", &mux_shift))
    {
        pr_debug("<%s> no mux-shift, treat as gate clock\n", clk_name);
        mux->shift = 0xFF;
    }
    else
    {
        mux->shift = (u8)mux_shift;
    }

    if (of_property_read_u32(node, "mux-width", &mux_width))
    {
        pr_debug("<%s> no mux-width, set to default 2 bits\n", clk_name);
        mux->mask = BIT(2) - 1;
    }
    else
    {
        mux->mask = BIT((u8)mux_width) - 1;
    }

    if (of_property_read_u32(node, "glitch-shift", &mux_glitch))
    {
        mux->glitch = 0;
    }
    else
    {
        mux->glitch = (u8)mux_glitch;
    }

    if (of_property_read_u32(node, "gate-shift", &bit_idx))
    {
        pr_debug("<%s> no gate-shift, can not be gated\n", clk_name);
        gate->bit_idx = 0xFF;
    }
    else
    {
        gate->bit_idx = (u8)bit_idx;
    }

    if (of_property_read_u32(node, "od-shift", &od_shift))
    {
        mux->od_shift = 0;
    }
    else
    {
        mux->od_shift = od_shift;
    }

    if (reg1 && div)
    {
        flag |= CLK_SET_RATE_UNGATE | CLK_GET_RATE_NOCACHE;
        of_property_read_u32(node, "dfs-shift", &div_shift);
        div->enable = div_shift;
        div->shift  = div_shift + 1;

        of_property_read_u32(node, "dfs-width", &div_width);
        div->width = div_width;

        div->mask = GENMASK(div->width - 1, 0) << div->shift;
    }

    mux->name = node->name;

    pr_debug("[%s]\nmux->reg=0x%08lX\nmux->shift=%d\nmux->width=%d\nmux->glitch=%d\ngate->bit_idx=%d\n", clk_name,
             (unsigned long)mux->reg, mux->shift, mux_width, mux->glitch, gate->bit_idx);

    pr_debug("clk_name:%s dif: width:%d shift:%d\n", clk_name, div->width, div->shift);
    if (mux->shift != 0xFF && gate->bit_idx != 0xFF && reg1 != NULL && div)
    {
        clk = clk_register_composite(NULL, clk_name, parent_names, num_parents, &mux->hw, &drv_clk_mux_ops, &div->hw,
                                     &drv_clk_dfs_divider_ops, &gate->hw, &clk_gate_ops, flag);
        memcpy(&mux->dfs_div, div, sizeof(*div));
    }
    else if (mux->shift != 0xFF && gate->bit_idx != 0xFF)
    {
        clk = clk_register_composite(NULL, clk_name, parent_names, num_parents, &mux->hw, &drv_clk_mux_ops, NULL, NULL,
                                     &gate->hw, &clk_gate_ops, flag);
        kfree(div);
        div = NULL;
    }
    else if (mux->shift != 0xFF)
    {
        clk = clk_register_composite(NULL, clk_name, parent_names, num_parents, &mux->hw, &drv_clk_mux_ops, NULL, NULL,
                                     NULL, NULL, flag);
        kfree(gate);
        kfree(div);
        div  = NULL;
        gate = NULL;
    }
    else if (gate->bit_idx != 0xFF)
    {
        clk = clk_register_composite(NULL, clk_name, parent_names, num_parents, NULL, NULL, NULL, NULL, &gate->hw,
                                     &clk_gate_ops, flag);
        kfree(mux);
        kfree(div);
        div = NULL;
        mux = NULL;
    }
    else
    {
        pr_err("clock <%s> info err\n", clk_name);
        goto fail;
    }

    if (IS_ERR(clk))
    {
        pr_err("%s: register clock <%s> fail\n", __func__, clk_name);
        goto fail;
    }

    of_clk_add_provider(node, of_clk_src_simple_get, clk);
    clk_register_clkdev(clk, clk_name, NULL);

    if (!of_property_read_u32(node, "nonod-shift", &nonod_shift))
    {
        clk_hw_set_rate_range(__clk_get_hw(clk), 0,
                              clk_get_rate(clk_hw_get_parent_by_index(__clk_get_hw(clk), nonod_shift)->clk));
        pr_debug("set %s max rate to %ld\n", clk_name,
                 clk_get_rate(clk_hw_get_parent_by_index(__clk_get_hw(clk), nonod_shift)->clk));
    }

    if (!of_property_read_u32(node, "auto-enable", &auto_enable))
    {
        if (auto_enable)
        {
            clk_prepare_enable(clk);
            pr_debug("clk_prepare_enable <%s>\n", clk_name);
        }
    }

#ifdef CONFIG_PM_SLEEP
    if (!of_property_read_bool(node, "str-ignore"))
    {
        if (mux)
        {
            clk_str->mux = mux;
        }
        if (gate)
        {
            clk_str->gate = gate;
        }
        list_add_tail(&clk_str->list, &drv_clk_str_list);
    }
    else
    {
        kfree(clk_str);
        clk_str = NULL;
    }
    if (!_is_syscore_register)
    {
        register_syscore_ops(&drv_clk_mux_syscore_ops);
        _is_syscore_register = 1;
    }
#endif
    kfree(parent_names);
    return;

fail:
    kfree(parent_names);
    kfree(mux);
    kfree(gate);
    kfree(div);
#ifdef CONFIG_PM_SLEEP
    kfree(clk_str);
#endif
    return;
}

CLK_OF_DECLARE(drv_clk_composite, "sgs,composite-clock", drv_clk_composite_init);

EXPORT_SYMBOL(drv_clk_get);
EXPORT_SYMBOL(drv_clk_prepare);
EXPORT_SYMBOL(drv_clk_enable);
EXPORT_SYMBOL(drv_clk_prepare_enable);
EXPORT_SYMBOL(drv_clk_is_enabled);
EXPORT_SYMBOL(drv_clk_set_rate);
EXPORT_SYMBOL(drv_clk_get_rate);
EXPORT_SYMBOL(drv_clk_round_rate);
EXPORT_SYMBOL(drv_clk_set_parent);
EXPORT_SYMBOL(drv_clk_get_parent);
EXPORT_SYMBOL(drv_clk_get_num_parents);
EXPORT_SYMBOL(drv_clk_get_parent_by_index);
EXPORT_SYMBOL(drv_clk_unprepare);
EXPORT_SYMBOL(drv_clk_disable);
EXPORT_SYMBOL(drv_clk_disable_unprepare);
EXPORT_SYMBOL(drv_clk_put);
EXPORT_SYMBOL(drv_clk_get_num_in_dev_node);
EXPORT_SYMBOL(drv_clk_get_od_shift);
EXPORT_SYMBOL(drv_clk_get_dfs_config);
EXPORT_SYMBOL(drv_clk_set_max_rate);
EXPORT_SYMBOL(drv_clk_clr_dfs);
