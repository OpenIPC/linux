// SPDX-License-Identifier: GPL-2.0
/*
 * Ingenic A1 SoC CGU driver
 */

#include <linux/bitfield.h>
#include <linux/clk-provider.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/math64.h>
#include <linux/of.h>
#include <linux/rational.h>

#include <dt-bindings/clock/ingenic,a1-cgu.h>

#include "cgu.h"
#include "pm.h"

#define CGU_REG_CPCCR		0x00
#define CGU_REG_APLL		0x10
#define CGU_REG_MPLL		0x14
#define CGU_REG_EPLL		0x18
#define CGU_REG_VPLL		0x1c
#define CGU_REG_CLKGR0		0x30
#define CGU_REG_CLKGR1		0x38
#define CGU_REG_DDRCDR		0x3c
#define CGU_REG_AHB1CDR		0x84
#define CGU_REG_SSICDR		0x8c
#define CGU_REG_SFC0CDR		0x90
#define CGU_REG_SFC1CDR		0x94
#define CGU_REG_MSC0CDR		0x98
#define CGU_REG_MSC1CDR		0x9c
#define CGU_REG_I2S0TCDR	0xa0
#define CGU_REG_I2S0RCDR	0xa8
#define CGU_REG_VDEVCDR		0xb0
#define CGU_REG_VDEACDR		0xb4
#define CGU_REG_VDEMCDR		0xb8
#define CGU_REG_IPUMCDR		0xbc
#define CGU_REG_MAC0CDR		0xc0
#define CGU_REG_MAC0TXCDR	0xc4
#define CGU_REG_MACPTPCDR	0xcc
#define CGU_REG_MAC1CDR		0xd0
#define CGU_REG_MAC1TXCDR	0xd4
#define CGU_REG_BT0CDR		0xf8
#define CGU_REG_PWMCDR		0xfc
#define CGU_REG_I2S1TCDR	0x100
#define CGU_REG_I2S1RCDR	0x108

#define PLL_M			GENMASK(31, 20)
#define PLL_N			GENMASK(19, 14)
#define PLL_OD0			GENMASK(13, 11)
#define PLL_OD1			GENMASK(10, 8)
#define PLL_STABLE		BIT(3)
#define PLL_ENABLE		BIT(0)

static struct ingenic_cgu *cgu;

static unsigned long a1_pll_recalc_rate(struct clk_hw *hw,
					unsigned long parent_rate)
{
	static const unsigned int regs[] = {
		[A1_CLK_APLL] = CGU_REG_APLL,
		[A1_CLK_MPLL] = CGU_REG_MPLL,
		[A1_CLK_VPLL] = CGU_REG_VPLL,
		[A1_CLK_EPLL] = CGU_REG_EPLL,
	};
	u32 ctl = readl(cgu->base + regs[to_ingenic_clk(hw)->idx]);
	unsigned int div = FIELD_GET(PLL_N, ctl) * FIELD_GET(PLL_OD0, ctl) *
			   FIELD_GET(PLL_OD1, ctl);

	if (!div)
		return 0;

	return div_u64((u64)parent_rate * FIELD_GET(PLL_M, ctl), div);
}

static const struct clk_ops a1_pll_ops = {
	.recalc_rate = a1_pll_recalc_rate,
};

static int a1_vpll_determine_rate(struct clk_hw *hw,
				  struct clk_rate_request *req)
{
	unsigned long step = req->best_parent_rate / 2;

	req->rate = clamp(req->rate, 600000000UL, 1500000000UL);
	req->rate = DIV_ROUND_CLOSEST(req->rate, step) * step;

	return 0;
}

static int a1_vpll_set_rate(struct clk_hw *hw, unsigned long rate,
			    unsigned long parent_rate)
{
	void __iomem *reg = cgu->base + CGU_REG_VPLL;
	u32 ctl = FIELD_PREP(PLL_M, rate / (parent_rate / 2)) |
		  FIELD_PREP(PLL_N, 1) | FIELD_PREP(PLL_OD0, 2) |
		  FIELD_PREP(PLL_OD1, 1);

	writel(ctl, reg);
	writel(ctl | PLL_ENABLE, reg);

	return readl_poll_timeout(reg, ctl, ctl & PLL_STABLE, 10, 10000);
}

static const struct clk_ops a1_vpll_ops = {
	.recalc_rate = a1_pll_recalc_rate,
	.determine_rate = a1_vpll_determine_rate,
	.set_rate = a1_vpll_set_rate,
};

static void a1_i2s_calc_m_n_od(const struct ingenic_cgu_pll_info *pll_info,
			       unsigned long rate, unsigned long parent_rate,
			       unsigned int *pm, unsigned int *pn,
			       unsigned int *pod)
{
	unsigned long m, n;

	rational_best_approximation(rate, parent_rate,
				    GENMASK(pll_info->m_bits - 1, 0),
				    GENMASK(pll_info->n_bits - 1, 0), &m, &n);
	*pm = m;
	*pn = max(n, 2 * m);
	*pod = 1;
}

#define A1_I2S_DIVIDER(_reg) {			\
	.reg = (_reg),				\
	.rate_multiplier = 1,			\
	.m_shift = 20,				\
	.m_bits = 9,				\
	.n_bits = 20,				\
	.bypass_bit = -1,			\
	.enable_bit = 29,			\
	.stable_bit = -1,			\
	.calc_m_n_od = a1_i2s_calc_m_n_od,	\
}

static const struct ingenic_cgu_clk_info a1_cgu_clocks[] = {
	[A1_CLK_EXCLK] = { "ext", CGU_CLK_EXT },
	[A1_CLK_RTCLK] = { "rtc", CGU_CLK_EXT },

	[A1_CLK_APLL] = {
		"apll", CGU_CLK_CUSTOM,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.custom = { &a1_pll_ops },
	},

	[A1_CLK_MPLL] = {
		"mpll", CGU_CLK_CUSTOM,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.custom = { &a1_pll_ops },
	},

	[A1_CLK_VPLL] = {
		"vpll", CGU_CLK_CUSTOM,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.custom = { &a1_vpll_ops },
	},

	[A1_CLK_EPLL] = {
		"epll", CGU_CLK_CUSTOM,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.custom = { &a1_pll_ops },
	},

	[A1_CLK_SCLKA] = {
		"sclka", CGU_CLK_MUX,
		.parents = { -1, A1_CLK_EXCLK, A1_CLK_APLL, -1 },
		.mux = { CGU_REG_CPCCR, 30, 2 },
	},

	[A1_CLK_CPUMUX] = {
		"cpu_mux", CGU_CLK_MUX,
		.parents = { -1, A1_CLK_SCLKA, A1_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 28, 2 },
	},

	[A1_CLK_CPU] = {
		"cpu", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { A1_CLK_CPUMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 0, 1, 4, 22, -1, -1 },
	},

	[A1_CLK_L2CACHE] = {
		"l2cache", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { A1_CLK_CPUMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 4, 1, 4, 22, -1, -1 },
	},

	[A1_CLK_AHB0] = {
		"ahb0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { -1, A1_CLK_SCLKA, A1_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 26, 2 },
		.div = { CGU_REG_CPCCR, 8, 1, 4, 21, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 2 },
	},

	[A1_CLK_AHB1] = {
		"ahb1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_AHB1CDR, 0, 2 },
		.div = { CGU_REG_AHB1CDR, 4, 1, 4, 8, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 19 },
	},

	[A1_CLK_AHB2PMUX] = {
		"ahb2_apb_mux", CGU_CLK_MUX,
		.parents = { -1, A1_CLK_SCLKA, A1_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 24, 2 },
	},

	[A1_CLK_AHB2] = {
		"ahb2", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { A1_CLK_AHB2PMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 12, 1, 4, 20, -1, -1 },
	},

	[A1_CLK_PCLK] = {
		"pclk", CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { A1_CLK_AHB2PMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 16, 1, 4, 20, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 1 },
	},

	[A1_CLK_DDR] = {
		"ddr", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { -1, A1_CLK_SCLKA, A1_CLK_MPLL, -1 },
		.mux = { CGU_REG_DDRCDR, 30, 2 },
		.div = { CGU_REG_DDRCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 3 },
	},

	[A1_CLK_SSIPLL] = {
		"ssi_pll", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_SSICDR, 30, 2 },
		.div = { CGU_REG_SSICDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_SFC0] = {
		"sfc0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_SFC0CDR, 30, 2 },
		.div = { CGU_REG_SFC0CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 24 },
	},

	[A1_CLK_SFC1] = {
		"sfc1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_SFC1CDR, 30, 2 },
		.div = { CGU_REG_SFC1CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 25 },
	},

	[A1_CLK_MSC0] = {
		"msc0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_EPLL, A1_CLK_EXCLK },
		.mux = { CGU_REG_MSC0CDR, 30, 2 },
		.div = { CGU_REG_MSC0CDR, 0, 4, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 14 },
	},

	[A1_CLK_MSC1] = {
		"msc1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_EPLL, A1_CLK_EXCLK },
		.mux = { CGU_REG_MSC1CDR, 30, 2 },
		.div = { CGU_REG_MSC1CDR, 0, 4, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 15 },
	},

	[A1_CLK_VDEV] = {
		"vdev", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_VDEVCDR, 30, 2 },
		.div = { CGU_REG_VDEVCDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_VDEA] = {
		"vdea", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_VDEACDR, 30, 2 },
		.div = { CGU_REG_VDEACDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 28 },
	},

	[A1_CLK_VDEM] = {
		"vdem", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_VDEMCDR, 30, 2 },
		.div = { CGU_REG_VDEMCDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_IPU] = {
		"ipu", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_IPUMCDR, 30, 2 },
		.div = { CGU_REG_IPUMCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 29 },
	},

	[A1_CLK_MAC0PHY] = {
		"mac0_phy", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_MAC0CDR, 30, 2 },
		.div = { CGU_REG_MAC0CDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_MAC0TX] = {
		"mac0_tx", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_MAC0TXCDR, 30, 2 },
		.div = { CGU_REG_MAC0TXCDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_MAC1PHY] = {
		"mac1_phy", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_MAC1CDR, 30, 2 },
		.div = { CGU_REG_MAC1CDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_MAC1TX] = {
		"mac1_tx", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_MAC1TXCDR, 30, 2 },
		.div = { CGU_REG_MAC1TXCDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_MACPTP] = {
		"mac_ptp", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_MACPTPCDR, 30, 2 },
		.div = { CGU_REG_MACPTPCDR, 0, 1, 8, 29, 28, 27 },
	},

	[A1_CLK_BT0] = {
		"bt0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_BT0CDR, 30, 2 },
		.div = { CGU_REG_BT0CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 14 },
	},

	[A1_CLK_PWM] = {
		"pwm", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_PWMCDR, 30, 2 },
		.div = { CGU_REG_PWMCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 15 },
	},

	[A1_CLK_HDMI] = {
		"hdmi", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 27 },
	},

	[A1_CLK_HDMILINK] = {
		"hdmi_link", CGU_CLK_GATE,
		.parents = { A1_CLK_VDEV, -1, -1, -1 },
		.gate = { CGU_REG_VDEVCDR, 11 },
	},

	[A1_CLK_VGA] = {
		"vga", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 26 },
	},

	[A1_CLK_RTC] = {
		"rtc_gate", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 22 },
	},

	[A1_CLK_I2C1] = {
		"i2c1", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 21 },
	},

	[A1_CLK_I2C0] = {
		"i2c0", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 20 },
	},

	[A1_CLK_AIP] = {
		"aip", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 18 },
	},

	[A1_CLK_SSI1] = {
		"ssi1", CGU_CLK_GATE,
		.parents = { A1_CLK_SSIPLL, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 17 },
	},

	[A1_CLK_SSI0] = {
		"ssi0", CGU_CLK_GATE,
		.parents = { A1_CLK_SSIPLL, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 16 },
	},

	[A1_CLK_OTG2] = {
		"otg2", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 13 },
	},

	[A1_CLK_OTG1] = {
		"otg1", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 12 },
	},

	[A1_CLK_OTG0] = {
		"otg0", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 11 },
	},

	[A1_CLK_UART2] = {
		"uart2", CGU_CLK_GATE,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 10 },
	},

	[A1_CLK_UART1] = {
		"uart1", CGU_CLK_GATE,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 9 },
	},

	[A1_CLK_UART0] = {
		"uart0", CGU_CLK_GATE,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 8 },
	},

	[A1_CLK_OST] = {
		"ost", CGU_CLK_GATE,
		.parents = { A1_CLK_EXCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 6 },
	},

	[A1_CLK_TCU] = {
		"tcu", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 5 },
	},

	[A1_CLK_EFUSE] = {
		"efuse", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 4 },
	},

	[A1_CLK_JPEG] = {
		"jpeg", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB1, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 13 },
	},

	[A1_CLK_SATA] = {
		"sata", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 11 },
	},

	[A1_CLK_MAC1] = {
		"mac1", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 10 },
	},

	[A1_CLK_AES] = {
		"aes", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 9 },
	},

	[A1_CLK_MAC0] = {
		"mac0", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 8 },
	},

	[A1_CLK_DTRNG] = {
		"dtrng", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 7 },
	},

	[A1_CLK_VC8000D] = {
		"vc8000d", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB1, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 6 },
	},

	[A1_CLK_DES] = {
		"des", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 5 },
	},

	[A1_CLK_PDMA] = {
		"pdma", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 3 },
	},

	[A1_CLK_HASH] = {
		"hash", CGU_CLK_GATE,
		.parents = { A1_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 2 },
	},

	[A1_CLK_I2S0TMUX] = {
		"i2s0t_mux", CGU_CLK_MUX,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_I2S0TCDR, 30, 2 },
	},

	[A1_CLK_I2S0T] = {
		"i2s0t", CGU_CLK_PLL,
		.parents = { A1_CLK_I2S0TMUX, -1, -1, -1 },
		.pll = A1_I2S_DIVIDER(CGU_REG_I2S0TCDR),
	},

	[A1_CLK_I2S0RMUX] = {
		"i2s0r_mux", CGU_CLK_MUX,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_I2S0RCDR, 30, 2 },
	},

	[A1_CLK_I2S0R] = {
		"i2s0r", CGU_CLK_PLL,
		.parents = { A1_CLK_I2S0RMUX, -1, -1, -1 },
		.pll = A1_I2S_DIVIDER(CGU_REG_I2S0RCDR),
	},

	[A1_CLK_I2S1TMUX] = {
		"i2s1t_mux", CGU_CLK_MUX,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_I2S1TCDR, 30, 2 },
	},

	[A1_CLK_I2S1T] = {
		"i2s1t", CGU_CLK_PLL,
		.parents = { A1_CLK_I2S1TMUX, -1, -1, -1 },
		.pll = A1_I2S_DIVIDER(CGU_REG_I2S1TCDR),
	},

	[A1_CLK_I2S1RMUX] = {
		"i2s1r_mux", CGU_CLK_MUX,
		.parents = { A1_CLK_SCLKA, A1_CLK_MPLL, A1_CLK_VPLL, A1_CLK_EPLL },
		.mux = { CGU_REG_I2S1RCDR, 30, 2 },
	},

	[A1_CLK_I2S1R] = {
		"i2s1r", CGU_CLK_PLL,
		.parents = { A1_CLK_I2S1RMUX, -1, -1, -1 },
		.pll = A1_I2S_DIVIDER(CGU_REG_I2S1RCDR),
	},

	[A1_CLK_AIC0] = {
		"aic0", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 30 },
	},

	[A1_CLK_AIC1] = {
		"aic1", CGU_CLK_GATE,
		.parents = { A1_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 23 },
	},
};

static void __init a1_cgu_init(struct device_node *np)
{
	cgu = ingenic_cgu_new(a1_cgu_clocks, ARRAY_SIZE(a1_cgu_clocks), np);
	if (!cgu) {
		pr_err("%s: failed to initialise CGU\n", __func__);
		return;
	}

	if (ingenic_cgu_register_clocks(cgu)) {
		pr_err("%s: failed to register CGU clocks\n", __func__);
		return;
	}

	ingenic_cgu_register_syscore(cgu);
}
CLK_OF_DECLARE_DRIVER(a1_cgu, "ingenic,a1-cgu", a1_cgu_init);
