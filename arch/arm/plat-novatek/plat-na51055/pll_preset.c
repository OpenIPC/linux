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

static int __init nvt_preset_pll(void)
{
	struct clk* pll13_clk;

	pll13_clk = clk_get(NULL, "pll13");
	if (!IS_ERR(pll13_clk))
		clk_set_rate(pll13_clk, 280000000);
	else
		pr_err("*** %s Get PLL13 Clock error\n", __func__);

	return 0;
}

arch_initcall_sync(nvt_preset_pll);
