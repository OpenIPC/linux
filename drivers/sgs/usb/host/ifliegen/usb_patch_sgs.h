/*
 * usb_patch_sgs.h- Sgs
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
#ifndef _USB_PATCH_SGS_H_
#define _USB_PATCH_SGS_H_

#define SGS_MIU_BUS_BASE_NONE 0xFFFFFFFF

#define SGS_MIU0_BUS_BASE 0x20000000
#define SGS_MIU1_BUS_BASE SGS_MIU_BUS_BASE_NONE

//=========================== Module:USB=======================================

#ifdef CONFIG_USB_SGS_PATCH_DEBUG
#define USB_SGS_PATCH_DEBUG 1
#endif

//=========================== Module:USB=======================================
#ifdef CONFIG_SGS_USB_STR_PATCH
#define SGS_USB_STR_PATCH 1
#endif

#ifdef CONFIG_SGS_USB_STR_PATCH_DEBUG
#define SGS_USB_STR_PATCH_DEBUG 1
#endif

#endif /* _USB_PATCH_SGS_H_ */
