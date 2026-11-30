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

static int __init nvt_preset_pll(void)
{
	struct clk* pll10_clk, *pll0_clk, *pll8_clk, *pll_dy_clk;
	struct device_node *node, *pll;
	struct clk* pll_clk;
	char pll_name[10] = {};
	u32 value[3] = {};

	node = of_find_node_by_path("/pll_preset@0");
	if (node) {
		for_each_child_of_node(node, pll) {
			if (!of_property_read_u32_array(pll, "pll_config", value, 3)) {
				if (value[1]) {
					snprintf(pll_name, 10, "pll%d", value[0]);
					pll_clk = clk_get(NULL, pll_name);
					if (!IS_ERR(pll_clk))
						clk_set_rate(pll_clk, value[1]);
					else
						pr_err("*** %s Get PLL%d Clock error\n", __func__, value[0]);
				}

				if (value[2]) {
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

	printk("------------------------------\r\n");
	pll10_clk = clk_get(NULL, "pll0");
	pll0_clk  = clk_get(NULL, "pll1");
	pll8_clk  = clk_get(NULL, "pll13");
	pll_dy_clk   = clk_get(NULL, "pll4");
	printk("AXI0=%d AXI1=%d AXI2=%d HCLK=%d\r\n",(int)(clk_get_rate(pll10_clk)+100)/1000000
								,(int)(clk_get_rate(pll0_clk)+100)/1000000
								,(int)(clk_get_rate(pll8_clk)+100)/1000000
								,(int)(clk_get_rate(pll_dy_clk)+100)/1000000);

	pll10_clk = clk_get(NULL, "pll16");
	pll0_clk  = clk_get(NULL, "pll3");
	pll8_clk  = clk_get(NULL, "pll15");
	pll_dy_clk   = clk_get(NULL, "pll14");
	printk("CPU=%d DRAM=%d DSP=%d CODEC=%d\r\n",(int)((clk_get_rate(pll10_clk)+100)/1000000)*8
								,(int)((clk_get_rate(pll0_clk)+100)/1000000)*8
								,(int)((clk_get_rate(pll8_clk)+100)/1000000)
								,(int)(clk_get_rate(pll_dy_clk)+100)/1000000);

	pll10_clk = clk_get(NULL, "pll9");
	pll0_clk  = clk_get(NULL, "pll10");
	pll8_clk  = clk_get(NULL, "pll11");
	pll_dy_clk   = clk_get(NULL, "pll2");
	printk("DISP0=%d DISP1=%d DISP2=%d CNN=%d\r\n",(int)(clk_get_rate(pll10_clk)+100)/1000000
								,(int)(clk_get_rate(pll0_clk)+100)/1000000
								,(int)(clk_get_rate(pll8_clk)+100)/1000000
								,(int)(clk_get_rate(pll_dy_clk)+100)/1000000);

	pll10_clk = clk_get(NULL, "pll8");
	pll0_clk  = clk_get(NULL, "pll12");
	printk("MPLL8(VCAP)=%d SSP=%d\r\n",(int)(clk_get_rate(pll10_clk)+100)/1000000
									  ,(int)(clk_get_rate(pll0_clk)+100)/1000000);
	printk("------------------------------\r\n");



	return 0;
}

arch_initcall_sync(nvt_preset_pll);
