/* SPDX-License-Identifier: GPL-2.0-only OR BSD-2-Clause */
/*
 * Clocks of the Molchip FY01 (MC6630, MC6830). Every clock controller node
 * numbers its own from 0.
 */

#ifndef _DT_BINDINGS_CLOCK_MOLCHIP_FY01_CLK_H
#define _DT_BINDINGS_CLOCK_MOLCHIP_FY01_CLK_H

/* molchip,fy01-top-clk */
#define FY01_TOP_CPLL			0
#define FY01_TOP_DPLL			1
#define FY01_TOP_UPLL			2
#define FY01_TOP_EPLL1			3
#define FY01_TOP_EPLL2			4
#define FY01_TOP_EPLL3			5
#define FY01_TOP_VPLL			6
#define FY01_TOP_DPLL_466		7
#define FY01_TOP_EPLL_200		8
#define FY01_TOP_EPLL_100		9
#define FY01_TOP_EPLL_50		10
#define FY01_TOP_EPLL_25		11
#define FY01_TOP_EPLL_167		12
#define FY01_TOP_UPLL_320		13
#define FY01_TOP_UPLL_128		14
#define FY01_TOP_UPLL_91		15
#define FY01_TOP_UPLL_64		16
#define FY01_TOP_VPLL_27		17
#define FY01_TOP_GLB_APB		18
#define FY01_TOP_VIO_SYS		19
#define FY01_TOP_VPU_SYS		20
#define FY01_TOP_VEU_SYS		21
#define FY01_TOP_AP_SYS			22
#define FY01_TOP_BGM			23
#define FY01_TOP_VI_ADC_REF0		24
#define FY01_TOP_VI_ADC_REF1		25
#define FY01_TOP_PTS			26
#define FY01_TOP_EPHY			27

/* molchip,fy01-ap-clk */
#define FY01_AP_AP_APB			0
#define FY01_AP_SPIC_SSI		1
#define FY01_AP_SPI			2
#define FY01_AP_EFUSE			3
#define FY01_AP_PWM			4
#define FY01_AP_SYST			5
#define FY01_AP_UART0			6
#define FY01_AP_UART1			7
#define FY01_AP_UART2			8
#define FY01_AP_IR			9
#define FY01_AP_I2C0			10
#define FY01_AP_I2C1			11
#define FY01_AP_I2S0			12
#define FY01_AP_I2S1			13
#define FY01_AP_I2S2			14
#define FY01_AP_I2S3			15

/* molchip,fy01-ap-ahb */
#define FY01_AHB_AP_APB_ARCH		0
#define FY01_AHB_DMA			1
#define FY01_AHB_DMA_FORCE		2
#define FY01_AHB_DMA_AUTO		3
#define FY01_AHB_GMAC			4
#define FY01_AHB_SPIC_SSI		5
#define FY01_AHB_USB0			6
#define FY01_AHB_USB1			7
#define FY01_AHB_AES			8
#define FY01_AHB_BGM			9
#define FY01_AHB_HSLOCK			10
#define FY01_AHB_AHB_SPIC		11

/* molchip,fy01-ap-apb */
#define FY01_PERI_SYST			0
#define FY01_PERI_RTC_TMR0		1
#define FY01_PERI_XTL_TMR0		2
#define FY01_PERI_RTC_TMR1		3
#define FY01_PERI_XTL_TMR1		4
#define FY01_PERI_RTC_TMR2		5
#define FY01_PERI_XTL_TMR2		6
#define FY01_PERI_WDG			7
#define FY01_PERI_IR			8
#define FY01_PERI_UART0			9
#define FY01_PERI_UART1			10
#define FY01_PERI_I2C0			11
#define FY01_PERI_I2C1			12
#define FY01_PERI_I2S0			13
#define FY01_PERI_I2S1			14
#define FY01_PERI_EFUSE			15
#define FY01_PERI_GMAC_CSR		16
#define FY01_PERI_I2S3			17
#define FY01_PERI_PWM			18
#define FY01_PERI_SPI			19
#define FY01_PERI_I2S2			20
#define FY01_PERI_UART2			21
#define FY01_PERI_APB_SYST		22
#define FY01_PERI_APB_TMR0		23
#define FY01_PERI_APB_TMR1		24
#define FY01_PERI_APB_TMR2		25
#define FY01_PERI_APB_WDG		26
#define FY01_PERI_APB_IR		27
#define FY01_PERI_APB_UART0		28
#define FY01_PERI_APB_UART1		29
#define FY01_PERI_APB_I2C0		30
#define FY01_PERI_APB_I2C1		31
#define FY01_PERI_APB_I2S0		32
#define FY01_PERI_APB_I2S1		33
#define FY01_PERI_APB_I2S2		34
#define FY01_PERI_APB_EFUSE		35
#define FY01_PERI_APB_RTC		36
#define FY01_PERI_APB_DBG_MON0		37
#define FY01_PERI_APB_DBG_MON1		38
#define FY01_PERI_APB_DBG_MON2		39
#define FY01_PERI_APB_GPIO		40
#define FY01_PERI_APB_SPIC		41
#define FY01_PERI_APB_SPI		42
#define FY01_PERI_APB_PWM		43
#define FY01_PERI_APB_I2S3		44
#define FY01_PERI_APB_UART2		45

/* molchip,fy01-vdu-ahb */
#define FY01_VDU_VDU_SYS		0
#define FY01_VDU_SATA_RXOOB_SEL		1
#define FY01_VDU_SATA_PMALIVE_SEL	2
#define FY01_VDU_AXI_SATA		3
#define FY01_VDU_SATA_RXOOB		4
#define FY01_VDU_SATA_PMALIVE		5
#define FY01_VDU_VDU			6
#define FY01_VDU_JPEG			7
#define FY01_VDU_ARCH			8

/* molchip,fy01-vpu-apb */
#define FY01_VPU_VPPU_SEL		0
#define FY01_VPU_VPU			1
#define FY01_VPU_AHB_VPU		2
#define FY01_VPU_AXI_VDMA		3
#define FY01_VPU_APB_VDMA		4
#define FY01_VPU_VPPU			5

/* molchip,fy01-vio-apb */
#define FY01_VIO_VOU_SEL		0
#define FY01_VIO_HDMITX_SF_SEL		1
#define FY01_VIO_CVBS_PIXEL		2
#define FY01_VIO_HDMITX_SF		3
#define FY01_VIO_DLL_REF		4
#define FY01_VIO_HDMITX_TCLK		5
#define FY01_VIO_HDMITX			6
#define FY01_VIO_AHB_VIU		7
#define FY01_VIO_AHB_CVBS		8
#define FY01_VIO_VIU			9
#define FY01_VIO_MTX_FORCE		10
#define FY01_VIO_HDMITX_I2S		11
#define FY01_VIO_VOU			12
#define FY01_VIO_ICEC			13
#define FY01_VIO_VIU_LITE		14

/* molchip,fy01-veu-apb */
#define FY01_VEU_AHB_VEU		0

/* molchip,fy01-glb-apb */
#define FY01_GLB_VI_ADC_REF0		0
#define FY01_GLB_VI_ADC_REF1		1
#define FY01_GLB_APB_VDU		2
#define FY01_GLB_APB_VPU		3
#define FY01_GLB_APB_VIO		4
#define FY01_GLB_APB_VEU		5
#define FY01_GLB_APB_AP			6
#define FY01_GLB_APB_DMC		7
#define FY01_GLB_APB_DSP		8
#define FY01_GLB_APB_JTAG		9
#define FY01_GLB_APB_ANA		10
#define FY01_GLB_APB_PIN		11

#endif
