/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
 *
 */

#ifndef _ALG_AESDMA_H_
#define _ALG_AESDMA_H_

#include <linux/platform_device.h>

int  drv_skcipher_alg_register(void);
void drv_skcipher_alg_unregister(void);
int  drv_skcipher_alg_state(void);

int  drv_hash_alg_register(void);
void drv_hash_alg_unregister(void);
int  drv_hash_alg_state(void);

int  drv_akcipher_alg_register(void);
void drv_akcipher_alg_unregister(void);
int  drv_akcipher_alg_state(void);

int  drv_rng_alg_register(void);
void drv_rng_alg_unregister(void);
int  drv_rng_alg_state(void);

#endif