/* SPDX-License-Identifier: GPL-2.0 */
/*
 * SC4336 gain and exposure splits.
 *
 * Copyright (C) 2020 Rockchip Electronics Co., Ltd.
 *
 * sc4336_gain_regs() is sc4336_set_gain_reg() from
 * drivers/media/i2c/sc4336.c (rockchip-linux/kernel, develop-5.10),
 * lines 432-485, without the I2C writes. Gain unit is the Rockchip
 * unit: 32 = 1x, max 32*15*32. The Anyka callback unit (256 = 1x) is
 * converted by the caller.
 *
 * sc4336_exp_bytes() is SC4336_FETCH_EXP_{H,M,L} from that file,
 * lines 83-85.
 *
 * No kernel headers, so a host test can include this file.
 */
#ifndef SC4336_AE_H
#define SC4336_AE_H

#define SC4336_GAIN_MIN		32
#define SC4336_GAIN_MAX		(32 * 15 * 32)
#define SC4336_EXP_MIN		1

static inline void sc4336_gain_regs(unsigned int gain,
				    unsigned int *again,
				    unsigned int *dgain,
				    unsigned int *fine)
{
	unsigned int factor;
	unsigned int a = 0;
	unsigned int d = 0;
	unsigned int f = 0;

	if (gain < SC4336_GAIN_MIN)
		gain = SC4336_GAIN_MIN;
	else if (gain > SC4336_GAIN_MAX)
		gain = SC4336_GAIN_MAX;

	factor = gain * 1000 / 32;
	if (factor < 2000) {
		a = 0x00;
		d = 0x00;
		f = factor * 128 / 1000;
	} else if (factor < 4000) {
		a = 0x08;
		d = 0x00;
		f = factor * 128 / 2000;
	} else if (factor < 8000) {
		a = 0x09;
		d = 0x00;
		f = factor * 128 / 4000;
	} else if (factor < 16000) {
		a = 0x0b;
		d = 0x00;
		f = factor * 128 / 8000;
	} else if (factor < 32000) {
		a = 0x0f;
		d = 0x00;
		f = factor * 128 / 16000;
	} else if (factor < 32000 * 2) {
		a = 0x1f;
		d = 0x00;
		f = factor * 128 / 32000;
	} else if (factor < 32000 * 4) {
		a = 0x1f;
		d = 0x01;
		f = factor * 128 / 32000 / 2;
	} else if (factor < 32000 * 8) {
		a = 0x1f;
		d = 0x03;
		f = factor * 128 / 32000 / 4;
	} else if (factor < 32000 * 15) {
		a = 0x1f;
		d = 0x07;
		f = factor * 128 / 32000 / 8;
	} else {
		a = 0x1f;
		d = 0x07;
		f = 0xf0;
	}

	*again = a;
	*dgain = d;
	*fine = f;
}

static inline void sc4336_exp_bytes(unsigned int exp,
				    unsigned int *h,
				    unsigned int *m,
				    unsigned int *l)
{
	*h = (exp >> 12) & 0x0f;
	*m = (exp >> 4) & 0xff;
	*l = (exp & 0x0f) << 4;
}

#endif
