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

#ifndef _DRV_AESDMA_TYPES_H_
#define _DRV_AESDMA_TYPES_H_

#include "cam_os_wrapper.h"

//***********************************************************************************************************
// AESDMA_LOG Setting
//***********************************************************************************************************

typedef enum
{
    DRV_AESDMA_LOG_LEVEL_EMERG = 0,
    DRV_AESDMA_LOG_LEVEL_ERROR = 1,
    DRV_AESDMA_LOG_LEVEL_INFO  = 2,
    DRV_AESDMA_LOG_LEVEL_DEBUG = 3
} drv_aesdma_log_level_e;

//***********************************************************************************************************
// Aesdma
//***********************************************************************************************************

#define DRV_AESDMA_SUCCESS 0
#define DRV_AESDMA_FAIL    1
#define DRV_AESDMA_ENABLE  1
#define DRV_AESDMA_DISABLE 0

typedef enum
{
    DRV_AESDMA_FEATURE_SCA      = 0,
    DRV_AESDMA_FEATURE_MCG      = 1,
    DRV_AESDMA_FEATURE_PA       = 2,
    DRV_AESDMA_FEATURE_RNG_INIT = 3,
    DRV_AESDMA_FEATURE_MROUND   = 4,
} drv_aesdma_feature;

//***********************************************************************************************************
// Skcipher
//***********************************************************************************************************

typedef enum
{
    DRV_SKCIPHER_KEY_SEL_SW,
    DRV_SKCIPHER_KEY_SEL_HW_1,
    DRV_SKCIPHER_KEY_SEL_HW_2,
    DRV_SKCIPHER_KEY_SEL_HW_3,
    DRV_SKCIPHER_KEY_SEL_HW_4,
    DRV_SKCIPHER_KEY_SEL_HW_5,
    DRV_SKCIPHER_KEY_SEL_HW_6,
    DRV_SKCIPHER_KEY_SEL_HW_7,
    DRV_SKCIPHER_KEY_SEL_HW_8,
    DRV_SKCIPHER_KEY_SEL_NUM,
} drv_skcipher_key_sel;

typedef enum
{
    DRV_SKCIPHER_KEY_LEN_64  = 8,
    DRV_SKCIPHER_KEY_LEN_128 = 16,
    DRV_SKCIPHER_KEY_LEN_192 = 24,
    DRV_SKCIPHER_KEY_LEN_256 = 32,
} drv_skcipher_key_len;

typedef enum
{
    DRV_SKCIPHER_ALG_TYPE_AES,
    DRV_SKCIPHER_ALG_TYPE_DES,
    DRV_SKCIPHER_ALG_TYPE_TDES,
    DRV_SKCIPHER_ALG_TYPE_SM4,
} drv_skcipher_alg_type;

typedef enum
{
    DRV_SKCIPHER_OP_MODE_ECB,
    DRV_SKCIPHER_OP_MODE_CBC,
    DRV_SKCIPHER_OP_MODE_CTR,
    DRV_SKCIPHER_OP_MODE_NUM,
} drv_skcipher_op_mode;

typedef enum
{
    DRV_SKCIPHER_OP_DIR_ENCRYPT,
    DRV_SKCIPHER_OP_DIR_DECRYPT,
    DRV_SKCIPHER_OP_DIR_COPY,
} drv_skcipher_op_dir;

typedef enum
{
    DRV_SKCIPHER_MROUND_NUM_1,
    DRV_SKCIPHER_MROUND_NUM_2,
    DRV_SKCIPHER_MROUND_NUM_3,
    DRV_SKCIPHER_MROUND_NUM_4,
} drv_skcipher_mround_num;

typedef struct
{
    drv_skcipher_key_len  key_len;
    u8                    swkey[DRV_SKCIPHER_KEY_LEN_256]; // max for aes256
    drv_skcipher_alg_type alg_type;
    drv_skcipher_op_mode  op_mode;
} drv_skcipher_tfm;

typedef struct
{
    drv_skcipher_key_sel    key_sel;
    u8                      swkey[DRV_SKCIPHER_KEY_LEN_256]; // max for aes256
    drv_skcipher_key_len    key_len;
    drv_skcipher_alg_type   alg_type;
    drv_skcipher_op_mode    op_mode;
    drv_skcipher_op_dir     op_dir;
    drv_skcipher_mround_num mround_num;
    u64                     src_phys; // phys
    u64                     dst_phys; // phys
    u8 *                    src_virt;
    u8 *                    dst_virt;
    u32                     len;
    u8 *                    iv;
    u8                      async; // 0:sync,1:async
} __attribute__((aligned(16))) drv_skcipher_config;

//***********************************************************************************************************
// Hash
//***********************************************************************************************************

typedef enum
{
    DRV_HASH_ALG_TYPE_SHA1,
    DRV_HASH_ALG_TYPE_SHA256,
    DRV_HASH_ALG_TYPE_SHA384,
    DRV_HASH_ALG_TYPE_SHA512,
    DRV_HASH_ALG_TYPE_SHA512_256,
    DRV_HASH_ALG_TYPE_SHA512_224,
    DRV_HASH_ALG_TYPE_SM3,
} drv_hash_alg_type;

typedef enum
{
    DRV_HASH_WORK_MODE_AUTO,
    DRV_HASH_WORK_MODE_MANUAL,
} drv_hash_work_mode;

typedef enum
{
    DRV_HASH_DIGEST_SIZE_SHA1       = 20,
    DRV_HASH_DIGEST_SIZE_SHA256     = 32,
    DRV_HASH_DIGEST_SIZE_SHA384     = 48,
    DRV_HASH_DIGEST_SIZE_SHA512     = 64,
    DRV_HASH_DIGEST_SIZE_SHA512_256 = 32,
    DRV_HASH_DIGEST_SIZE_SHA512_224 = 28,
    DRV_HASH_DIGEST_SIZE_SM3        = 32,
} drv_hash_digest_size;

typedef struct
{
    u8  state[64];
    u64 count;
    u64 hw_count;
    u8  buf[64];
    u64 nbytes;
} __attribute__((aligned(16))) drv_hash_state;

typedef struct
{
    drv_hash_alg_type  alg_type;
    drv_hash_work_mode work_mode;
    drv_hash_state *   ctx;
    u64                src_phys; // phy
    u8 *               src_virt;
    u8 *               digest;
    u32                len;
    u8                 async; // 0:sync,1:async
} __attribute__((aligned(16))) drv_hash_config;

//***********************************************************************************************************
// Akcipher
//***********************************************************************************************************

// RSA keylen and ECC precision
typedef enum
{
    DRV_AKCIPHER_KEY_LEN_RSA2048 = 256,
    DRV_AKCIPHER_KEY_LEN_RSA4096 = 512,
    DRV_AKCIPHER_KEY_LEN_ECC_160 = 5,
    DRV_AKCIPHER_KEY_LEN_ECC_192 = 6,
    DRV_AKCIPHER_KEY_LEN_ECC_224 = 7,
    DRV_AKCIPHER_KEY_LEN_ECC_255 = 8,
    DRV_AKCIPHER_KEY_LEN_ECC_256 = 8,
    DRV_AKCIPHER_KEY_LEN_ECC_320 = 10,
    DRV_AKCIPHER_KEY_LEN_ECC_384 = 12,
    DRV_AKCIPHER_KEY_LEN_ECC_512 = 16,
    DRV_AKCIPHER_KEY_LEN_ECC_521 = 17,
} drv_akcipher_key_len;

typedef enum
{
    DRV_AKCIPHER_KEY_SEL_SW,
    DRV_AKCIPHER_KEY_SEL_HW,
} drv_akcipher_key_sel;

typedef enum
{
    DRV_AKCIPHER_KEY_TYPE_PRI,
    DRV_AKCIPHER_KEY_TYPE_PUB,
} drv_akcipher_key_type;

typedef enum
{
    DRV_AKCIPHER_ALG_TYPE_RSA,
    DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT,
    DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD,
    DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY
} drv_akcipher_alg_type;

#define SM2_MAX_PRECISION (17) // 544/32, unit: 4byte
typedef struct
{
    unsigned int X[SM2_MAX_PRECISION];
    unsigned int Y[SM2_MAX_PRECISION];
} drv_sm2_point;

typedef struct
{
    unsigned int  P[SM2_MAX_PRECISION];
    unsigned int  A[SM2_MAX_PRECISION];
    unsigned int  B[SM2_MAX_PRECISION];
    drv_sm2_point G;
    unsigned int  N[SM2_MAX_PRECISION];
    unsigned int  RSqr[SM2_MAX_PRECISION];
    unsigned int  Mu[SM2_MAX_PRECISION + 1]; // for barrett reduction, = floor(4^(precision * 32) / N)
    unsigned int  precision;                 // unit: 4byte
} drv_sm2_curve;

typedef enum
{
    E_DRV_SM2_CURVE_DEFAULT = 0, // sm2 spec recommend curve

    // 160-bit
    E_DRV_SM2_CURVE_BRAINPOOLP160R1,

    // 192-bit
    E_DRV_SM2_CURVE_BRAINPOOLP192R1,
    E_DRV_SM2_CURVE_FIPS186P192,
    E_DRV_SM2_CURVE_SECP192K1,

    // 224-bit
    E_DRV_SM2_CURVE_BRAINPOOLP224R1,
    E_DRV_SM2_CURVE_FIPS186P224,

    // 256-bit
    E_DRV_SM2_CURVE_BRAINPOOLP256R1,
    E_DRV_SM2_CURVE_FIPS186P256,
    E_DRV_SM2_CURVE_SECP256K1,
    E_DRV_SM2_CURVE_ANSIX9P256R1,

    // 320-bit
    E_DRV_SM2_CURVE_BRAINPOOLP320R1,

    // 384-bit
    E_DRV_SM2_CURVE_BRAINPOOLP384R1,
    E_DRV_SM2_CURVE_FIPS186P384,

    // 512-bit
    E_DRV_SM2_CURVE_BRAINPOOLP512R1,

    // 521-bit
    E_DRV_SM2_CURVE_SECP521R1,

    E_DRV_SM2_CURVE_MAX,
} drv_sm2_curve_e;

typedef struct drv_sm2_ctx_s
{
    drv_sm2_point   pubkey;
    unsigned int    prikey[SM2_MAX_PRECISION];
    drv_sm2_curve_e ecurve;
} drv_sm2_ctx_t;

typedef struct
{
    drv_akcipher_key_sel  key_sel;
    drv_akcipher_alg_type alg_type;
    drv_akcipher_key_len  key_n_len; // key_n_len or ecc precision
    u8                    async;     // 0:sync,1:async
    union
    {
        struct
        {
            drv_akcipher_key_type key_type;
            u8 *                  key_n;
            u8 *                  dst_virt;
            u8 *                  key_e;
            u32                   key_e_len;
            u8 *                  src_virt;
            u32                   data_len;
        } rsa;
        struct
        {
            drv_sm2_curve *curve;
            drv_sm2_point *point_out;
            drv_sm2_point *point_g;
            drv_sm2_point *point_p;
            u32 *          K;
            u32 *          S;
            u32 *          T;
            u32 *          in_curve; // 0:not in,1:in
        } ecc;
    };
} __attribute__((aligned(16))) drv_akcipher_config;

typedef enum
{
    DRV_SM2_MODE_ENC,
    DRV_SM2_MODE_DEC,
    DRV_SM2_MODE_SIGN,
    DRV_SM2_MODE_VERIFY
} drv_sm2_mode;

typedef struct
{
    drv_sm2_mode    mode;
    drv_sm2_point * pubkey;
    u32 *           prikey;
    drv_sm2_curve_e curve;
    u8 *            in;
    u8 *            buf;
    u8 *            sign;
    u8 *            out;
    u32             len;
    u8              async; // 0:sync,1:async
} drv_sm2_config;

#endif //_DRV_AESDMA_TYPES_H_
