/**
    NVT pll preset function
    This file will preset PLL value
    @file       pll_preset.c
    @ingroup
    @note
    Copyright   Novatek Microelectronics Corp. 2016.  All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/
#include <linux/clk.h>
#include <linux/of.h>
#include <linux/clk-provider.h>
#include <plat/nvt-sramctl.h>

/*
 * extclk_src / extclk_src_ep0: <prop> = n selects ext_name[n] as the parent
 * of the mux clock <mux>. A mux the clock tree does not have is skipped:
 * NA51103's has extclk_from and extclk2_from only (top.h lists EXT3/EXT4
 * as second pins of EXT/EXT2), while the loader's tree also sets
 * extclk3_from and extclk4_from.
 */
static void ext_clkout_parent_set(struct device_node *of_node, const char *prop, const char *mux)
{
	static const char * const ext_name[] = {"ext", "ext2", "ext3", "ext4"};
	struct clk *extclk, *source_clk;
	u32 m_ext_clk;
	int ret;

	if (of_property_read_u32(of_node, prop, &m_ext_clk))
		return;
	if (m_ext_clk >= ARRAY_SIZE(ext_name)) {
		pr_err("*** %s %s = %u: no such ext source\n", __func__, prop, m_ext_clk);
		return;
	}

	extclk = clk_get(NULL, mux);
	if (IS_ERR(extclk)) {
		pr_debug("%s no %s clock, %s not applied\n", __func__, mux, prop);
		return;
	}
	source_clk = clk_get(NULL, ext_name[m_ext_clk]);
	if (IS_ERR(source_clk)) {
		pr_err("*** %s Get %s source %s error\n", __func__, mux, ext_name[m_ext_clk]);
		clk_put(extclk);
		return;
	}
	ret = clk_set_parent(extclk, source_clk);
	if (ret)
		pr_err("*** %s %s parent %s error %d\n", __func__, mux, ext_name[m_ext_clk], ret);
	clk_put(source_clk);
	clk_put(extclk);
}

static void ext_clkout_src_set(void)
{
	struct device_node *of_node;

	// rc
	of_node = of_find_node_by_name(NULL, "extclk_src");
	if (of_node) {
		ext_clkout_parent_set(of_node, "extclk_from", "extclk_from");
		ext_clkout_parent_set(of_node, "extclk2_from", "extclk2_from");
		ext_clkout_parent_set(of_node, "extclk3_from", "extclk3_from");
		ext_clkout_parent_set(of_node, "extclk4_from", "extclk4_from");
		of_node_put(of_node);
	} else {
		pr_err("%s no extclk_src node found in dtsi\n", __func__);
	}

	// ep0: only with a PCIe endpoint
	of_node = of_find_node_by_name(NULL, "extclk_src_ep0");
	if (of_node) {
		ext_clkout_parent_set(of_node, "extclk_from", "extclk_from_ep0");
		ext_clkout_parent_set(of_node, "extclk2_from", "extclk2_from_ep0");
		ext_clkout_parent_set(of_node, "extclk3_from", "extclk3_from_ep0");
		ext_clkout_parent_set(of_node, "extclk4_from", "extclk4_from_ep0");
		of_node_put(of_node);
	} else {
		pr_debug("%s no extclk_src_ep0 node\n", __func__);
	}
}

static void disable_cnn(void)
{
}

static int __init nvt_preset_pll(void)
{
	struct device_node *node, *pll;
	struct clk* pll_clk;
	char pll_name[10] = {};
	u32 value[3] = {};

	node = of_find_node_by_path("/pll_preset@0");
	if (node) {
		for_each_child_of_node(node, pll) {
			if (!of_property_read_u32_array(pll, "pll_config", value, 3)) {
				if (value[1]) {
					if (value[0] == 24)
						snprintf(pll_name, 10, "pllf320");
					else
						snprintf(pll_name, 10, "pll%d", value[0]);

					pll_clk = clk_get(NULL, pll_name);
					if (!IS_ERR(pll_clk))
						clk_set_rate(pll_clk, value[1]);
					else
						pr_err("*** %s Get PLL%d Clock error\n", __func__, value[0]);
				}

				if (value[2]) {
					if (value[0] == 24)
						snprintf(pll_name, 10, "pllf320");
					else
						snprintf(pll_name, 10, "pll%d", value[0]);

					pll_clk = clk_get(NULL, pll_name);
					if (!IS_ERR(pll_clk)) {
						if (!__clk_is_enabled(pll_clk))
							clk_prepare_enable(pll_clk);
					} else
						pr_err("*** %s Get PLL%d Clock error\n", __func__, value[0]);
				}
			}
		}
	} else
		pr_err("*** %s not get dts node ***\n", __func__);

	disable_cnn();
	ext_clkout_src_set();

	return 0;
}

arch_initcall_sync(nvt_preset_pll);
