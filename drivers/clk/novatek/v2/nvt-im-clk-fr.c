/**
    NVT clock management module
    To handle Linux clock framework API interface
    @file nvt-im-clk.c
    @ingroup
    @note
    Copyright Novatek Microelectronics Corp. 2017. All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/

#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/spinlock.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/list.h>
#include <linux/err.h>
#include <linux/string.h>
#include <linux/delay.h>
#include <linux/clk.h>
#include <linux/soc/nvt/nvt-clk-ext.h>

#include <plat/cg-reg.h>
#include "nvt-im-clk-fr.h"
#include <linux/console.h>
#define div_mask(width) ((1 << (width)) - 1)

static int log_index_cgate = 0;
static int log_index_cmux = 0;
int fastboot = 0x0;

void __iomem *cg_base = NULL;
void __iomem *cg_ep_base[NVT_EP_NUM_LIMIT] = {NULL};
int cg_ep_idx = -1;

struct list_head nvt_clk_pll_list;
struct list_head nvt_clk_gate_list;
struct list_head nvt_clk_mux_list;

#define CG_SETREG(ofs, value)           writel((value), (cg_base+(ofs)))
#define CG_GETREG(ofs)                  readl(cg_base+(ofs))

#define CG_SETREG32(ofs, value)         CG_SETREG((ofs), CG_GETREG(ofs) | (value))
#define CG_CLRREG32(ofs, value)         CG_SETREG((ofs), CG_GETREG(ofs) & ~(value))


#define CG_EP_SETREG(idx, ofs, value)    writel((value), (cg_ep_base[idx]+(ofs)))
#define CG_EP_GETREG(idx, ofs)           readl(cg_ep_base[idx]+(ofs))

void nvt_fastboot_detect(int fastboot_init)
{
	fastboot = fastboot_init;
}

void nvt_cg_base_remap(void __iomem *remap_base)
{
	INIT_LIST_HEAD(&nvt_clk_pll_list);
	INIT_LIST_HEAD(&nvt_clk_gate_list);
	INIT_LIST_HEAD(&nvt_clk_mux_list);
	cg_base = remap_base;
}

void __iomem *nvt_get_cg_base(void)
{
	return cg_base;
}

void nvt_cg_ep_base_remap(void __iomem *remap_base, int ep_idx)
{
	if (NVT_EP_NUM_LIMIT <= ep_idx) {
		pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, ep_idx, NVT_EP_NUM_LIMIT);
		return;
	}
	cg_ep_base[ep_idx] = remap_base;
	cg_ep_idx = ep_idx;
}
EXPORT_SYMBOL(nvt_cg_ep_base_remap);

void nvt_init_clk_auto_gating(struct nvt_clk_gating_init nvt_clk_gating_init[],
							  int array_size, spinlock_t *lock)
{
	unsigned long flags;
	int i = 0;
	unsigned int idx;

	spin_lock_irqsave(lock, flags);
	for (i = 0; i < array_size; i++) {
		if (nvt_clk_gating_init[i].is_ep_base) {
			idx = nvt_clk_gating_init[i].is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return;
			}

			if (cg_ep_base[idx]) {
				CG_EP_SETREG(idx, nvt_clk_gating_init[i].autogating_reg_offset, \
							 nvt_clk_gating_init[i].autogating_value);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			CG_SETREG(nvt_clk_gating_init[i].autogating_reg_offset, \
					  nvt_clk_gating_init[i].autogating_value);
		}
	}
	spin_unlock_irqrestore(lock, flags);
}
EXPORT_SYMBOL(nvt_init_clk_auto_gating);


int nvt_fixed_rate_clk_register(struct nvt_fixed_rate_clk fixed_rate_clks[],
								int array_size)
{
	struct clk *clk;
	int i, ret = 0;

	for (i = 0; i < array_size; i++) {
		clk = clk_register_fixed_rate(NULL, fixed_rate_clks[i].name, NULL, 0,
									  fixed_rate_clks[i].fixed_rate);
		if (IS_ERR(clk)) {
			pr_err("%s: failed to register fixed rate clock \"%s\"\n", __func__,
				   fixed_rate_clks[i].name);
			ret = -EPERM;
			goto err;
		}

		if (clk_register_clkdev(clk, fixed_rate_clks[i].name, NULL)) {
			pr_err("%s: failed to register lookup %s!\n", __func__,
				   fixed_rate_clks[i].name);
			ret = -EPERM;
			goto err;
		} else {
			ret = clk_prepare_enable(clk);
			if (ret < 0) {
				pr_err("Fixed clock prepare & enable failed!\n");
			}
		}
	}

err:
	return ret;
}

static int nvt_pll_clk_enable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_pll_clk *pll = container_of(hw, struct nvt_pll_clk, pll_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(pll->lock, flags);
	if (pll->is_ep_base) {
		idx = pll->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(pll->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			reg_val = CG_EP_GETREG(idx, pll->gate_reg_offset);
			reg_val |= (0x1 << pll->gate_bit_idx);
			CG_EP_SETREG(idx, pll->gate_reg_offset, reg_val);

			if (!(CG_EP_GETREG(idx, pll->status_reg_offset) & (0x1 << pll->gate_bit_idx))) {
				mdelay(3);
			}
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		reg_val = CG_GETREG(pll->gate_reg_offset);
		reg_val |= (0x1 << pll->gate_bit_idx);
		CG_SETREG(pll->gate_reg_offset, reg_val);

		if (!(CG_GETREG(pll->status_reg_offset) & (0x1 << pll->gate_bit_idx))) {
			mdelay(3);
		}
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(pll->lock, flags);

	return 0;
}

static void nvt_pll_clk_disable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_pll_clk *pll = container_of(hw, struct nvt_pll_clk, pll_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(pll->lock, flags);
	if (pll->is_ep_base) {
		idx = pll->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(pll->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return;
		}

		if (cg_ep_base[idx]) {
			reg_val = CG_EP_GETREG(idx, pll->gate_reg_offset);
			reg_val &= ~(0x1 << pll->gate_bit_idx);
			CG_EP_SETREG(idx, pll->gate_reg_offset, reg_val);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		reg_val = CG_GETREG(pll->gate_reg_offset);
		reg_val &= ~(0x1 << pll->gate_bit_idx);
		CG_SETREG(pll->gate_reg_offset, reg_val);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(pll->lock, flags);
}

static int nvt_pll_clk_is_enabled(struct clk_hw *hw)
{
	unsigned long flags;
	bool is_enabled;
	struct nvt_pll_clk *pll = container_of(hw, struct nvt_pll_clk, pll_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(pll->lock, flags);
	if (pll->is_ep_base) {
		idx = pll->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(pll->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			is_enabled = CG_EP_GETREG(idx, pll->gate_reg_offset) & (0x1 << pll->gate_bit_idx);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		is_enabled = CG_GETREG(pll->gate_reg_offset) & (0x1 << pll->gate_bit_idx);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(pll->lock, flags);

	return is_enabled;
}

static long nvt_pll_clk_round_rate(struct clk_hw *hw, unsigned long rate,
								   unsigned long *parent_rate)
{
	struct nvt_pll_clk *pll = container_of(hw, struct nvt_pll_clk, pll_hw);
	unsigned long long temp_rate, ratio;

	temp_rate = rate;

	ratio = (temp_rate * pll_cal_factor);

	do_div(ratio, pll->parent_rate);

	if (!ratio) {
		pll->pll_ratio = 1;
	} else {
		pll->pll_ratio = ratio;
	}

	/*
	 * The CG controller requires cpu clock needs to be written to the value of divided by 32
	 * */
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
	if (strncmp(pll->name, "pll16", strlen("pll16")) == 0) {
		do_div(ratio, CG_CPU_RATIO);
		pll->pll_ratio = ratio;
	}
#else
	if (strncmp(pll->name, "cpu_clk", strlen("cpu_clk")) == 0) {
		do_div(ratio, CG_CPU_RATIO);
		pll->pll_ratio = ratio;
	}
#endif
	temp_rate = pll->pll_ratio * pll->parent_rate;

	do_div(temp_rate, pll_cal_factor);
	pll->current_rate = temp_rate;

	return pll->current_rate;
}

static unsigned long nvt_pll_clk_recalc_rate(struct clk_hw *hw,
		unsigned long parent_rate)
{
	struct nvt_pll_clk *pll = container_of(hw, struct nvt_pll_clk, pll_hw);
	unsigned long long temp_rate;
	unsigned int ratio0, ratio1, ratio2;
	unsigned int idx;

	if (pll->is_ep_base) {
		idx = pll->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			ratio0 = CG_EP_GETREG(idx, pll->rate_reg_offset) & 0xFF;
			ratio1 = CG_EP_GETREG(idx, pll->rate_reg_offset + 0x4) & 0xFF;
			ratio2 = CG_EP_GETREG(idx, pll->rate_reg_offset + 0x8) & 0xFF;
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		ratio0 = CG_GETREG(pll->rate_reg_offset) & 0xFF;
		ratio1 = CG_GETREG(pll->rate_reg_offset + 0x4) & 0xFF;
		ratio2 = CG_GETREG(pll->rate_reg_offset + 0x8) & 0xFF;
	}

	pll->pll_ratio = ratio0 | (ratio1 << 8) | (ratio2 << 16);

	temp_rate = pll->pll_ratio * pll->parent_rate;

	do_div(temp_rate, pll_cal_factor);

	pll->current_rate = temp_rate;

	/*
	 * The CG controller requires cpu clock needs to be written to the value of divided by 32,
	 * So the return system should be multiplied by 32
	 * */
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
	if (strncmp(pll->name, "pll16", strlen("pll16")) == 0) {
		if (((CG_GETREG(0x8000) & 0x1) == 0x1)) {
			return pll->current_rate * CG_CPU_RATIO;
		} else {
			return pll->current_rate;
		}
	}
#else
	if (strncmp(pll->name, "cpu_clk", strlen("cpu_clk")) == 0) {
		return pll->current_rate * CG_CPU_RATIO;
	}
#endif

#ifdef CONFIG_NVT_FPGA_EMULATION
	pll->current_rate = 12000000;
	pr_debug("%s: use fixed 12M on FPGA\n", __func__);
#endif

	return pll->current_rate;
}

static int nvt_pll_clk_set_rate(struct clk_hw *hw, unsigned long rate,
								unsigned long parent_rate)
{
	struct nvt_pll_clk *pll = container_of(hw, struct nvt_pll_clk, pll_hw);
	unsigned long flags;
	unsigned int idx;
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
	unsigned int cpu_arm_pll = 0;
#endif

	spin_lock_irqsave(pll->lock, flags);
	if (pll->is_ep_base) {
		idx = pll->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(pll->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			CG_EP_SETREG(idx, pll->rate_reg_offset, pll->pll_ratio & 0xFF);
			CG_EP_SETREG(idx, pll->rate_reg_offset + 0x4, (pll->pll_ratio >> 8) & 0xFF);
			CG_EP_SETREG(idx, pll->rate_reg_offset + 0x8, (pll->pll_ratio >> 16) & 0xFF);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
		//if pll target freq < 480MHz, use CPU pll instead of ARMPLL
		if ((strncmp(pll->name, "pll16", strlen("pll16")) == 0) && (pll->pll_ratio < 0x28000)) {
			pll->pll_ratio *= CG_CPU_RATIO;
			cpu_arm_pll = 0;
			//Prepare use normal PLL
			//0xF0028000 bit[0] = 0 //switch to 1x mode
			CG_CLRREG32(0x8000, 0x1);
			//resetb_armpll --> disable PLL & BG LDO OFF
			CG_CLRREG32(0x8000 + 0x10, 0x3);
		} else {
			cpu_arm_pll = 1;
		}
		//if pll = PLL8 and target == 853MHz
		if ((strncmp(pll->name, "pll8", strlen("pll8")) == 0) && (pll->pll_ratio == 0x008e2aaa)) {
			pll->pll_ratio = 0x008e38E3;
		}
#endif
//		printk("nvt_pll_clk_set_rate rate = 0x%08x\r\n", pll->pll_ratio);
		CG_SETREG(pll->rate_reg_offset, pll->pll_ratio & 0xFF);
		CG_SETREG(pll->rate_reg_offset + 0x4, (pll->pll_ratio >> 8) & 0xFF);
		CG_SETREG(pll->rate_reg_offset + 0x8, (pll->pll_ratio >> 16) & 0xFF);
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
		//if pll target freq < 480MHz, use CPU pll instead of ARMPLL
		if (strncmp(pll->name, "pll16", strlen("pll16")) == 0) {
			//Prepare use armpll => need check if last is normal PLL
			if (cpu_arm_pll == 1) { //
				udelay(300);
				//resetb_armpll --> enable PLL & BG LDO ON
				CG_SETREG32(0x8000 + 0x10, 0x3);
				udelay(500);
				//select ti ARMPLL
				CG_SETREG32(0x8000, 0x1);
			}
		}
#endif
	}
	spin_unlock_irqrestore(pll->lock, flags);

	return 0;
}

static const struct clk_ops nvt_pll_clk_ops = {
	.enable = nvt_pll_clk_enable,
	.disable = nvt_pll_clk_disable,
	.is_enabled = nvt_pll_clk_is_enabled,
	.round_rate = nvt_pll_clk_round_rate,
	.recalc_rate = nvt_pll_clk_recalc_rate,
	.set_rate = nvt_pll_clk_set_rate,
};

int nvt_pll_clk_register(struct nvt_pll_clk pll_clks[], int array_size,
						 unsigned long pll_div_value, spinlock_t *cg_spinlock)
{
	struct clk *clk;
	struct clk_init_data init;
	struct nvt_pll_clk *p_pll_clk;
	const char *parent_name;
	char *pstr, *parent_pstr;
	int i, ret = 0;

	pstr = kzalloc(CLK_NAME_STR_SIZE, GFP_KERNEL);
	if (!pstr) {
		ret = -EPERM;
		pr_err("%s: failed to alloc string buf!\n", __func__);
		goto err;
	}

	parent_pstr = kzalloc(CLK_NAME_STR_SIZE, GFP_KERNEL);
	if (!parent_pstr) {
		ret = -EPERM;
		pr_err("%s: failed to alloc parent string buf!\n", __func__);
		goto err;
	}

	for (i = 0; i < array_size; i++) {
		snprintf(pstr, CLK_NAME_STR_SIZE, "%s_factor",
				 pll_clks[i].name);

		p_pll_clk = NULL;
		p_pll_clk = kzalloc(sizeof(struct nvt_pll_clk), GFP_KERNEL);
		if (!p_pll_clk) {
			pr_err("%s: failed to alloc pll_clk!\n", __func__);
			kfree(pstr);
			return -EPERM;
		}
#ifdef CONFIG_PCI
		if (CHIP_RC == pll_clks[i].is_ep_base) {
			clk = clk_register_fixed_factor(NULL, pstr, "osc_in", 0,
											pll_clks[i].pll_ratio,
											pll_div_value);
		} else {
			snprintf(parent_pstr, CLK_NAME_STR_SIZE, "osc_in_ep%ld",
					 pll_clks[i].is_ep_base - CHIP_EP0);
			clk = clk_register_fixed_factor(NULL, pstr, parent_pstr, 0,
											pll_clks[i].pll_ratio,
											pll_div_value);
		}
#else
		clk = clk_register_fixed_factor(NULL, pstr, "osc_in", 0,
										pll_clks[i].pll_ratio,
										pll_div_value);
#endif

		p_pll_clk->fixed_factor = __clk_get_hw(clk);
		p_pll_clk->parent_rate = clk_get_rate(clk_get_parent(clk));
		p_pll_clk->current_rate = clk_get_rate(clk);

		memcpy(p_pll_clk->name, pll_clks[i].name, CLK_NAME_STR_SIZE);
		p_pll_clk->pll_ratio = pll_clks[i].pll_ratio;
		p_pll_clk->rate_reg_offset = pll_clks[i].rate_reg_offset;
		p_pll_clk->gate_reg_offset = pll_clks[i].gate_reg_offset;
		p_pll_clk->gate_bit_idx = pll_clks[i].gate_bit_idx;
		p_pll_clk->status_reg_offset = pll_clks[i].status_reg_offset;
		p_pll_clk->is_ep_base = pll_clks[i].is_ep_base;
		p_pll_clk->lock = cg_spinlock;
		p_pll_clk->pll_fixed = pll_clks[i].pll_fixed;

		init.name = pll_clks[i].name;
		init.ops = &nvt_pll_clk_ops;
		init.flags = CLK_IGNORE_UNUSED | CLK_GET_RATE_NOCACHE;
		init.num_parents = 1;
		parent_name = pstr;
		init.parent_names = &parent_name;
		p_pll_clk->pll_hw.init = &init;

		list_add_tail(&p_pll_clk->list, &nvt_clk_pll_list);
		clk = clk_register(NULL, &p_pll_clk->pll_hw);
		if (IS_ERR(clk)) {
			pr_err("%s: failed to register clk %s!\n", __func__,
				   p_pll_clk->name);
			ret = -EPERM;
			goto err;
		}

#ifdef CONFIG_NVT_IVOT_PLAT_NA51103
		if (p_pll_clk->rate_reg_offset && (pll_clks[i].pll_ratio != 0)) {
			clk_set_rate(clk, clk_get_rate(clk_get_parent(clk)));
		}
#endif

		if (clk_register_clkdev(clk, p_pll_clk->name, NULL)) {
			pr_err("%s: failed to register lookup %s!\n", __func__,
				   p_pll_clk->name);
			ret = -EPERM;
			goto err;
		} else {
			if (__clk_is_enabled(clk)) {
				ret = clk_prepare_enable(clk);
				if (ret < 0)
					pr_err("%s: %s prepare & enable failed!\n", __func__,
						   p_pll_clk->name);
			}
		}
	}

err:
	if (parent_pstr) {
		kfree(parent_pstr);
	}
	if (pstr) {
		kfree(pstr);
	}
	return ret;
}
EXPORT_SYMBOL(nvt_pll_clk_register);

static int nvt_composite_gate_clk_prepare(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	if (gate->do_reset) {
		if (gate->reset_reg_offset != 0) {
			/* race condition protect. enter critical section */
			spin_lock_irqsave(gate->lock, flags);
			if (gate->is_ep_base) {
				idx = gate->is_ep_base - CHIP_EP0;
				if (NVT_EP_NUM_LIMIT <= idx) {
					spin_unlock_irqrestore(gate->lock, flags);
					pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
					return -1;
				}

				if (cg_ep_base[idx]) {
					reg_val = CG_EP_GETREG(idx, gate->reset_reg_offset);
					reg_val &= ~(0x1 << gate->reset_bit_idx);
					CG_EP_SETREG(idx, gate->reset_reg_offset, reg_val);
				} else {
					pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
				}
			} else {
				reg_val = CG_GETREG(gate->reset_reg_offset);
				reg_val &= ~(0x1 << gate->reset_bit_idx);
				CG_SETREG(gate->reset_reg_offset, reg_val);
			}
			/* race condition protect. leave critical section */
			spin_unlock_irqrestore(gate->lock, flags);
			udelay(10);
		}
	}
	if (gate->reset_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gate->lock, flags);
		if (gate->is_ep_base) {
			idx = gate->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gate->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gate->reset_reg_offset);
				if ((reg_val & (0x1 << gate->reset_bit_idx)) == 0) {
					reg_val |= 0x1 << gate->reset_bit_idx;
					CG_EP_SETREG(idx, gate->reset_reg_offset, reg_val);
				}
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gate->reset_reg_offset);
			if ((reg_val & (0x1 << gate->reset_bit_idx)) == 0) {
				reg_val |= 0x1 << gate->reset_bit_idx;
				CG_SETREG(gate->reset_reg_offset, reg_val);
			}
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gate->lock, flags);
	}
	return 0;
}

static void nvt_composite_gate_clk_unprepare(struct clk_hw *hw)
{
	/* Do nothing */
}

static int nvt_composite_gate_clk_is_prepared(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	if (gate->reset_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gate->lock, flags);
		/* Check if RSTN bit is released */
		if (gate->is_ep_base) {
			idx = gate->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gate->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gate->reset_reg_offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gate->reset_reg_offset);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gate->lock, flags);
		return (reg_val & (0x1 << gate->reset_bit_idx));
	} else {
		return 0;
	}
}

static int nvt_composite_gate_clk_enable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	if ((gate->max_rate) && (gate->current_rate > gate->max_rate)) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld), return !!!!\n",
			   __func__, gate->name, gate->current_rate, gate->max_rate);
		return -1;
	}

	if (gate->gate_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gate->lock, flags);
		if (gate->is_ep_base) {
			idx = gate->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gate->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gate->gate_reg_offset);
				reg_val |= (0x1 << gate->gate_bit_idx);
				CG_EP_SETREG(idx, gate->gate_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gate->gate_reg_offset);
			reg_val |= (0x1 << gate->gate_bit_idx);
			CG_SETREG(gate->gate_reg_offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gate->lock, flags);
	}

	return 0;
}

static void nvt_composite_gate_clk_disable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	if (gate->gate_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gate->lock, flags);
		if (gate->is_ep_base) {
			idx = gate->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gate->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gate->gate_reg_offset);
				reg_val &= ~(0x1 << gate->gate_bit_idx);
				CG_EP_SETREG(idx, gate->gate_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gate->gate_reg_offset);
			reg_val &= ~(0x1 << gate->gate_bit_idx);
			CG_SETREG(gate->gate_reg_offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gate->lock, flags);
	}
}

static int nvt_composite_gate_clk_is_enabled(struct clk_hw *hw)
{
	unsigned long flags;
	bool is_enabled;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(gate->lock, flags);
	if (gate->is_ep_base) {
		idx = gate->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(gate->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			is_enabled = CG_EP_GETREG(idx, gate->gate_reg_offset) & (0x1 << gate->gate_bit_idx);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		is_enabled = CG_GETREG(gate->gate_reg_offset) & (0x1 << gate->gate_bit_idx);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(gate->lock, flags);

	return is_enabled;
}

static long nvt_composite_gate_clk_round_rate(struct clk_hw *hw,
		unsigned long rate,
		unsigned long *parent_rate)
{
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);

	if ((gate->max_rate) && (gate->current_rate > gate->max_rate) && nvt_composite_gate_clk_is_enabled(hw) && log_index_cgate) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld) !!!!\n",
			   __func__, gate->name, gate->current_rate, gate->max_rate);
	}

	if (gate->divider == NULL) {
		return rate;
	} else
		return clk_divider_ops.round_rate(gate->divider, rate,
										  &gate->parent_rate);
}

static unsigned long nvt_composite_gate_clk_recalc_rate(struct clk_hw *hw,
		unsigned long parent_rate)
{
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);

	if ((gate->max_rate) && (gate->current_rate > gate->max_rate) && nvt_composite_gate_clk_is_enabled(hw) && log_index_cgate) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld) !!!!\n",
			   __func__, gate->name, gate->current_rate, gate->max_rate);
	}

	return gate->current_rate;
}

static int nvt_composite_gate_clk_set_rate(struct clk_hw *hw,
		unsigned long rate,
		unsigned long parent_rate)
{
	int ret;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);

	if (gate->divider == NULL) {
		return 0;
	}

	if ((gate->max_rate) && (gate->current_rate > gate->max_rate) && nvt_composite_gate_clk_is_enabled(hw)) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld), return !!!!\n",
			   __func__, gate->name, gate->current_rate, gate->max_rate);
		return -1;
	}

	/* race condition protect. enter critical section */
	ret = clk_divider_ops.set_rate(gate->divider, rate, gate->parent_rate);
	/* race condition protect. leave critical section */
	if (ret == 0) {
		gate->current_rate = rate;
	}
	return ret;
}

static int nvt_pll_clk_set_ss_rate(struct clk_hw *hw, int steps)
{
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned long flags;
	unsigned int reg_val;
	unsigned long ssc_period_value = 0xBC;

	spin_lock_irqsave(gate->lock, flags);

	/*Disable PLLx*/
	reg_val = CG_GETREG(0x0);
	reg_val &= ~(0x1 << gate->gate_bit_idx);
	CG_SETREG(0x0, reg_val);

	/* Setup period vlaue */
	CG_SETREG(gate->reset_reg_offset, ssc_period_value);

	/* Setup MULFAC */
	CG_SETREG(gate->gate_reg_offset, steps);

	/* Setup SET_SEL */
#if (CLK_DSSC_SETTING_APPLY == 1)
	reg_val = CG_GETREG(gate->div_reg_offset);
	reg_val |= (0x1 << SSC_DSSC);
#if (CLK_SSC_NEW_MODE_ENABLE == 1)
	reg_val |= (0x1 << SSC_NEW_MODE);
#endif
	CG_SETREG(gate->div_reg_offset, reg_val);
#endif

	/*Write 1 to SSC_EN*/
	reg_val = CG_GETREG(gate->div_reg_offset);
	if (steps == 0) {
		reg_val &= ~0x1;
	} else {
		reg_val |= 0x1;
	}
	CG_SETREG(gate->div_reg_offset, reg_val);

	/*Enable PLLx*/
	reg_val = CG_GETREG(0x0);
	reg_val |= (0x1 << gate->gate_bit_idx);
	CG_SETREG(0x0, reg_val);

	spin_unlock_irqrestore(gate->lock, flags);
	return 0;
}

static int nvt_composite_gate_clk_set_phase(struct clk_hw *hw, int enable)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	if (gate->gate_reg_offset > SSC_BOUND && gate->gate_reg_offset < SSC_BOUND_END) {
		nvt_pll_clk_set_ss_rate(hw, enable);
	} else if (gate->autogating_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gate->lock, flags);
		if (gate->is_ep_base) {
			idx = gate->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gate->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gate->autogating_reg_offset);

				if (enable == 0) {
					reg_val &= ~(0x1 << gate->autogating_bit_idx);
				} else {
					reg_val |= (0x1 << gate->autogating_bit_idx);
				}

				CG_EP_SETREG(idx, gate->autogating_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gate->autogating_reg_offset);

			if (enable == 0) {
				reg_val &= ~(0x1 << gate->autogating_bit_idx);
			} else {
				reg_val |= (0x1 << gate->autogating_bit_idx);
			}

			CG_SETREG(gate->autogating_reg_offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gate->lock, flags);
	}

	return 0;
}

static int nvt_composite_gate_clk_get_phase(struct clk_hw *hw)
{
	unsigned long flags;
	int is_enabled = 0;
	struct nvt_composite_gate_clk *gate =
		container_of(hw, struct nvt_composite_gate_clk, cgate_hw);
	unsigned int idx;

	if (gate->autogating_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gate->lock, flags);
		if (gate->is_ep_base) {
			idx = gate->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gate->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				is_enabled = (CG_EP_GETREG(idx, gate->autogating_reg_offset) & (0x1 << gate->autogating_bit_idx)) ? 1 : 0;
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			is_enabled = (CG_GETREG(gate->autogating_reg_offset) & (0x1 << gate->autogating_bit_idx)) ? 1 : 0;
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gate->lock, flags);
	}

	return is_enabled;
}

static const struct clk_ops nvt_composite_gate_clk_ops = {
	.prepare = nvt_composite_gate_clk_prepare,
	.unprepare = nvt_composite_gate_clk_unprepare,
	.is_prepared = nvt_composite_gate_clk_is_prepared,
	.enable = nvt_composite_gate_clk_enable,
	.disable = nvt_composite_gate_clk_disable,
	.is_enabled = nvt_composite_gate_clk_is_enabled,
	.round_rate = nvt_composite_gate_clk_round_rate,
	.recalc_rate = nvt_composite_gate_clk_recalc_rate,
	.set_rate = nvt_composite_gate_clk_set_rate,
	.set_phase = nvt_composite_gate_clk_set_phase,
	.get_phase = nvt_composite_gate_clk_get_phase,
};

int nvt_composite_gate_clk_register(struct nvt_composite_gate_clk
									composite_gate_clks[], int array_size,
									spinlock_t *cg_spinlock)
{
	struct clk *clk;
	struct clk_init_data init;
	struct nvt_composite_gate_clk *p_cgate_clk;
	const char *parent_name;
	char *pstr;
	int i, ret = 0;

	pstr = kzalloc(CLK_NAME_STR_SIZE, GFP_KERNEL);
	if (!pstr) {
		ret = -EPERM;
		pr_err("%s: failed to alloc string buf!\n", __func__);
		goto err;
	}

	for (i = 0; i < array_size; i++) {
		snprintf(pstr, CLK_NAME_STR_SIZE, "%s_div",
				 composite_gate_clks[i].name);

		p_cgate_clk = NULL;
		p_cgate_clk =
			kzalloc(sizeof(struct nvt_composite_gate_clk), GFP_KERNEL);
		if (!p_cgate_clk) {
			pr_err("%s: failed to alloc cgate_clk!\n", __func__);
			kfree(pstr);
			return -EPERM;
		}

		memcpy(p_cgate_clk->name, composite_gate_clks[i].name,
			   CLK_NAME_STR_SIZE);
		p_cgate_clk->div_reg_offset =
			composite_gate_clks[i].div_reg_offset;
		p_cgate_clk->div_bit_idx = composite_gate_clks[i].div_bit_idx;
		p_cgate_clk->div_bit_width =
			composite_gate_clks[i].div_bit_width;
		p_cgate_clk->gate_reg_offset =
			composite_gate_clks[i].gate_reg_offset;
		p_cgate_clk->gate_bit_idx = composite_gate_clks[i].gate_bit_idx;
		p_cgate_clk->do_enable = composite_gate_clks[i].do_enable;
		p_cgate_clk->reset_reg_offset =
			composite_gate_clks[i].reset_reg_offset;
		p_cgate_clk->reset_bit_idx =
			composite_gate_clks[i].reset_bit_idx;
		p_cgate_clk->do_reset = composite_gate_clks[i].do_reset;
		p_cgate_clk->autogating_reg_offset =
			composite_gate_clks[i].autogating_reg_offset;
		p_cgate_clk->autogating_bit_idx =
			composite_gate_clks[i].autogating_bit_idx;
		p_cgate_clk->do_autogating = composite_gate_clks[i].do_autogating;
		p_cgate_clk->max_rate = composite_gate_clks[i].max_rate;
		p_cgate_clk->is_ep_base = composite_gate_clks[i].is_ep_base;
		p_cgate_clk->lock = cg_spinlock;

		if (composite_gate_clks[i].div_bit_width == 0) {
			/* No clock divider */
			snprintf(pstr, CLK_NAME_STR_SIZE, "%s",
					 composite_gate_clks[i].parent_name);
			p_cgate_clk->divider = NULL;
		} else {
			clk = clk_register_divider(NULL, pstr,
									   composite_gate_clks[i].parent_name,
									   CLK_GET_RATE_NOCACHE,
									   (p_cgate_clk->is_ep_base ? cg_ep_base[cg_ep_idx] : cg_base) +
									   composite_gate_clks[i].div_reg_offset,
									   composite_gate_clks[i].div_bit_idx,
									   composite_gate_clks[i].div_bit_width,
									   composite_gate_clks[i].div_flags,
									   cg_spinlock);
			p_cgate_clk->divider = __clk_get_hw(clk);
			p_cgate_clk->parent_rate =
				clk_get_rate(clk_get_parent(clk));
		}

		if (p_cgate_clk->divider != NULL) {
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
			if (strstr(p_cgate_clk->name, "nand") == NULL && strstr(p_cgate_clk->name, "nor") == NULL) {
#endif
				if (!fastboot) {
					/* race condition protect. enter critical section */
					clk_divider_ops.set_rate(p_cgate_clk->divider,
											 composite_gate_clks
											 [i].current_rate,
											 p_cgate_clk->parent_rate);
					/* race condition protect. leave critical section */
				}

				p_cgate_clk->current_rate =
					composite_gate_clks[i].current_rate;
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
			} else {
				int reg_val, divider;
				reg_val = CG_GETREG(p_cgate_clk->div_reg_offset);
				reg_val &= (div_mask(p_cgate_clk->div_bit_width) << p_cgate_clk->div_bit_idx);
				divider = (reg_val >> p_cgate_clk->div_bit_idx);

				p_cgate_clk->current_rate = p_cgate_clk->parent_rate / (divider + 1);

				clk_divider_ops.set_rate(p_cgate_clk->divider,
										 p_cgate_clk->current_rate,
										 p_cgate_clk->parent_rate);
			}
#endif
		}

		init.name = composite_gate_clks[i].name;
		init.ops = &nvt_composite_gate_clk_ops;
		init.flags = CLK_IGNORE_UNUSED | CLK_GET_RATE_NOCACHE;
		init.num_parents = 1;
		parent_name = pstr;
		init.parent_names = &parent_name;
		p_cgate_clk->cgate_hw.init = &init;

		list_add_tail(&p_cgate_clk->list, &nvt_clk_gate_list);
		clk = clk_register(NULL, &(p_cgate_clk->cgate_hw));
		if (IS_ERR(clk)) {
			pr_err("%s: failed to register clk %s!\n", __func__,
				   p_cgate_clk->name);
			ret = -EPERM;
			goto err;
		}

		if (clk_register_clkdev(clk, p_cgate_clk->name, NULL)) {
			pr_err("%s: failed to register lookup %s!\n", __func__,
				   p_cgate_clk->name);
			ret = -EPERM;
			goto err;
		} else {
			if (p_cgate_clk->divider == NULL) {
				p_cgate_clk->parent_rate =
					p_cgate_clk->current_rate =
						clk_get_rate(clk_get_parent(clk));
			}
			if (composite_gate_clks[i].do_enable) {
				ret = clk_prepare_enable(clk);
				if (ret < 0)
					pr_err("%s prepare & enable failed!\n",
						   p_cgate_clk->name);
			}

			ret = clk_set_phase(clk, composite_gate_clks[i].do_autogating);
			if (ret < 0)
				pr_err("%s enable autogating failed!\n",
					   p_cgate_clk->name);
		}
	}

	log_index_cgate = 1;

	kfree(pstr);

err:
	return ret;
}
EXPORT_SYMBOL(nvt_composite_gate_clk_register);

static int nvt_composite_group_pwm_clk_prepare(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);
	unsigned int idx;

	if (gpwm->reset_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gpwm->lock, flags);
		if (gpwm->is_ep_base) {
			idx = gpwm->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gpwm->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gpwm->reset_reg_offset);
				if ((reg_val & (0x1 << gpwm->reset_bit_idx)) == 0) {
					reg_val |= 0x1 << gpwm->reset_bit_idx;
					CG_EP_SETREG(idx, gpwm->reset_reg_offset, reg_val);
				}
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gpwm->reset_reg_offset);
			if ((reg_val & (0x1 << gpwm->reset_bit_idx)) == 0) {
				reg_val |= 0x1 << gpwm->reset_bit_idx;
				CG_SETREG(gpwm->reset_reg_offset, reg_val);
			}
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gpwm->lock, flags);
	}

	return 0;
}

static void nvt_composite_group_pwm_clk_unprepare(struct clk_hw *hw)
{
	/* Do nothing */
}

static int nvt_composite_group_pwm_clk_is_prepared(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);
	unsigned int idx;

	if (gpwm->reset_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(gpwm->lock, flags);
		/* Check if RSTN bit is released */
		if (gpwm->is_ep_base) {
			idx = gpwm->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(gpwm->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, gpwm->reset_reg_offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(gpwm->reset_reg_offset);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(gpwm->lock, flags);
		return (reg_val & (0x1 << gpwm->reset_bit_idx));
	} else {
		return 0;
	}
}

static int nvt_composite_group_pwm_clk_enable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(gpwm->lock, flags);
	if (gpwm->is_ep_base) {
		idx = gpwm->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(gpwm->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			reg_val = CG_EP_GETREG(idx, gpwm->gate_reg_offset);
			reg_val |= (0x1 << gpwm->gate_bit_idx);
			CG_EP_SETREG(idx, gpwm->gate_reg_offset, reg_val);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		reg_val = CG_GETREG(gpwm->gate_reg_offset);
		reg_val |= (0x1 << gpwm->gate_bit_idx);
		CG_SETREG(gpwm->gate_reg_offset, reg_val);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(gpwm->lock, flags);

	return 0;
}

static void nvt_composite_group_pwm_clk_disable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(gpwm->lock, flags);
	if (gpwm->is_ep_base) {
		idx = gpwm->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(gpwm->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return;
		}

		if (cg_ep_base[idx]) {
			reg_val = CG_EP_GETREG(idx, gpwm->gate_reg_offset);
			reg_val &= ~(0x1 << gpwm->gate_bit_idx);
			CG_EP_SETREG(idx, gpwm->gate_reg_offset, reg_val);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		reg_val = CG_GETREG(gpwm->gate_reg_offset);
		reg_val &= ~(0x1 << gpwm->gate_bit_idx);
		CG_SETREG(gpwm->gate_reg_offset, reg_val);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(gpwm->lock, flags);
}

static int nvt_composite_group_pwm_clk_is_enabled(struct clk_hw *hw)
{
	unsigned long flags;
	bool is_enabled;
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(gpwm->lock, flags);
	if (gpwm->is_ep_base) {
		idx = gpwm->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(gpwm->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -EINVAL;
		}

		if (cg_ep_base[idx]) {
			is_enabled = CG_EP_GETREG(idx, gpwm->gate_reg_offset) & (0x1 << gpwm->gate_bit_idx);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		is_enabled = CG_GETREG(gpwm->gate_reg_offset) & (0x1 << gpwm->gate_bit_idx);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(gpwm->lock, flags);

	return is_enabled;
}

static long nvt_composite_group_pwm_clk_round_rate(struct clk_hw *hw,
		unsigned long rate,
		unsigned long *parent_rate)
{
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);

	if (gpwm->divider == NULL) {
		return rate;
	} else
		return clk_divider_ops.round_rate(gpwm->divider, rate,
										  &gpwm->parent_rate);
}

static unsigned long nvt_composite_group_pwm_clk_recalc_rate(struct clk_hw *hw,
		unsigned long
		parent_rate)
{
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);
	return gpwm->current_rate;
}

static int nvt_composite_group_pwm_clk_set_rate(struct clk_hw *hw,
		unsigned long rate,
		unsigned long parent_rate)
{
	int ret;
	struct nvt_composite_group_pwm_clk *gpwm =
		container_of(hw, struct nvt_composite_group_pwm_clk, cgpwm_hw);

	if (gpwm->divider == NULL) {
		return 0;
	}
	/* race condition protect. enter critical section */
	ret = clk_divider_ops.set_rate(gpwm->divider, rate, gpwm->parent_rate);
	/* race condition protect. leave critical section */
	if (ret == 0) {
		gpwm->current_rate = rate;
	}
	return ret;
}

static const struct clk_ops nvt_composite_group_pwm_clk_ops = {
	.prepare = nvt_composite_group_pwm_clk_prepare,
	.unprepare = nvt_composite_group_pwm_clk_unprepare,
	.is_prepared = nvt_composite_group_pwm_clk_is_prepared,
	.enable = nvt_composite_group_pwm_clk_enable,
	.disable = nvt_composite_group_pwm_clk_disable,
	.is_enabled = nvt_composite_group_pwm_clk_is_enabled,
	.round_rate = nvt_composite_group_pwm_clk_round_rate,
	.recalc_rate = nvt_composite_group_pwm_clk_recalc_rate,
	.set_rate = nvt_composite_group_pwm_clk_set_rate,
};

/*
int nvt_composite_group_pwm_clk_register(struct nvt_composite_group_pwm_clk
                     composite_group_pwm_clks[],
                     int array_size,
                     spinlock_t *cg_spinlock)
{
    struct clk *clk, *div_clk;
    struct clk_init_data init;
    struct nvt_composite_group_pwm_clk *p_cgpwm_clk;
    const char *parent_name;
    char *pstr1, *pstr2;
    int i, j, ret = 0;

    pstr1 = kzalloc(CLK_NAME_STR_SIZE, GFP_KERNEL);
    if (!pstr1) {
        ret = -EPERM;
        pr_err("%s: failed to alloc string buf!\n", __func__);
        goto err;
    }
    pstr2 = kzalloc(CLK_NAME_STR_SIZE, GFP_KERNEL);
    if (!pstr2) {
        ret = -EPERM;
        pr_err("%s: failed to alloc string buf!\n", __func__);
        goto err;
    }

    for (i = 0; i < array_size; i++) {
        if (composite_group_pwm_clks[i].div_bit_width == 0) {
            pr_err("%s: PWM clock should have a divider HW!\n",
                   __func__);
            ret = -EPERM;
            goto err;
        }
        if (composite_group_pwm_clks[i].gate_bit_start_idx >
            composite_group_pwm_clks[i].gate_bit_end_idx) {
            pr_err
                ("%s: PWM start idx should be less than end idx!\n",
                 __func__);
            ret = -EPERM;
            goto err;
        }
        snprintf(pstr1, CLK_NAME_STR_SIZE, "pwm_clk%d-%d_div",
             composite_group_pwm_clks[i].gate_bit_start_idx,
             composite_group_pwm_clks[i].gate_bit_end_idx);

        div_clk =
            clk_register_divider(NULL, pstr1,
                     composite_group_pwm_clks
                     [i].parent_name,
                     CLK_GET_RATE_NOCACHE,
                     cg_base +
                     composite_group_pwm_clks
                     [i].div_reg_offset,
                     composite_group_pwm_clks
                     [i].div_bit_idx,
                     composite_group_pwm_clks
                     [i].div_bit_width,
                     composite_group_pwm_clks
                     [i].div_flags, cg_spinlock);

        for (j = composite_group_pwm_clks[i].gate_bit_start_idx;
             j <= composite_group_pwm_clks[i].gate_bit_end_idx; j++) {

            p_cgpwm_clk = NULL;
            p_cgpwm_clk =
                kzalloc(sizeof(struct nvt_composite_group_pwm_clk),
                    GFP_KERNEL);
            if (!p_cgpwm_clk) {
                pr_err("%s: failed to alloc cgpwm_clk!\n",
                       __func__);
                kfree(pstr1);
                ret = -EPERM;
                goto err;
            }

            p_cgpwm_clk->div_reg_offset =
                composite_group_pwm_clks[i].div_reg_offset;
            p_cgpwm_clk->div_bit_idx =
                composite_group_pwm_clks[i].div_bit_idx;
            p_cgpwm_clk->div_bit_width =
                composite_group_pwm_clks[i].div_bit_width;
            p_cgpwm_clk->gate_reg_offset =
                composite_group_pwm_clks[i].gate_reg_offset;
            p_cgpwm_clk->gate_bit_start_idx =
                composite_group_pwm_clks[i].gate_bit_start_idx;
            p_cgpwm_clk->gate_bit_end_idx =
                composite_group_pwm_clks[i].gate_bit_end_idx;
            p_cgpwm_clk->do_enable =
                composite_group_pwm_clks[i].do_enable;
            p_cgpwm_clk->reset_reg_offset =
                composite_group_pwm_clks[i].reset_reg_offset;
            p_cgpwm_clk->reset_bit_idx =
                composite_group_pwm_clks[i].reset_bit_idx;
            p_cgpwm_clk->gate_bit_idx = j;
            p_cgpwm_clk->lock = cg_spinlock;

            p_cgpwm_clk->divider = __clk_get_hw(div_clk);
            p_cgpwm_clk->parent_rate =
                clk_get_rate(clk_get_parent(div_clk));
            p_cgpwm_clk->current_rate =
                composite_group_pwm_clks[i].current_rate;
            p_cgpwm_clk->is_ep_base = composite_group_pwm_clks[i].is_ep_base;

            snprintf(pstr2, CLK_NAME_STR_SIZE, "pwm_clk.%d", j);
            init.name = pstr2;
            init.ops = &nvt_composite_group_pwm_clk_ops;
            init.flags = CLK_IGNORE_UNUSED | CLK_GET_RATE_NOCACHE;
            init.num_parents = 1;
            parent_name = pstr1;
            init.parent_names = &parent_name;

            p_cgpwm_clk->cgpwm_hw.init = &init;
            clk = clk_register(NULL, &(p_cgpwm_clk->cgpwm_hw));
            if (IS_ERR(clk)) {
                pr_err("%s: failed to register clk %s!",
                       __func__, pstr2);
                ret = -EPERM;
                goto err;
            }
            if (clk_register_clkdev(clk, pstr2, NULL)) {
                pr_err("%s: failed to register lookup %s!",
                       __func__, pstr2);
                ret = -EPERM;
                goto err;
            } else {
                if (composite_group_pwm_clks[i].do_enable) {
                    ret = clk_prepare_enable(clk);
                    if (ret < 0)
                        pr_err
                            ("%s prepare & enable failed!",
                             pstr2);
                }
            }
        }
    }
    kfree(pstr1);
    kfree(pstr2);
err:
    return ret;
}
*/

static int nvt_composite_mux_clk_is_enabled(struct clk_hw *hw)
{
	unsigned long flags;
	bool is_enabled;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned int idx;

	/* race condition protect. enter critical section */
	spin_lock_irqsave(mux->lock, flags);
	if (mux->is_ep_base) {
		idx = mux->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(mux->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -EINVAL;
		}

		if (cg_ep_base[idx]) {
			is_enabled = CG_EP_GETREG(idx, mux->gate_reg_offset) & (0x1 << mux->gate_bit_idx);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		is_enabled = CG_GETREG(mux->gate_reg_offset) & (0x1 << mux->gate_bit_idx);
	}
	/* race condition protect. leave critical section */
	spin_unlock_irqrestore(mux->lock, flags);

	return is_enabled;
}

static int nvt_composite_mux_clk_prepare(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	int keep_do_reset = 1;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned int idx;

	if (strstr(mux->name, "lcd") != NULL || strstr(mux->name, "hdmi") != NULL) {
		/* Reset always changes from 0 -> 1 or 1 -> 0 -> 1 */
		pr_info("%s: %s reset\n", __func__, mux->name);
	}

	if (fastboot && nvt_composite_mux_clk_is_enabled(hw)) {
		keep_do_reset = 0;
	}

	if (mux->do_reset && keep_do_reset) {
		if (mux->reset_reg_offset != 0) {
			/* race condition protect. enter critical section */
			spin_lock_irqsave(mux->lock, flags);
			if (mux->is_ep_base) {
				idx = mux->is_ep_base - CHIP_EP0;
				if (NVT_EP_NUM_LIMIT <= idx) {
					spin_unlock_irqrestore(mux->lock, flags);
					pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
					return -1;
				}

				if (cg_ep_base[idx]) {
					reg_val = CG_EP_GETREG(idx, mux->reset_reg_offset);
					reg_val &= ~(0x1 << mux->reset_bit_idx);
					CG_EP_SETREG(idx, mux->reset_reg_offset, reg_val);
				} else {
					pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
				}
			} else {
				reg_val = CG_GETREG(mux->reset_reg_offset);
				reg_val &= ~(0x1 << mux->reset_bit_idx);
				CG_SETREG(mux->reset_reg_offset, reg_val);
			}
			/* race condition protect. leave critical section */
			spin_unlock_irqrestore(mux->lock, flags);
			udelay(10);
		}
	}

	if (mux->reset_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->reset_reg_offset);
				if ((reg_val & (0x1 << mux->reset_bit_idx)) == 0) {
					reg_val |= 0x1 << mux->reset_bit_idx;
					CG_EP_SETREG(idx, mux->reset_reg_offset, reg_val);
					udelay(10);
				}
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->reset_reg_offset);
			if ((reg_val & (0x1 << mux->reset_bit_idx)) == 0) {
				reg_val |= 0x1 << mux->reset_bit_idx;
				CG_SETREG(mux->reset_reg_offset, reg_val);
				udelay(10);
			}
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
	}

	return 0;
}

static void nvt_composite_mux_clk_unprepare(struct clk_hw *hw)
{
	/* Do nothing */
}

static int nvt_composite_mux_clk_is_prepared(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned int idx;

	if (mux->reset_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		/* Check if RSTN bit is released */
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->reset_reg_offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->reset_reg_offset);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
		return (reg_val & (0x1 << mux->reset_bit_idx));
	} else {
		return 0;
	}
}

static int nvt_composite_mux_clk_enable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned int idx;

	if ((mux->max_rate) && (mux->current_rate > mux->max_rate)) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld), return !!!!\n",
			   __func__, mux->name, mux->current_rate, mux->max_rate);
		return -1;
	}

	if (mux->gate_reg_offset == SIEMCLK_COMM_CLK_EN_REG0_OFFSET) {
		unsigned long offset = mux->gate_reg_offset & SIEMCLK_COMM_MASK;

		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
				reg_val |= (0x1 << mux->gate_bit_idx);
				reg_val |= (0x1 << (mux->gate_bit_idx + SIEMCLK_COMM_EN_SHIFT));
				CG_EP_SETREG(idx, offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
			reg_val |= (0x1 << mux->gate_bit_idx);
			reg_val |= (0x1 << (mux->gate_bit_idx + SIEMCLK_COMM_EN_SHIFT));
			CG_SETREG(offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);

		return 0;
	}

	if (mux->gate_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->gate_reg_offset);
				reg_val |= (0x1 << mux->gate_bit_idx);
				CG_EP_SETREG(idx, mux->gate_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->gate_reg_offset);
			reg_val |= (0x1 << mux->gate_bit_idx);
			CG_SETREG(mux->gate_reg_offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
	}

	return 0;
}

static void nvt_composite_mux_clk_disable(struct clk_hw *hw)
{
	unsigned int reg_val;
	unsigned long flags;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned int idx;

	if (mux->gate_reg_offset == SIEMCLK_COMM_CLK_EN_REG0_OFFSET) {
		unsigned long offset = mux->gate_reg_offset & SIEMCLK_COMM_MASK;

		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
				reg_val &= ~(0x1 << mux->gate_bit_idx);
				reg_val &= ~(0x1 << (mux->gate_bit_idx + SIEMCLK_COMM_EN_SHIFT));
				CG_EP_SETREG(idx, offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
			reg_val &= ~(0x1 << mux->gate_bit_idx);
			reg_val &= ~(0x1 << (mux->gate_bit_idx + SIEMCLK_COMM_EN_SHIFT));
			CG_SETREG(offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
		return;
	}

	if (mux->gate_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->gate_reg_offset);
				reg_val &= ~(0x1 << mux->gate_bit_idx);
				CG_EP_SETREG(idx, mux->gate_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->gate_reg_offset);
			reg_val &= ~(0x1 << mux->gate_bit_idx);
			CG_SETREG(mux->gate_reg_offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
	}
}

static long nvt_composite_mux_clk_round_rate(struct clk_hw *hw,
		unsigned long rate,
		unsigned long *prate)
{
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	u32 best_div, max_div;

	if (!(mux->div_bit_width)) {
		return mux->current_rate;
	}

	max_div = div_mask(mux->div_bit_width);

	best_div = DIV_ROUND_UP(*prate, rate);

	if (best_div < 1) {
		best_div = 1;
	}
	if (best_div > max_div) {
		best_div = max_div + 1;
	}

	mux->current_rate = *prate / best_div;

	if ((mux->max_rate) && (mux->current_rate > mux->max_rate) && nvt_composite_mux_clk_is_enabled(hw) && log_index_cmux) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld) !!!!\n",
			   __func__, mux->name, mux->current_rate, mux->max_rate);
	}

	return mux->current_rate;
}

static unsigned long nvt_composite_mux_clk_recalc_rate(struct clk_hw *hw,
		unsigned long parent_rate)
{
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned long flags;
	u32 divider, reg_val;
	unsigned int idx;

	if (mux->div_reg_offset == SIEMCLK_COMM_CLK_DIV_REG0_OFFSET) {
		unsigned long offset = mux->div_reg_offset & SIEMCLK_COMM_MASK;
		unsigned long siemclk1_rate, siemclk2_rate;

		/*Update current rate with hardware runtime value*/
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
		}
		reg_val &= (div_mask(mux->div_bit_width) << mux->div_bit_idx);
		divider = (reg_val >> mux->div_bit_idx);
		spin_unlock_irqrestore(mux->lock, flags);

		siemclk1_rate = parent_rate / (divider + 1);

		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
		}
		reg_val &= (div_mask(mux->div_bit_width) <<
					(mux->div_bit_idx + SIEMCLK_COMM_DIV_SHIFT));
		divider = (reg_val >>
				   (mux->div_bit_idx + SIEMCLK_COMM_DIV_SHIFT));
		spin_unlock_irqrestore(mux->lock, flags);

		siemclk2_rate = parent_rate / (divider + 1);

		mux->current_rate = (siemclk1_rate == siemclk2_rate) ?
							siemclk1_rate : 0;

		return mux->current_rate;
	}

	/*If there is no divider, parent rate equals to current rate*/
	if (!(mux->div_bit_width)) {
		mux->current_rate = parent_rate;
	} else {
		/*Update current rate with hardware runtime value*/
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->div_reg_offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->div_reg_offset);
		}
		reg_val &= (div_mask(mux->div_bit_width) << mux->div_bit_idx);
		divider = (reg_val >> mux->div_bit_idx);
		spin_unlock_irqrestore(mux->lock, flags);

		mux->current_rate = parent_rate / (divider + 1);
	}

	if ((mux->max_rate) && (mux->current_rate > mux->max_rate) && nvt_composite_mux_clk_is_enabled(hw) && log_index_cmux) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld) !!!!\n",
			   __func__, mux->name, mux->current_rate, mux->max_rate);
	}

	return mux->current_rate;
}

static int nvt_composite_mux_clk_set_rate(struct clk_hw *hw,
		unsigned long rate,
		unsigned long parent_rate)
{
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned long flags;
	u32 divider, reg_val;
	unsigned int idx;

	if (!(mux->div_reg_offset)) {
		return 0;
	}

	if ((mux->max_rate) && (mux->current_rate > mux->max_rate) && nvt_composite_mux_clk_is_enabled(hw)) {
		pr_err("!!!! %s: %s current_freq(%ld) exceed max_freq(%ld), return !!!!\n",
			   __func__, mux->name, mux->current_rate, mux->max_rate);
		return -1;
	}

	divider = (parent_rate / rate);
	if (!divider) {
		divider = 1;
	}

	if (mux->div_reg_offset == SIEMCLK_COMM_CLK_DIV_REG0_OFFSET) {
		unsigned long offset = mux->div_reg_offset & SIEMCLK_COMM_MASK;

		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
				reg_val &= ~(div_mask(mux->div_bit_width) << mux->div_bit_idx);
				reg_val &= ~(div_mask(mux->div_bit_width) <<
							 (mux->div_bit_idx + SIEMCLK_COMM_DIV_SHIFT));
				CG_EP_SETREG(idx, offset, reg_val);
				udelay(2);
				reg_val |= ((divider - 1) << mux->div_bit_idx);
				reg_val |= ((divider - 1) <<
							(mux->div_bit_idx + SIEMCLK_COMM_DIV_SHIFT));
				CG_EP_SETREG(idx, offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
			reg_val &= ~(div_mask(mux->div_bit_width) << mux->div_bit_idx);
			reg_val &= ~(div_mask(mux->div_bit_width) <<
						 (mux->div_bit_idx + SIEMCLK_COMM_DIV_SHIFT));
			CG_SETREG(offset, reg_val);
			udelay(2);
			reg_val |= ((divider - 1) << mux->div_bit_idx);
			reg_val |= ((divider - 1) <<
						(mux->div_bit_idx + SIEMCLK_COMM_DIV_SHIFT));
			CG_SETREG(offset, reg_val);
		}
		spin_unlock_irqrestore(mux->lock, flags);

		return 0;
	}


	spin_lock_irqsave(mux->lock, flags);
	if (mux->is_ep_base) {
		idx = mux->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			spin_unlock_irqrestore(mux->lock, flags);
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			reg_val = CG_EP_GETREG(idx, mux->div_reg_offset);
			reg_val &= ~(div_mask(mux->div_bit_width) << mux->div_bit_idx);
			reg_val |= ((divider - 1) << mux->div_bit_idx);
			CG_EP_SETREG(idx, mux->div_reg_offset, reg_val);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		reg_val = CG_GETREG(mux->div_reg_offset);
		reg_val &= ~(div_mask(mux->div_bit_width) << mux->div_bit_idx);
		reg_val |= ((divider - 1) << mux->div_bit_idx);
		CG_SETREG(mux->div_reg_offset, reg_val);
	}
	spin_unlock_irqrestore(mux->lock, flags);

	return 0;
}

static int nvt_composite_mux_clk_set_parent(struct clk_hw *hw, u8 index)
{
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned long flags;
	u32 reg_val;
	unsigned int idx;

	if (strstr(mux->name, "lcd") != NULL || strstr(mux->name, "hdmi") != NULL) {
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->mux_reg_offset);
#ifdef CONFIG_NVT_IVOT_PLAT_NA51090
				//patch for IC write/read bug, offset 0x20, write bit21, read bit22
				if ((mux->mux_reg_offset == 0x20) && (reg_val & (0x1 << 22))) {
					reg_val |= 1 << 21;
				}
#endif
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
				return -1;
			}
		} else {
			reg_val = CG_GETREG(mux->mux_reg_offset);
#ifdef CONFIG_NVT_IVOT_PLAT_NA51090
			//patch for IC write/read bug, offset 0x20, write bit21, read bit22
			if ((mux->mux_reg_offset == 0x20) && (reg_val & (0x1 << 22))) {
				reg_val |= 1 << 21;
			}
#endif
		}

		reg_val &= (div_mask(mux->mux_bit_width) << mux->mux_bit_idx);
		if (reg_val != (index << mux->mux_bit_idx)) {
			pr_info("%s: Change %s clock parent to 0x%x\n", __func__, mux->name, index);
		}
	}

	if (mux->mux_reg_offset == SIEMCLK_COMM_CLK_RATE_REG0_OFFSET) {
		unsigned long offset = mux->mux_reg_offset & SIEMCLK_COMM_MASK;

		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
				reg_val &= ~(div_mask(mux->mux_bit_width) << mux->mux_bit_idx);
				reg_val &= ~(div_mask(mux->mux_bit_width) <<
							 (mux->mux_bit_idx + SIEMCLK_COMM_RATE_SHIFT));
				reg_val |= (index << mux->mux_bit_idx);
				reg_val |= (index << (mux->mux_bit_idx + SIEMCLK_COMM_RATE_SHIFT));
				CG_EP_SETREG(idx, offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
			reg_val &= ~(div_mask(mux->mux_bit_width) << mux->mux_bit_idx);
			reg_val &= ~(div_mask(mux->mux_bit_width) <<
						 (mux->mux_bit_idx + SIEMCLK_COMM_RATE_SHIFT));
			reg_val |= (index << mux->mux_bit_idx);
			reg_val |= (index << (mux->mux_bit_idx + SIEMCLK_COMM_RATE_SHIFT));
			CG_SETREG(offset, reg_val);
		}
		spin_unlock_irqrestore(mux->lock, flags);

		return 0;
	}

	if (mux->mux_reg_offset != 0) {
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->mux_reg_offset);
#ifdef CONFIG_NVT_IVOT_PLAT_NA51090
				//patch for IC write/read bug, offset 0x20, write bit21, read bit22
				if ((mux->mux_reg_offset == 0x20) && (reg_val & (0x1 << 22))) {
					reg_val |= 1 << 21;
				}
#endif
				reg_val &= ~(div_mask(mux->mux_bit_width) << mux->mux_bit_idx);
				reg_val |= (index << mux->mux_bit_idx);
				CG_EP_SETREG(idx, mux->mux_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->mux_reg_offset);
#ifdef CONFIG_NVT_IVOT_PLAT_NA51090
			//patch for IC write/read bug, offset 0x20, write bit21, read bit22
			if ((mux->mux_reg_offset == 0x20) && (reg_val & (0x1 << 22))) {
				reg_val |= 1 << 21;
			}
#endif
			reg_val &= ~(div_mask(mux->mux_bit_width) << mux->mux_bit_idx);
			reg_val |= (index << mux->mux_bit_idx);
			CG_SETREG(mux->mux_reg_offset, reg_val);
#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
			if (mux->mux_reg_offset == CG_SYS_CLK_RATE_REG_OFFSET && mux->mux_bit_idx == BIT0) {
				CG_SETREG(CG_SLEEP_MODE_REG_OFFSET, 0x34);
				while ((CG_GETREG(CG_SLEEP_MODE_REG_OFFSET) & (0x1 << 3)) != (0x1 << 3)) {
				}
				CG_SETREG(CG_SLEEP_MODE_REG_OFFSET, 0x28);
				if(index != 1) {
					//Prepare use normal PLL
					//0xF0028000 bit[0] = 0 //switch to 1x mode
					CG_CLRREG32(0x8000, 0x1);
					//resetb_armpll --> disable PLL & BG LDO OFF
					CG_CLRREG32(0x8000 + 0x10, 0x3);
				}
			}
#endif
		}
		spin_unlock_irqrestore(mux->lock, flags);
	}

	return 0;
}

static u8 nvt_composite_mux_clk_get_parent(struct clk_hw *hw)
{
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	u32 reg_val, index;
	unsigned int idx;

	if (mux->mux_reg_offset == SIEMCLK_COMM_CLK_RATE_REG0_OFFSET) {
		unsigned long offset = mux->mux_reg_offset & SIEMCLK_COMM_MASK;

		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, offset);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(offset);
		}
		index = reg_val & (div_mask(mux->mux_bit_width) << mux->mux_bit_idx);

		return index >> mux->mux_bit_idx;
	}

	if (mux->is_ep_base) {
		idx = mux->is_ep_base - CHIP_EP0;
		if (NVT_EP_NUM_LIMIT <= idx) {
			pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
			return -1;
		}

		if (cg_ep_base[idx]) {
			reg_val = CG_EP_GETREG(idx, mux->mux_reg_offset);
		} else {
			pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
		}
	} else {
		reg_val = CG_GETREG(mux->mux_reg_offset);
	}
	index = reg_val & (div_mask(mux->mux_bit_width) << mux->mux_bit_idx);

	return index >> mux->mux_bit_idx;
}

static int nvt_composite_mux_clk_set_phase(struct clk_hw *hw, int enable)
{
	unsigned int reg_val;
	unsigned long flags;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned int idx;

	if (mux->autogating_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				reg_val = CG_EP_GETREG(idx, mux->autogating_reg_offset);

				if (enable == 0) {
					reg_val &= ~(0x1 << mux->autogating_bit_idx);
				} else {
					reg_val |= (0x1 << mux->autogating_bit_idx);
				}

				CG_EP_SETREG(idx, mux->autogating_reg_offset, reg_val);
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			reg_val = CG_GETREG(mux->autogating_reg_offset);

			if (enable == 0) {
				reg_val &= ~(0x1 << mux->autogating_bit_idx);
			} else {
				reg_val |= (0x1 << mux->autogating_bit_idx);
			}

			CG_SETREG(mux->autogating_reg_offset, reg_val);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
	}

	return 0;
}

static int nvt_composite_mux_clk_get_phase(struct clk_hw *hw)
{
	unsigned long flags;
	int is_enabled = 0;
	struct clk_mux *cmux = container_of(hw, struct clk_mux, hw);
	struct nvt_composite_mux_clk *mux =
		container_of(cmux, struct nvt_composite_mux_clk, mux);
	unsigned idx;

	if (mux->autogating_reg_offset != 0) {
		/* race condition protect. enter critical section */
		spin_lock_irqsave(mux->lock, flags);
		if (mux->is_ep_base) {
			idx = mux->is_ep_base - CHIP_EP0;
			if (NVT_EP_NUM_LIMIT <= idx) {
				spin_unlock_irqrestore(mux->lock, flags);
				pr_err("%s: ep_idx[%d] > NVT_EP_NUM_LIMIT[%d], overflow !!\n", __func__, idx, NVT_EP_NUM_LIMIT);
				return -1;
			}

			if (cg_ep_base[idx]) {
				is_enabled = (CG_EP_GETREG(idx, mux->autogating_reg_offset) & (0x1 << mux->autogating_bit_idx)) ? 1 : 0;
			} else {
				pr_err("%s: cg_ep_base[%d] is NULL\n", __func__, idx);
			}
		} else {
			is_enabled = (CG_GETREG(mux->autogating_reg_offset) & (0x1 << mux->autogating_bit_idx)) ? 1 : 0;
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
	}

	return is_enabled;
}

static const struct clk_ops nvt_composite_mux_clk_ops = {
	.prepare = nvt_composite_mux_clk_prepare,
	.unprepare = nvt_composite_mux_clk_unprepare,
	.is_prepared = nvt_composite_mux_clk_is_prepared,
	.enable = nvt_composite_mux_clk_enable,
	.disable = nvt_composite_mux_clk_disable,
	.is_enabled = nvt_composite_mux_clk_is_enabled,
	.round_rate = nvt_composite_mux_clk_round_rate,
	.recalc_rate = nvt_composite_mux_clk_recalc_rate,
	.set_rate = nvt_composite_mux_clk_set_rate,
	.set_parent = nvt_composite_mux_clk_set_parent,
	.get_parent = nvt_composite_mux_clk_get_parent,
	.set_phase = nvt_composite_mux_clk_set_phase,
	.get_phase = nvt_composite_mux_clk_get_phase,
};

#ifdef CONFIG_COMMON_CLK_NA51103
/*
 * keep_rate keeps the parent and divider the boot loader set, e.g. for a
 * boot logo.  A boot loader that never set the clock up leaves the divider
 * at 0, and the parent's full rate can be more than the block takes: the
 * AHB80N04R-MH-V3's tree has the LCD210 (lcd2) on a 297 MHz PLL with a
 * 148.5 MHz limit, and enabling it then fails.  In that case bring it to
 * the tree's current_rate before the clock is registered: from the tree's
 * parent if that one is enabled and runs, else from the selected one.  The
 * divider is written before the mux, so the output never goes above what
 * it was.  A clock whose parent cannot be looked up, or that cannot be
 * divided down under its limit, is left as it is.  NA51103 only: its
 * loader trees are the ones this has been checked against.
 */
static void nvt_composite_mux_clk_fix_kept_rate(struct nvt_composite_mux_clk *c,
						void __iomem *base,
						spinlock_t *lock)
{
	u32 mux_mask = (u32)(BIT(c->mux_bit_width) - 1);
	u32 max_div = div_mask(c->div_bit_width) + 1;
	unsigned long flags, prate;
	struct clk *parent, *tree;
	u32 reg, sel, idx, div;

	if (!c->keep_rate || !c->max_rate || !c->current_rate ||
	    !c->div_bit_width || !base ||
	    c->div_reg_offset == SIEMCLK_COMM_CLK_DIV_REG0_OFFSET)
		return;

	sel = (readl(base + c->mux_reg_offset) >> c->mux_bit_idx) & mux_mask;
	div = (readl(base + c->div_reg_offset) >> c->div_bit_idx) &
	      div_mask(c->div_bit_width);
	parent = sel < c->num_parents ? __clk_lookup(c->parent_names[sel]) : NULL;
	if (!parent || clk_get_rate(parent) / (div + 1) <= c->max_rate)
		return;

	idx = sel;
	if (mux_mask && c->parent_idx < c->num_parents && c->parent_idx != sel) {
		tree = __clk_lookup(c->parent_names[c->parent_idx]);
		if (tree && __clk_is_enabled(tree) && clk_get_rate(tree)) {
			idx = c->parent_idx;
			parent = tree;
		}
	}
	prate = clk_get_rate(parent);
	div = clamp_t(u32, DIV_ROUND_UP(prate, c->current_rate), 1, max_div);
	if (prate / div > c->max_rate) {
		pr_warn("%s: over %lu Hz as the boot loader left it, and %s cannot be divided down\n",
			c->name, c->max_rate, c->parent_names[idx]);
		return;
	}

	spin_lock_irqsave(lock, flags);
	reg = readl(base + c->div_reg_offset);
	reg &= ~(div_mask(c->div_bit_width) << c->div_bit_idx);
	reg |= (div - 1) << c->div_bit_idx;
	writel(reg, base + c->div_reg_offset);
	if (idx != sel) {
		reg = readl(base + c->mux_reg_offset);
		reg &= ~(mux_mask << c->mux_bit_idx);
		reg |= idx << c->mux_bit_idx;
		writel(reg, base + c->mux_reg_offset);
	}
	spin_unlock_irqrestore(lock, flags);

	pr_info("%s: not set up by the boot loader, %lu Hz from %s\n",
		c->name, prate / div, c->parent_names[idx]);
}
#endif

int nvt_composite_mux_clk_register(struct nvt_composite_mux_clk
								   composite_mux_clks[], int array_size,
								   spinlock_t *cg_spinlock)
{
	struct clk *clk;
	struct clk_init_data init;
	struct nvt_composite_mux_clk *p_cmux_clk;
#ifdef CONFIG_COMMON_CLK_NA51103
	void __iomem *base;
#endif
	int i, ret = 0;

	for (i = 0; i < array_size; i++) {
		p_cmux_clk = NULL;
		p_cmux_clk =
			kzalloc(sizeof(struct nvt_composite_mux_clk), GFP_KERNEL);
		if (!p_cmux_clk) {
			pr_err("%s: failed to alloc cmux_clk\n", __func__);
			return -EPERM;
		}

		memcpy(p_cmux_clk->name, composite_mux_clks[i].name,
			   CLK_NAME_STR_SIZE);
		p_cmux_clk->mux_reg_offset =
			composite_mux_clks[i].mux_reg_offset;
		p_cmux_clk->mux_bit_idx = composite_mux_clks[i].mux_bit_idx;
		p_cmux_clk->mux_bit_width = composite_mux_clks[i].mux_bit_width;
		p_cmux_clk->div_reg_offset =
			composite_mux_clks[i].div_reg_offset;
		p_cmux_clk->div_bit_idx = composite_mux_clks[i].div_bit_idx;
		p_cmux_clk->div_bit_width = composite_mux_clks[i].div_bit_width;
		p_cmux_clk->gate_reg_offset =
			composite_mux_clks[i].gate_reg_offset;
		p_cmux_clk->gate_bit_idx = composite_mux_clks[i].gate_bit_idx;
		p_cmux_clk->do_enable = composite_mux_clks[i].do_enable;
		p_cmux_clk->reset_reg_offset =
			composite_mux_clks[i].reset_reg_offset;
		p_cmux_clk->reset_bit_idx = composite_mux_clks[i].reset_bit_idx;
		p_cmux_clk->do_reset = composite_mux_clks[i].do_reset;
		p_cmux_clk->autogating_reg_offset =
			composite_mux_clks[i].autogating_reg_offset;
		p_cmux_clk->autogating_bit_idx = composite_mux_clks[i].autogating_bit_idx;
		p_cmux_clk->do_autogating = composite_mux_clks[i].do_autogating;
		p_cmux_clk->max_rate = composite_mux_clks[i].max_rate;
		p_cmux_clk->is_ep_base = composite_mux_clks[i].is_ep_base;
		p_cmux_clk->lock = cg_spinlock;

		init.name = composite_mux_clks[i].name;
		init.ops = &nvt_composite_mux_clk_ops;
		init.flags = CLK_IGNORE_UNUSED | CLK_GET_RATE_NOCACHE;
		init.num_parents = composite_mux_clks[i].num_parents;
		init.parent_names = composite_mux_clks[i].parent_names;

		/* struct clk_mux assignments */
		p_cmux_clk->mux.reg = (p_cmux_clk->is_ep_base ? cg_ep_base[cg_ep_idx] : cg_base) + composite_mux_clks[i].mux_reg_offset;
		p_cmux_clk->mux.shift = composite_mux_clks[i].mux_bit_idx;
		p_cmux_clk->mux.mask = (u32)(BIT(composite_mux_clks[i].mux_bit_width) - 1);
		p_cmux_clk->mux.flags = composite_mux_clks[i].mux_flags;
		p_cmux_clk->mux.lock = cg_spinlock;
		p_cmux_clk->mux.table = NULL;
		p_cmux_clk->mux.hw.init = &init;

#ifdef CONFIG_COMMON_CLK_NA51103
		base = !p_cmux_clk->is_ep_base ? cg_base :
		       cg_ep_idx >= 0 ? cg_ep_base[cg_ep_idx] : NULL;
		nvt_composite_mux_clk_fix_kept_rate(&composite_mux_clks[i], base,
						    cg_spinlock);
#endif

		list_add_tail(&p_cmux_clk->list, &nvt_clk_mux_list);

		clk = clk_register(NULL, &(p_cmux_clk->mux.hw));
		if (IS_ERR(clk)) {
			pr_err("%s: failed to register clk %s\n",
				   __func__, p_cmux_clk->name);
			ret = -EPERM;
			goto err;
		}

		if (clk_register_clkdev(clk, p_cmux_clk->name, NULL)) {
			pr_err("%s: failed to register lookup %s\n",
				   __func__, p_cmux_clk->name);
			ret = -EPERM;
			goto err;
		}

#ifdef CONFIG_NVT_IVOT_PLAT_NA51102
		if (strncmp(p_cmux_clk->name, "cpu_clk", 16) == 0) {
			if (clk_get_rate(clk) == 480000000) {
				composite_mux_clks[i].parent_idx = 2;
			} else if (clk_get_rate(clk) == 80000000) {
				composite_mux_clks[i].parent_idx = 0;
			} else {
				composite_mux_clks[i].parent_idx = 1;
			}
		}
#endif

		/* Skip changing clock parent if you want to keep the clock frequency */
		if (composite_mux_clks[i].keep_rate) {
			struct clk_hw *hw = __clk_get_hw(clk);
			if (hw != NULL) {
				composite_mux_clks[i].parent_idx = nvt_composite_mux_clk_get_parent(hw);
			} else {
				pr_err("%s get clock hw failed!\n",
					   p_cmux_clk->name);
			}
		}

		clk_set_parent(clk,
					   __clk_lookup(composite_mux_clks[i].parent_names
									[composite_mux_clks
									 [i].parent_idx]));

		p_cmux_clk->parent_rate = clk_get_rate(clk_get_parent(clk));

		if ((composite_mux_clks[i].div_bit_width) && (fastboot == 0) && !composite_mux_clks[i].keep_rate) {
			clk_set_rate(clk, composite_mux_clks[i].current_rate);
		}

		p_cmux_clk->current_rate = clk_get_rate(clk);

		if (composite_mux_clks[i].do_enable) {
			ret = clk_prepare_enable(clk);
			if (ret < 0)
				pr_err("%s prepare & enable failed!\n",
					   p_cmux_clk->name);
		}

		ret = clk_set_phase(clk, composite_mux_clks[i].do_autogating);
		if (ret < 0)
			pr_err("%s enable autogating failed!\n",
				   p_cmux_clk->name);

		if (__clk_is_enabled(clk) && fastboot) {
			ret = clk_prepare_enable(clk);
			if (ret < 0)
				pr_err("%s prepare & enable failed!\n",
					   p_cmux_clk->name);
		}
	}

	log_index_cmux = 1;

err:
	return ret;
}
EXPORT_SYMBOL(nvt_composite_mux_clk_register);


int nvt_mux_clk_reset(struct clk *clock, bool reset)
{
	unsigned int reg_val;
	unsigned long flags;
	struct clk_mux *cmux;
	struct nvt_composite_mux_clk *mux;
	struct clk_hw *hw = __clk_get_hw(clock);

	if (!hw) {
		pr_err("%s: clock not found \n", __func__);
		return -EINVAL;
	}

	cmux = container_of(hw, struct clk_mux, hw);
	mux = container_of(cmux, struct nvt_composite_mux_clk, mux);

	if (mux->reset_reg_offset != 0) {
		spin_lock_irqsave(mux->lock, flags);
		/* race condition protect. enter critical section */
		reg_val = CG_GETREG(mux->reset_reg_offset);
		if (reset) {
			reg_val &= ~(0x1 << mux->reset_bit_idx);
			CG_SETREG(mux->reset_reg_offset, reg_val);
			udelay(10);
		} else {
			reg_val |= 0x1 << mux->reset_bit_idx;
			CG_SETREG(mux->reset_reg_offset, reg_val);
			udelay(10);
		}
		/* race condition protect. leave critical section */
		spin_unlock_irqrestore(mux->lock, flags);
	}
	return 0;
}
EXPORT_SYMBOL(nvt_mux_clk_reset);

#if defined(CONFIG_NVT_IVOT_PLAT_NA51102)
int nvt_spread_spectrum(struct clk *clock, unsigned int steps, unsigned long ssc_step, unsigned long ssc_period_value)
{
	struct clk_hw *hw = __clk_get_hw(clock);
	unsigned long flags;
	unsigned int reg_val;
	struct nvt_pll_clk *pll;
	ssc_period_value = 0xBC;

	if (!hw) {
		pr_err("%s: clock not found \n", __func__);
		return -EINVAL;
	}
	pll = container_of(hw, struct nvt_pll_clk, pll_hw);

	spin_lock_irqsave(pll->lock, flags);

	/*Disable PLLx*/
	if (steps) {
		reg_val = CG_GETREG(pll->gate_reg_offset);
		reg_val &= ~(0x1 << pll->gate_bit_idx);
		CG_SETREG(pll->gate_reg_offset, reg_val);
	}

	/* Setup period vlaue */
	CG_SETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG2_MINUS_OFFSET, ssc_period_value);

	/* Setup MULFAC */
	CG_SETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG1_MINUS_OFFSET, steps);

	/* Setup SET_SEL */
	reg_val = CG_GETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG0_MINUS_OFFSET);
	reg_val &= ~(0x3 << SPREAD_SPECTRUM_STEP_OFFSET);
	reg_val |= (ssc_step << SPREAD_SPECTRUM_STEP_OFFSET);
	CG_SETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG0_MINUS_OFFSET, reg_val);

	/* Set spread spectrum mode and dssc */
	reg_val &= ~((0x1 << SPREAD_SPECTRUM_NEW_MODE_OFFSET) | (0x1 << SPREAD_SPECTRUM_DSSC_OFFSET));
	reg_val |= (0x1 << SPREAD_SPECTRUM_DSSC_OFFSET);

	CG_SETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG0_MINUS_OFFSET, reg_val);

	/*Write 1 to SSC_EN*/
	reg_val = CG_GETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG0_MINUS_OFFSET);
	if (steps == 0) {
		reg_val &= ~0x1;
	} else {
		reg_val |= 0x1;
	}
	CG_SETREG(pll->rate_reg_offset - SPREAD_SPECTRUM_REG0_MINUS_OFFSET, reg_val);

	/*Enable PLLx*/
	if (steps) {
		reg_val = CG_GETREG(pll->gate_reg_offset);
		reg_val |= (0x1 << pll->gate_bit_idx);
		CG_SETREG(pll->gate_reg_offset, reg_val);

		if (!(CG_GETREG(pll->status_reg_offset) & (0x1 << pll->gate_bit_idx))) {
			mdelay(3);
		}
	}

	spin_unlock_irqrestore(pll->lock, flags);
	return 0;
}
EXPORT_SYMBOL(nvt_spread_spectrum);
#endif

void nvt_clkmux_pm_suspend(struct nvt_composite_mux_clk *mux)
{
	if (!console_suspend_enabled && (strstr(mux->name, "uart") != NULL))
		return;

	mux->parent_idx = nvt_composite_mux_clk_get_parent(&mux->mux.hw);
	mux->do_autogating = nvt_composite_mux_clk_get_phase(&mux->mux.hw);
	mux->is_enabled = nvt_composite_mux_clk_is_enabled(&mux->mux.hw);

	if (mux->is_enabled) {
		nvt_composite_mux_clk_disable(&mux->mux.hw);
		nvt_composite_mux_clk_unprepare(&mux->mux.hw);
	}
}
EXPORT_SYMBOL(nvt_clkmux_pm_suspend);

void nvt_clkgate_pm_suspend(struct nvt_composite_gate_clk *gate)
{
	if (!console_suspend_enabled && (strstr(gate->name, "uart") != NULL))
		return;

	gate->do_autogating = nvt_composite_gate_clk_get_phase(&gate->cgate_hw);
	gate->is_enabled = nvt_composite_gate_clk_is_enabled(&gate->cgate_hw);

	if (gate->is_enabled) {
		nvt_composite_gate_clk_disable(&gate->cgate_hw);
		nvt_composite_gate_clk_unprepare(&gate->cgate_hw);
	}
}
EXPORT_SYMBOL(nvt_clkgate_pm_suspend);

void nvt_clkpll_pm_suspend(struct nvt_pll_clk *pll)
{
	pll->is_enabled = nvt_pll_clk_is_enabled(&pll->pll_hw);
	if (pll->is_enabled) {
		if (!pll->pll_fixed) {
			nvt_pll_clk_disable(&pll->pll_hw);
		}
	}
}
EXPORT_SYMBOL(nvt_clkpll_pm_suspend);

void nvt_clkmux_pm_resume(struct nvt_composite_mux_clk *mux)
{
	if (!console_suspend_enabled && (strstr(mux->name, "uart") != NULL))
		return;

	if (nvt_composite_mux_clk_set_parent(&mux->mux.hw, mux->parent_idx))
		return;

	if (nvt_composite_mux_clk_set_phase(&mux->mux.hw, mux->do_autogating))
		return;

	if (nvt_composite_mux_clk_set_rate(&mux->mux.hw, mux->current_rate, mux->parent_rate))
		return;

	if (!mux->is_enabled)
		return;

	if (nvt_composite_mux_clk_prepare(&mux->mux.hw))
		return;

	if (nvt_composite_mux_clk_enable(&mux->mux.hw))
		return;
}
EXPORT_SYMBOL(nvt_clkmux_pm_resume);

void nvt_clkgate_pm_resume(struct nvt_composite_gate_clk *gate)
{
	if (!console_suspend_enabled && (strstr(gate->name, "uart") != NULL))
		return;

	if (nvt_composite_gate_clk_set_phase(&gate->cgate_hw, gate->do_autogating))
		return;

	if (nvt_composite_gate_clk_set_rate(&gate->cgate_hw, gate->current_rate, gate->parent_rate))
		return;

	if (!gate->is_enabled)
		return;

	if (nvt_composite_gate_clk_prepare(&gate->cgate_hw))
		return;

	if (nvt_composite_gate_clk_enable(&gate->cgate_hw))
		return;
}
EXPORT_SYMBOL(nvt_clkgate_pm_resume);

void nvt_clkpll_pm_resume(struct nvt_pll_clk *pll)
{
	if (nvt_pll_clk_set_rate(&pll->pll_hw, pll->current_rate, 12000000))
		return;

	if (!pll->is_enabled)
		return;

	if (nvt_pll_clk_enable(&pll->pll_hw))
		return;
}
EXPORT_SYMBOL(nvt_clkpll_pm_resume);

int __maybe_unused nvt_clk_pm_suspend(void)
{
	struct nvt_pll_clk *pll, *_list;
	struct nvt_composite_gate_clk *gate, *_list_gate;
	struct nvt_composite_mux_clk *mux, *_list_mux;

	list_for_each_entry_safe(mux, _list_mux, &nvt_clk_mux_list, list) {
		nvt_clkmux_pm_suspend(mux);
	}

	list_for_each_entry_safe(gate, _list_gate, &nvt_clk_gate_list, list) {
		nvt_clkgate_pm_suspend(gate);
	}

	list_for_each_entry_safe(pll, _list, &nvt_clk_pll_list, list) {
		nvt_clkpll_pm_suspend(pll);
	}

	pr_info("%s: successfully\n", __func__);
	return 0;
}

void __maybe_unused nvt_clk_pm_resume(void)
{
	struct nvt_pll_clk *pll, *_list;
	struct nvt_composite_gate_clk *gate, *_list_gate;
	struct nvt_composite_mux_clk *mux, *_list_mux;

	list_for_each_entry_safe(pll, _list, &nvt_clk_pll_list, list) {
		nvt_clkpll_pm_resume(pll);
	}

	list_for_each_entry_safe(gate, _list_gate, &nvt_clk_gate_list, list) {
		nvt_clkgate_pm_resume(gate);
	}

	list_for_each_entry_safe(mux, _list_mux, &nvt_clk_mux_list, list) {
		nvt_clkmux_pm_resume(mux);
	}
	pr_info("%s: successfully\n", __func__);
}

