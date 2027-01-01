/* SPDX-License-Identifier: (GPL-2.0-only OR BSD-2-Clause) */
/*
 * Clocks of the Ingenic T31: those of the T23 except CLK_EFUSE, CLK_I2C2,
 * CLK_IVDC and CLK_CGU_SFC, plus the ones below. The flash controller runs
 * from CLK_CGU_SSI.
 */
#ifndef __DT_BINDINGS_CLOCK_INGENIC_T31_CGU_H__
#define __DT_BINDINGS_CLOCK_INGENIC_T31_CGU_H__

#include <dt-bindings/clock/ingenic,t23-cgu.h>

#define CLK_VPLL		61
#define CLK_DMIC		62
#define CLK_SSI_SLV		63
#define CLK_SSI1		64
#define CLK_RTC_GATE		65
#define CLK_AHB1		66

#endif
