#include <linux/init.h>
#include <linux/clk.h>
#include <mach/pmu.h>
#include <mach/clock.h>
#include "chip.h"

static struct fh_clk osc_clk = {
	.name               = "osc_clk",
	.frequency          = OSC_FREQUENCY,
	.flag               = CLOCK_FIXED,
};

static struct fh_clk pll_ddr_pclk = {
	.name               = "pll_ddr_pclk",
	.flag               = CLOCK_NOGATE|CLOCK_PLL_P,
	.parent             = {&osc_clk},
	.div_reg_offset     = REG_PMU_PLL0,
	.en_reg_offset      = REG_PMU_PLL0_CTRL,
	.en_reg_mask        = 0xf00,
};

static struct fh_clk pll_ddr_rclk = {
	.name               = "pll_ddr_rclk",
	.flag               = CLOCK_NOGATE|CLOCK_PLL_R,
	.parent             = {&osc_clk},
	.div_reg_offset     = REG_PMU_PLL0,
	.en_reg_offset      = REG_PMU_PLL0_CTRL,
	.en_reg_mask        = 0xf000,
};

static struct fh_clk pll_cpu_pclk = {
	.name               = "pll_cpu_pclk",
	.flag               = CLOCK_NOGATE|CLOCK_PLL_P,
	.parent             = {&osc_clk},
	.div_reg_offset     = REG_PMU_PLL1,
	.en_reg_offset      = REG_PMU_PLL1_CTRL,
	.en_reg_mask        = 0xf00,
};

static struct fh_clk pll_cpu_rclk = {
	.name               = "pll_cpu_rclk",
	.flag               = CLOCK_NOGATE|CLOCK_PLL_R,
	.parent             = {&osc_clk},
	.div_reg_offset     = REG_PMU_PLL1,
	.en_reg_offset      = REG_PMU_PLL1_CTRL,
	.en_reg_mask        = 0xf000,
};

static struct fh_clk ac_clk = {
	.name               = "ac_clk",
	.parent             = {&osc_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV6,
	.div_reg_mask       = 0x3f,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x800,
};

static struct fh_clk adapt_hclk_gate = {
	.name               = "adapt_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x2,
};

static struct fh_clk aes_hclk_gate = {
	.name               = "aes_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x80,
};

static struct fh_clk ahb_clk = {
	.name               = "ahb_clk",
	.flag               = CLOCK_NOGATE|CLOCK_MULTI_PARENT,
	.parent             = {&osc_clk, &pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV0,
	.div_reg_mask       = 0xf0000,
	.sel_reg_offset     = REG_PMU_SYS_CTRL,
	.sel_reg_mask       = 0x1,
};

static struct fh_clk arc_clk = {
	.name               = "arc_clk",
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV6,
	.div_reg_mask       = 0xf000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x400000,
};

static struct fh_clk bgm_clk = {
	.name               = "bgm_clk",
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV7,
	.div_reg_mask       = 0xf,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x40000,
};

static struct fh_clk bgm_hclk_gate = {
	.name               = "bgm_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x80000000,
};

static struct fh_clk cis_clk_out = {
	.name               = "cis_clk_out",
	.flag               = CLOCK_MULTI_PARENT,
	.parent             = {&osc_clk, &pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV1,
	.div_reg_mask       = 0xff0000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x800000,
	.sel_reg_offset     = REG_PMU_SYS_CTRL,
	.sel_reg_mask       = 0x10,
};

static struct fh_clk cpu_div15_clk = {
	.name               = "cpu_div15_clk",
	.flag               = CLOCK_NOGATE|CLOCK_NORESET,
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV5,
	.div_reg_mask       = 0xff000000,
};

static struct fh_clk cpu_fclk_p = {
	.name               = "cpu_fclk_p",
	.flag               = CLOCK_NOGATE|CLOCK_MULTI_PARENT,
	.parent             = {&pll_cpu_pclk, &pll_ddr_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV6,
	.div_reg_mask       = 0xf00,
	.sel_reg_offset     = REG_PMU_SYS_CTRL,
	.sel_reg_mask       = 0x8,
};

static struct fh_clk arm_clk = {
	.name               = "arm_clk",
	.flag               = CLOCK_NOGATE|CLOCK_NODIV|CLOCK_MULTI_PARENT,
	.parent             = {&osc_clk, &cpu_fclk_p},
	.prediv             = 1,
	.sel_reg_offset     = REG_PMU_SYS_CTRL,
	.sel_reg_mask       = 0x1,
};

static struct fh_clk ddr_clk = {
	.name               = "ddr_clk",
	.flag               = CLOCK_NODIV,
	.parent             = {&pll_ddr_rclk},
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x4000000,
};

static struct fh_clk efuse_clk = {
	.name               = "efuse_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV1,
	.div_reg_mask       = 0x3f000000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x200000,
};

static struct fh_clk emac_hclk_gate = {
	.name               = "emac_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x2000000,
};

static struct fh_clk ephy_clk_gate = {
	.name               = "ephy_clk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x1,
};

static struct fh_clk ephy_pclk_gate = {
	.name               = "ephy_pclk_gate",
	.flag               = CLOCK_NODIV,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x80,
};

static struct fh_clk eth_clk = {
	.name               = "eth_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV6,
	.div_reg_mask       = 0xf000000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x2000000,
};

static struct fh_clk gpio0_db_clk = {
	.name               = "gpio0_db_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 100,
	.div_reg_offset     = REG_PMU_CLK_DIV8,
	.div_reg_mask       = 0x3fff,
	.en_reg_offset      = REG_PMU_CLK_DIV8,
	.en_reg_mask        = 0x8000,
};

static struct fh_clk gpio0_pclk_gate = {
	.name               = "gpio0_pclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV8,
	.en_reg_mask        = 0x4000,
};

static struct fh_clk gpio1_db_clk = {
	.name               = "gpio1_db_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 100,
	.div_reg_offset     = REG_PMU_CLK_DIV8,
	.div_reg_mask       = 0x3fff0000,
	.en_reg_offset      = REG_PMU_CLK_DIV8,
	.en_reg_mask        = 0x80000000,
};

static struct fh_clk gpio1_pclk_gate = {
	.name               = "gpio1_pclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV8,
	.en_reg_mask        = 0x40000000,
};

static struct fh_clk i2c0_clk = {
	.name               = "i2c0_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV4,
	.div_reg_mask       = 0x3f0000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x1000,
};

static struct fh_clk i2c1_clk = {
	.name               = "i2c1_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV4,
	.div_reg_mask       = 0x3f000000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x8000000,
};

static struct fh_clk i2c2_clk = {
	.name               = "i2c2_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV2,
	.div_reg_mask       = 0x3f000,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x20,
};

static struct fh_clk intc_hclk_gate = {
	.name               = "intc_hclk_gate",
	.flag               = CLOCK_NODIV,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x80000000,
};

static struct fh_clk isp_aclk = {
	.name               = "isp_aclk",
	.flag               = CLOCK_NOGATE|CLOCK_NORESET,
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV0,
	.div_reg_mask       = 0x3f00,
};

static struct fh_clk jpeg_clk = {
	.name               = "jpeg_clk",
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV7,
	.div_reg_mask       = 0x3f0000,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x40000000,
};

static struct fh_clk jpeg_adapt_clk = {
	.name               = "jpeg_adapt_clk",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.parent             = {&jpeg_clk},
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x20000000,
};

static struct fh_clk jpg_hclk_gate = {
	.name               = "jpg_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x80000000,
};

static struct fh_clk mipi_cfg_clk = {
	.name               = "mipi_cfg_clk",
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV1,
	.div_reg_mask       = 0x3f00,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x10,
};

static struct fh_clk mipi_dphy_clk = {
	.name               = "mipi_dphy_clk",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.parent             = {&osc_clk},
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x40,
};

static struct fh_clk mipi_wrap_gate = {
	.name               = "mipi_wrap_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x20000000,
};

static struct fh_clk mipic_pclk_gate = {
	.name               = "mipic_pclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x10,
};

static struct fh_clk nn_clk = {
	.name               = "nn_clk",
	.flag               = CLOCK_MULTI_PARENT,
	.parent             = {&pll_cpu_rclk, &pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV7,
	.div_reg_mask       = 0x3f00,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x10000000,
	.sel_reg_offset     = REG_PMU_SYS_CTRL,
	.sel_reg_mask       = 0x40,
};

static struct fh_clk nn_hclk_gate = {
	.name               = "nn_hclk_gate",
	.flag               = CLOCK_NODIV,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x20000000,
};

static struct fh_clk pix_clk = {
	.name               = "pix_clk",
	.flag               = CLOCK_NORESET,
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV2,
	.div_reg_mask       = 0xf000000,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x800000,
};

static struct fh_clk pts_clk = {
	.name               = "pts_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV2,
	.div_reg_mask       = 0x1ff,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x80000,
	.def_rate           = 1000000,
};

static struct fh_clk pwm_clk = {
	.name               = "pwm_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV5,
	.div_reg_mask       = 0xff,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x10000,
	.def_rate           = 50000000,
};

static struct fh_clk rtc_hclk_gate = {
	.name               = "rtc_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x10000000,
};

static struct fh_clk sadc_clk = {
	.name               = "sadc_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV6,
	.div_reg_mask       = 0x7f0000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x4000000,
};

static struct fh_clk sdc0_clk = {
	.name               = "sdc0_clk",
	.parent             = {&pll_cpu_rclk},
	.prediv             = 4,
	.div_reg_offset     = REG_PMU_CLK_DIV3,
	.div_reg_mask       = 0xf00,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x200,
};

static struct fh_clk sdc0_clk8x_gate = {
	.name               = "sdc0_clk8x_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x4,
};

static struct fh_clk sdc0_clk_drv = {
	.name               = "sdc0_clk_drv",
	.flag               = CLOCK_NOGATE|CLOCK_PHASE,
	.parent             = {&sdc0_clk},
	.prediv             = 1,
	.sel_reg_offset     = REG_PMU_CLK_GATE1,
	.sel_reg_mask       = 0x700000,
};

static struct fh_clk sdc0_clk_sample = {
	.name               = "sdc0_clk_sample",
	.flag               = CLOCK_NOGATE|CLOCK_PHASE,
	.parent             = {&sdc0_clk},
	.prediv             = 1,
	.sel_reg_offset     = REG_PMU_CLK_GATE1,
	.sel_reg_mask       = 0x70000,
};

static struct fh_clk sdc1_clk = {
	.name               = "sdc1_clk",
	.parent             = {&pll_cpu_rclk},
	.prediv             = 4,
	.div_reg_offset     = REG_PMU_CLK_DIV3,
	.div_reg_mask       = 0xf000000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x400,
};

static struct fh_clk sdc1_clk8x_gate = {
	.name               = "sdc1_clk8x_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x8,
};

static struct fh_clk sdc1_clk_drv = {
	.name               = "sdc1_clk_drv",
	.flag               = CLOCK_NOGATE|CLOCK_PHASE,
	.parent             = {&sdc0_clk},
	.prediv             = 1,
	.sel_reg_offset     = REG_PMU_CLK_GATE1,
	.sel_reg_mask       = 0x7000,
};

static struct fh_clk sdc1_clk_sample = {
	.name               = "sdc1_clk_sample",
	.flag               = CLOCK_NOGATE|CLOCK_PHASE,
	.parent             = {&sdc0_clk},
	.prediv             = 1,
	.sel_reg_offset     = REG_PMU_CLK_GATE1,
	.sel_reg_mask       = 0x700,
};

static struct fh_clk spi0_clk = {
	.name               = "spi0_clk",
	.parent             = {&pll_cpu_rclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV3,
	.div_reg_mask       = 0xff,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x80,
};

static struct fh_clk spi1_clk = {
	.name               = "spi1_clk",
	.parent             = {&pll_cpu_rclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV3,
	.div_reg_mask       = 0xf0000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x100,
};

static struct fh_clk spi2_clk = {
	.name               = "spi2_clk",
	.parent             = {&pll_cpu_rclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV3,
	.div_reg_mask       = 0xf000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x2,
};

static struct fh_clk stm0_clk = {
	.name               = "stm0_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV0,
	.div_reg_mask       = 0x3f,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x4,
};

static struct fh_clk stm1_clk = {
	.name               = "stm1_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV1,
	.div_reg_mask       = 0x3f,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x8,
};

static struct fh_clk tmr0_clk = {
	.name               = "tmr0_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV5,
	.div_reg_mask       = 0xff0000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x20000,
};

static struct fh_clk uart0_clk = {
	.name               = "uart0_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV4,
	.div_reg_mask       = 0x3f,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x2000,
	.def_rate           = 16666666,
};

static struct fh_clk uart1_clk = {
	.name               = "uart1_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV4,
	.div_reg_mask       = 0x3f00,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x4000,
	.def_rate           = 16666666,
};

static struct fh_clk uart2_clk = {
	.name               = "uart2_clk",
	.parent             = {&cpu_div15_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV2,
	.div_reg_mask       = 0xfc0000,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x40,
	.def_rate           = 16666666,
};

static struct fh_clk usb_clk = {
	.name               = "usb_clk",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x1000000,
};

static struct fh_clk veu_adapt_hclk = {
	.name               = "veu_adapt_hclk",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x8000000,
};

static struct fh_clk veu_clk = {
	.name               = "veu_clk",
	.parent             = {&pll_cpu_pclk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV0,
	.div_reg_mask       = 0x3f000000,
	.en_reg_offset      = REG_PMU_CLK_GATE,
	.en_reg_mask        = 0x10,
};

static struct fh_clk veu_adapt_clk = {
	.name               = "veu_adapt_clk",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.parent             = {&veu_clk},
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x4000000,
};

static struct fh_clk veu_hclk_gate = {
	.name               = "veu_hclk_gate",
	.flag               = CLOCK_NODIV|CLOCK_NORESET,
	.prediv             = 1,
	.en_reg_offset      = REG_PMU_CLK_DIV7,
	.en_reg_mask        = 0x2000000,
};

static struct fh_clk wdt_clk = {
	.name               = "wdt_clk",
	.parent             = {&ahb_clk},
	.prediv             = 1,
	.div_reg_offset     = REG_PMU_CLK_DIV5,
	.div_reg_mask       = 0xff00,
	.en_reg_offset      = REG_PMU_CLK_GATE1,
	.en_reg_mask        = 0x8000000,
	.def_rate           = 1000000,
};

struct fh_clk *fh_clks[] = {
	&osc_clk,
	&pll_ddr_pclk,
	&pll_ddr_rclk,
	&pll_cpu_pclk,
	&pll_cpu_rclk,
	&ac_clk,
	&adapt_hclk_gate,
	&aes_hclk_gate,
	&ahb_clk,
	&arc_clk,
	&bgm_clk,
	&bgm_hclk_gate,
	&cis_clk_out,
	&cpu_div15_clk,
	&cpu_fclk_p,
	&arm_clk,
	&ddr_clk,
	&efuse_clk,
	&emac_hclk_gate,
	&ephy_clk_gate,
	&ephy_pclk_gate,
	&eth_clk,
	&gpio0_db_clk,
	&gpio0_pclk_gate,
	&gpio1_db_clk,
	&gpio1_pclk_gate,
	&i2c0_clk,
	&i2c1_clk,
	&i2c2_clk,
	&intc_hclk_gate,
	&isp_aclk,
	&jpeg_clk,
	&jpeg_adapt_clk,
	&jpg_hclk_gate,
	&mipi_cfg_clk,
	&mipi_dphy_clk,
	&mipi_wrap_gate,
	&mipic_pclk_gate,
	&nn_clk,
	&nn_hclk_gate,
	&pix_clk,
	&pts_clk,
	&pwm_clk,
	&rtc_hclk_gate,
	&sadc_clk,
	&sdc0_clk,
	&sdc0_clk8x_gate,
	&sdc0_clk_drv,
	&sdc0_clk_sample,
	&sdc1_clk,
	&sdc1_clk8x_gate,
	&sdc1_clk_drv,
	&sdc1_clk_sample,
	&spi0_clk,
	&spi1_clk,
	&spi2_clk,
	&stm0_clk,
	&stm1_clk,
	&tmr0_clk,
	&uart0_clk,
	&uart1_clk,
	&uart2_clk,
	&usb_clk,
	&veu_adapt_hclk,
	&veu_clk,
	&veu_adapt_clk,
	&veu_hclk_gate,
	&wdt_clk,
	NULL,
};
EXPORT_SYMBOL(fh_clks);
