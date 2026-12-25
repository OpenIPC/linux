/*
 * ehci-sgs-chip.h- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 */

#ifndef _EHCI_SGS_CHIP_H_
#define _EHCI_SGS_CHIP_H_

//---Port -----------------------------------------------------------------
/* If only 1 ports */
//#define DISABLE_SECOND_EHC

//------ Additional port enable (default: 2 ports) -------------------
//#define ENABLE_THIRD_EHC

//#define ENABLE_FOURTH_EHC

//--------------------------------------------------------------------

//------ Battery charger -------------------- -------------------
//#define ENABLE_BATTERY_CHARGE
//#define ENABLE_APPLE_CHARGER_SUPPORT
//#define USB_NO_BC_FUNCTION
//#define USB_BATTERY_CHARGE_SETTING_1
//--------------------------------------------------------------------

//------ UTMI, USBC and UHC base address -----------------------------
//---- Port0
#define _SGS_UTMI0_BASE (_SGS_USB_BASEADR + (0x42100 * 2))
#define _SGS_BC0_BASE   (_SGS_USB_BASEADR + (0x42200 * 2))
#define _SGS_USBC0_BASE (_SGS_USB_BASEADR + (0x42300 * 2))
#define _SGS_UHC0_BASE  (_SGS_USB_BASEADR + (0x42400 * 2))

//---- Port1
//#define _SGS_UTMI1_BASE (_SGS_USB_BASEADR + (0x42900 * 2))
//#define _SGS_BC1_BASE   (_SGS_USB_BASEADR + (0x43000 * 2))
//#define _SGS_USBC1_BASE (_SGS_USB_BASEADR + (0x43100 * 2))
//#define _SGS_UHC1_BASE  (_SGS_USB_BASEADR + (0x43200 * 2))

//---- Chiptop for Chip version
//#define SGS_CHIP_TOP_BASE	(_SGS_USB_BASEADR+(0x1E00*2))
//--------------------------------------------------------------------

#endif /* _EHCI_SGS_CHIP_H_ */
