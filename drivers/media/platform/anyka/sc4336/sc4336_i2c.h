/* SPDX-License-Identifier: GPL-2.0 */
/*
 * ABI declaration for symbol_get(). The AV130 ak_i2c package exports this
 * IRQ-safe transfer helper; it is not part of the in-tree I2C adapter.
 */
#ifndef SC4336_I2C_H
#define SC4336_I2C_H

struct i2c_adapter;
struct i2c_msg;

int ak_i2c_xfer_in_irqctx(struct i2c_adapter *adap, struct i2c_msg *msgs,
			  int num);

#endif
