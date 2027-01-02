/* SPDX-License-Identifier: (GPL-2.0-only OR BSD-2-Clause) */
/*
 * Clocks of the Ingenic T40 and T41. EPLL, CIM1, CIM2, BSCALER, EL150, I2C3
 * and DSI are in the T40 only; SFC1, SSISLV, ISPS, ISPA, LDC, EL200, PWM, RTC,
 * VO_BUS, UART4, UART5, IVDC, RJPEG and LZMA in the T41 only.
 */
#ifndef __DT_BINDINGS_CLOCK_INGENIC_T41_CGU_H__
#define __DT_BINDINGS_CLOCK_INGENIC_T41_CGU_H__

#define T41_CLK_EXCLK           0
#define T41_CLK_RTCLK           1
#define T41_CLK_APLL            2
#define T41_CLK_MPLL            3
#define T41_CLK_VPLL            4
#define T41_CLK_EPLL            5
#define T41_CLK_SCLKA           6
#define T41_CLK_CPUMUX          7
#define T41_CLK_CPU             8
#define T41_CLK_L2CACHE         9
#define T41_CLK_AHB0            10
#define T41_CLK_AHB2PMUX        11
#define T41_CLK_AHB2            12
#define T41_CLK_PCLK            13
#define T41_CLK_DDR             14
#define T41_CLK_RSA             15
#define T41_CLK_MACPHY          16
#define T41_CLK_LCD             17
#define T41_CLK_SFC0            18
#define T41_CLK_SFC1            19
#define T41_CLK_MSC0            20
#define T41_CLK_MSC1            21
#define T41_CLK_SSIPLL          22
#define T41_CLK_SSISLV          23
#define T41_CLK_CIM0            24
#define T41_CLK_CIM1            25
#define T41_CLK_CIM2            26
#define T41_CLK_ISP             27
#define T41_CLK_ISPS            28
#define T41_CLK_ISPA            29
#define T41_CLK_BSCALER         30
#define T41_CLK_LDC             31
#define T41_CLK_EL150           32
#define T41_CLK_EL200           33
#define T41_CLK_VO              34
#define T41_CLK_PWM             35
#define T41_CLK_I2STMUX         36
#define T41_CLK_I2ST            37
#define T41_CLK_I2SRMUX         38
#define T41_CLK_I2SR            39
#define T41_CLK_TCU             40
#define T41_CLK_RTC             41
#define T41_CLK_DES             42
#define T41_CLK_VO_BUS          43
#define T41_CLK_CSI             44
#define T41_CLK_PDMA            45
#define T41_CLK_SSI0            46
#define T41_CLK_SSI1            47
#define T41_CLK_UART0           48
#define T41_CLK_UART1           49
#define T41_CLK_UART2           50
#define T41_CLK_UART3           51
#define T41_CLK_UART4           52
#define T41_CLK_UART5           53
#define T41_CLK_SADC            54
#define T41_CLK_DMIC            55
#define T41_CLK_AIC             56
#define T41_CLK_SLV             57
#define T41_CLK_I2C0            58
#define T41_CLK_I2C1            59
#define T41_CLK_I2C2            60
#define T41_CLK_I2C3            61
#define T41_CLK_OTG             62
#define T41_CLK_HASH            63
#define T41_CLK_EFUSE           64
#define T41_CLK_NEMC            65
#define T41_CLK_IVDC            66
#define T41_CLK_RJPEG           67
#define T41_CLK_OST             68
#define T41_CLK_MONITOR         69
#define T41_CLK_I2D             70
#define T41_CLK_DSI             71
#define T41_CLK_DRAWBOX         72
#define T41_CLK_AES             73
#define T41_CLK_GMAC            74
#define T41_CLK_LZMA            75
#define T41_CLK_IPU             76
#define T41_CLK_DTRNG           77
#define T41_CLK_USBPHY          78
#define T41_CLK_AHB1            79

#endif
