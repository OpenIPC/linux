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

#ifndef _DRV_AESDMA_H_
#define _DRV_AESDMA_H_

#include "drv_aesdma_types.h"

//***********************************************************************************************************
// Aesdma
//***********************************************************************************************************

u32 drv_skcipher_run(drv_skcipher_config *config);
u32 drv_hash_manual_init(drv_hash_state *ctx);
u32 drv_hash_run(drv_hash_config *config);
u32 drv_hash_manual_final(drv_hash_config *config);
u32 drv_akcipher_run(drv_akcipher_config *config);
u16 drv_rng_read(void);
u32 drv_sm2_encrypt(drv_sm2_config *sm2_cfg);
u32 drv_sm2_decrypt(drv_sm2_config *sm2_cfg);

//***********************************************************************************************************
// Security
//***********************************************************************************************************

void run_decrypt(u64 u64ImageAddr, u32 u32ImageSize, u32 u32KeySel, u16 *pu16Key, u32 keylen);
u8   run_authenticate2(u64 u64ImageAddr, u32 u32ImageSize, u64 u32Key, u32 u32KeySize, u32 u32Sig, u32 u32SigSize);
u8   run_authenticate(u64 u32ImageAddr, u32 u32ImageSize, u32 *pu32Key);
u32  drv_sm2_sign(drv_sm2_config *sm2_cfg);
u8   drv_sm2_verify(drv_sm2_config *sm2_cfg);

#endif //_DRV_AESDMA_H_