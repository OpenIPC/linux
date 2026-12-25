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

#ifndef _DRV_CLK_H_
#define _DRV_CLK_H_

#include <linux/of.h>
#include <linux/version.h>
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
#include <linux/of_clk.h>
#endif

struct clk_dfs_divider
{
    struct clk_hw hw;
    void __iomem *reg;
    u8            enable;
    u8            shift;
    u8            width;
    u32           mask;
    u8            flags;
    u8            dfs_num;
    u8            dfs_den;
    void (*approximation)(struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate, unsigned long *m,
                          unsigned long *n);
    spinlock_t *lock;
};

struct clk_mux_info
{
    struct clk_hw          hw;
    void __iomem *         reg;
    u32 *                  table;
    u32                    mask;
    u8                     shift;
    u8                     flags;
    u8                     glitch;
    u8                     od_shift;
    spinlock_t *           lock;
    struct clk_dfs_divider dfs_div;
    const char *           name;
};

#ifdef CONFIG_PM_SLEEP
struct clk_str_info
{
    u8                   enable;
    u8                   parent_save;
    struct clk_mux_info *mux;
    struct clk_gate *    gate;
    struct list_head     list;
};
#endif

#ifdef CONFIG_HWIP_DEBUG
struct clk_hwip_debug
{
    const char *   clk_name;
    struct clk_hw *clk_hw;
    u8             enable_cnt;
    u8             prepare_cnt;
    unsigned long  rate;
    char           dfs_info[6];
    char           parent_info[40];
    char           hw_enable[30];
    char           hw_parent[30];
    char           hw_reg[30];
};
#endif

#define to_clk_mux_info(_hw) container_of(_hw, struct clk_mux_info, hw)
#define to_clk_dfs_div(_hw)  container_of(_hw, struct clk_dfs_divider, hw)

int drv_clk_dfs_clr_cfg(struct clk_dfs_divider *dfs_div);
int clk_dfs_set_config(struct clk_dfs_divider *dd);

#endif
