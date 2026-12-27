// SPDX-License-Identifier: GPL-2.0-only
/*
 * Clocks and block resets in the PMU of the Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 *
 * The clock table comes from Difan Zhang's Linux 4.19 driver.
 */

#include <linux/bitfield.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/math.h>
#include <linux/mfd/syscon.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/reset-controller.h>
#include <linux/slab.h>

#include <dt-bindings/clock/fullhan,fh8626v100-pmu.h>
#include <dt-bindings/reset/fullhan,fh8626v100-pmu.h>

#define FH_NR_CLKS		(FH8626_CLK_MIPIC_PCLK + 1)

#define PLL_M			GENMASK(7, 0)
#define PLL_N			GENMASK(11, 8)
#define PLL_OD			GENMASK(17, 16)

#define FH_CLK_STRICT_RANGE	BIT(0)

struct fh_clk_desc {
	const char *name;
	const char * const *parents;
	u8 num_parents;
	u8 prediv;
	u8 flags;
	u16 div_reg;
	u16 gate_reg;
	u16 mux_reg;
	u32 div_mask;
	u32 gate_mask;
	u32 mux_mask;
};

struct fh_clk {
	struct clk_hw hw;
	struct regmap *regmap;
	const struct fh_clk_desc *desc;
};

#define to_fh_clk(_hw)	container_of(_hw, struct fh_clk, hw)

static unsigned long fh_pll_recalc_rate(struct clk_hw *hw,
					unsigned long parent_rate)
{
	struct fh_clk *clk = to_fh_clk(hw);
	u32 val, n;

	regmap_read(clk->regmap, clk->desc->div_reg, &val);
	n = FIELD_GET(PLL_N, val);
	if (!n)
		return 0;

	return div_u64((u64)parent_rate * FIELD_GET(PLL_M, val), n) >>
	       FIELD_GET(PLL_OD, val);
}

static const struct clk_ops fh_pll_ops = {
	.recalc_rate = fh_pll_recalc_rate,
};

static int fh_clk_enable(struct clk_hw *hw)
{
	struct fh_clk *clk = to_fh_clk(hw);

	if (!clk->desc->gate_mask)
		return 0;

	return regmap_clear_bits(clk->regmap, clk->desc->gate_reg,
				 clk->desc->gate_mask);
}

static void fh_clk_disable(struct clk_hw *hw)
{
	struct fh_clk *clk = to_fh_clk(hw);

	if (clk->desc->gate_mask)
		regmap_set_bits(clk->regmap, clk->desc->gate_reg,
				clk->desc->gate_mask);
}

static int fh_clk_is_enabled(struct clk_hw *hw)
{
	struct fh_clk *clk = to_fh_clk(hw);

	if (!clk->desc->gate_mask)
		return 1;

	return !regmap_test_bits(clk->regmap, clk->desc->gate_reg,
				 clk->desc->gate_mask);
}

static u8 fh_clk_get_parent(struct clk_hw *hw)
{
	struct fh_clk *clk = to_fh_clk(hw);
	u32 val;

	if (!clk->desc->mux_mask)
		return 0;

	regmap_read(clk->regmap, clk->desc->mux_reg, &val);

	return (val & clk->desc->mux_mask) >> __ffs(clk->desc->mux_mask);
}

static int fh_clk_set_parent(struct clk_hw *hw, u8 index)
{
	struct fh_clk *clk = to_fh_clk(hw);

	if (!clk->desc->mux_mask)
		return 0;

	return regmap_update_bits(clk->regmap, clk->desc->mux_reg,
				  clk->desc->mux_mask,
				  index << __ffs(clk->desc->mux_mask));
}

static unsigned long fh_clk_recalc_rate(struct clk_hw *hw,
					unsigned long parent_rate)
{
	struct fh_clk *clk = to_fh_clk(hw);
	u32 val, div = 1;

	if (clk->desc->div_mask) {
		regmap_read(clk->regmap, clk->desc->div_reg, &val);
		div += (val & clk->desc->div_mask) >>
		       __ffs(clk->desc->div_mask);
	}

	return parent_rate / div / clk->desc->prediv;
}

static int fh_clk_find_div(struct fh_clk *clk, unsigned long rate,
			   unsigned long parent_rate, unsigned long *div)
{
	unsigned long max = 1;

	if (!rate)
		return -EINVAL;

	if (clk->desc->div_mask)
		max += clk->desc->div_mask >> __ffs(clk->desc->div_mask);

	parent_rate /= clk->desc->prediv;

	/*
	 * The 8250 driver takes any answer for the baud rate it asks for,
	 * unless it is an error.
	 */
	if ((clk->desc->flags & FH_CLK_STRICT_RANGE) &&
	    (rate > parent_rate || rate < parent_rate / max))
		return -EINVAL;

	*div = clamp(DIV_ROUND_CLOSEST(parent_rate, rate), 1UL, max);

	return 0;
}

static int fh_clk_determine_rate(struct clk_hw *hw,
				 struct clk_rate_request *req)
{
	struct fh_clk *clk = to_fh_clk(hw);
	unsigned long div;
	int ret;

	ret = fh_clk_find_div(clk, req->rate, req->best_parent_rate, &div);
	if (ret)
		return ret;

	req->rate = req->best_parent_rate / div / clk->desc->prediv;

	return 0;
}

static int fh_clk_set_rate(struct clk_hw *hw, unsigned long rate,
			   unsigned long parent_rate)
{
	struct fh_clk *clk = to_fh_clk(hw);
	unsigned long div;
	int ret;

	if (!clk->desc->div_mask)
		return 0;

	ret = fh_clk_find_div(clk, rate, parent_rate, &div);
	if (ret)
		return ret;

	return regmap_update_bits(clk->regmap, clk->desc->div_reg,
				  clk->desc->div_mask,
				  (div - 1) << __ffs(clk->desc->div_mask));
}

static const struct clk_ops fh_clk_ops = {
	.enable = fh_clk_enable,
	.disable = fh_clk_disable,
	.is_enabled = fh_clk_is_enabled,
	.get_parent = fh_clk_get_parent,
	.set_parent = fh_clk_set_parent,
	.recalc_rate = fh_clk_recalc_rate,
	.determine_rate = fh_clk_determine_rate,
	.set_rate = fh_clk_set_rate,
};

static const char * const osc_parent[] = { "osc" };
static const char * const pll0_parent[] = { "pll0" };
static const char * const pll1_parent[] = { "pll1" };
static const char * const dw_100m_parent[] = { "dw_100m" };
static const char * const ahb_parent[] = { "ahb" };
static const char * const ac_parent[] = { "ac" };
static const char * const arm_parents[] = { "osc", "pll1", "osc", "pll0" };
static const char * const osc_pll0_parents[] = { "osc", "pll0" };
static const char * const pll0_pll1_parents[] = { "pll0", "pll1" };
static const char * const ddr_parents[] = { "pll0", "pll1_div2" };
static const char * const usb_parents[] = { "osc", "dw_50m" };
static const char * const ac_parents[] = { "osc", "acodec_pll" };

#define PARENTS(_p)	.parents = _p, .num_parents = ARRAY_SIZE(_p)
#define DIV(_r, _m)	.div_reg = _r, .div_mask = _m
#define GATE(_r, _b)	.gate_reg = _r, .gate_mask = BIT(_b)
#define MUX(_r, _m)	.mux_reg = _r, .mux_mask = _m

#define CLK(_id, _name, _parents, _prediv, ...)		\
	[FH8626_CLK_##_id] = {				\
		.name = _name,				\
		PARENTS(_parents),			\
		.prediv = _prediv,			\
		__VA_ARGS__				\
	}

#define CLK_GATE(_id, _name, _reg, _bit)		\
	[FH8626_CLK_##_id] = {				\
		.name = _name,				\
		.prediv = 1,				\
		GATE(_reg, _bit),			\
	}

static const struct fh_clk_desc fh_clks[FH_NR_CLKS] = {
	CLK(PLL0, "pll0", osc_parent, 1, .div_reg = 0x10),
	CLK(PLL1, "pll1", osc_parent, 1, .div_reg = 0x14),

	CLK(ARM, "arm", arm_parents, 1, DIV(0x2c, GENMASK(3, 0)),
	    MUX(0x0c, GENMASK(1, 0))),
	CLK(ARC, "arc", osc_pll0_parents, 1, DIV(0x2c, GENMASK(7, 4)),
	    GATE(0x1c, 2), MUX(0x0c, BIT(0))),
	CLK(AHB, "ahb", osc_pll0_parents, 2, DIV(0x2c, GENMASK(7, 4)),
	    MUX(0x0c, BIT(0))),
	CLK(PLL1_DIV2, "pll1_div2", pll1_parent, 2),
	CLK(DDR, "ddr", ddr_parents, 1, GATE(0x1c, 6), MUX(0x28, BIT(0))),
	CLK(DW_100M, "dw_100m", pll1_parent, 6),
	CLK(DW_50M, "dw_50m", dw_100m_parent, 2),

	/* These three share one mux and one divider */
	CLK(ISP_ACLK, "isp_aclk", pll0_pll1_parents, 1,
	    DIV(0x3c, GENMASK(12, 8)), GATE(0x1c, 0), MUX(0x28, BIT(4))),
	CLK(BGM, "bgm", pll0_pll1_parents, 1,
	    DIV(0x3c, GENMASK(12, 8)), GATE(0x24, 20), MUX(0x28, BIT(4))),
	CLK(JPEG, "jpeg", pll0_pll1_parents, 1,
	    DIV(0x3c, GENMASK(12, 8)), GATE(0x24, 18), MUX(0x28, BIT(4))),
	CLK(PAE, "pae", pll0_parent, 1, DIV(0x3c, GENMASK(26, 24)),
	    GATE(0x24, 22)),
	CLK(CIS_DIV, "cis_div", pll0_parent, 1, DIV(0x30, GENMASK(28, 24))),
	[FH8626_CLK_CIS_OUT] = {
		.name = "cis_out",
		.parents = (const char * const []){ "osc", "cis_div" },
		.num_parents = 2,
		.prediv = 1,
		GATE(0x1c, 23),
		MUX(0x28, BIT(3)),
	},

	CLK(PTS, "pts", dw_100m_parent, 1, DIV(0x38, GENMASK(24, 16)),
	    GATE(0x1c, 19)),
	CLK(SPI0, "spi0", dw_100m_parent, 1, DIV(0x2c, GENMASK(11, 8)),
	    GATE(0x1c, 7)),
	CLK(SPI1, "spi1", dw_100m_parent, 1, DIV(0x2c, GENMASK(15, 12)),
	    GATE(0x1c, 8)),
	CLK(SDC0, "sdc0", dw_100m_parent, 2, DIV(0x2c, GENMASK(19, 16)),
	    GATE(0x1c, 9)),
	CLK(SDC1, "sdc1", dw_100m_parent, 2, DIV(0x2c, GENMASK(23, 20)),
	    GATE(0x1c, 10)),
	CLK(UART0, "uart0", dw_100m_parent, 1, DIV(0x30, GENMASK(4, 0)),
	    GATE(0x1c, 13), .flags = FH_CLK_STRICT_RANGE),
	CLK(UART1, "uart1", dw_100m_parent, 1, DIV(0x30, GENMASK(12, 8)),
	    GATE(0x1c, 14), .flags = FH_CLK_STRICT_RANGE),
	CLK(UART2, "uart2", dw_100m_parent, 1, DIV(0x30, GENMASK(20, 16)),
	    GATE(0x1c, 15), .flags = FH_CLK_STRICT_RANGE),
	CLK(I2C0, "i2c0", dw_100m_parent, 1, DIV(0x34, GENMASK(5, 0)),
	    GATE(0x1c, 12)),
	CLK(I2C1, "i2c1", dw_100m_parent, 1, DIV(0x34, GENMASK(13, 8)),
	    GATE(0x1c, 27)),
	CLK(I2C2, "i2c2", dw_100m_parent, 1, DIV(0x34, GENMASK(21, 16)),
	    GATE(0x20, 9)),
	CLK(PWM, "pwm", dw_100m_parent, 1, DIV(0x34, GENMASK(31, 24)),
	    GATE(0x1c, 16)),
	CLK(TMR0, "tmr0", dw_100m_parent, 1, DIV(0x38, GENMASK(7, 0)),
	    GATE(0x1c, 17)),
	CLK(WDT, "wdt", ahb_parent, 1, DIV(0x38, GENMASK(15, 8)),
	    GATE(0x20, 2)),
	CLK(USB, "usb", usb_parents, 1, GATE(0x24, 13), MUX(0x28, BIT(15))),
	CLK(AC, "ac", ac_parents, 1, DIV(0x48, GENMASK(9, 4)),
	    GATE(0x48, 20), MUX(0x48, BIT(0))),
	CLK(I2S, "i2s", ac_parent, 1, DIV(0x48, GENMASK(17, 12)),
	    GATE(0x48, 24)),
	CLK(SADC, "sadc", dw_100m_parent, 1, DIV(0x3c, GENMASK(6, 0)),
	    GATE(0x1c, 26)),
	CLK(ETH, "eth", dw_100m_parent, 1, DIV(0x2c, GENMASK(27, 24)),
	    GATE(0x1c, 25)),
	CLK(EFUSE, "efuse", dw_100m_parent, 1, DIV(0x2c, GENMASK(31, 28)),
	    GATE(0x1c, 21)),

	CLK_GATE(ISP_HCLK, "isp_hclk", 0x1c, 1),
	CLK_GATE(ETH_RMII, "eth_rmii", 0x1c, 28),
	CLK_GATE(EMC_HCLK, "emc_hclk", 0x20, 0),
	CLK_GATE(AES_HCLK, "aes_hclk", 0x20, 5),
	CLK_GATE(DMAC_HCLK, "dmac_hclk", 0x20, 6),
	CLK_GATE(PLL0_CIS, "pll0_cis", 0x24, 4),
	CLK_GATE(MULTI_PAE, "multi_pae", 0x24, 9),
	CLK_GATE(MIPI_DPHY, "mipi_dphy", 0x24, 10),
	CLK_GATE(MIPI_WRAP_PCLK, "mipi_wrap_pclk", 0x24, 11),
	CLK_GATE(MIPIC_PCLK, "mipic_pclk", 0x24, 12),
	CLK_GATE(USB_HCLK, "usb_hclk", 0x24, 14),
	CLK_GATE(ACODEC_MCLK, "acodec_mclk", 0x24, 15),
	CLK_GATE(ACODEC_PCLK, "acodec_pclk", 0x24, 16),
	CLK_GATE(JPEG_HCLK, "jpeg_hclk", 0x24, 19),
	CLK_GATE(BGM_HCLK, "bgm_hclk", 0x24, 21),
	CLK_GATE(PAE_HCLK, "pae_hclk", 0x24, 23),
	CLK_GATE(PAE_ADPT, "pae_adpt", 0x24, 24),
};

struct fh_reset_desc {
	u16 reg;
	u8 bit;
	bool self_clearing;
};

static const struct fh_reset_desc fh_resets[] = {
	[FH8626_RST_GMAC] = { 0x054, 10, true },
	[FH8626_RST_SDC0] = { 0x054, 12, true },
	[FH8626_RST_SDC1] = { 0x054, 11, true },
	[FH8626_RST_USB_UTMI] = { 0x04c, 19 },
	[FH8626_RST_ARC] = { 0x1c4, 18 },
};

struct fh_pmu {
	struct reset_controller_dev rcdev;
	struct regmap *regmap;
	struct clk_hw_onecell_data clks;
};

#define to_fh_pmu(_rcdev) container_of(_rcdev, struct fh_pmu, rcdev)

static int fh_reset_assert(struct reset_controller_dev *rcdev,
			   unsigned long id)
{
	struct fh_pmu *pmu = to_fh_pmu(rcdev);
	const struct fh_reset_desc *rst = &fh_resets[id];

	if (rst->self_clearing)
		return regmap_write(pmu->regmap, rst->reg, ~BIT(rst->bit));

	return regmap_clear_bits(pmu->regmap, rst->reg, BIT(rst->bit));
}

static int fh_reset_deassert(struct reset_controller_dev *rcdev,
			     unsigned long id)
{
	struct fh_pmu *pmu = to_fh_pmu(rcdev);
	const struct fh_reset_desc *rst = &fh_resets[id];
	u32 val;

	if (rst->self_clearing)
		return regmap_read_poll_timeout_atomic(pmu->regmap, rst->reg,
						       val, val & BIT(rst->bit),
						       1, 10000);

	return regmap_set_bits(pmu->regmap, rst->reg, BIT(rst->bit));
}

static int fh_reset_reset(struct reset_controller_dev *rcdev,
			  unsigned long id)
{
	int ret;

	ret = fh_reset_assert(rcdev, id);
	if (ret)
		return ret;
	udelay(2);

	return fh_reset_deassert(rcdev, id);
}

static int fh_reset_status(struct reset_controller_dev *rcdev,
			   unsigned long id)
{
	struct fh_pmu *pmu = to_fh_pmu(rcdev);

	return !regmap_test_bits(pmu->regmap, fh_resets[id].reg,
				 BIT(fh_resets[id].bit));
}

static const struct reset_control_ops fh_reset_ops = {
	.assert = fh_reset_assert,
	.deassert = fh_reset_deassert,
	.reset = fh_reset_reset,
	.status = fh_reset_status,
};

static struct clk_hw * __init fh_clk_register(struct regmap *regmap,
					      unsigned int id)
{
	const struct fh_clk_desc *desc = &fh_clks[id];
	struct clk_init_data init = {
		.name = desc->name,
		.parent_names = desc->parents,
		.num_parents = desc->num_parents,
		.flags = CLK_IGNORE_UNUSED | CLK_SET_RATE_NO_REPARENT,
	};
	struct fh_clk *clk;
	int ret;

	if (id == FH8626_CLK_ACODEC_PLL)
		return clk_hw_register_fixed_rate(NULL, "acodec_pll", NULL, 0,
						  98304000);

	clk = kzalloc(sizeof(*clk), GFP_KERNEL);
	if (!clk)
		return ERR_PTR(-ENOMEM);

	if (id == FH8626_CLK_PLL0 || id == FH8626_CLK_PLL1)
		init.ops = &fh_pll_ops;
	else
		init.ops = &fh_clk_ops;

	clk->hw.init = &init;
	clk->regmap = regmap;
	clk->desc = desc;

	ret = clk_hw_register(NULL, &clk->hw);
	if (ret) {
		kfree(clk);
		return ERR_PTR(ret);
	}

	return &clk->hw;
}

static void __init fh8626v100_pmu_init(struct device_node *np)
{
	struct fh_pmu *pmu;
	int i, ret;

	pmu = kzalloc(struct_size(pmu, clks.hws, FH_NR_CLKS), GFP_KERNEL);
	if (!pmu)
		return;

	pmu->regmap = syscon_node_to_regmap(np->parent);
	if (IS_ERR(pmu->regmap)) {
		pr_err("%pOF: no PMU registers: %pe\n", np, pmu->regmap);
		kfree(pmu);
		return;
	}

	pmu->clks.num = FH_NR_CLKS;
	for (i = 0; i < FH_NR_CLKS; i++) {
		pmu->clks.hws[i] = fh_clk_register(pmu->regmap, i);
		if (IS_ERR(pmu->clks.hws[i]))
			pr_err("%pOF: clock %d: %pe\n", np, i,
			       pmu->clks.hws[i]);
	}

	ret = of_clk_add_hw_provider(np, of_clk_hw_onecell_get, &pmu->clks);
	if (ret)
		pr_err("%pOF: no clock provider: %d\n", np, ret);

	pmu->rcdev.ops = &fh_reset_ops;
	pmu->rcdev.nr_resets = ARRAY_SIZE(fh_resets);
	pmu->rcdev.of_node = np;
	ret = reset_controller_register(&pmu->rcdev);
	if (ret)
		pr_err("%pOF: no reset controller: %d\n", np, ret);
}
CLK_OF_DECLARE(fh8626v100_pmu, "fullhan,fh8626v100-clk", fh8626v100_pmu_init);
