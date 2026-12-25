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

#ifndef _HAL_AESDMA_H
#define _HAL_AESDMA_H
#ifndef __UBOOT__
#include "ms_platform.h"
#endif
#include "drv_types.h"
#include "drv_aesdma_types.h"

//***********************************************************************************************************
// Aesdma
//***********************************************************************************************************

/* reg base bank */
#ifndef MS_IO_OFFSET
#define MS_IO_OFFSET 0
#endif

#define CONFIG_RIU_BASE_ADDRESS (MS_IO_OFFSET + 0x1f000000UL)
#define AESDMA_BASE_ADDR        (0x112200)
#define SHA_BASE_ADDR           (0x112200)
#define RSA_BASE_ADDR           (0x112200)
#define AESDMA2_BASE_ADDR       (0x112E00)
#define RNG_BASE_ADDR           (0x112F00)
#define RNG_CLK_ADDR            (0x103F00)
#define OTP2_BASE_ADDR          (0x101F00)

/* irq index of dtsi */
#define HAL_AESDMA_IRQS_NUM_MAX       2
#define HAL_AESDMA_IRQ_INDEX_WADR_ERR 0
#define HAL_AESDMA_IRQ_INDEX_PS       1

/* clk index of dtsi */
#define HAL_AESDMA_CLKS_NUM_MAX     2
#define HAL_AESDMA_CLK_INDEX_AESDMA 0
#define HAL_AESDMA_CLK_INDEX_RNG    1

/* support feature */
#define SUPPORT_DRV_AESDMA_SCA
#define SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
#define SUPPORT_DRV_AESDMA_RNG_INIT
#define SUPPORT_DRV_AESDMA_MCG
#define SUPPORT_DRV_AESDMA_PA
#define SUPPORT_DRV_AESDMA_SM
// #define SUPPORT_DRV_AESDMA_SHA2_512

#ifdef SUPPORT_DRV_AESDMA_MCG
void hal_aesdma_mcg_init(int enable);
u16  hal_aesdma_get_mcg_init(void);
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
void hal_aesdma_pa_init(int enable);
u16  hal_aesdma_get_pa_init(void);
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_AESDMA_SCA
void hal_aesdma_sca_init(int enable);
u16  hal_aesdma_get_sca_init(void);
u16  hal_aesdma_polling_sca_rng(void);
void hal_aesdma_regenerate_sca_rng(void);
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
void hal_skcipher_set_multi_round(u8 u8_mround);
u16  hal_skcipher_get_multi_round(void);
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

//***********************************************************************************************************
// Skcipher
//***********************************************************************************************************
void hal_skcipher_set_int_enable(u8 enable);
void hal_skcipher_set_xiu_length(u64 u64_size);
u16  hal_skcipher_set_op_dir(drv_skcipher_op_dir op_dir);
u16  hal_skcipher_set_alg_type(drv_skcipher_alg_type alg_type);
void hal_skcipher_file_out_enable(u8 enable);
void hal_skcipher_set_filein_addr(u64 u64_addr);
void hal_skcipher_set_fileout_addr(u64 u64_addr, u32 u32_size);
void hal_skcipher_set_cipher_key(u16 *pu16_key, u32 u32_len);
void hal_skcipher_set_iv(u16 *pu16_IV);
void hal_skcipher_reset(void);
void hal_skcipher_start(u8 u8_start);
u16  hal_skcipher_get_status(void);
u16  hal_skcipher_set_op_mode(drv_skcipher_op_mode op_mode);
u16  hal_skcipher_set_key_sel(drv_skcipher_key_sel key_sel);
u16  hal_skcipher_set_key_len(drv_skcipher_key_len key_len);
u16  hal_skcipher_done(void);
void hal_skcipher_clear_int(void);

//***********************************************************************************************************
// Hash
//***********************************************************************************************************
void hal_hash_set_address(u64 u64_addr);
void hal_hash_set_length(u32 u32_size);
void hal_hash_sel_mode(u8 u8_mode);
u16  hal_hash_get_status(void);
void hal_hash_clear_reset(void);
void hal_hash_start(void);
void hal_hash_read_out(u32 *pu32_buf);
void hal_hash_set_init_hash_mode(u8 u8_mode);
void hal_hash_write_init_value(u32 *pu32_buf);
u32  hal_hash_read_word_cnt(void);
void hal_hash_write_word_cnt(u32 u32_count);
u8   hal_hash_set_alg_type(drv_hash_alg_type alg_type);
u8   hal_hash_set_work_mode(drv_hash_work_mode hash_type);
u8   hal_hash_done(void);
void hal_hash_set_int_enable(u8 enable);
void hal_hash_clear_int(void);
u8   hal_hash_get_alg_type(void);
u8   hal_hash_busy(void);

//***********************************************************************************************************
// Akcipher
//***********************************************************************************************************
#define RSA_A_BASE_ADDR (0x00)
#define RSA_E_BASE_ADDR (0x80)
#define RSA_N_BASE_ADDR (0x100)
#define RSA_Z_BASE_ADDR (0x180)

// RSA
void hal_akcipher_clear_int(void);
void hal_akcipher_reset(void);
void hal_akcipher_ind32_ctrl(u8 u8_direction);
void hal_akcipher_load_data(u16 u16_addr, u8 *pu8_data, u16 u16_datalen, u16 u16_keylen);
int  hal_akcipher_set_key_sel(drv_akcipher_key_sel key_sel);
int  hal_akcipher_set_key_type(drv_akcipher_key_type key_type);
int  hal_akcipher_set_alg_type(drv_akcipher_alg_type alg_type);
void hal_akcipher_start(void);
u16  hal_akcipher_get_status(void);
void hal_akcipher_file_out_start(void);
void hal_akcipher_file_out_end(void);
void hal_akcipher_set_file_out_addr(u32 u32_addr);
u32  hal_akcipher_file_out(void);
u8   hal_akcipher_set_key_len(drv_akcipher_key_len key_len);
u8   hal_akcipher_done(void);
u8   hal_akcipher_save_result(u32 *pu32_data, u16 u16_len);
void hal_akcipher_set_int_enable(u8 enable);
u8   hal_akcipher_busy(void);

// ECC
#ifdef SUPPORT_DRV_AESDMA_SM
#define ECC_A_BASE_ADDR             (0x0000)
#define ECC_D_BASE_ADDR             (0x0180)
#define AESDMA_ECC_START_BASE_GX    (0)
#define AESDMA_ECC_START_BASE_GY    (1)
#define AESDMA_ECC_START_BASE_K     (2)
#define AESDMA_ECC_START_BASE_S     (2)
#define AESDMA_ECC_START_BASE_PX    (3)
#define AESDMA_ECC_START_BASE_PY    (4)
#define AESDMA_ECC_START_BASE_T     (5)
#define AESDMA_ECC_START_BASE_A     (6)
#define AESDMA_ECC_START_BASE_B     (7)
#define AESDMA_ECC_START_BASE_R_SQR (8)
#define AESDMA_ECC_START_BASE_N     (9)
#define AESDMA_ECC_START_BASE_OX    (0)
#define AESDMA_ECC_START_BASE_OY    (1)

void hal_ecc_load_input(u16 u16_addr, u32 *pu32_data, u32 u32_precision);
void hal_ecc_set_file_out_addr(u16 u16_addr);
u32  hal_ecc_file_out(void);
u32  hal_ecc_point_verify_res(void);
#endif /* SUPPORT_DRV_AESDMA_SM */

//***********************************************************************************************************
// RNG
//***********************************************************************************************************
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
void hal_rng_init(unsigned char enable);
u16  hal_get_rng_init(void);
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */
u16  hal_rng_ready(void);
u16  hal_rng_read(void);
void hal_rng_reset(void);

//***********************************************************************************************************
// AESDMA TEST
//***********************************************************************************************************
#ifdef CONFIG_SGS_AESDMA_YMY_TEST
void hal_akcipher_read_data(u16 addr, u16 u16_len, u32 *read_data);
void hal_rsa_sram_load_read(u16 addr, u16 len, u8 *load_data, u8 *read_data);
u32  hal_rsa_sram2sha(u16 addr, u16 len, u8 *data, u8 alg_type, u8 *sha_out);
void hal_aes_move_data(u32 in_addr, u8 in_imi, u32 dst_addr, u8 dst_imi, u32 len);
void hal_set_imi_to_top(void);
#endif /* CONFIG_SGS_AESDMA_YMY_TEST */

#endif /* _HAL_AESDMA_H */