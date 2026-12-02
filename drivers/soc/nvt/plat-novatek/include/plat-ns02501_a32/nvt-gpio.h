/**
	GPIO header file
	This file will setup gpio number
	@file       nvt-gpio.h
	@ingroup
	@note
	Copyright   Novatek Microelectronics Corp. 2025.  All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/
#ifndef __NVT_GPIO_H
#define __NVT_GPIO_H

#include <linux/types.h>
#include <linux/irq.h>
#include "hardware.h"

#define NVT_GPIO_STG_DATA_0		0x00
#define NVT_GPIO_STG_DIR_0		0x20
#define NVT_GPIO_STG_SET_0		0x40
#define NVT_GPIO_STG_CLR_0		0x60
#define NVT_GPIO_STS_CPU		0x80
#define NVT_GPIO_STS_CPU2		0x90
#define NVT_GPIO_INTEN_CPU		0xB0
#define NVT_GPIO_INTEN_CPU2		0xC0
#define NVT_GPIO_INT_TYPE		0x110
#define NVT_GPIO_INT_POL		0x120
#define NVT_GPIO_EDGE_TYPE		0x130
#define NVT_GPIO_TO_CPU			0xE0
#define NVT_GPIO_TO_CPU2		0xF0
#define NVT_GPIO_TOTAL_SIZE		0x150
#define NVT_GPIO_ITNL_SET		0x140

/* GPIO pin number translation  */
#define NVT_GPIO_BASE_NUM    (0x120)

/* GPIO pin number translation  */
#define C_GPIO(pin)			(pin)
#define HSI_GPIO(pin)			(pin + 0x20)
#define S_GPIO(pin)			(pin + 0x40)
#define P_GPIO(pin)			(pin + 0x60)
#define DSI_GPIO(pin)			(pin + 0x80)
#define L_GPIO(pin)			(pin + 0xA0)
#define D_GPIO(pin)			(pin + 0xC0)
#define A_GPIO(pin)			(pin + 0xE0)
#define INTERNAL_GPIO(pin)		(pin + 0x100)

#define C_GPIO_NUM			25
#define HSI_GPIO_NUM			12
#define S_GPIO_NUM			9
#define P_GPIO_NUM			26
#define DSI_GPIO_NUM			11
#define L_GPIO_NUM			10
#define D_GPIO_NUM			8
#define A_GPIO_NUM			4
#define INTERNAL_GPIO_NUM		6

int nvt_gpio_trigger_irq(int irq);

#endif /* __NVT_GPIO_H */
