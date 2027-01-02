// SPDX-License-Identifier: GPL-2.0
/*
 * Ingenic T40 and T41 SoC CGU driver
 */

#include <linux/bitfield.h>
#include <linux/clk-provider.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <linux/of.h>
#include <linux/rational.h>

#include <dt-bindings/clock/ingenic,t41-cgu.h>

#include "cgu.h"
#include "pm.h"

#define CGU_REG_CPCCR           0x00
#define CGU_REG_APLL            0x10
#define CGU_REG_MPLL            0x14
#define CGU_REG_CLKGR0          0x20
#define CGU_REG_OPCR            0x24
#define CGU_REG_CLKGR1          0x28
#define CGU_REG_DDRCDR          0x2c
#define CGU_REG_EL150CDR        0x30	/* T40 */
#define CGU_REG_RSACDR          0x4c
#define CGU_REG_SSISLVCDR       0x50
#define CGU_REG_MACCDR          0x54
#define CGU_REG_EPLL            0x58	/* T40 */
#define CGU_REG_SFC0CDR         0x60
#define CGU_REG_LCDCDR          0x64
#define CGU_REG_MSC0CDR         0x68
#define CGU_REG_MSC1CDR         0x6c
#define CGU_REG_I2STCDR         0x70
#define CGU_REG_SSICDR          0x74
#define CGU_REG_SFC1CDR         0x7c
#define CGU_REG_ISPCDR          0x80
#define CGU_REG_I2SRCDR         0x84
#define CGU_REG_CIM0CDR         0x90
#define CGU_REG_CIM1CDR         0x94
#define CGU_REG_CIM2CDR         0x98
#define CGU_REG_LDCCDR          0xa0	/* T41 */
#define CGU_REG_BSCALERCDR      0xa0	/* T40 */
#define CGU_REG_ISPSCDR         0xa8
#define CGU_REG_ISPACDR         0xac
#define CGU_REG_VOCDR           0xb8
#define CGU_REG_EL200CDR        0xbc
#define CGU_REG_VPLL            0xe0
#define CGU_REG_PWMCDR          0xfc

/* T40, as in the A1 */
#define T40_PLL_M		GENMASK(31, 20)
#define T40_PLL_N		GENMASK(19, 14)
#define T40_PLL_OD0		GENMASK(13, 11)
#define T40_PLL_OD1		GENMASK(10, 8)

#define T41_PLL_M		GENMASK(28, 20)
#define T41_PLL_N		GENMASK(19, 14)
#define T41_PLL_OD0		GENMASK(13, 11)
#define T41_PLL_OD1		GENMASK(10, 7)

static struct ingenic_cgu *cgu;

static u32 t41_pll_read(struct clk_hw *hw)
{
	static const unsigned int regs[] = {
		[T41_CLK_APLL] = CGU_REG_APLL,
		[T41_CLK_MPLL] = CGU_REG_MPLL,
		[T41_CLK_VPLL] = CGU_REG_VPLL,
		[T41_CLK_EPLL] = CGU_REG_EPLL,
	};

	return readl(cgu->base + regs[to_ingenic_clk(hw)->idx]);
}

static unsigned long t40_pll_recalc_rate(struct clk_hw *hw,
					 unsigned long parent_rate)
{
	u32 ctl = t41_pll_read(hw);
	unsigned int div = FIELD_GET(T40_PLL_N, ctl) *
			   FIELD_GET(T40_PLL_OD0, ctl) *
			   FIELD_GET(T40_PLL_OD1, ctl);

	if (!div)
		return 0;

	return div_u64((u64)parent_rate * FIELD_GET(T40_PLL_M, ctl), div);
}

static unsigned long t41_pll_recalc_rate(struct clk_hw *hw,
					 unsigned long parent_rate)
{
	u32 ctl = t41_pll_read(hw);
	unsigned int div = (FIELD_GET(T41_PLL_N, ctl) + 1) *
			   (FIELD_GET(T41_PLL_OD1, ctl) + 1);

	return div_u64((u64)parent_rate * 2 * (FIELD_GET(T41_PLL_M, ctl) + 1),
		       div) >> FIELD_GET(T41_PLL_OD0, ctl);
}

/* The boot loader sets the PLLs */
static const struct clk_ops t40_pll_ops = {
	.recalc_rate = t40_pll_recalc_rate,
};

static const struct clk_ops t41_pll_ops = {
	.recalc_rate = t41_pll_recalc_rate,
};

static void t41_i2s_calc_m_n_od(const struct ingenic_cgu_pll_info *pll_info,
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

#define T41_I2S_DIVIDER(_reg) {			\
	.reg = (_reg),				\
	.rate_multiplier = 1,			\
	.m_shift = 20,				\
	.m_bits = 9,				\
	.n_bits = 20,				\
	.bypass_bit = -1,			\
	.enable_bit = 29,			\
	.stable_bit = -1,			\
	.calc_m_n_od = t41_i2s_calc_m_n_od,	\
}

static const struct ingenic_cgu_clk_info t40_cgu_clocks[] = {
	[T41_CLK_EXCLK] = { "ext", CGU_CLK_EXT },
	[T41_CLK_RTCLK] = { "rtc", CGU_CLK_EXT },

	[T41_CLK_APLL] = {
		"apll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t40_pll_ops },
	},

	[T41_CLK_MPLL] = {
		"mpll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t40_pll_ops },
	},

	[T41_CLK_VPLL] = {
		"vpll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t40_pll_ops },
	},

	[T41_CLK_EPLL] = {
		"epll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t40_pll_ops },
	},

	[T41_CLK_SCLKA] = {
		"sclka", CGU_CLK_MUX,
		.parents = { -1, T41_CLK_EXCLK, T41_CLK_APLL, -1 },
		.mux = { CGU_REG_CPCCR, 30, 2 },
	},

	[T41_CLK_CPUMUX] = {
		"cpu_mux", CGU_CLK_MUX,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 28, 2 },
	},

	[T41_CLK_CPU] = {
		"cpu", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_CPUMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 0, 1, 4, 22, -1, -1 },
	},

	[T41_CLK_L2CACHE] = {
		"l2cache", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_CPUMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 4, 1, 4, 22, -1, -1 },
	},

	[T41_CLK_AHB0] = {
		"ahb0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 26, 2 },
		.div = { CGU_REG_CPCCR, 8, 1, 4, 21, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 10 },
	},

	[T41_CLK_AHB2PMUX] = {
		"ahb2_apb_mux", CGU_CLK_MUX,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 24, 2 },
	},

	[T41_CLK_AHB2] = {
		"ahb2", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_AHB2PMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 12, 1, 4, 20, -1, -1 },
	},

	[T41_CLK_PCLK] = {
		"pclk", CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_AHB2PMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 16, 1, 4, 20, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 14 },
	},

	[T41_CLK_DDR] = {
		"ddr", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_DDRCDR, 30, 2 },
		.div = { CGU_REG_DDRCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 31 },
	},

	[T41_CLK_RSA] = {
		"rsa", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_RSACDR, 30, 2 },
		.div = { CGU_REG_RSACDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 27 },
	},

	[T41_CLK_MACPHY] = {
		"macphy", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_MACCDR, 30, 2 },
		.div = { CGU_REG_MACCDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_LCD] = {
		"lcd", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_LCDCDR, 30, 2 },
		.div = { CGU_REG_LCDCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 24 },
	},

	[T41_CLK_SFC0] = {
		"sfc0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_SFC0CDR, 30, 2 },
		.div = { CGU_REG_SFC0CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 21 },
	},

	[T41_CLK_MSC0] = {
		"msc0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_MSC0CDR, 30, 2 },
		.div = { CGU_REG_MSC0CDR, 0, 4, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 4 },
	},

	[T41_CLK_MSC1] = {
		"msc1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_MSC1CDR, 30, 2 },
		.div = { CGU_REG_MSC1CDR, 0, 4, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 5 },
	},

	[T41_CLK_SSIPLL] = {
		"ssi_pll", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_SSICDR, 30, 2 },
		.div = { CGU_REG_SSICDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_CIM0] = {
		"cim0", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_CIM0CDR, 30, 2 },
		.div = { CGU_REG_CIM0CDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_VO] = {
		"vo", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_VOCDR, 30, 2 },
		.div = { CGU_REG_VOCDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_CIM1] = {
		"cim1", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_CIM1CDR, 30, 2 },
		.div = { CGU_REG_CIM1CDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_CIM2] = {
		"cim2", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_CIM2CDR, 30, 2 },
		.div = { CGU_REG_CIM2CDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_ISP] = {
		"isp", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_ISPCDR, 30, 2 },
		.div = { CGU_REG_ISPCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 23 },
	},

	[T41_CLK_BSCALER] = {
		"bscaler", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_BSCALERCDR, 30, 2 },
		.div = { CGU_REG_BSCALERCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 2 },
	},

	[T41_CLK_EL150] = {
		"el150", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_EL150CDR, 30, 2 },
		.div = { CGU_REG_EL150CDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 0 },
	},

	[T41_CLK_I2STMUX] = {
		"i2st_mux", CGU_CLK_MUX,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_I2STCDR, 30, 2 },
	},

	[T41_CLK_I2ST] = {
		"i2st", CGU_CLK_PLL,
		.parents = { T41_CLK_I2STMUX, -1, -1, -1 },
		.pll = T41_I2S_DIVIDER(CGU_REG_I2STCDR),
	},

	[T41_CLK_I2SRMUX] = {
		"i2sr_mux", CGU_CLK_MUX,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL,
			     T41_CLK_VPLL, T41_CLK_EPLL },
		.mux = { CGU_REG_I2SRCDR, 30, 2 },
	},

	[T41_CLK_I2SR] = {
		"i2sr", CGU_CLK_PLL,
		.parents = { T41_CLK_I2SRMUX, -1, -1, -1 },
		.pll = T41_I2S_DIVIDER(CGU_REG_I2SRCDR),
	},

	[T41_CLK_TCU] = {
		"tcu", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 30 },
	},

	[T41_CLK_DES] = {
		"des", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 28 },
	},

	[T41_CLK_CSI] = {
		"csi", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 25 },
	},

	[T41_CLK_PDMA] = {
		"pdma", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 22 },
	},

	[T41_CLK_SSI1] = {
		"ssi1", CGU_CLK_GATE,
		.parents = { T41_CLK_SSIPLL, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 20 },
	},

	[T41_CLK_UART3] = {
		"uart3", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 17 },
	},

	[T41_CLK_UART2] = {
		"uart2", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 16 },
	},

	[T41_CLK_UART1] = {
		"uart1", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 15 },
	},

	[T41_CLK_UART0] = {
		"uart0", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 14 },
	},

	[T41_CLK_SADC] = {
		"sadc", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 13 },
	},

	[T41_CLK_DMIC] = {
		"dmic", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 12 },
	},

	[T41_CLK_AIC] = {
		"aic", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 11 },
	},

	[T41_CLK_SLV] = {
		"slv", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 18 },
	},

	[T41_CLK_I2C2] = {
		"i2c2", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 9 },
	},

	[T41_CLK_I2C1] = {
		"i2c1", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 8 },
	},

	[T41_CLK_I2C0] = {
		"i2c0", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 7 },
	},

	[T41_CLK_SSI0] = {
		"ssi0", CGU_CLK_GATE,
		.parents = { T41_CLK_SSIPLL, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 6 },
	},

	[T41_CLK_OTG] = {
		"otg", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 3 },
	},

	[T41_CLK_HASH] = {
		"hash", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 19 },
	},

	[T41_CLK_EFUSE] = {
		"efuse", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 1 },
	},

	[T41_CLK_NEMC] = {
		"nemc", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 0 },
	},

	[T41_CLK_OST] = {
		"ost", CGU_CLK_GATE,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 11 },
	},

	[T41_CLK_MONITOR] = {
		"monitor", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 9 },
	},

	[T41_CLK_I2D] = {
		"i2d", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 8 },
	},

	[T41_CLK_DRAWBOX] = {
		"drawbox", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 6 },
	},

	[T41_CLK_AES] = {
		"aes", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 5 },
	},

	[T41_CLK_GMAC] = {
		"gmac", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 4 },
	},

	[T41_CLK_IPU] = {
		"ipu", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 2 },
	},

	[T41_CLK_DTRNG] = {
		"dtrng", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 1 },
	},

	[T41_CLK_I2C3] = {
		"i2c3", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 10 },
	},

	[T41_CLK_DSI] = {
		"dsi", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 7 },
	},

	/* the bus of the video encoder */
	[T41_CLK_AHB1] = {
		"ahb1", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 3 },
	},

	[T41_CLK_USBPHY] = {
		"usbphy", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_OPCR, 23 },
	},
};

static const struct ingenic_cgu_clk_info t41_cgu_clocks[] = {
	[T41_CLK_EXCLK] = { "ext", CGU_CLK_EXT },
	[T41_CLK_RTCLK] = { "rtc", CGU_CLK_EXT },

	[T41_CLK_APLL] = {
		"apll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t41_pll_ops },
	},

	[T41_CLK_MPLL] = {
		"mpll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t41_pll_ops },
	},

	[T41_CLK_VPLL] = {
		"vpll", CGU_CLK_CUSTOM,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.custom = { &t41_pll_ops },
	},

	[T41_CLK_SCLKA] = {
		"sclka", CGU_CLK_MUX,
		.parents = { -1, T41_CLK_EXCLK, T41_CLK_APLL, -1 },
		.mux = { CGU_REG_CPCCR, 30, 2 },
	},

	[T41_CLK_CPUMUX] = {
		"cpu_mux", CGU_CLK_MUX,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 28, 2 },
	},

	[T41_CLK_CPU] = {
		"cpu", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_CPUMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 0, 1, 4, 22, -1, -1 },
	},

	[T41_CLK_L2CACHE] = {
		"l2cache", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_CPUMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 4, 1, 4, 22, -1, -1 },
	},

	[T41_CLK_AHB0] = {
		"ahb0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 26, 2 },
		.div = { CGU_REG_CPCCR, 8, 1, 4, 21, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 10 },
	},

	[T41_CLK_AHB2PMUX] = {
		"ahb2_apb_mux", CGU_CLK_MUX,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 24, 2 },
	},

	[T41_CLK_AHB2] = {
		"ahb2", CGU_CLK_DIV,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_AHB2PMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 12, 1, 4, 20, -1, -1 },
	},

	[T41_CLK_PCLK] = {
		"pclk", CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { T41_CLK_AHB2PMUX, -1, -1, -1 },
		.div = { CGU_REG_CPCCR, 16, 1, 4, 20, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 15 },
	},

	[T41_CLK_DDR] = {
		"ddr", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.flags = CLK_IS_CRITICAL,
		.parents = { -1, T41_CLK_SCLKA, T41_CLK_MPLL, -1 },
		.mux = { CGU_REG_DDRCDR, 30, 2 },
		.div = { CGU_REG_DDRCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 31 },
	},

	[T41_CLK_RSA] = {
		"rsa", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_RSACDR, 30, 2 },
		.div = { CGU_REG_RSACDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 27 },
	},

	[T41_CLK_MACPHY] = {
		"macphy", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_MACCDR, 30, 2 },
		.div = { CGU_REG_MACCDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_LCD] = {
		"lcd", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_LCDCDR, 30, 2 },
		.div = { CGU_REG_LCDCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 24 },
	},

	[T41_CLK_SFC0] = {
		"sfc0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_SFC0CDR, 30, 2 },
		.div = { CGU_REG_SFC0CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 21 },
	},

	[T41_CLK_MSC0] = {
		"msc0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_EXCLK, -1 },
		.mux = { CGU_REG_MSC0CDR, 30, 2 },
		.div = { CGU_REG_MSC0CDR, 0, 4, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 4 },
	},

	[T41_CLK_MSC1] = {
		"msc1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_EXCLK, -1 },
		.mux = { CGU_REG_MSC1CDR, 30, 2 },
		.div = { CGU_REG_MSC1CDR, 0, 4, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 5 },
	},

	[T41_CLK_SSIPLL] = {
		"ssi_pll", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_SSICDR, 30, 2 },
		.div = { CGU_REG_SSICDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_CIM0] = {
		"cim0", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_CIM0CDR, 30, 2 },
		.div = { CGU_REG_CIM0CDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_VO] = {
		"vo", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_VOCDR, 30, 2 },
		.div = { CGU_REG_VOCDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_SFC1] = {
		"sfc1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_SFC1CDR, 30, 2 },
		.div = { CGU_REG_SFC1CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 12 },
	},

	[T41_CLK_SSISLV] = {
		"ssi_slv", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_SSISLVCDR, 30, 2 },
		.div = { CGU_REG_SSISLVCDR, 0, 1, 8, 29, 28, 27 },
	},

	[T41_CLK_ISP] = {
		"isp", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_ISPCDR, 30, 2 },
		.div = { CGU_REG_ISPCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR0, 23 },
	},

	[T41_CLK_ISPS] = {
		"isps", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_ISPSCDR, 30, 2 },
		.div = { CGU_REG_ISPSCDR, 0, 1, 4, 29, 28, 27 },
	},

	[T41_CLK_ISPA] = {
		"ispa", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_ISPACDR, 30, 2 },
		.div = { CGU_REG_ISPACDR, 0, 1, 4, 29, 28, 27 },
	},

	[T41_CLK_LDC] = {
		"ldc", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_LDCCDR, 30, 2 },
		.div = { CGU_REG_LDCCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 13 },
	},

	[T41_CLK_EL200] = {
		"el200", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_EL200CDR, 30, 2 },
		.div = { CGU_REG_EL200CDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 0 },
	},

	[T41_CLK_PWM] = {
		"pwm", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_PWMCDR, 30, 2 },
		.div = { CGU_REG_PWMCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR1, 7 },
	},

	[T41_CLK_I2STMUX] = {
		"i2st_mux", CGU_CLK_MUX,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_I2STCDR, 30, 2 },
	},

	[T41_CLK_I2ST] = {
		"i2st", CGU_CLK_PLL,
		.parents = { T41_CLK_I2STMUX, -1, -1, -1 },
		.pll = T41_I2S_DIVIDER(CGU_REG_I2STCDR),
	},

	[T41_CLK_I2SRMUX] = {
		"i2sr_mux", CGU_CLK_MUX,
		.parents = { T41_CLK_SCLKA, T41_CLK_MPLL, T41_CLK_VPLL, -1 },
		.mux = { CGU_REG_I2SRCDR, 30, 2 },
	},

	[T41_CLK_I2SR] = {
		"i2sr", CGU_CLK_PLL,
		.parents = { T41_CLK_I2SRMUX, -1, -1, -1 },
		.pll = T41_I2S_DIVIDER(CGU_REG_I2SRCDR),
	},

	[T41_CLK_TCU] = {
		"tcu", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 30 },
	},

	[T41_CLK_DES] = {
		"des", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 28 },
	},

	[T41_CLK_CSI] = {
		"csi", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 25 },
	},

	[T41_CLK_PDMA] = {
		"pdma", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 22 },
	},

	[T41_CLK_SSI1] = {
		"ssi1", CGU_CLK_GATE,
		.parents = { T41_CLK_SSIPLL, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 20 },
	},

	[T41_CLK_UART3] = {
		"uart3", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 17 },
	},

	[T41_CLK_UART2] = {
		"uart2", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 16 },
	},

	[T41_CLK_UART1] = {
		"uart1", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 15 },
	},

	[T41_CLK_UART0] = {
		"uart0", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 14 },
	},

	[T41_CLK_SADC] = {
		"sadc", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 13 },
	},

	[T41_CLK_DMIC] = {
		"dmic", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 12 },
	},

	[T41_CLK_AIC] = {
		"aic", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 11 },
	},

	[T41_CLK_SLV] = {
		"slv", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 10 },
	},

	[T41_CLK_I2C2] = {
		"i2c2", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 9 },
	},

	[T41_CLK_I2C1] = {
		"i2c1", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 8 },
	},

	[T41_CLK_I2C0] = {
		"i2c0", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 7 },
	},

	[T41_CLK_SSI0] = {
		"ssi0", CGU_CLK_GATE,
		.parents = { T41_CLK_SSIPLL, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 6 },
	},

	[T41_CLK_OTG] = {
		"otg", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 3 },
	},

	[T41_CLK_HASH] = {
		"hash", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 2 },
	},

	[T41_CLK_EFUSE] = {
		"efuse", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 1 },
	},

	[T41_CLK_NEMC] = {
		"nemc", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 0 },
	},

	[T41_CLK_OST] = {
		"ost", CGU_CLK_GATE,
		.parents = { T41_CLK_EXCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 11 },
	},

	[T41_CLK_MONITOR] = {
		"monitor", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 9 },
	},

	[T41_CLK_I2D] = {
		"i2d", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 8 },
	},

	[T41_CLK_DRAWBOX] = {
		"drawbox", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 6 },
	},

	[T41_CLK_AES] = {
		"aes", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 5 },
	},

	[T41_CLK_GMAC] = {
		"gmac", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB2, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 4 },
	},

	[T41_CLK_IPU] = {
		"ipu", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 2 },
	},

	[T41_CLK_DTRNG] = {
		"dtrng", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 1 },
	},

	[T41_CLK_RTC] = {
		"rtc_gate", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 29 },
	},

	[T41_CLK_VO_BUS] = {
		"vo_bus", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 26 },
	},

	[T41_CLK_UART5] = {
		"uart5", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 19 },
	},

	[T41_CLK_UART4] = {
		"uart4", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR0, 18 },
	},

	[T41_CLK_IVDC] = {
		"ivdc", CGU_CLK_GATE,
		.parents = { T41_CLK_AHB0, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 17 },
	},

	[T41_CLK_RJPEG] = {
		"rjpeg", CGU_CLK_GATE,
		.parents = { T41_CLK_ISPA, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 14 },
	},

	[T41_CLK_LZMA] = {
		"lzma", CGU_CLK_GATE,
		.parents = { T41_CLK_ISPA, -1, -1, -1 },
		.gate = { CGU_REG_CLKGR1, 3 },
	},

	[T41_CLK_USBPHY] = {
		"usbphy", CGU_CLK_GATE,
		.parents = { T41_CLK_PCLK, -1, -1, -1 },
		.gate = { CGU_REG_OPCR, 23 },
	},
};

static void __init t4x_cgu_init(struct device_node *np,
				const struct ingenic_cgu_clk_info *clocks,
				unsigned int num)
{
	cgu = ingenic_cgu_new(clocks, num, np);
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

static void __init t40_cgu_init(struct device_node *np)
{
	t4x_cgu_init(np, t40_cgu_clocks, ARRAY_SIZE(t40_cgu_clocks));
}
CLK_OF_DECLARE_DRIVER(t40_cgu, "ingenic,t40-cgu", t40_cgu_init);

static void __init t41_cgu_init(struct device_node *np)
{
	t4x_cgu_init(np, t41_cgu_clocks, ARRAY_SIZE(t41_cgu_clocks));
}
CLK_OF_DECLARE_DRIVER(t41_cgu, "ingenic,t41-cgu", t41_cgu_init);
