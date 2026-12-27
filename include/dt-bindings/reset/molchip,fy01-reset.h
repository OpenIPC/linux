/* SPDX-License-Identifier: GPL-2.0-only OR BSD-2-Clause */
/*
 * Resets of the Molchip FY01 (MC6630, MC6830). Every reset controller node
 * numbers its own from 0.
 */

#ifndef _DT_BINDINGS_RESET_MOLCHIP_FY01_RESET_H
#define _DT_BINDINGS_RESET_MOLCHIP_FY01_RESET_H

/* molchip,fy01-ap-ahb */
#define FY01_AHB_RST_DMA		0
#define FY01_AHB_RST_USB0		1
#define FY01_AHB_RST_USB1		2
#define FY01_AHB_RST_USB0_UTMI		3
#define FY01_AHB_RST_USB1_UTMI		4
#define FY01_AHB_RST_USB0_AHB		5
#define FY01_AHB_RST_USB1_AHB		6
#define FY01_AHB_RST_AES		7
#define FY01_AHB_RST_SPIC		8
#define FY01_AHB_RST_HSLOCK		9

/* molchip,fy01-ap-apb */
#define FY01_PERI_RST_SYST		0
#define FY01_PERI_RST_WDG		1
#define FY01_PERI_RST_TMR0		2
#define FY01_PERI_RST_TMR1		3
#define FY01_PERI_RST_UART0		4
#define FY01_PERI_RST_UART1		5
#define FY01_PERI_RST_GPIO		6
#define FY01_PERI_RST_EFUSE		7

/* molchip,fy01-vdu-ahb */
#define FY01_VDU_RST_JPEG		0

/* molchip,fy01-ana */
#define FY01_ANA_RST_EPHY		0

/* molchip,fy01-glb-apb */
#define FY01_GLB_RST_EXT_PHY		0

#endif
