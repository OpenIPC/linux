// SPDX-License-Identifier: GPL-2.0
/*
 * Allwinner V831/V833 clock controller, based on the A100 driver
 */

#include <linux/clk-provider.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>

#include <dt-bindings/clock/sun8i-v831-ccu.h>
#include <dt-bindings/reset/sun8i-v831-ccu.h>

#include "ccu_common.h"
#include "ccu_reset.h"

#include "ccu_div.h"
#include "ccu_gate.h"
#include "ccu_mp.h"
#include "ccu_mult.h"
#include "ccu_nkmp.h"
#include "ccu_nm.h"

/* Not for consumers */
#define CLK_PLL_AUDIO_BASE	(CLK_BUS_NNA + 1)

#define PLL_OUTPUT_ENABLE	BIT(27)
#define PLL_LOCK		BIT(28)
#define PLL_LOCK_ENABLE		BIT(29)
#define PLL_ENABLE		BIT(31)

/* P and M are left at /1, P is only for rates below 288 MHz */
static struct ccu_mult pll_cpux_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.mult		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.common		= {
		.reg		= 0x000,
		.hw.init	= CLK_HW_INIT("pll-cpux", "osc24M",
					      &ccu_mult_ops,
					      CLK_SET_RATE_UNGATE),
	},
};

static struct ccu_nkmp pll_ddr0_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.n		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.m		= _SUNXI_CCU_DIV(1, 1),
	.p		= _SUNXI_CCU_DIV(0, 1),
	.common		= {
		.reg		= 0x010,
		.hw.init	= CLK_HW_INIT("pll-ddr0", "osc24M",
					      &ccu_nkmp_ops,
					      CLK_SET_RATE_UNGATE | CLK_IS_CRITICAL),
	},
};

static struct ccu_nkmp pll_periph0_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.n		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.m		= _SUNXI_CCU_DIV(1, 1),
	.p		= _SUNXI_CCU_DIV(0, 1),
	.fixed_post_div	= 2,
	.common		= {
		.reg		= 0x020,
		.features	= CCU_FEATURE_FIXED_POSTDIV,
		.hw.init	= CLK_HW_INIT("pll-periph0", "osc24M",
					      &ccu_nkmp_ops,
					      CLK_SET_RATE_UNGATE | CLK_IS_CRITICAL),
	},
};

static struct ccu_nkmp pll_uni_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.n		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.m		= _SUNXI_CCU_DIV(1, 1),
	.p		= _SUNXI_CCU_DIV(0, 1),
	.fixed_post_div	= 2,
	.common		= {
		.reg		= 0x028,
		.features	= CCU_FEATURE_FIXED_POSTDIV,
		.hw.init	= CLK_HW_INIT("pll-uni", "osc24M",
					      &ccu_nkmp_ops,
					      CLK_SET_RATE_UNGATE),
	},
};

static struct ccu_nm pll_video0_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.n		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.m		= _SUNXI_CCU_DIV(1, 1),
	.fixed_post_div	= 4,
	.common		= {
		.reg		= 0x040,
		.features	= CCU_FEATURE_FIXED_POSTDIV,
		.hw.init	= CLK_HW_INIT("pll-video0", "osc24M",
					      &ccu_nm_ops,
					      CLK_SET_RATE_UNGATE),
	},
};

/* The input divider is kept at /1 and the output divider at /2 */
static struct ccu_sdm_setting pll_audio_sdm_table[] = {
	{ .rate = 812851200, .pattern = 0xc001bcd3, .m = 1, .n = 33 },
	{ .rate = 983040000, .pattern = 0xc001eb85, .m = 1, .n = 40 },
};

static struct ccu_nm pll_audio_base_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.n		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.m		= _SUNXI_CCU_DIV(1, 1),
	.sdm		= _SUNXI_CCU_SDM(pll_audio_sdm_table, BIT(24),
					 0x178, BIT(31)),
	.min_rate	= 288000000,
	.max_rate	= 1200000000,
	.common		= {
		.reg		= 0x078,
		.features	= CCU_FEATURE_SIGMA_DELTA_MOD,
		.hw.init	= CLK_HW_INIT("pll-audio-base", "osc24M",
					      &ccu_nm_ops,
					      CLK_SET_RATE_UNGATE),
	},
};

static struct ccu_div pll_audio_clk = {
	.div		= _SUNXI_CCU_DIV(16, 6),
	.fixed_post_div	= 2,
	.common		= {
		.reg		= 0x078,
		.features	= CCU_FEATURE_FIXED_POSTDIV,
		.hw.init	= CLK_HW_INIT_HW("pll-audio",
						 &pll_audio_base_clk.common.hw,
						 &ccu_div_ops,
						 CLK_SET_RATE_PARENT),
	},
};

static struct ccu_nkmp pll_csi_clk = {
	.enable		= PLL_OUTPUT_ENABLE,
	.lock		= PLL_LOCK,
	.n		= _SUNXI_CCU_MULT_MIN(8, 8, 12),
	.m		= _SUNXI_CCU_DIV(1, 1),
	.p		= _SUNXI_CCU_DIV(0, 1),
	.common		= {
		.reg		= 0x0e0,
		.hw.init	= CLK_HW_INIT("pll-csi", "osc24M",
					      &ccu_nkmp_ops,
					      CLK_SET_RATE_UNGATE),
	},
};

static CLK_FIXED_FACTOR_FW_NAME(osc12M_clk, "osc12M", "hosc", 2, 1, 0);
static CLK_FIXED_FACTOR_HW(pll_periph0_2x_clk, "pll-periph0-2x",
			   &pll_periph0_clk.common.hw, 1, 2, 0);
static CLK_FIXED_FACTOR_HW(pll_periph0_25m_clk, "pll-periph0-25M",
			   &pll_periph0_clk.common.hw, 24, 1, 0);
static CLK_FIXED_FACTOR_HW(pll_uni_2x_clk, "pll-uni-2x",
			   &pll_uni_clk.common.hw, 1, 2, 0);
static CLK_FIXED_FACTOR_HW(pll_video0_4x_clk, "pll-video0-4x",
			   &pll_video0_clk.common.hw, 1, 4,
			   CLK_SET_RATE_PARENT);
static CLK_FIXED_FACTOR_HW(pll_audio_2x_clk, "pll-audio-2x",
			   &pll_audio_base_clk.common.hw, 4, 1,
			   CLK_SET_RATE_PARENT);
static CLK_FIXED_FACTOR_HW(pll_audio_4x_clk, "pll-audio-4x",
			   &pll_audio_base_clk.common.hw, 2, 1,
			   CLK_SET_RATE_PARENT);
static CLK_FIXED_FACTOR_HW(mbus_clk, "mbus",
			   &pll_ddr0_clk.common.hw, 4, 1, 0);

static const char * const cpux_parents[] = {
	"osc24M",
	"osc32k",
	"iosc",
	"pll-cpux",
	"pll-periph0"
};

static SUNXI_CCU_MUX(cpux_clk, "cpux", cpux_parents,
		     0x500, 24, 3, CLK_SET_RATE_PARENT | CLK_IS_CRITICAL);

static SUNXI_CCU_M(axi_clk, "axi", "cpux", 0x500, 0, 2, 0);

static SUNXI_CCU_M(cpux_apb_clk, "cpux-apb", "cpux", 0x500, 8, 2, 0);

static const char * const psi_ahb1_ahb2_parents[] = {
	"osc24M",
	"osc32k",
	"iosc",
	"pll-periph0"
};

static SUNXI_CCU_MP_WITH_MUX(psi_ahb1_ahb2_clk, "psi-ahb1-ahb2", psi_ahb1_ahb2_parents, 0x510,
				  0, 2,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  0);

static const char * const ahb3_apb_parents[] = {
	"osc24M",
	"osc32k",
	"psi-ahb1-ahb2",
	"pll-periph0"
};

static SUNXI_CCU_MP_WITH_MUX(ahb3_clk, "ahb3", ahb3_apb_parents, 0x51c,
				  0, 2,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  0);

static SUNXI_CCU_MP_WITH_MUX(apb1_clk, "apb1", ahb3_apb_parents, 0x520,
				  0, 2,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  0);

static SUNXI_CCU_MP_WITH_MUX(apb2_clk, "apb2", ahb3_apb_parents, 0x524,
				  0, 2,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  0);

static const char * const de_parents[] = {
	"pll-uni",
	"pll-uni-2x",
	"pll-periph0-2x"
};

static SUNXI_CCU_M_WITH_MUX_GATE(de_clk, "de", de_parents, 0x600,
				 0, 5,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_de_clk, "bus-de", "psi-ahb1-ahb2",
		      0x60c, BIT(0), 0);

static SUNXI_CCU_M_WITH_MUX_GATE(g2d_clk, "g2d", de_parents, 0x630,
				 0, 5,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_g2d_clk, "bus-g2d", "psi-ahb1-ahb2",
		      0x63c, BIT(0), 0);

static const char * const ce_parents[] = {
	"osc24M",
	"pll-periph0-2x"
};

static SUNXI_CCU_MP_WITH_MUX_GATE(ce_clk, "ce", ce_parents, 0x680,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 1,	/* mux */
				  BIT(31),	/* gate */
				  0);

static SUNXI_CCU_GATE(bus_ce_clk, "bus-ce", "psi-ahb1-ahb2",
		      0x68c, BIT(0), 0);

static const char * const ve_parents[] = {
	"pll-uni",
	"pll-uni-2x",
	"pll-periph0",
	"pll-video0-4x"
};

static SUNXI_CCU_M_WITH_MUX_GATE(ve_clk, "ve", ve_parents, 0x690,
				 0, 4,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_ve_clk, "bus-ve", "psi-ahb1-ahb2",
		      0x69c, BIT(0), 0);

static SUNXI_CCU_M_WITH_MUX_GATE(eise_clk, "eise", ve_parents, 0x6d0,
				 0, 5,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_eise_clk, "bus-eise", "psi-ahb1-ahb2",
		      0x6dc, BIT(0), 0);

static const char * const nna_parents[] = {
	"pll-periph0",
	"pll-periph0-2x",
	"pll-uni",
	"pll-uni-2x"
};

static SUNXI_CCU_M_WITH_MUX_GATE(nna_clk, "nna", nna_parents, 0x6e0,
				 0, 5,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_nna_clk, "bus-nna", "psi-ahb1-ahb2",
		      0x6ec, BIT(0), 0);

static SUNXI_CCU_GATE(bus_dma_clk, "bus-dma", "psi-ahb1-ahb2",
		      0x70c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_hstimer_clk, "bus-hstimer", "psi-ahb1-ahb2",
		      0x73c, BIT(0), 0);

static SUNXI_CCU_GATE(avs_clk, "avs", "osc24M",
		      0x740, BIT(31), 0);

static SUNXI_CCU_GATE(bus_dbg_clk, "bus-dbg", "psi-ahb1-ahb2",
		      0x78c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_psi_clk, "bus-psi", "psi-ahb1-ahb2",
		      0x79c, BIT(0), CLK_IS_CRITICAL);

static SUNXI_CCU_GATE(bus_pwm_clk, "bus-pwm", "apb1",
		      0x7ac, BIT(0), 0);

static SUNXI_CCU_GATE(bus_iommu_clk, "bus-iommu", "psi-ahb1-ahb2",
		      0x7bc, BIT(0), 0);

static SUNXI_CCU_GATE(mbus_dma_clk, "mbus-dma", "mbus",
		      0x804, BIT(0), 0);

static SUNXI_CCU_GATE(mbus_ve_clk, "mbus-ve", "mbus",
		      0x804, BIT(1), 0);

static SUNXI_CCU_GATE(mbus_ce_clk, "mbus-ce", "mbus",
		      0x804, BIT(2), 0);

static SUNXI_CCU_GATE(mbus_csi_clk, "mbus-csi", "mbus",
		      0x804, BIT(8), 0);

static SUNXI_CCU_GATE(mbus_isp_clk, "mbus-isp", "mbus",
		      0x804, BIT(9), 0);

static SUNXI_CCU_GATE(mbus_g2d_clk, "mbus-g2d", "mbus",
		      0x804, BIT(10), 0);

static SUNXI_CCU_GATE(mbus_eise_clk, "mbus-eise", "mbus",
		      0x804, BIT(23), 0);

static SUNXI_CCU_GATE(bus_dram_clk, "bus-dram", "psi-ahb1-ahb2",
		      0x80c, BIT(0), CLK_IS_CRITICAL);

static const char * const mmc_parents[] = {
	"osc24M",
	"pll-periph0-2x",
	"pll-uni-2x"
};

static SUNXI_CCU_MP_WITH_MUX_GATE_POSTDIV(mmc0_clk, "mmc0", mmc_parents, 0x830,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  BIT(31),	/* gate */
				  2,	/* post-div */
				  0);

static SUNXI_CCU_MP_WITH_MUX_GATE_POSTDIV(mmc1_clk, "mmc1", mmc_parents, 0x834,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  BIT(31),	/* gate */
				  2,	/* post-div */
				  0);

static SUNXI_CCU_MP_WITH_MUX_GATE_POSTDIV(mmc2_clk, "mmc2", mmc_parents, 0x838,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  BIT(31),	/* gate */
				  2,	/* post-div */
				  0);

static SUNXI_CCU_GATE(bus_mmc0_clk, "bus-mmc0", "ahb3",
		      0x84c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_mmc1_clk, "bus-mmc1", "ahb3",
		      0x84c, BIT(1), 0);

static SUNXI_CCU_GATE(bus_mmc2_clk, "bus-mmc2", "ahb3",
		      0x84c, BIT(2), 0);

static SUNXI_CCU_GATE(bus_uart0_clk, "bus-uart0", "apb2",
		      0x90c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_uart1_clk, "bus-uart1", "apb2",
		      0x90c, BIT(1), 0);

static SUNXI_CCU_GATE(bus_uart2_clk, "bus-uart2", "apb2",
		      0x90c, BIT(2), 0);

static SUNXI_CCU_GATE(bus_uart3_clk, "bus-uart3", "apb2",
		      0x90c, BIT(3), 0);

static SUNXI_CCU_GATE(bus_i2c0_clk, "bus-i2c0", "apb2",
		      0x91c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_i2c1_clk, "bus-i2c1", "apb2",
		      0x91c, BIT(1), 0);

static SUNXI_CCU_GATE(bus_i2c2_clk, "bus-i2c2", "apb2",
		      0x91c, BIT(2), 0);

static SUNXI_CCU_GATE(bus_i2c3_clk, "bus-i2c3", "apb2",
		      0x91c, BIT(3), 0);

static const char * const spi_parents[] = {
	"osc24M",
	"pll-periph0",
	"pll-uni",
	"pll-periph0-2x",
	"pll-uni-2x"
};

static SUNXI_CCU_MP_WITH_MUX_GATE(spi0_clk, "spi0", spi_parents, 0x940,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 3,	/* mux */
				  BIT(31),	/* gate */
				  0);

static SUNXI_CCU_MP_WITH_MUX_GATE(spi1_clk, "spi1", spi_parents, 0x944,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 3,	/* mux */
				  BIT(31),	/* gate */
				  0);

static SUNXI_CCU_MP_WITH_MUX_GATE(spi2_clk, "spi2", spi_parents, 0x948,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 3,	/* mux */
				  BIT(31),	/* gate */
				  0);

static SUNXI_CCU_GATE(bus_spi0_clk, "bus-spi0", "ahb3",
		      0x96c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_spi1_clk, "bus-spi1", "ahb3",
		      0x96c, BIT(1), 0);

static SUNXI_CCU_GATE(bus_spi2_clk, "bus-spi2", "ahb3",
		      0x96c, BIT(2), 0);

static SUNXI_CCU_GATE(ephy_25m_clk, "ephy-25m", "pll-periph0-25M",
		      0x970, BIT(31) | BIT(30), CLK_IGNORE_UNUSED);

static SUNXI_CCU_GATE(bus_emac_clk, "bus-emac", "ahb3",
		      0x97c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_gpadc_clk, "bus-gpadc", "apb1",
		      0x9ec, BIT(0), 0);

static SUNXI_CCU_GATE(bus_ths_clk, "bus-ths", "apb1",
		      0x9fc, BIT(0), 0);

static const char * const audio_parents[] = {
	"pll-audio",
	"pll-audio-2x",
	"pll-audio-4x"
};

static struct ccu_div i2s0_clk = {
	.enable		= BIT(31),
	.div		= _SUNXI_CCU_DIV_FLAGS(8, 2, CLK_DIVIDER_POWER_OF_TWO),
	.mux		= _SUNXI_CCU_MUX(24, 2),
	.common		= {
		.reg		= 0xa10,
		.hw.init	= CLK_HW_INIT_PARENTS("i2s0",
						      audio_parents,
						      &ccu_div_ops,
						      CLK_SET_RATE_PARENT),
	},
};

static struct ccu_div i2s1_clk = {
	.enable		= BIT(31),
	.div		= _SUNXI_CCU_DIV_FLAGS(8, 2, CLK_DIVIDER_POWER_OF_TWO),
	.mux		= _SUNXI_CCU_MUX(24, 2),
	.common		= {
		.reg		= 0xa14,
		.hw.init	= CLK_HW_INIT_PARENTS("i2s1",
						      audio_parents,
						      &ccu_div_ops,
						      CLK_SET_RATE_PARENT),
	},
};

static SUNXI_CCU_GATE(bus_i2s0_clk, "bus-i2s0", "apb1",
		      0xa1c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_i2s1_clk, "bus-i2s1", "apb1",
		      0xa1c, BIT(1), 0);

static SUNXI_CCU_M_WITH_MUX_GATE(codec_1x_clk, "codec-1x", audio_parents, 0xa50,
				 0, 4,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 CLK_SET_RATE_PARENT);

static SUNXI_CCU_M_WITH_MUX_GATE(codec_4x_clk, "codec-4x", audio_parents, 0xa54,
				 0, 4,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 CLK_SET_RATE_PARENT);

static SUNXI_CCU_GATE(bus_codec_clk, "bus-codec", "apb1",
		      0xa5c, BIT(0), 0);

static SUNXI_CCU_GATE(usb_ohci0_clk, "usb-ohci0", "osc12M",
		      0xa70, BIT(31), 0);

static SUNXI_CCU_GATE(usb_phy0_clk, "usb-phy0", "osc24M",
		      0xa70, BIT(29), 0);

static SUNXI_CCU_GATE(bus_ohci0_clk, "bus-ohci0", "ahb3",
		      0xa8c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_ehci0_clk, "bus-ehci0", "ahb3",
		      0xa8c, BIT(4), 0);

static SUNXI_CCU_GATE(bus_otg_clk, "bus-otg", "ahb3",
		      0xa8c, BIT(8), 0);

static const char * const mipi_dphy_parents[] = {
	"pll-video0",
	"pll-video0-4x"
};

static SUNXI_CCU_MP_WITH_MUX_GATE(mipi_dphy_clk, "mipi-dphy", mipi_dphy_parents, 0xb20,
				  0, 4,	/* M */
				  8, 2,	/* P */
				  24, 2,	/* mux */
				  BIT(31),	/* gate */
				  0);

static const char * const mipi_host_parents[] = {
	"pll-periph0",
	"pll-periph0-2x",
	"osc24M"
};

static SUNXI_CCU_M_WITH_MUX_GATE(mipi_host_clk, "mipi-host", mipi_host_parents, 0xb24,
				 0, 4,	/* M */
				 24, 2,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_mipi_clk, "bus-mipi", "ahb3",
		      0xb4c, BIT(0), 0);

static SUNXI_CCU_GATE(bus_display_top_clk, "bus-display-top", "ahb3",
		      0xb5c, BIT(0), 0);

static SUNXI_CCU_MUX_WITH_GATE(tcon_lcd_clk, "tcon-lcd", mipi_dphy_parents,
			       0xb60, 24, 3, BIT(31), CLK_SET_RATE_PARENT);

static SUNXI_CCU_GATE(bus_tcon_lcd_clk, "bus-tcon-lcd", "ahb3",
		      0xb7c, BIT(0), 0);

static const char * const isp_parents[] = {
	"pll-uni",
	"pll-uni-2x",
	"pll-periph0",
	"pll-periph0-2x",
	"pll-video0-4x",
	"pll-csi"
};

static SUNXI_CCU_M_WITH_MUX_GATE(csi_top_clk, "csi-top", isp_parents, 0xc04,
				 0, 5,	/* M */
				 24, 3,	/* mux */
				 BIT(31),	/* gate */
				 0);

static const char * const csi_mclk_parents[] = {
	"osc24M",
	"pll-uni",
	"pll-uni-2x",
	"pll-periph0",
	"pll-periph0-2x",
	"pll-video0",
	"pll-csi"
};

static SUNXI_CCU_M_WITH_MUX_GATE(csi_mclk0_clk, "csi-mclk0", csi_mclk_parents, 0xc08,
				 0, 5,	/* M */
				 24, 3,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_M_WITH_MUX_GATE(csi_mclk1_clk, "csi-mclk1", csi_mclk_parents, 0xc0c,
				 0, 5,	/* M */
				 24, 3,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_M_WITH_MUX_GATE(isp_clk, "isp", isp_parents, 0xc20,
				 0, 5,	/* M */
				 24, 3,	/* mux */
				 BIT(31),	/* gate */
				 0);

static SUNXI_CCU_GATE(bus_csi_clk, "bus-csi", "ahb3",
		      0xc2c, BIT(0), 0);

static const char * const dspo_parents[] = {
	"pll-video0",
	"pll-video0-4x",
	"pll-periph0",
	"pll-periph0-2x",
	"pll-uni",
	"pll-uni-2x",
	"pll-csi"
};

static SUNXI_CCU_MP_WITH_MUX_GATE(dspo_clk, "dspo", dspo_parents, 0xc60,
				  0, 5,	/* M */
				  8, 2,	/* P */
				  24, 3,	/* mux */
				  BIT(31),	/* gate */
				  0);

static SUNXI_CCU_GATE(bus_dspo_clk, "bus-dspo", "ahb3",
		      0xc6c, BIT(0), 0);

static struct ccu_common *sun8i_v831_ccu_clks[] = {
	&pll_cpux_clk.common,
	&pll_ddr0_clk.common,
	&pll_periph0_clk.common,
	&pll_uni_clk.common,
	&pll_video0_clk.common,
	&pll_audio_base_clk.common,
	&pll_audio_clk.common,
	&pll_csi_clk.common,
	&cpux_clk.common,
	&axi_clk.common,
	&cpux_apb_clk.common,
	&psi_ahb1_ahb2_clk.common,
	&ahb3_clk.common,
	&apb1_clk.common,
	&apb2_clk.common,
	&de_clk.common,
	&bus_de_clk.common,
	&g2d_clk.common,
	&bus_g2d_clk.common,
	&ce_clk.common,
	&bus_ce_clk.common,
	&ve_clk.common,
	&bus_ve_clk.common,
	&eise_clk.common,
	&bus_eise_clk.common,
	&nna_clk.common,
	&bus_nna_clk.common,
	&bus_dma_clk.common,
	&bus_hstimer_clk.common,
	&avs_clk.common,
	&bus_dbg_clk.common,
	&bus_psi_clk.common,
	&bus_pwm_clk.common,
	&bus_iommu_clk.common,
	&mbus_dma_clk.common,
	&mbus_ve_clk.common,
	&mbus_ce_clk.common,
	&mbus_csi_clk.common,
	&mbus_isp_clk.common,
	&mbus_g2d_clk.common,
	&mbus_eise_clk.common,
	&bus_dram_clk.common,
	&mmc0_clk.common,
	&mmc1_clk.common,
	&mmc2_clk.common,
	&bus_mmc0_clk.common,
	&bus_mmc1_clk.common,
	&bus_mmc2_clk.common,
	&bus_uart0_clk.common,
	&bus_uart1_clk.common,
	&bus_uart2_clk.common,
	&bus_uart3_clk.common,
	&bus_i2c0_clk.common,
	&bus_i2c1_clk.common,
	&bus_i2c2_clk.common,
	&bus_i2c3_clk.common,
	&spi0_clk.common,
	&spi1_clk.common,
	&spi2_clk.common,
	&bus_spi0_clk.common,
	&bus_spi1_clk.common,
	&bus_spi2_clk.common,
	&ephy_25m_clk.common,
	&bus_emac_clk.common,
	&bus_gpadc_clk.common,
	&bus_ths_clk.common,
	&i2s0_clk.common,
	&i2s1_clk.common,
	&bus_i2s0_clk.common,
	&bus_i2s1_clk.common,
	&codec_1x_clk.common,
	&codec_4x_clk.common,
	&bus_codec_clk.common,
	&usb_ohci0_clk.common,
	&usb_phy0_clk.common,
	&bus_ohci0_clk.common,
	&bus_ehci0_clk.common,
	&bus_otg_clk.common,
	&mipi_dphy_clk.common,
	&mipi_host_clk.common,
	&bus_mipi_clk.common,
	&bus_display_top_clk.common,
	&tcon_lcd_clk.common,
	&bus_tcon_lcd_clk.common,
	&csi_top_clk.common,
	&csi_mclk0_clk.common,
	&csi_mclk1_clk.common,
	&isp_clk.common,
	&bus_csi_clk.common,
	&dspo_clk.common,
	&bus_dspo_clk.common,
};

static struct clk_hw_onecell_data sun8i_v831_hw_clks = {
	.hws	= {
		[CLK_PLL_CPUX]			= &pll_cpux_clk.common.hw,
		[CLK_PLL_DDR0]			= &pll_ddr0_clk.common.hw,
		[CLK_PLL_PERIPH0]		= &pll_periph0_clk.common.hw,
		[CLK_PLL_UNI]			= &pll_uni_clk.common.hw,
		[CLK_PLL_VIDEO0]		= &pll_video0_clk.common.hw,
		[CLK_PLL_AUDIO]			= &pll_audio_clk.common.hw,
		[CLK_PLL_CSI]			= &pll_csi_clk.common.hw,
		[CLK_OSC12M]			= &osc12M_clk.hw,
		[CLK_PLL_PERIPH0_2X]		= &pll_periph0_2x_clk.hw,
		[CLK_PLL_PERIPH0_25M]		= &pll_periph0_25m_clk.hw,
		[CLK_PLL_UNI_2X]		= &pll_uni_2x_clk.hw,
		[CLK_PLL_VIDEO0_4X]		= &pll_video0_4x_clk.hw,
		[CLK_PLL_AUDIO_2X]		= &pll_audio_2x_clk.hw,
		[CLK_PLL_AUDIO_4X]		= &pll_audio_4x_clk.hw,
		[CLK_MBUS]			= &mbus_clk.hw,
		[CLK_CPUX]			= &cpux_clk.common.hw,
		[CLK_AXI]			= &axi_clk.common.hw,
		[CLK_CPUX_APB]			= &cpux_apb_clk.common.hw,
		[CLK_PSI_AHB1_AHB2]		= &psi_ahb1_ahb2_clk.common.hw,
		[CLK_AHB3]			= &ahb3_clk.common.hw,
		[CLK_APB1]			= &apb1_clk.common.hw,
		[CLK_APB2]			= &apb2_clk.common.hw,
		[CLK_DE]			= &de_clk.common.hw,
		[CLK_BUS_DE]			= &bus_de_clk.common.hw,
		[CLK_G2D]			= &g2d_clk.common.hw,
		[CLK_BUS_G2D]			= &bus_g2d_clk.common.hw,
		[CLK_CE]			= &ce_clk.common.hw,
		[CLK_BUS_CE]			= &bus_ce_clk.common.hw,
		[CLK_VE]			= &ve_clk.common.hw,
		[CLK_BUS_VE]			= &bus_ve_clk.common.hw,
		[CLK_EISE]			= &eise_clk.common.hw,
		[CLK_BUS_EISE]			= &bus_eise_clk.common.hw,
		[CLK_BUS_DMA]			= &bus_dma_clk.common.hw,
		[CLK_BUS_HSTIMER]		= &bus_hstimer_clk.common.hw,
		[CLK_AVS]			= &avs_clk.common.hw,
		[CLK_BUS_DBG]			= &bus_dbg_clk.common.hw,
		[CLK_BUS_PSI]			= &bus_psi_clk.common.hw,
		[CLK_BUS_PWM]			= &bus_pwm_clk.common.hw,
		[CLK_BUS_IOMMU]			= &bus_iommu_clk.common.hw,
		[CLK_MBUS_DMA]			= &mbus_dma_clk.common.hw,
		[CLK_MBUS_VE]			= &mbus_ve_clk.common.hw,
		[CLK_MBUS_CE]			= &mbus_ce_clk.common.hw,
		[CLK_MBUS_CSI]			= &mbus_csi_clk.common.hw,
		[CLK_MBUS_ISP]			= &mbus_isp_clk.common.hw,
		[CLK_MBUS_G2D]			= &mbus_g2d_clk.common.hw,
		[CLK_MBUS_EISE]			= &mbus_eise_clk.common.hw,
		[CLK_BUS_DRAM]			= &bus_dram_clk.common.hw,
		[CLK_MMC0]			= &mmc0_clk.common.hw,
		[CLK_MMC1]			= &mmc1_clk.common.hw,
		[CLK_MMC2]			= &mmc2_clk.common.hw,
		[CLK_BUS_MMC0]			= &bus_mmc0_clk.common.hw,
		[CLK_BUS_MMC1]			= &bus_mmc1_clk.common.hw,
		[CLK_BUS_MMC2]			= &bus_mmc2_clk.common.hw,
		[CLK_BUS_UART0]			= &bus_uart0_clk.common.hw,
		[CLK_BUS_UART1]			= &bus_uart1_clk.common.hw,
		[CLK_BUS_UART2]			= &bus_uart2_clk.common.hw,
		[CLK_BUS_UART3]			= &bus_uart3_clk.common.hw,
		[CLK_BUS_I2C0]			= &bus_i2c0_clk.common.hw,
		[CLK_BUS_I2C1]			= &bus_i2c1_clk.common.hw,
		[CLK_BUS_I2C2]			= &bus_i2c2_clk.common.hw,
		[CLK_BUS_I2C3]			= &bus_i2c3_clk.common.hw,
		[CLK_SPI0]			= &spi0_clk.common.hw,
		[CLK_SPI1]			= &spi1_clk.common.hw,
		[CLK_SPI2]			= &spi2_clk.common.hw,
		[CLK_BUS_SPI0]			= &bus_spi0_clk.common.hw,
		[CLK_BUS_SPI1]			= &bus_spi1_clk.common.hw,
		[CLK_BUS_SPI2]			= &bus_spi2_clk.common.hw,
		[CLK_EPHY_25M]			= &ephy_25m_clk.common.hw,
		[CLK_BUS_EMAC]			= &bus_emac_clk.common.hw,
		[CLK_BUS_GPADC]			= &bus_gpadc_clk.common.hw,
		[CLK_BUS_THS]			= &bus_ths_clk.common.hw,
		[CLK_I2S0]			= &i2s0_clk.common.hw,
		[CLK_I2S1]			= &i2s1_clk.common.hw,
		[CLK_BUS_I2S0]			= &bus_i2s0_clk.common.hw,
		[CLK_BUS_I2S1]			= &bus_i2s1_clk.common.hw,
		[CLK_CODEC_1X]			= &codec_1x_clk.common.hw,
		[CLK_CODEC_4X]			= &codec_4x_clk.common.hw,
		[CLK_BUS_CODEC]			= &bus_codec_clk.common.hw,
		[CLK_USB_OHCI0]			= &usb_ohci0_clk.common.hw,
		[CLK_USB_PHY0]			= &usb_phy0_clk.common.hw,
		[CLK_BUS_OHCI0]			= &bus_ohci0_clk.common.hw,
		[CLK_BUS_EHCI0]			= &bus_ehci0_clk.common.hw,
		[CLK_BUS_OTG]			= &bus_otg_clk.common.hw,
		[CLK_MIPI_DPHY]			= &mipi_dphy_clk.common.hw,
		[CLK_MIPI_HOST]			= &mipi_host_clk.common.hw,
		[CLK_BUS_MIPI]			= &bus_mipi_clk.common.hw,
		[CLK_BUS_DISPLAY_TOP]		= &bus_display_top_clk.common.hw,
		[CLK_TCON_LCD]			= &tcon_lcd_clk.common.hw,
		[CLK_BUS_TCON_LCD]		= &bus_tcon_lcd_clk.common.hw,
		[CLK_CSI_TOP]			= &csi_top_clk.common.hw,
		[CLK_CSI_MCLK0]			= &csi_mclk0_clk.common.hw,
		[CLK_CSI_MCLK1]			= &csi_mclk1_clk.common.hw,
		[CLK_ISP]			= &isp_clk.common.hw,
		[CLK_BUS_CSI]			= &bus_csi_clk.common.hw,
		[CLK_DSPO]			= &dspo_clk.common.hw,
		[CLK_BUS_DSPO]			= &bus_dspo_clk.common.hw,
		[CLK_NNA]			= &nna_clk.common.hw,
		[CLK_BUS_NNA]			= &bus_nna_clk.common.hw,
		[CLK_PLL_AUDIO_BASE]		= &pll_audio_base_clk.common.hw,
	},
	.num = CLK_PLL_AUDIO_BASE + 1,
};

static const struct ccu_reset_map sun8i_v831_ccu_resets[] = {
	[RST_MBUS]			= { 0x540, BIT(30) },
	[RST_USB_PHY0]			= { 0xa70, BIT(30) },
	[RST_BUS_DE]			= { 0x60c, BIT(16) },
	[RST_BUS_G2D]			= { 0x63c, BIT(16) },
	[RST_BUS_CE]			= { 0x68c, BIT(16) },
	[RST_BUS_VE]			= { 0x69c, BIT(16) },
	[RST_BUS_EISE]			= { 0x6dc, BIT(16) },
	[RST_BUS_DMA]			= { 0x70c, BIT(16) },
	[RST_BUS_HSTIMER]		= { 0x73c, BIT(16) },
	[RST_BUS_DBG]			= { 0x78c, BIT(16) },
	[RST_BUS_PSI]			= { 0x79c, BIT(16) },
	[RST_BUS_PWM]			= { 0x7ac, BIT(16) },
	[RST_BUS_DRAM]			= { 0x80c, BIT(16) },
	[RST_BUS_MMC0]			= { 0x84c, BIT(16) },
	[RST_BUS_MMC1]			= { 0x84c, BIT(17) },
	[RST_BUS_MMC2]			= { 0x84c, BIT(18) },
	[RST_BUS_UART0]			= { 0x90c, BIT(16) },
	[RST_BUS_UART1]			= { 0x90c, BIT(17) },
	[RST_BUS_UART2]			= { 0x90c, BIT(18) },
	[RST_BUS_UART3]			= { 0x90c, BIT(19) },
	[RST_BUS_I2C0]			= { 0x91c, BIT(16) },
	[RST_BUS_I2C1]			= { 0x91c, BIT(17) },
	[RST_BUS_I2C2]			= { 0x91c, BIT(18) },
	[RST_BUS_I2C3]			= { 0x91c, BIT(19) },
	[RST_BUS_SPI0]			= { 0x96c, BIT(16) },
	[RST_BUS_SPI1]			= { 0x96c, BIT(17) },
	[RST_BUS_SPI2]			= { 0x96c, BIT(18) },
	[RST_BUS_EMAC]			= { 0x97c, BIT(16) },
	[RST_BUS_GPADC]			= { 0x9ec, BIT(16) },
	[RST_BUS_THS]			= { 0x9fc, BIT(16) },
	[RST_BUS_I2S0]			= { 0xa1c, BIT(16) },
	[RST_BUS_I2S1]			= { 0xa1c, BIT(17) },
	[RST_BUS_CODEC]			= { 0xa5c, BIT(16) },
	[RST_BUS_OHCI0]			= { 0xa8c, BIT(16) },
	[RST_BUS_EHCI0]			= { 0xa8c, BIT(20) },
	[RST_BUS_OTG]			= { 0xa8c, BIT(24) },
	[RST_BUS_MIPI]			= { 0xb4c, BIT(16) },
	[RST_BUS_DISPLAY_TOP]		= { 0xb5c, BIT(16) },
	[RST_BUS_TCON_LCD]		= { 0xb7c, BIT(16) },
	[RST_BUS_CSI]			= { 0xc2c, BIT(16) },
	[RST_BUS_DSPO]			= { 0xc6c, BIT(16) },
	[RST_NNA]			= { 0x6e0, BIT(30) },
	[RST_BUS_NNA]			= { 0x6ec, BIT(16) },
};

static const struct sunxi_ccu_desc sun8i_v831_ccu_desc = {
	.ccu_clks	= sun8i_v831_ccu_clks,
	.num_ccu_clks	= ARRAY_SIZE(sun8i_v831_ccu_clks),

	.hw_clks	= &sun8i_v831_hw_clks,

	.resets		= sun8i_v831_ccu_resets,
	.num_resets	= ARRAY_SIZE(sun8i_v831_ccu_resets),
};

static const u32 sun8i_v831_pll_regs[] = {
	0x000, 0x010, 0x020, 0x028, 0x040, 0x078, 0x0e0,
};

static struct ccu_pll_nb sun8i_v831_pll_cpu_nb = {
	.common	= &pll_cpux_clk.common,
	.enable	= PLL_OUTPUT_ENABLE,
	.lock	= PLL_LOCK,
};

static struct ccu_mux_nb sun8i_v831_cpu_nb = {
	.common		= &cpux_clk.common,
	.cm		= &cpux_clk.mux,
	.delay_us	= 1,
	.bypass_index	= 4, /* pll-periph0 */
};

static int sun8i_v831_ccu_probe(struct platform_device *pdev)
{
	void __iomem *reg;
	u32 val;
	int i, ret;

	reg = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(reg))
		return PTR_ERR(reg);

	/* The PLLs stay powered, disabling one only gates its output */
	for (i = 0; i < ARRAY_SIZE(sun8i_v831_pll_regs); i++) {
		val = readl(reg + sun8i_v831_pll_regs[i]);
		val |= PLL_LOCK_ENABLE | PLL_ENABLE;
		writel(val, reg + sun8i_v831_pll_regs[i]);
	}

	/* Video PLL: output divider /1 */
	val = readl(reg + 0x040);
	writel(val & ~BIT(0), reg + 0x040);

	/* Audio PLL: input divider /1, output divider /2 */
	val = readl(reg + 0x078);
	writel((val & ~BIT(1)) | BIT(0), reg + 0x078);

	/* OHCI 12 MHz from the 48 MHz clock */
	val = readl(reg + 0xa70);
	writel(val & ~GENMASK(25, 24), reg + 0xa70);

	ret = devm_sunxi_ccu_probe(&pdev->dev, reg, &sun8i_v831_ccu_desc);
	if (ret)
		return ret;

	ccu_pll_notifier_register(&sun8i_v831_pll_cpu_nb);
	ccu_mux_notifier_register(pll_cpux_clk.common.hw.clk,
				  &sun8i_v831_cpu_nb);

	return 0;
}

static const struct of_device_id sun8i_v831_ccu_ids[] = {
	{ .compatible = "allwinner,sun8i-v831-ccu" },
	{ }
};
MODULE_DEVICE_TABLE(of, sun8i_v831_ccu_ids);

static struct platform_driver sun8i_v831_ccu_driver = {
	.probe	= sun8i_v831_ccu_probe,
	.driver	= {
		.name	= "sun8i-v831-ccu",
		.suppress_bind_attrs = true,
		.of_match_table	= sun8i_v831_ccu_ids,
	},
};
module_platform_driver(sun8i_v831_ccu_driver);

MODULE_IMPORT_NS("SUNXI_CCU");
MODULE_DESCRIPTION("Support for the Allwinner V831/V833 CCU");
MODULE_LICENSE("GPL");
