/* SPDX-License-Identifier: (GPL-2.0-only OR BSD-2-Clause) */
/*
 * Clocks of the Ingenic T10, T20, T21, T30 and T31: those of the T23 that the
 * chip has, plus the ones below. None of them has CLK_EFUSE, CLK_IVDC and
 * CLK_CGU_SFC; the flash controller runs from CLK_CGU_SSI.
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

/* T30 */
#define CLK_EPLL		67
#define CLK_MSCALER		68
#define CLK_LDC			69
#define CLK_RADIX		70
#define CLK_NCU			71

/* T10, T20, T21 and T30 */
#define CLK_CGU_I2S		72

#endif
