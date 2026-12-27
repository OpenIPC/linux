/* SPDX-License-Identifier: GPL-2.0-only OR BSD-2-Clause */
/*
 * Pins of the Molchip FY01 (MC6630, MC6830) for the pinmux property. The
 * functions of a pin are numbered as in its multiplexer field.
 */

#ifndef _DTS_FULLHAN_FY01_PINMUX_H
#define _DTS_FULLHAN_FY01_PINMUX_H

#define FY01_PINMUX(pin, func)		(((pin) << 16) | (func))

#define FY01_PIN_UART2_RXD		FY01_PINMUX(5, 0)
#define FY01_PIN_UART2_TXD		FY01_PINMUX(6, 0)
#define FY01_PIN_PWM2			FY01_PINMUX(7, 1)
#define FY01_PIN_PWM3			FY01_PINMUX(8, 1)
#define FY01_PIN_UART0_RXD		FY01_PINMUX(22, 0)
#define FY01_PIN_UART0_TXD		FY01_PINMUX(23, 0)
#define FY01_PIN_EPHY_LED_DATA		FY01_PINMUX(24, 0)
#define FY01_PIN_UART1_RXD		FY01_PINMUX(25, 0)
#define FY01_PIN_UART1_TXD		FY01_PINMUX(26, 0)
#define FY01_PIN_SATA_LED		FY01_PINMUX(27, 0)
#define FY01_PIN_IR_IN			FY01_PINMUX(28, 0)
#define FY01_PIN_EPHY_LED_LINK		FY01_PINMUX(29, 0)
#define FY01_PIN_I2C1_SCL		FY01_PINMUX(31, 2)
#define FY01_PIN_I2C1_SDA		FY01_PINMUX(32, 2)
#define FY01_PIN_I2C0_SDA		FY01_PINMUX(51, 0)
#define FY01_PIN_I2C0_SCL		FY01_PINMUX(52, 0)
#define FY01_PIN_PWM0			FY01_PINMUX(54, 2)
#define FY01_PIN_PWM1			FY01_PINMUX(55, 2)

#endif
