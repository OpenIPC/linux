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

#ifndef _DRV_AESDMA_INTERNAL_H_
#define _DRV_AESDMA_INTERNAL_H_

#include "drv_aesdma_types.h"

#ifdef __UBOOT__
#include <stdio.h>
#define CamOsPrintf printf
#else
#include "cam_os_wrapper.h"
#endif
#include "hal_aesdma.h"

#define SECRET_MSG_PRINT

extern int drv_aesdma_log_level;
#define drv_aesdma_log_emerg(_fmt, ...)                         \
    {                                                           \
        if (DRV_AESDMA_LOG_LEVEL_EMERG <= drv_aesdma_log_level) \
        {                                                       \
            CamOsPrintf(_fmt, ##__VA_ARGS__);                   \
        }                                                       \
    }

#define drv_aesdma_log_error(_fmt, ...)                         \
    {                                                           \
        if (DRV_AESDMA_LOG_LEVEL_ERROR <= drv_aesdma_log_level) \
        {                                                       \
            CamOsPrintf(_fmt, ##__VA_ARGS__);                   \
        }                                                       \
    }

#define drv_aesdma_log_info(_fmt, ...)                         \
    {                                                          \
        if (DRV_AESDMA_LOG_LEVEL_INFO <= drv_aesdma_log_level) \
        {                                                      \
            CamOsPrintf(_fmt, ##__VA_ARGS__);                  \
        }                                                      \
    }

#define drv_aesdma_log_debug(_fmt, ...)                         \
    {                                                           \
        if (DRV_AESDMA_LOG_LEVEL_DEBUG <= drv_aesdma_log_level) \
        {                                                       \
            CamOsPrintf(_fmt, ##__VA_ARGS__);                   \
        }                                                       \
    }

void drv_aesdma_log_debug_dump_data(void *addr, int size);
void drv_aesdma_log_error_dump_data(void *addr, int size);

u32 drv_aesdma_set_hash_timeout(u32 timeout);
u32 drv_aesdma_get_hash_timeout(void);
u32 drv_aesdma_set_skcipher_timeout(u32 timeout);
u32 drv_aesdma_get_skcipher_timeout(void);
u32 drv_aesdma_set_akcipher_timeout(u32 timeout);
u32 drv_aesdma_get_akcipher_timeout(void);

unsigned int drv_aesdma_get_feature(drv_aesdma_feature func);
unsigned int drv_aesdma_set_feature(drv_aesdma_feature func, unsigned int enable);
unsigned int drv_aesdma_reset(void);

#ifdef __KERNEL__
u32                drv_aesdma_get_irq_state_index(u32 index);
u32                drv_aesdma_set_irq_state_index(u32 index, u32 enable);
unsigned int       drv_aesdma_get_irq_index(unsigned int index);
unsigned long      drv_aesdma_get_clk_freq_index(u32 index);
unsigned long      drv_aesdma_set_clk_freq_index(u32 index, unsigned long freq);
u32                drv_aesdma_get_clk_state_index(u32 index);
u32                drv_aesdma_set_clk_state_index(u32 index, u32 enable);
u32                drv_aesdma_get_log_level(void);
u32                drv_aesdma_set_log_level(u32 num);
unsigned long long drv_aesdma_get_skcipher_count(void);
unsigned long long drv_aesdma_get_hash_count(void);
unsigned long long drv_aesdma_get_akcipher_count(void);
unsigned long long drv_aesdma_get_rng_count(void);

u32 drv_aesdma_add_skcipher_count_one(void);
u32 drv_aesdma_add_hash_count_one(void);
u32 drv_aesdma_add_akcipher_count_one(void);
u32 drv_aesdma_add_rng_count_one(void);

u64 drv_aesdma_get_skcipher_icount(void);
u32 drv_aesdma_add_skcipher_icount_one(void);
u64 drv_aesdma_get_hash_icount(void);
u32 drv_aesdma_add_hash_icount_one(void);
u64 drv_aesdma_get_akcipher_icount(void);
u32 drv_aesdma_add_akcipher_icount_one(void);

u64 drv_aesdma_get_skcipher_tdata(void);
u64 drv_aesdma_get_skcipher_ttime(void);
u64 drv_aesdma_get_skcipher_ldata(void);
u64 drv_aesdma_get_skcipher_ltime(void);
u64 drv_aesdma_get_hash_tdata(void);
u64 drv_aesdma_get_hash_ttime(void);
u64 drv_aesdma_get_hash_ldata(void);
u64 drv_aesdma_get_hash_ltime(void);
u64 drv_aesdma_get_akcipher_tdata(void);
u64 drv_aesdma_get_akcipher_ttime(void);
u64 drv_aesdma_get_akcipher_ldata(void);
u64 drv_aesdma_get_akcipher_ltime(void);

void drv_aesdma_skcipher_record(u64 data, u64 time);
void drv_aesdma_hash_record(u64 data, u64 time);
void drv_aesdma_akcipher_record(u64 data, u64 time);

unsigned char *drv_aesdma_get_async_buf(void);

u32  drv_skcipher_wait_done_timeout(u32 timeout);
u32  drv_hash_wait_done_timeout(u32 timeout);
u32  drv_akcipher_wait_done_timeout(u32 timeout);
int  drv_aesdma_debugsys_init(void);
void drv_aesdma_debugsys_deinit(void);
#else
#define drv_aesdma_get_irq_index(a)          0
#define drv_aesdma_get_irq_state_index(a)    0
#define drv_aesdma_set_irq_state_index(a, b) 0
#define drv_aesdma_get_clk_freq_index(a)     0
#define drv_aesdma_set_clk_freq_index(a, b)  0
#define drv_aesdma_get_clk_state_index(a)    0
#define drv_aesdma_set_clk_state_index(a, b) 0
#define drv_aesdma_get_log_level()           0
#define drv_aesdma_set_log_level(a)          0
#define drv_aesdma_get_skcipher_count()      0
#define drv_aesdma_get_hash_count()          0
#define drv_aesdma_set_hash_count(a)         0
#define drv_aesdma_get_akcipher_count()      0
#define drv_aesdma_get_rng_count()           0
#define drv_aesdma_add_skcipher_count_one()  0
#define drv_aesdma_add_hash_count_one()      0
#define drv_aesdma_add_akcipher_count_one()  0
#define drv_aesdma_add_rng_count_one()       0
#define drv_aesdma_get_skcipher_icount()     0
#define drv_aesdma_add_skcipher_icount_one() 0
#define drv_aesdma_get_hash_icount()         0
#define drv_aesdma_add_hash_icount_one()     0
#define drv_aesdma_get_akcipher_icount()     0
#define drv_aesdma_add_akcipher_icount_one() 0
#define drv_aesdma_get_skcipher_tdata()      0
#define drv_aesdma_get_skcipher_ttime()      0
#define drv_aesdma_get_skcipher_ldata()      0
#define drv_aesdma_get_skcipher_ltime()      0
#define drv_aesdma_get_hash_tdata()          0
#define drv_aesdma_get_hash_ttime()          0
#define drv_aesdma_get_hash_ldata()          0
#define drv_aesdma_get_hash_ltime()          0
#define drv_aesdma_get_akcipher_tdata()      0
#define drv_aesdma_get_akcipher_ttime()      0
#define drv_aesdma_get_akcipher_ldata()      0
#define drv_aesdma_get_akcipher_ltime()      0
#define drv_aesdma_get_async_buf()           0
#define drv_skcipher_wait_done_timeout(a)    0
#define drv_hash_wait_done_timeout(a)        0
#define drv_akcipher_wait_done_timeout(a)    0
#define drv_aesdma_debugsys_init()           0
#define drv_aesdma_debugsys_deinit()         0
#define drv_aesdma_hash_record(a, b)
#define drv_aesdma_akcipher_record(a, b)
#define drv_aesdma_skcipher_record(a, b)
#endif

//***********************************************************************************************************
// HASH
//***********************************************************************************************************
#ifdef SUPPORT_DRV_AESDMA_SHA2_512
#define DRV_HASH_DIGEST_SIZE_MAX DRV_HASH_DIGEST_SIZE_SHA512
#else
#define DRV_HASH_DIGEST_SIZE_MAX DRV_HASH_DIGEST_SIZE_SHA256
#endif

#define HASH_AUTO_SIZE_MAX 4096

//***********************************************************************************************************
// ECC
//***********************************************************************************************************

#define AESDMA_ECC_N_LEN_E_160 (0x4)
#define AESDMA_ECC_N_LEN_E_192 (0x5)
#define AESDMA_ECC_N_LEN_E_224 (0x6)
#define AESDMA_ECC_N_LEN_E_256 (0x7)
#define AESDMA_ECC_N_LEN_E_320 (0x9)
#define AESDMA_ECC_N_LEN_E_384 (0xb)
#define AESDMA_ECC_N_LEN_E_512 (0xf)
#define AESDMA_ECC_N_LEN_E_544 (0x10)

#define SM2_ENTLA_LEN       (2)
#define SM2_SIGN_ID_DEFAULT "sm2@sgs"
#define SM2_CRYPT_MAX_LEN   1024

#define CRYPTO_NOLOAD 0x00008000

#define PRINT_BIG_NUM(tag, bigNum, precision)                      \
    {                                                              \
        int i;                                                     \
        drv_aesdma_log_debug(KERN_ALERT "%s:", (tag));             \
        for (i = (precision)-1; i >= 0; i--)                       \
        {                                                          \
            drv_aesdma_log_debug(KERN_ALERT "%08X ", (bigNum)[i]); \
        }                                                          \
    }

#define BIG_NUM_IS_EVEN(bigNum) (!((bigNum)[0] & 1))

#define ECC_TIMEOUT_MS (5000) // 5000ms

#define SM2_MAX_PRECISION (17) // 544/32, unit: 4byte

#define SM2_COPY_FROM_USER(dest, src, len)                                      \
    (                                                                           \
        {                                                                       \
            int s32Ret = 0;                                                     \
            if (CamOsAccessOk((void __user *)(src), (len)))                     \
            {                                                                   \
                if (copy_from_user((dest), (void *)(src), (len)))               \
                {                                                               \
                    drv_aesdma_log_debug("copy_from_user failed\n");            \
                    s32Ret = -1;                                                \
                }                                                               \
            }                                                                   \
            else                                                                \
            {                                                                   \
                drv_aesdma_log_debug("copy_from_user failed: cannot access\n"); \
                s32Ret = -1;                                                    \
            }                                                                   \
            s32Ret;                                                             \
        })

#define SM2_COPY_TO_USER(dest, src, len)                                      \
    (                                                                         \
        {                                                                     \
            int s32Ret = 0;                                                   \
            if (CamOsAccessOk((void __user *)(dest), (len)))                  \
            {                                                                 \
                if (copy_to_user((void *)(dest), (src), (len)))               \
                {                                                             \
                    drv_aesdma_log_debug("copy_to_user failed\n");            \
                    s32Ret = -1;                                              \
                }                                                             \
            }                                                                 \
            else                                                              \
            {                                                                 \
                drv_aesdma_log_debug("copy_to_user failed: cannot access\n"); \
                s32Ret = -1;                                                  \
            }                                                                 \
            s32Ret;                                                           \
        })

/* check big number is zero or not */
int            bignum_iszero(u32 *num, u32 precision);
int            bignum_cmp(u32 *left, u32 *right, u32 precision);
u32            bignum_add(u32 *result, u32 *left, u32 *right, u32 precision);
u32            bignum_sub(u32 *result, u32 *left, u32 *right, u32 precision);
u32            bignum_usub(u32 *result, u32 *left, u32 right, u32 precision);
void           bignum_modadd(u32 *result, u32 *left, u32 *right, u32 *mod, u32 precision);
void           bignum_modsub(u32 *result, u32 *left, u32 *right, u32 *mod, u32 precision);
void           bignum_mod(u32 *result, u32 *left, u32 *mod, u32 precision);
void           bignum_mult(u32 *result, u32 *left, u32 *right, u32 precision);
void           bignum_modbarrett(u32 *result, u32 *product, u32 *mod, u32 *Mu, u32 precision);
void           bignum_modmult(u32 *result, u32 *left, u32 *right, u32 *mod, u32 *Mu, u32 precision);
void           bignum_rshift1(u32 *result, u32 precision);
void           bignum_modinv(u32 *result, u32 *input, u32 *mod, u32 precision);
u32            bignum_randunit(void);
int            bignum_randrange(u32 *pu32Out, u32 *pu32Max, u32 precision);
int            sm2_get_nlen(u32 precision);
void           hash_to_bytes(u32 *pu32Hash, u32 u32HashLen, unsigned char *buf);
void           hash_to_bignum(u32 *pu32Hash, u32 u32HashLen, u32 *num);
void           bignum_to_bytes(u32 *num, u32 precision, unsigned char *buf);
void           bytes_to_bignum(u8 *inbuf, u32 *num, u32 precision);
int            kdf(unsigned char *buf, u64 inbuf_phys, u32 datalen, unsigned char *maskbuf, u32 klen, u8 async);
int            sm2_get_c1(u8 *inbuf, drv_sm2_point *outpoint, u32 precision);
drv_sm2_curve *drv_get_curve(drv_sm2_curve_e ecurve);
u32            drv_hash_manual_run(drv_hash_config *config);

#endif //_DRV_AESDMA_INTERNAL_H_
