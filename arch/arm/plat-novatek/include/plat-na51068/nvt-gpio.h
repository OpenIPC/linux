/**
	GPIO header file
	This file will setup gpio related base address
	@file       nvt-gpio.h
	@ingroup
	@note
	Copyright   Novatek Microelectronics Corp. 2021.  All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#ifndef __ASM_ARCH_NA51068_NVT_GPIO_H
#define __ASM_ARCH_NA51068_NVT_GPIO_H

#include <linux/types.h>

/* na51068 platform */
#define GPIO_0(pin)			(pin)
#define GPIO_1(pin)			(pin + 0x20)
#define GPIO_2(pin)			(pin + 0x40)
#define GPIO_3(pin)			(pin + 0x60)
#endif
