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

#include <cam_os_wrapper.h>
#include "hal_aesdma.h"
#include "drv_aesdma_internal.h"
#include "drv_aesdma.h"
// ECC
#define AESDMA_ECC_N_LEN_E_160 (0x4)
#define AESDMA_ECC_N_LEN_E_192 (0x5)
#define AESDMA_ECC_N_LEN_E_224 (0x6)
#define AESDMA_ECC_N_LEN_E_256 (0x7)
#define AESDMA_ECC_N_LEN_E_320 (0x9)
#define AESDMA_ECC_N_LEN_E_384 (0xb)
#define AESDMA_ECC_N_LEN_E_512 (0xf)
#define AESDMA_ECC_N_LEN_E_544 (0x10)

/* check big number is zero or not */
int bignum_iszero(u32 *num, u32 precision)
{
    int i;
    for (i = 0; i < precision; i++)
    {
        if (num[i] != 0)
        {
            return 0;
        }
    }
    return 1;
}

/* compare two big numbers
 * return 1 if left > right, -1 if left < right, 0 if left = right.
 */
int bignum_cmp(u32 *left, u32 *right, u32 precision)
{
    int i;
    for (i = precision - 1; i >= 0; i--)
    {
        if (left[i] > right[i])
        {
            return 1;
        }
        if (left[i] < right[i])
        {
            return -1;
        }
    }
    return 0;
}

/* computes result = left + right, return carry */
u32 bignum_add(u32 *result, u32 *left, u32 *right, u32 precision)
{
    u32 carry = 0;
    int i;

    for (i = 0; i < precision; i++)
    {
        u32 sum;

        sum = left[i] + right[i] + carry;
        if (sum != left[i])
        {
            carry = (sum < left[i]);
        }

        result[i] = sum;
    }

    return carry;
}

/* computes result = left - right, return borrow */
u32 bignum_sub(u32 *result, u32 *left, u32 *right, u32 precision)
{
    u32 borrow = 0;
    int i;

    for (i = 0; i < precision; i++)
    {
        u32 u32_diff;

        u32_diff = left[i] - right[i] - borrow;
        if (u32_diff != left[i])
        {
            borrow = (u32_diff > left[i]);
        }

        result[i] = u32_diff;
    }

    return borrow;
}

/* computes result = left - right(u32 number, not big number), return borrow */
u32 bignum_usub(u32 *result, u32 *left, u32 right, u32 precision)
{
    u32 borrow = right;
    int i;

    for (i = 0; i < precision; i++)
    {
        u32 u32_diff;

        u32_diff = left[i] - borrow;
        if (u32_diff != left[i])
        {
            borrow = (u32_diff > left[i]);
        }

        result[i] = u32_diff;
    }

    return borrow;
}

/* computes result = (left + right) % mod.
 * assumes that left < mod and right < mod, result != mod.
 */
void bignum_modadd(u32 *result, u32 *left, u32 *right, u32 *mod, u32 precision)
{
    u32 carry;

    carry = bignum_add(result, left, right, precision);

    if (carry || bignum_cmp(result, mod, precision) >= 0)
    {
        bignum_sub(result, result, mod, precision);
    }
}

/* computes result = (left - right) % mod.
 * assumes that left < mod and right < mod, result != mod.
 */
void bignum_modsub(u32 *result, u32 *left, u32 *right, u32 *mod, u32 precision)
{
    u32 borrow = bignum_sub(result, left, right, precision);

    /* In this case, p_result == -diff == (max int) - diff.
     * Since -x % d == d - x, we can get the correct result from
     * result + mod (with overflow).
     */
    if (borrow)
    {
        bignum_add(result, result, mod, precision);
    }
}

/* computes result = left % mod.
 * just for left and mod are the same precision, if left's precision is two times of mod's, use
 * bignum_modbarrett instead.
 */
void bignum_mod(u32 *result, u32 *left, u32 *mod, u32 precision)
{
    u32 temp[SM2_MAX_PRECISION];

    CamOsMemset(temp, 0, SM2_MAX_PRECISION * 4);
    CamOsMemcpy(temp, left, precision * 4);

    while (bignum_cmp(temp, mod, precision) >= 0)
    {
        bignum_sub(temp, temp, mod, precision);
    }

    CamOsMemcpy(result, temp, precision * 4);
}

/* computes result = left * right.
 * the result's precision is two times of input's precision.
 */
void bignum_mult(u32 *result, u32 *left, u32 *right, u32 precision)
{
    u64 r01 = 0;
    u32 r2  = 0;
    u32 i, k;

    for (k = 0; k < precision * 2 - 1; k++)
    {
        u32 min;

        if (k < precision)
        {
            min = 0;
        }
        else
        {
            min = (k + 1) - precision;
        }

        for (i = min; i <= k && i < precision; i++)
        {
            u64 product;

            product = (u64)left[i] * (u64)right[k - i];

            r01 = r01 + product;
            r2 += (r01 < product);
        }

        result[k] = (u32)(r01 & 0xFFFFFFFFULL);
        r01       = ((r01 >> 32) & 0xFFFFFFFFULL);
        r01 |= ((u64)r2 << 32);
        r2 = 0;
    }

    result[precision * 2 - 1] = (u32)(r01 & 0xFFFFFFFFULL);
}

/* computes result = product % mod.
 * assume that the product's precision is two times of mod.
 * fast method to do mod for the multiplying result of two big numbers.
 */
void bignum_modbarrett(u32 *result, u32 *product, u32 *mod, u32 *Mu, u32 precision)
{
    int  i = 0;
    u32  q[SM2_MAX_PRECISION * 2];
    u32  r[SM2_MAX_PRECISION * 2];
    u32  temp[SM2_MAX_PRECISION * 2];
    u32 *ptr;
    CamOsMemset(q, 0, SM2_MAX_PRECISION * 2 * 4);
    CamOsMemset(r, 0, SM2_MAX_PRECISION * 2 * 4);

    ptr = product + precision;
    // ecc521 special deal
    if (precision == 17)
    {
        CamOsMemcpy(temp, product, SM2_MAX_PRECISION * 2 * 4);
        for (i = 0; i < 521; i++)
        {
            bignum_rshift1(temp, precision * 2);
        }
        ptr = temp;
    }
    bignum_mult(q, ptr, Mu, precision);
    if (Mu[precision])
    {
        bignum_add(q + precision, q + precision, product + precision, precision);
    }

    ptr = q + precision;
    // ecc521 special deal
    if (precision == 17)
    {
        CamOsMemcpy(temp, q, SM2_MAX_PRECISION * 2 * 4);
        for (i = 0; i < 521; i++)
        {
            bignum_rshift1(temp, precision * 2);
        }
        ptr = temp;
    }

    bignum_mult(r, mod, ptr, precision);
    bignum_sub(r, product, r, precision * 2);
    while (!bignum_iszero(r + precision, precision) || bignum_cmp(r, mod, precision) != -1)
    {
        u32 carry;

        carry = bignum_sub(r, r, mod, precision);
        bignum_usub(r + precision, r + precision, carry, precision);
    }

    CamOsMemcpy(result, r, precision * 4);
}

/* computes result = (left * right) % mod. */
void bignum_modmult(u32 *result, u32 *left, u32 *right, u32 *mod, u32 *Mu, u32 precision)
{
    u32 temp[SM2_MAX_PRECISION * 2];

    CamOsMemset(temp, 0, SM2_MAX_PRECISION * 2 * 4);

    bignum_mult(temp, left, right, precision);
    bignum_modbarrett(result, temp, mod, Mu, precision);
}

/* computes result = (result >> 1). */
void bignum_rshift1(u32 *result, u32 precision)
{
    u32 *pu32_end = result;
    u32  carry    = 0;

    result += precision;

    while (result-- > pu32_end)
    {
        u32 temp = *result;
        *result  = (temp >> 1) | carry;
        carry    = temp << 31;
    }
}

/* computes result = (input ^ -1) % mod
 * See paper "From Euclid's GCD to Montgomery Multiplication to the Great Divide"
 */
void bignum_modinv(u32 *result, u32 *input, u32 *mod, u32 precision)
{
    u32 a[SM2_MAX_PRECISION], b[SM2_MAX_PRECISION];
    u32 u[SM2_MAX_PRECISION], v[SM2_MAX_PRECISION];
    u32 carry;
    int s32_cmp_result;

    if (bignum_iszero(input, precision))
    {
        CamOsMemset(result, 0, precision * 4);
        return;
    }

    CamOsMemcpy(a, input, precision * 4);
    CamOsMemcpy(b, mod, precision * 4);
    CamOsMemset(u, 0, precision * 4);
    CamOsMemset(v, 0, precision * 4);
    u[0] = 1;

    while ((s32_cmp_result = bignum_cmp(a, b, precision)) != 0)
    {
        carry = 0;

        if (BIG_NUM_IS_EVEN(a))
        {
            bignum_rshift1(a, precision);

            if (!BIG_NUM_IS_EVEN(u))
            {
                carry = bignum_add(u, u, mod, precision);
            }

            bignum_rshift1(u, precision);
            if (carry)
            {
                u[precision - 1] |= 0x80000000;
            }
        }
        else if (BIG_NUM_IS_EVEN(b))
        {
            bignum_rshift1(b, precision);

            if (!BIG_NUM_IS_EVEN(v))
            {
                carry = bignum_add(v, v, mod, precision);
            }

            bignum_rshift1(v, precision);
            if (carry)
            {
                v[precision - 1] |= 0x80000000;
            }
        }
        else if (s32_cmp_result > 0)
        {
            bignum_sub(a, a, b, precision);
            bignum_rshift1(a, precision);

            if (bignum_cmp(u, v, precision) < 0)
            {
                bignum_add(u, u, mod, precision);
            }

            bignum_sub(u, u, v, precision);
            if (!BIG_NUM_IS_EVEN(u))
            {
                carry = bignum_add(u, u, mod, precision);
            }

            bignum_rshift1(u, precision);
            if (carry)
            {
                u[precision - 1] |= 0x80000000;
            }
        }
        else
        {
            bignum_sub(b, b, a, precision);
            bignum_rshift1(b, precision);

            if (bignum_cmp(v, u, precision) < 0)
            {
                bignum_add(v, v, mod, precision);
            }

            bignum_sub(v, v, u, precision);
            if (!BIG_NUM_IS_EVEN(v))
            {
                carry = bignum_add(v, v, mod, precision);
            }

            bignum_rshift1(v, precision);
            if (carry)
            {
                v[precision - 1] |= 0x80000000;
            }
        }
    }

    CamOsMemcpy(result, u, precision * 4);
}

/* use HW to rand an u32 value. */
u32 bignum_randunit(void)
{
    u32 temp = 0xFFFFFFFF;
    temp     = ((drv_rng_read() & 0xFFFF) << 16) | (drv_rng_read() & 0xFFFF);
    return temp;
}

/* random a big number in range[1, pu32Max - 1] */
int bignum_randrange(u32 *pu32Out, u32 *pu32Max, u32 precision)
{
    int i = 0;

    do
    {
        for (i = 0; i < precision; i++)
        {
            pu32Out[i] = bignum_randunit();
        }

        // make rand value not greater than pu32Max
        for (i = precision - 1; i >= 0; i--)
        {
            if (pu32Out[i] > pu32Max[i])
            {
                if (pu32Max[i] != 0)
                {
                    pu32Out[i] = pu32Out[i] % pu32Max[i];
                    break;
                }

                pu32Out[i] = 0;
            }
            else if (pu32Out[i] < pu32Max[i])
            {
                break;
            }
        }
    } while (bignum_iszero(pu32Out, precision) || bignum_cmp(pu32Out, pu32Max, precision) >= 0);

    return 0;
}

int sm2_get_nlen(u32 precision)
{
    switch (precision)
    {
        case 5:
            return AESDMA_ECC_N_LEN_E_160;
        case 6:
            return AESDMA_ECC_N_LEN_E_192;
        case 7:
            return AESDMA_ECC_N_LEN_E_224;
        case 8:
            return AESDMA_ECC_N_LEN_E_256;
        case 10:
            return AESDMA_ECC_N_LEN_E_320;
        case 12:
            return AESDMA_ECC_N_LEN_E_384;
        case 16:
            return AESDMA_ECC_N_LEN_E_512;
        case 17:
            return AESDMA_ECC_N_LEN_E_544;
        default:
            return 0;
    }

    return 0;
}

void hash_to_bytes(u32 *pu32Hash, u32 u32HashLen, unsigned char *buf)
{
    int i;
    u8 *pu8_temp = (u8 *)pu32Hash;
    for (i = 0; i < u32HashLen * 4; i++)
    {
        buf[i] = pu8_temp[i];
    }
}

void hash_to_bignum(u32 *pu32Hash, u32 u32HashLen, u32 *num)
{
    int i, j;
    u8 *pu8_temp = (u8 *)pu32Hash;
    for (i = 0, j = u32HashLen - 1; i < u32HashLen * 4; i += 4, j--)
    {
        num[j] = ((pu8_temp[i + 0]) << 24);
        num[j] |= ((pu8_temp[i + 1]) << 16);
        num[j] |= ((pu8_temp[i + 2]) << 8);
        num[j] |= ((pu8_temp[i + 3]) << 0);
    }
}

void bignum_to_bytes(u32 *num, u32 precision, unsigned char *buf)
{
    int i, j;
    for (i = precision - 1, j = 0; i >= 0; i--, j += 4)
    {
        *(buf + j + 0) = ((num[i] >> 24) & 0xFF);
        *(buf + j + 1) = ((num[i] >> 16) & 0xFF);
        *(buf + j + 2) = ((num[i] >> 8) & 0xFF);
        *(buf + j + 3) = ((num[i] >> 0) & 0xFF);
    }
}

void bytes_to_bignum(u8 *inbuf, u32 *num, u32 precision)
{
    int i, j;
    u32 temp;
    for (i = 0, j = precision - 1; i < precision * 4; i += 4, j--)
    {
        temp = ((inbuf[i + 0] & 0xFF) << 24);
        temp |= ((inbuf[i + 1] & 0xFF) << 16);
        temp |= ((inbuf[i + 2] & 0xFF) << 8);
        temp |= ((inbuf[i + 3] & 0xFF) << 0);
        num[j] = temp;
    }
}

/* KDF function use in SM2 encrypt/decrypt. */
int kdf(unsigned char *buf, u64 inbuf_phys, u32 datalen, unsigned char *maskbuf, u32 klen, u8 async)
{
    u32             counter  = 1;
    u32             groupnum = ((klen + (DRV_HASH_DIGEST_SIZE_SM3 - 1)) / DRV_HASH_DIGEST_SIZE_SM3);
    int             i;
    u32             leftlen                              = klen;
    u32             offset                               = 0;
    u32             copysize                             = 0;
    u8              sm3_digest[DRV_HASH_DIGEST_SIZE_MAX] = {0};
    drv_hash_config sm3_config                           = {0};
    sm3_config.alg_type                                  = DRV_HASH_ALG_TYPE_SM3;
    sm3_config.work_mode                                 = DRV_HASH_WORK_MODE_AUTO;
    sm3_config.async                                     = async;
    for (i = 0; i < groupnum; i++)
    {
        // copy counter to last 4 byte
        buf[datalen]        = (counter >> 24) & 0xFF;
        buf[datalen + 1]    = (counter >> 16) & 0xFF;
        buf[datalen + 2]    = (counter >> 8) & 0xFF;
        buf[datalen + 3]    = (counter >> 0) & 0xFF;
        sm3_config.src_phys = inbuf_phys;
        sm3_config.src_virt = buf;
        sm3_config.digest   = sm3_digest;
        sm3_config.len      = datalen + 4;
        drv_hash_run(&sm3_config);
        copysize = ((leftlen < DRV_HASH_DIGEST_SIZE_SM3) ? leftlen : DRV_HASH_DIGEST_SIZE_SM3);
        CamOsMemcpy(maskbuf + offset, sm3_digest, copysize);
        offset += copysize;
        leftlen -= copysize;
        counter++;
    }
    return 0;
}

int sm2_get_c1(u8 *inbuf, drv_sm2_point *outpoint, u32 precision)
{
    bytes_to_bignum(inbuf, outpoint->X, precision);
    bytes_to_bignum(inbuf + precision * 4, outpoint->Y, precision);
    return 0;
}
