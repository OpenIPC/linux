/*
 * uart_os.h- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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

#ifndef __UART_OS__
#define __UART_OS__

#include <ms_platform.h>
#include <ms_platform.h>
#include <cam_os_wrapper.h>
#include <drv_gpio.h>
#include <cam_os_wrapper.h>
#include <mdrv_types.h>

/* ===== os diff ======= */
#define HAL_UART_IMPL_USDELAY(x) CamOsUsDelay(x)

#define uart_gpio_pad_oen     sstar_gpio_pad_oen
#define uart_gpio_pad_odn     sstar_gpio_pad_odn
#define uart_gpio_set_low     sstar_gpio_set_low
#define uart_gpio_set_high    sstar_gpio_set_high
#define uart_gpio_pad_val_set sstar_gpio_pad_val_set
#define uart_gpio_pad_set     sstar_gpio_pad_set
#endif
