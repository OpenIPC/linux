// SPDX-License-Identifier: GPL-2.0-only
/*
 * Clocks and resets of the Molchip FY01 (MC6630, MC6830)
 *
 * The muxes and dividers sit in two blocks of their own, one for the whole
 * chip and one for the CPU subsystem's peripherals. The gates and the reset
 * lines are bits in the system registers of each subsystem, next to registers
 * that other drivers use, so everything goes through the syscon regmaps.
 *
 * The boot loader sets up the PLLs. They are described here by the rates it
 * leaves them at.
 */

#include <linux/clk-provider.h>
#include <linux/mfd/syscon.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/regmap.h>
#include <linux/reset-controller.h>
#include <linux/slab.h>

#include <dt-bindings/clock/molchip,fy01-clk.h>
#include <dt-bindings/reset/molchip,fy01-reset.h>

struct fy01_fixed_desc {
	unsigned int id;
	const char *name;
	const char *parent;	/* NULL: a PLL, with its rate in @val */
	unsigned long val;	/* or the divider */
};

struct fy01_clk_desc {
	unsigned int id;
	const char *name;
	const char * const *parents;
	u8 num_parents;
	u8 shift;		/* of the gate, or of the mux */
	u8 width;		/* of the mux, 0 for a gate */
	u8 div_shift;
	u8 div_width;		/* 0 if there is no divider */
	u16 reg;
	unsigned long flags;
};

struct fy01_reset_desc {
	u16 reg;
	u8 bit;
	bool active_low;
};

struct fy01_ctrl_desc {
	const struct fy01_fixed_desc *fixed;
	unsigned int num_fixed;
	const struct fy01_clk_desc *clks;
	unsigned int num_clks;
	const struct fy01_reset_desc *resets;
	unsigned int num_resets;
};

struct fy01_clk {
	struct clk_hw hw;
	struct regmap *regmap;
	const struct fy01_clk_desc *desc;
};

struct fy01_reset {
	struct reset_controller_dev rcdev;
	struct regmap *regmap;
	const struct fy01_reset_desc *descs;
};

#define to_fy01_clk(_hw) container_of(_hw, struct fy01_clk, hw)
#define to_fy01_reset(_rcdev) container_of(_rcdev, struct fy01_reset, rcdev)

static int fy01_gate_enable(struct clk_hw *hw)
{
	struct fy01_clk *clk = to_fy01_clk(hw);

	return regmap_set_bits(clk->regmap, clk->desc->reg,
			       BIT(clk->desc->shift));
}

static void fy01_gate_disable(struct clk_hw *hw)
{
	struct fy01_clk *clk = to_fy01_clk(hw);

	regmap_clear_bits(clk->regmap, clk->desc->reg, BIT(clk->desc->shift));
}

static int fy01_gate_is_enabled(struct clk_hw *hw)
{
	struct fy01_clk *clk = to_fy01_clk(hw);

	return regmap_test_bits(clk->regmap, clk->desc->reg,
				BIT(clk->desc->shift)) == 1;
}

static const struct clk_ops fy01_gate_ops = {
	.enable = fy01_gate_enable,
	.disable = fy01_gate_disable,
	.is_enabled = fy01_gate_is_enabled,
};

static u32 fy01_field_mask(u8 shift, u8 width)
{
	return GENMASK(shift + width - 1, shift);
}

static u8 fy01_mux_get_parent(struct clk_hw *hw)
{
	struct fy01_clk *clk = to_fy01_clk(hw);
	const struct fy01_clk_desc *d = clk->desc;
	u32 val = 0;

	regmap_read(clk->regmap, d->reg, &val);

	return (val & fy01_field_mask(d->shift, d->width)) >> d->shift;
}

static int fy01_mux_set_parent(struct clk_hw *hw, u8 index)
{
	struct fy01_clk *clk = to_fy01_clk(hw);
	const struct fy01_clk_desc *d = clk->desc;

	return regmap_update_bits(clk->regmap, d->reg,
				  fy01_field_mask(d->shift, d->width),
				  index << d->shift);
}

static const struct clk_ops fy01_mux_ops = {
	.get_parent = fy01_mux_get_parent,
	.set_parent = fy01_mux_set_parent,
	.determine_rate = __clk_mux_determine_rate,
};

static unsigned long fy01_div_recalc_rate(struct clk_hw *hw,
					  unsigned long parent_rate)
{
	struct fy01_clk *clk = to_fy01_clk(hw);
	const struct fy01_clk_desc *d = clk->desc;
	u32 val = 0;

	regmap_read(clk->regmap, d->reg, &val);
	val = (val & fy01_field_mask(d->div_shift, d->div_width)) >> d->div_shift;

	return DIV_ROUND_UP(parent_rate, val + 1);
}

/* The fastest rate up to the one asked for, or the slowest that there is */
static int fy01_div_determine_rate(struct clk_hw *hw,
				   struct clk_rate_request *req)
{
	const struct fy01_clk_desc *d = to_fy01_clk(hw)->desc;
	unsigned long best = 0, slowest = ULONG_MAX;
	struct clk_hw *slowest_parent = NULL;
	unsigned int i;

	if (!req->rate)
		req->rate = 1;

	for (i = 0; i < clk_hw_get_num_parents(hw); i++) {
		struct clk_hw *parent = clk_hw_get_parent_by_index(hw, i);
		unsigned long prate, rate, div;

		if (!parent)
			continue;

		prate = clk_hw_get_rate(parent);
		div = min(DIV_ROUND_UP(prate, req->rate), BIT(d->div_width));
		if (!div)
			continue;

		rate = DIV_ROUND_UP(prate, div);
		if (rate <= req->rate && rate > best) {
			best = rate;
			req->best_parent_hw = parent;
			req->best_parent_rate = prate;
		}
		if (rate < slowest) {
			slowest = rate;
			slowest_parent = parent;
		}
	}

	if (!slowest_parent)
		return -EINVAL;

	if (!best) {
		best = slowest;
		req->best_parent_hw = slowest_parent;
		req->best_parent_rate = clk_hw_get_rate(slowest_parent);
	}
	req->rate = best;

	return 0;
}

static u32 fy01_div_val(const struct fy01_clk_desc *d, unsigned long rate,
			unsigned long parent_rate)
{
	unsigned long div = DIV_ROUND_UP(parent_rate, rate);

	return (clamp(div, 1UL, BIT(d->div_width)) - 1) << d->div_shift;
}

static int fy01_div_set_rate(struct clk_hw *hw, unsigned long rate,
			     unsigned long parent_rate)
{
	struct fy01_clk *clk = to_fy01_clk(hw);
	const struct fy01_clk_desc *d = clk->desc;

	return regmap_update_bits(clk->regmap, d->reg,
				  fy01_field_mask(d->div_shift, d->div_width),
				  fy01_div_val(d, rate, parent_rate));
}

static int fy01_div_set_rate_and_parent(struct clk_hw *hw, unsigned long rate,
					unsigned long parent_rate, u8 index)
{
	struct fy01_clk *clk = to_fy01_clk(hw);
	const struct fy01_clk_desc *d = clk->desc;

	return regmap_update_bits(clk->regmap, d->reg,
				  fy01_field_mask(d->div_shift, d->div_width) |
				  fy01_field_mask(d->shift, d->width),
				  fy01_div_val(d, rate, parent_rate) |
				  index << d->shift);
}

static const struct clk_ops fy01_mux_div_ops = {
	.get_parent = fy01_mux_get_parent,
	.set_parent = fy01_mux_set_parent,
	.recalc_rate = fy01_div_recalc_rate,
	.determine_rate = fy01_div_determine_rate,
	.set_rate = fy01_div_set_rate,
	.set_rate_and_parent = fy01_div_set_rate_and_parent,
};

static int fy01_reset_update(struct reset_controller_dev *rcdev,
			     unsigned long id, bool assert)
{
	struct fy01_reset *rst = to_fy01_reset(rcdev);
	const struct fy01_reset_desc *d = &rst->descs[id];

	return regmap_assign_bits(rst->regmap, d->reg, BIT(d->bit),
				  assert != d->active_low);
}

static int fy01_reset_assert(struct reset_controller_dev *rcdev,
			     unsigned long id)
{
	return fy01_reset_update(rcdev, id, true);
}

static int fy01_reset_deassert(struct reset_controller_dev *rcdev,
			       unsigned long id)
{
	return fy01_reset_update(rcdev, id, false);
}

static int fy01_reset_status(struct reset_controller_dev *rcdev,
			     unsigned long id)
{
	struct fy01_reset *rst = to_fy01_reset(rcdev);
	const struct fy01_reset_desc *d = &rst->descs[id];
	int ret = regmap_test_bits(rst->regmap, d->reg, BIT(d->bit));

	return ret < 0 ? ret : ret != d->active_low;
}

static const struct reset_control_ops fy01_reset_ops = {
	.assert = fy01_reset_assert,
	.deassert = fy01_reset_deassert,
	.status = fy01_reset_status,
};

#define PARENTS(_name, ...) \
	static const char * const _name[] = { __VA_ARGS__ }

PARENTS(clk24m_p, "clk24m");
PARENTS(rtc32k_p, "rtc32k");
PARENTS(ap_sys_p, "ap_sys");
PARENTS(ap_apb_p, "ap_apb");
PARENTS(glb_apb_p, "glb_apb");
PARENTS(vio_sys_p, "vio_sys");
PARENTS(vpu_sys_p, "vpu_sys");
PARENTS(veu_sys_p, "veu_sys");
PARENTS(vdu_sys_p, "vdu_sys");

#define GATE(_id, _name, _parents, _reg, _bit, _flags) \
	{ .id = _id, .name = _name, .parents = _parents, .num_parents = 1, \
	  .reg = _reg, .shift = _bit, .flags = _flags }

#define MUX(_id, _name, _parents, _reg, _shift, _width) \
	{ .id = _id, .name = _name, .parents = _parents, \
	  .num_parents = ARRAY_SIZE(_parents), .reg = _reg, .shift = _shift, \
	  .width = _width }

#define MUX_DIV(_id, _name, _parents, _reg, _shift, _width, _dshift, _dwidth) \
	{ .id = _id, .name = _name, .parents = _parents, \
	  .num_parents = ARRAY_SIZE(_parents), .reg = _reg, .shift = _shift, \
	  .width = _width, .div_shift = _dshift, .div_width = _dwidth }

/* The whole chip: PLLs and the subsystems' clocks */

static const struct fy01_fixed_desc fy01_top_fixed[] = {
	{ FY01_TOP_CPLL, "cpll", NULL, 1300000000 },
	{ FY01_TOP_DPLL, "dpll", NULL, 933000000 },
	{ FY01_TOP_UPLL, "upll", NULL, 640000000 },
	{ FY01_TOP_EPLL1, "epll1", NULL, 400000000 },
	{ FY01_TOP_EPLL2, "epll2", NULL, 333000000 },
	{ FY01_TOP_EPLL3, "epll3", NULL, 360000000 },
	{ FY01_TOP_VPLL, "vpll", NULL, 108000000 },
	{ FY01_TOP_DPLL_466, "dpll_466", "dpll", 2 },
	{ FY01_TOP_EPLL_200, "epll_200", "epll1", 2 },
	{ FY01_TOP_EPLL_100, "epll_100", "epll1", 4 },
	{ FY01_TOP_EPLL_50, "epll_50", "epll1", 8 },
	{ FY01_TOP_EPLL_25, "epll_25", "epll1", 16 },
	{ FY01_TOP_EPLL_167, "epll_167", "epll2", 2 },
	{ FY01_TOP_UPLL_320, "upll_320", "upll", 2 },
	{ FY01_TOP_UPLL_128, "upll_128", "upll", 5 },
	{ FY01_TOP_UPLL_91, "upll_91", "upll", 7 },
	{ FY01_TOP_UPLL_64, "upll_64", "upll", 10 },
	{ FY01_TOP_VPLL_27, "vpll_27", "vpll", 4 },
};

PARENTS(glb_apb_sel_p, "clk24m", "upll_64", "epll_100", "epll_200");
PARENTS(vio_sel_p, "clk24m", "epll_100", "epll_200", "epll2");
PARENTS(vpu_sel_p, "clk24m", "epll_100", "epll_200", "epll3");
PARENTS(ap_sys_sel_p, "clk24m", "epll_100", "epll_200");
PARENTS(adc_ref_p, "clk24m", "vpll_27");
PARENTS(pts_p, "clk24m", "vpll_27", "upll_64");
PARENTS(ephy_p, "epll1");

static const struct fy01_clk_desc fy01_top_clks[] = {
	MUX(FY01_TOP_GLB_APB, "glb_apb", glb_apb_sel_p, 0x220, 0, 2),
	MUX(FY01_TOP_VIO_SYS, "vio_sys", vio_sel_p, 0x224, 0, 2),
	MUX(FY01_TOP_VPU_SYS, "vpu_sys", vpu_sel_p, 0x228, 0, 2),
	MUX(FY01_TOP_VEU_SYS, "veu_sys", vpu_sel_p, 0x22c, 0, 2),
	MUX(FY01_TOP_AP_SYS, "ap_sys", ap_sys_sel_p, 0x230, 0, 2),
	MUX(FY01_TOP_BGM, "bgm", vio_sel_p, 0x23c, 0, 2),
	MUX(FY01_TOP_VI_ADC_REF0, "vi_adc_ref0_sel", adc_ref_p, 0x240, 0, 1),
	MUX(FY01_TOP_VI_ADC_REF1, "vi_adc_ref1_sel", adc_ref_p, 0x244, 0, 1),
	MUX_DIV(FY01_TOP_PTS, "pts", pts_p, 0x248, 0, 2, 8, 6),
	MUX_DIV(FY01_TOP_EPHY, "ephy", ephy_p, 0x24c, 0, 1, 8, 6),
};

static const struct fy01_ctrl_desc fy01_top_clk = {
	.fixed = fy01_top_fixed,
	.num_fixed = ARRAY_SIZE(fy01_top_fixed),
	.clks = fy01_top_clks,
	.num_clks = ARRAY_SIZE(fy01_top_clks),
};

/* The CPU subsystem's peripherals: muxes and dividers */

PARENTS(ap_apb_sel_p, "clk24m", "upll_64", "epll_100");
PARENTS(spi_p, "clk24m", "upll_64", "upll_91");
PARENTS(efuse_p, "clk24m", "upll_64");
PARENTS(pwm_p, "clk24m", "epll_50", "epll_100");
PARENTS(uart_p, "clk24m", "upll_64", "epll_100", "upll_128");
PARENTS(i2c_p, "clk24m", "epll_100", "upll_128");
PARENTS(i2s_p, "clk24m", "upll_64", "epll_100", "upll_128", "epll_200");

static const struct fy01_clk_desc fy01_ap_clks[] = {
	MUX(FY01_AP_AP_APB, "ap_apb", ap_apb_sel_p, 0x220, 0, 2),
	MUX(FY01_AP_SPIC_SSI, "spic_ssi_sel", spi_p, 0x230, 0, 2),
	MUX(FY01_AP_SPI, "spi_sel", spi_p, 0x234, 0, 2),
	MUX(FY01_AP_EFUSE, "efuse_sel", efuse_p, 0x238, 0, 1),
	MUX_DIV(FY01_AP_SYST, "syst_sel", rtc32k_p, 0x23c, 0, 1, 8, 6),
	MUX_DIV(FY01_AP_UART0, "uart0_sel", uart_p, 0x258, 0, 2, 8, 3),
	MUX_DIV(FY01_AP_UART1, "uart1_sel", uart_p, 0x25c, 0, 2, 8, 3),
	MUX_DIV(FY01_AP_UART2, "uart2_sel", uart_p, 0x260, 0, 2, 8, 3),
	MUX_DIV(FY01_AP_IR, "ir_sel", uart_p, 0x264, 0, 2, 8, 8),
	MUX_DIV(FY01_AP_I2C0, "i2c0_sel", i2c_p, 0x268, 0, 2, 8, 3),
	MUX_DIV(FY01_AP_I2C1, "i2c1_sel", i2c_p, 0x26c, 0, 2, 8, 3),
	MUX_DIV(FY01_AP_I2S0, "i2s0_sel", i2s_p, 0x270, 0, 3, 8, 3),
	MUX_DIV(FY01_AP_I2S1, "i2s1_sel", i2s_p, 0x274, 0, 3, 8, 3),
	MUX_DIV(FY01_AP_I2S2, "i2s2_sel", i2s_p, 0x278, 0, 3, 8, 3),
	MUX_DIV(FY01_AP_I2S3, "i2s3_sel", i2s_p, 0x27c, 0, 3, 8, 3),
	MUX(FY01_AP_PWM, "pwm_sel", pwm_p, 0x280, 0, 2),
};

static const struct fy01_ctrl_desc fy01_ap_clk = {
	.clks = fy01_ap_clks,
	.num_clks = ARRAY_SIZE(fy01_ap_clks),
};

/* The CPU subsystem's AHB */

PARENTS(spic_ssi_p, "spic_ssi_sel");

static const struct fy01_clk_desc fy01_ap_ahb_clks[] = {
	GATE(FY01_AHB_AP_APB_ARCH, "ap_apb_arch", ap_sys_p, 0x0, 0, CLK_IS_CRITICAL),
	GATE(FY01_AHB_DMA, "ahb_dma", ap_sys_p, 0x0, 1, 0),
	GATE(FY01_AHB_DMA_FORCE, "axi_dma_force", ap_sys_p, 0x0, 3, 0),
	GATE(FY01_AHB_DMA_AUTO, "axi_dma_auto", ap_sys_p, 0x0, 5, 0),
	GATE(FY01_AHB_GMAC, "ahb_gmac", ap_sys_p, 0x0, 7, 0),
	GATE(FY01_AHB_SPIC_SSI, "spic_ssi", spic_ssi_p, 0x0, 8, CLK_SET_RATE_PARENT),
	GATE(FY01_AHB_USB0, "ahb_usb0", ap_sys_p, 0x0, 10, 0),
	GATE(FY01_AHB_USB1, "ahb_usb1", ap_sys_p, 0x0, 11, 0),
	GATE(FY01_AHB_AES, "ahb_aes", ap_sys_p, 0x0, 12, 0),
	GATE(FY01_AHB_BGM, "ahb_bgm", ap_sys_p, 0x0, 13, 0),
	GATE(FY01_AHB_HSLOCK, "ahb_hslock", ap_sys_p, 0x0, 14, 0),
	GATE(FY01_AHB_AHB_SPIC, "ahb_spic", ap_sys_p, 0x0, 15, 0),
};

static const struct fy01_reset_desc fy01_ap_ahb_resets[] = {
	[FY01_AHB_RST_DMA]	 = { 0x44, 0 },
	[FY01_AHB_RST_USB0]	 = { 0x44, 2 },
	[FY01_AHB_RST_USB1]	 = { 0x44, 3 },
	[FY01_AHB_RST_USB0_UTMI] = { 0x44, 4 },
	[FY01_AHB_RST_USB1_UTMI] = { 0x44, 5 },
	[FY01_AHB_RST_USB0_AHB]	 = { 0x44, 6 },
	[FY01_AHB_RST_USB1_AHB]	 = { 0x44, 7 },
	[FY01_AHB_RST_AES]	 = { 0x44, 8 },
	[FY01_AHB_RST_SPIC]	 = { 0x44, 10 },
	[FY01_AHB_RST_HSLOCK]	 = { 0x44, 11 },
};

static const struct fy01_ctrl_desc fy01_ap_ahb = {
	.clks = fy01_ap_ahb_clks,
	.num_clks = ARRAY_SIZE(fy01_ap_ahb_clks),
	.resets = fy01_ap_ahb_resets,
	.num_resets = ARRAY_SIZE(fy01_ap_ahb_resets),
};

/* The CPU subsystem's APB peripherals: function clocks, then bus clocks */

PARENTS(syst_p, "syst_sel");
PARENTS(ir_p, "ir_sel");
PARENTS(uart0_p, "uart0_sel");
PARENTS(uart1_p, "uart1_sel");
PARENTS(uart2_p, "uart2_sel");
PARENTS(i2c0_p, "i2c0_sel");
PARENTS(i2c1_p, "i2c1_sel");
PARENTS(i2s0_p, "i2s0_sel");
PARENTS(i2s1_p, "i2s1_sel");
PARENTS(i2s2_p, "i2s2_sel");
PARENTS(i2s3_p, "i2s3_sel");
PARENTS(efuse_sel_p, "efuse_sel");
PARENTS(pwm_sel_p, "pwm_sel");
PARENTS(spi_sel_p, "spi_sel");

static const struct fy01_clk_desc fy01_ap_apb_clks[] = {
	GATE(FY01_PERI_SYST, "syst", syst_p, 0x0, 0, 0),
	GATE(FY01_PERI_RTC_TMR0, "rtc_tmr0", rtc32k_p, 0x0, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_XTL_TMR0, "xtl_tmr0", clk24m_p, 0x0, 2, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_RTC_TMR1, "rtc_tmr1", rtc32k_p, 0x0, 3, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_XTL_TMR1, "xtl_tmr1", clk24m_p, 0x0, 4, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_RTC_TMR2, "rtc_tmr2", rtc32k_p, 0x0, 5, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_XTL_TMR2, "xtl_tmr2", clk24m_p, 0x0, 6, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_WDG, "wdg", rtc32k_p, 0x0, 7, 0),
	GATE(FY01_PERI_IR, "ir", ir_p, 0x0, 9, CLK_SET_RATE_PARENT),
	/*
	 * The dividers are too coarse for the UART driver, which would ask for
	 * 16 times the baud rate: let it use its own divisor instead.
	 */
	GATE(FY01_PERI_UART0, "uart0", uart0_p, 0x0, 10, 0),
	GATE(FY01_PERI_UART1, "uart1", uart1_p, 0x0, 11, 0),
	GATE(FY01_PERI_I2C0, "i2c0", i2c0_p, 0x0, 12, 0),
	GATE(FY01_PERI_I2C1, "i2c1", i2c1_p, 0x0, 13, 0),
	GATE(FY01_PERI_I2S0, "i2s0", i2s0_p, 0x0, 14, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_I2S1, "i2s1", i2s1_p, 0x0, 15, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_EFUSE, "efuse", efuse_sel_p, 0x0, 16, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_GMAC_CSR, "gmac_csr", ap_apb_p, 0x0, 17, 0),
	GATE(FY01_PERI_I2S3, "i2s3", i2s3_p, 0x0, 18, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_PWM, "pwm", pwm_sel_p, 0x0, 19, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_SPI, "spi", spi_sel_p, 0x0, 20, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_I2S2, "i2s2", i2s2_p, 0x0, 21, CLK_SET_RATE_PARENT),
	GATE(FY01_PERI_UART2, "uart2", uart2_p, 0x0, 22, 0),

	GATE(FY01_PERI_APB_SYST, "apb_syst", ap_apb_p, 0x4, 0, 0),
	GATE(FY01_PERI_APB_TMR0, "apb_tmr0", ap_apb_p, 0x4, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_APB_TMR1, "apb_tmr1", ap_apb_p, 0x4, 2, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_APB_TMR2, "apb_tmr2", ap_apb_p, 0x4, 3, CLK_IGNORE_UNUSED),
	GATE(FY01_PERI_APB_WDG, "apb_wdg", ap_apb_p, 0x4, 4, 0),
	GATE(FY01_PERI_APB_IR, "apb_ir", ap_apb_p, 0x4, 5, 0),
	GATE(FY01_PERI_APB_UART0, "apb_uart0", ap_apb_p, 0x4, 6, 0),
	GATE(FY01_PERI_APB_UART1, "apb_uart1", ap_apb_p, 0x4, 7, 0),
	GATE(FY01_PERI_APB_I2C0, "apb_i2c0", ap_apb_p, 0x4, 8, 0),
	GATE(FY01_PERI_APB_I2C1, "apb_i2c1", ap_apb_p, 0x4, 9, 0),
	GATE(FY01_PERI_APB_I2S0, "apb_i2s0", ap_apb_p, 0x4, 10, 0),
	GATE(FY01_PERI_APB_I2S1, "apb_i2s1", ap_apb_p, 0x4, 11, 0),
	GATE(FY01_PERI_APB_I2S2, "apb_i2s2", ap_apb_p, 0x4, 12, 0),
	GATE(FY01_PERI_APB_EFUSE, "apb_efuse", ap_apb_p, 0x4, 13, 0),
	GATE(FY01_PERI_APB_RTC, "apb_rtc", ap_apb_p, 0x4, 14, 0),
	GATE(FY01_PERI_APB_DBG_MON0, "apb_dbg_mon0", ap_apb_p, 0x4, 15, 0),
	GATE(FY01_PERI_APB_DBG_MON1, "apb_dbg_mon1", ap_apb_p, 0x4, 16, 0),
	GATE(FY01_PERI_APB_DBG_MON2, "apb_dbg_mon2", ap_apb_p, 0x4, 17, 0),
	GATE(FY01_PERI_APB_GPIO, "apb_gpio", ap_apb_p, 0x4, 18, 0),
	GATE(FY01_PERI_APB_SPIC, "apb_spic", ap_apb_p, 0x4, 19, 0),
	GATE(FY01_PERI_APB_SPI, "apb_spi", ap_apb_p, 0x4, 20, 0),
	GATE(FY01_PERI_APB_PWM, "apb_pwm", ap_apb_p, 0x4, 21, 0),
	GATE(FY01_PERI_APB_I2S3, "apb_i2s3", ap_apb_p, 0x4, 22, 0),
	GATE(FY01_PERI_APB_UART2, "apb_uart2", ap_apb_p, 0x4, 23, 0),
};

static const struct fy01_reset_desc fy01_ap_apb_resets[] = {
	[FY01_PERI_RST_SYST]	= { 0x8, 0 },
	[FY01_PERI_RST_WDG]	= { 0x8, 1 },
	[FY01_PERI_RST_TMR0]	= { 0x8, 2 },
	[FY01_PERI_RST_TMR1]	= { 0x8, 3 },
	[FY01_PERI_RST_UART0]	= { 0x8, 6 },
	[FY01_PERI_RST_UART1]	= { 0x8, 7 },
	[FY01_PERI_RST_GPIO]	= { 0x8, 8 },
	[FY01_PERI_RST_EFUSE]	= { 0x8, 18 },
};

static const struct fy01_ctrl_desc fy01_ap_apb = {
	.clks = fy01_ap_apb_clks,
	.num_clks = ARRAY_SIZE(fy01_ap_apb_clks),
	.resets = fy01_ap_apb_resets,
	.num_resets = ARRAY_SIZE(fy01_ap_apb_resets),
};

/*
 * The media subsystems. Not all of their drivers ask for all of the clocks
 * they need, so leave on what the boot loader has left on.
 */

PARENTS(sata_rxoob_sel_p, "clk24m", "epll_25", "epll_50", "upll_64", "epll_100");
PARENTS(sata_pmalive_sel_p, "clk24m", "upll_64", "epll_100");
PARENTS(sata_rxoob_p, "sata_rxoob_sel");
PARENTS(sata_pmalive_p, "sata_pmalive_sel");
PARENTS(media_sel_p, "clk24m", "epll_100", "epll2");

static const struct fy01_clk_desc fy01_vdu_ahb_clks[] = {
	MUX(FY01_VDU_VDU_SYS, "vdu_sys", media_sel_p, 0x30, 25, 2),
	MUX(FY01_VDU_SATA_RXOOB_SEL, "sata_rxoob_sel", sata_rxoob_sel_p, 0x30, 15, 3),
	MUX(FY01_VDU_SATA_PMALIVE_SEL, "sata_pmalive_sel", sata_pmalive_sel_p, 0x30, 19, 2),
	GATE(FY01_VDU_AXI_SATA, "axi_sata", vdu_sys_p, 0x30, 13, 0),
	GATE(FY01_VDU_SATA_RXOOB, "sata_rxoob", sata_rxoob_p, 0x30, 14, 0),
	GATE(FY01_VDU_SATA_PMALIVE, "sata_pmalive", sata_pmalive_p, 0x30, 18, 0),
	GATE(FY01_VDU_VDU, "vdu", vdu_sys_p, 0x30, 22, CLK_IGNORE_UNUSED),
	GATE(FY01_VDU_JPEG, "jpeg", vdu_sys_p, 0x30, 23, CLK_IGNORE_UNUSED),
	GATE(FY01_VDU_ARCH, "vdu_arch", vdu_sys_p, 0x30, 24, CLK_IS_CRITICAL),
};

static const struct fy01_reset_desc fy01_vdu_ahb_resets[] = {
	[FY01_VDU_RST_JPEG]	= { 0x34, 4 },
};

static const struct fy01_ctrl_desc fy01_vdu_ahb = {
	.clks = fy01_vdu_ahb_clks,
	.num_clks = ARRAY_SIZE(fy01_vdu_ahb_clks),
	.resets = fy01_vdu_ahb_resets,
	.num_resets = ARRAY_SIZE(fy01_vdu_ahb_resets),
};

PARENTS(vppu_p, "vppu_sel");

static const struct fy01_clk_desc fy01_vpu_apb_clks[] = {
	MUX(FY01_VPU_VPPU_SEL, "vppu_sel", media_sel_p, 0xc, 0, 2),
	GATE(FY01_VPU_VPU, "vpu", vpu_sys_p, 0x0, 0, CLK_IGNORE_UNUSED),
	GATE(FY01_VPU_AHB_VPU, "ahb_vpu", vpu_sys_p, 0x0, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_VPU_AXI_VDMA, "axi_vdma", vpu_sys_p, 0x4, 0, CLK_IGNORE_UNUSED),
	GATE(FY01_VPU_APB_VDMA, "apb_vdma", vpu_sys_p, 0x4, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_VPU_VPPU, "vppu", vppu_p, 0x8, 0, CLK_IGNORE_UNUSED | CLK_SET_RATE_PARENT),
};

static const struct fy01_ctrl_desc fy01_vpu_apb = {
	.clks = fy01_vpu_apb_clks,
	.num_clks = ARRAY_SIZE(fy01_vpu_apb_clks),
};

PARENTS(vou_sel_p, "clk24m", "epll_100", "epll2", "epll1");
PARENTS(vou_p, "vou_sel");
PARENTS(hdmitx_sf_p, "hdmitx_sf_sel");

static const struct fy01_clk_desc fy01_vio_apb_clks[] = {
	MUX(FY01_VIO_VOU_SEL, "vou_sel", vou_sel_p, 0x0, 12, 2),
	MUX(FY01_VIO_HDMITX_SF_SEL, "hdmitx_sf_sel", adc_ref_p, 0x0, 14, 2),
	GATE(FY01_VIO_CVBS_PIXEL, "cvbs_pixel", vio_sys_p, 0x0, 0, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_HDMITX_SF, "hdmitx_sf", hdmitx_sf_p, 0x0, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_DLL_REF, "dll_ref", vio_sys_p, 0x0, 2, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_HDMITX_TCLK, "hdmitx_tclk", vio_sys_p, 0x0, 3, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_HDMITX, "hdmitx", vio_sys_p, 0x0, 4, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_AHB_VIU, "ahb_viu", vio_sys_p, 0x0, 5, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_AHB_CVBS, "ahb_cvbs", vio_sys_p, 0x0, 6, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_VIU, "viu", vio_sys_p, 0x0, 7, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_MTX_FORCE, "vio_mtx_force", vio_sys_p, 0x0, 8, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_HDMITX_I2S, "hdmitx_i2s", vio_sys_p, 0x0, 9, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_VOU, "vou", vou_p, 0x0, 11, CLK_IGNORE_UNUSED | CLK_SET_RATE_PARENT),
	GATE(FY01_VIO_ICEC, "icec", vio_sys_p, 0x0, 16, CLK_IGNORE_UNUSED),
	GATE(FY01_VIO_VIU_LITE, "viu_lite", vio_sys_p, 0x20, 0, CLK_IGNORE_UNUSED),
};

static const struct fy01_ctrl_desc fy01_vio_apb = {
	.clks = fy01_vio_apb_clks,
	.num_clks = ARRAY_SIZE(fy01_vio_apb_clks),
};

static const struct fy01_clk_desc fy01_veu_apb_clks[] = {
	GATE(FY01_VEU_AHB_VEU, "ahb_veu", veu_sys_p, 0x0, 0, CLK_IGNORE_UNUSED),
};

static const struct fy01_ctrl_desc fy01_veu_apb = {
	.clks = fy01_veu_apb_clks,
	.num_clks = ARRAY_SIZE(fy01_veu_apb_clks),
};

/* The registers' own bus to every subsystem: turning it off locks them up */

PARENTS(vi_adc_ref0_p, "vi_adc_ref0_sel");
PARENTS(vi_adc_ref1_p, "vi_adc_ref1_sel");

static const struct fy01_clk_desc fy01_glb_apb_clks[] = {
	GATE(FY01_GLB_VI_ADC_REF0, "vi_adc_ref0", vi_adc_ref0_p, 0x18, 0, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_VI_ADC_REF1, "vi_adc_ref1", vi_adc_ref1_p, 0x18, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_VDU, "glb_apb_vdu", glb_apb_p, 0xbc, 0, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_VPU, "glb_apb_vpu", glb_apb_p, 0xbc, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_VIO, "glb_apb_vio", glb_apb_p, 0xbc, 2, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_VEU, "glb_apb_veu", glb_apb_p, 0xbc, 3, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_AP, "glb_apb_ap", glb_apb_p, 0xbc, 4, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_DMC, "glb_apb_dmc", glb_apb_p, 0xbc, 5, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_DSP, "glb_apb_dsp", glb_apb_p, 0xbc, 6, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_JTAG, "glb_apb_jtag", glb_apb_p, 0xc4, 0, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_ANA, "glb_apb_ana", glb_apb_p, 0xc4, 1, CLK_IGNORE_UNUSED),
	GATE(FY01_GLB_APB_PIN, "glb_apb_pin", glb_apb_p, 0xc4, 2, CLK_IGNORE_UNUSED),
};

static const struct fy01_reset_desc fy01_glb_apb_resets[] = {
	[FY01_GLB_RST_EXT_PHY]	= { 0x64, 5 },
};

static const struct fy01_ctrl_desc fy01_glb_apb = {
	.clks = fy01_glb_apb_clks,
	.num_clks = ARRAY_SIZE(fy01_glb_apb_clks),
	.resets = fy01_glb_apb_resets,
	.num_resets = ARRAY_SIZE(fy01_glb_apb_resets),
};

static const struct fy01_reset_desc fy01_ana_resets[] = {
	[FY01_ANA_RST_EPHY]	= { 0x90, 11, true },
};

static const struct fy01_ctrl_desc fy01_ana = {
	.resets = fy01_ana_resets,
	.num_resets = ARRAY_SIZE(fy01_ana_resets),
};

static int fy01_register_fixed(struct device *dev,
			       const struct fy01_ctrl_desc *desc,
			       struct clk_hw_onecell_data *data)
{
	unsigned int i;

	for (i = 0; i < desc->num_fixed; i++) {
		const struct fy01_fixed_desc *d = &desc->fixed[i];
		struct clk_hw *hw;

		if (d->parent)
			hw = devm_clk_hw_register_fixed_factor(dev, d->name,
							       d->parent, 0, 1,
							       d->val);
		else
			hw = devm_clk_hw_register_fixed_rate(dev, d->name, NULL,
							     0, d->val);
		if (IS_ERR(hw))
			return dev_err_probe(dev, PTR_ERR(hw),
					     "failed to register %s\n", d->name);

		data->hws[d->id] = hw;
	}

	return 0;
}

static int fy01_register_clks(struct device *dev, struct regmap *regmap,
			      const struct fy01_ctrl_desc *desc,
			      struct clk_hw_onecell_data *data)
{
	struct fy01_clk *clks;
	unsigned int i;
	int ret;

	clks = devm_kcalloc(dev, desc->num_clks, sizeof(*clks), GFP_KERNEL);
	if (!clks)
		return -ENOMEM;

	for (i = 0; i < desc->num_clks; i++) {
		const struct fy01_clk_desc *d = &desc->clks[i];
		struct clk_init_data init = {
			.name = d->name,
			.parent_names = d->parents,
			.num_parents = d->num_parents,
			.flags = d->flags,
		};

		if (!d->width)
			init.ops = &fy01_gate_ops;
		else if (!d->div_width)
			init.ops = &fy01_mux_ops;
		else
			init.ops = &fy01_mux_div_ops;

		clks[i].regmap = regmap;
		clks[i].desc = d;
		clks[i].hw.init = &init;

		ret = devm_clk_hw_register(dev, &clks[i].hw);
		if (ret)
			return dev_err_probe(dev, ret, "failed to register %s\n",
					     d->name);

		data->hws[d->id] = &clks[i].hw;
	}

	return 0;
}

static int fy01_register_resets(struct device *dev, struct regmap *regmap,
				const struct fy01_ctrl_desc *desc)
{
	struct fy01_reset *rst;

	rst = devm_kzalloc(dev, sizeof(*rst), GFP_KERNEL);
	if (!rst)
		return -ENOMEM;

	rst->regmap = regmap;
	rst->descs = desc->resets;
	rst->rcdev.owner = THIS_MODULE;
	rst->rcdev.dev = dev;
	rst->rcdev.of_node = dev->of_node;
	rst->rcdev.ops = &fy01_reset_ops;
	rst->rcdev.nr_resets = desc->num_resets;

	return devm_reset_controller_register(dev, &rst->rcdev);
}

static int fy01_clk_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	const struct fy01_ctrl_desc *desc = device_get_match_data(dev);
	unsigned int num = desc->num_fixed + desc->num_clks;
	struct clk_hw_onecell_data *data;
	struct regmap *regmap;
	int ret;

	regmap = device_node_to_regmap(dev->of_node);
	if (IS_ERR(regmap))
		return dev_err_probe(dev, PTR_ERR(regmap), "no registers\n");

	if (desc->num_resets) {
		ret = fy01_register_resets(dev, regmap, desc);
		if (ret)
			return ret;
	}

	if (!num)
		return 0;

	data = devm_kzalloc(dev, struct_size(data, hws, num), GFP_KERNEL);
	if (!data)
		return -ENOMEM;
	data->num = num;

	ret = fy01_register_fixed(dev, desc, data);
	if (ret)
		return ret;

	ret = fy01_register_clks(dev, regmap, desc, data);
	if (ret)
		return ret;

	return devm_of_clk_add_hw_provider(dev, of_clk_hw_onecell_get, data);
}

static const struct of_device_id fy01_clk_of_match[] = {
	{ .compatible = "molchip,fy01-ana", .data = &fy01_ana },
	{ .compatible = "molchip,fy01-ap-ahb", .data = &fy01_ap_ahb },
	{ .compatible = "molchip,fy01-ap-apb", .data = &fy01_ap_apb },
	{ .compatible = "molchip,fy01-ap-clk", .data = &fy01_ap_clk },
	{ .compatible = "molchip,fy01-glb-apb", .data = &fy01_glb_apb },
	{ .compatible = "molchip,fy01-top-clk", .data = &fy01_top_clk },
	{ .compatible = "molchip,fy01-vdu-ahb", .data = &fy01_vdu_ahb },
	{ .compatible = "molchip,fy01-veu-apb", .data = &fy01_veu_apb },
	{ .compatible = "molchip,fy01-vio-apb", .data = &fy01_vio_apb },
	{ .compatible = "molchip,fy01-vpu-apb", .data = &fy01_vpu_apb },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_clk_of_match);

static struct platform_driver fy01_clk_driver = {
	.probe = fy01_clk_probe,
	.driver = {
		.name = "clk-fy01",
		.of_match_table = fy01_clk_of_match,
		.suppress_bind_attrs = true,
	},
};

static int __init fy01_clk_init(void)
{
	return platform_driver_register(&fy01_clk_driver);
}
core_initcall(fy01_clk_init);
