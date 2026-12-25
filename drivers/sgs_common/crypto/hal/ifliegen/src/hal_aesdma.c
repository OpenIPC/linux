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

#include "hal_aesdma.h"
#ifndef __UBOOT__
#include "ms_platform.h"
#endif

#define RIU   ((u16 volatile *)CONFIG_RIU_BASE_ADDRESS)
#define RIU8  ((u8 volatile *)CONFIG_RIU_BASE_ADDRESS)
#define RIU32 ((u32 volatile *)CONFIG_RIU_BASE_ADDRESS)

/* HASH ENGINE */
#define SHA_CTRL_SHA_CLR           (0x0040)
#define SHA_CTRL_SHA_MSG_BLOCK_NUM (0x0001)
#define SHA_CTRL_SHA_FIRE_ONCE     (0x0001)
#define SHA_CTRL_SHA_READY         (0x0001)
#define SHA_CTRL_SHA_RST           (0x0080)
#define SHA_CTRL_SHA_BUSY          (0x0002)
#define SHA_CTRL_WORK_MODE_MANUAL  (0x4000)
#define SHA_CTRL_SHA_INIT_HASH     (0x2000)
#define SHA_CTRL_SHA_SRC_IMI       (0x0040)
#define SHA_INT_CLR                (0x0040)
#define SHA_CTRL_SHA_SEL_SHA256    (0x0200)

#ifdef SUPPORT_DRV_AESDMA_SM
#define SHA_CTRL_SEL_SM3 (0x0008)
#endif /* SUPPORT_DRV_AESDMA_SM */

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
#define SHA_CTRL_SEL_SHA384     (0x0003)
#define SHA_CTRL_SEL_SHA512     (0x0001)
#define SHA_CTRL_SEL_SHA512_256 (0x0005)
#define SHA_CTRL_SEL_SHA512_224 (0x0007)
#define SHA_CTRL_SHA_READ_LOW   (0x8000)
#endif /* SUPPORT_DRV_AESDMA_SHA2_512 */

/* RSA ENGINE */
#define RSA_INT_CLR                      (0x0002)
#define RSA_CTRL_RSA_RST                 (0x0001)
#define RSA_IND32_START                  (0x0001)
#define RSA_IND32_CTRL_DIRECTION_WRITE   (0x0002)
#define RSA_IND32_CTRL_ADDR_AUTO_INC     (0x0004)
#define RSA_IND32_CTRL_ACCESS_AUTO_START (0x0008)
#define RSA_EXP_START                    (0x0001)
#define RSA_STATUS_RSA_BUSY              (0x0001)
#define RSA_STATUS_RSA_DONE              (0x0002)
#define RSA_SEL_HW_KEY                   (0x0002)
#define RSA_SEL_PUBLIC_KEY               (0x0004)

#ifdef SUPPORT_DRV_AESDMA_SM
#define ECC_MODE_POINT_MULT         (0x0004)
#define ECC_MODE_POINT_MULT_AND_ADD (0x0005)
#define ECC_MODE_POINT_VERIFY       (0x0006)
#endif /* SUPPORT_DRV_AESDMA_SM */

/* AES ENGINE */
#define AESDMA_CTRL_FILE_ST        (0x0001)
#define AESDMA_CTRL_FOUT_EN        (0x0100)
#define AESDMA_CTRL_CBC_MODE       (0x2000)
#define AESDMA_CTRL_CIPHER_DECRYPT (0x0200)
#define AESDMA_CTRL_AES_EN         (0x0100)
#define AESDMA_CTRL_DES_EN         (0x0004)
#define AESDMA_CTRL_TDES_EN        (0x0008)
#define AESDMA_CTRL_SM4_EN         (0x0100)
#define AESDMA_CTRL_CHAINMODE_ECB  (0x0000)
#define AESDMA_CTRL_CHAINMODE_CTR  (0x1000)
#define AESDMA_CTRL_CHAINMODE_CBC  (0x2000)
#define AESDMA_CTRL_DMA_DONE       (0x0001)
#define AESDMA_CTRL_SCA_RNG_DONE   (0x0001)
#define AESDMA_CTRL_SW_RST         (0x8000)
#define AESDMA_INT_CLR             (0x0001)
#define AESDMA_KEY_LEN_128         (0x0000)
#define AESDMA_KEY_LEN_192         (0x1000)
#define AESDMA_KEY_LEN_256         (0x2000)
#define AESDMA_KEY_LEN_MASK        (0x3000)

/* RNG */
#define HAL_RNG_READY (1 << 15)

#define DUMMY_CNT_RST    1
#define DUMMY_CNT_COMMON 6

static __attribute__((optimize("O0"))) u16 hal_aesdma_dummy_read(u16 u16_offset, u8 dummy)
{
    u8  c;
    u16 data = 0;

    for (c = 0; dummy > c; c++)
    {
        data = RIU[(RSA_BASE_ADDR + (u16_offset << 1))];
    }

    return data;
}

//***********************************************************************************************************
// Aesdma Feature
//***********************************************************************************************************
#ifdef SUPPORT_DRV_AESDMA_MCG
void hal_aesdma_mcg_init(int enable)
{
    if (enable)
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] | (1U << 1); // AES/DMA
        RIU[(AESDMA_BASE_ADDR + (0x07 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x07 << 1))] | (1U << 4); // SHA
        RIU[(AESDMA_BASE_ADDR + (0x28 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x28 << 1))] | (1U << 6); // RSA
    }
    else
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] & ~(1U << 1); // AES/DMA
        RIU[(AESDMA_BASE_ADDR + (0x07 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x07 << 1))] & ~(1U << 4); // SHA
        RIU[(AESDMA_BASE_ADDR + (0x28 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x28 << 1))] & ~(1U << 6); // RSA
    }
}

u16 hal_aesdma_get_mcg_init(void)
{
    return ((RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] & (1U << 1)) && (RIU[(AESDMA_BASE_ADDR + (0x07 << 1))] & (1U << 4))
            && (RIU[(AESDMA_BASE_ADDR + (0x28 << 1))] & (1U << 6)));
}
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
void hal_aesdma_pa_init(int enable)
{
    if (enable)
    {
        RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] = RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] | (1U << 0); // AES/DMA
        RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] = RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] | (1U << 1); // AES/DMA
    }
    else
    {
        RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] = RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] & ~(1U << 0); // AES/DMA
        RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] = RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] & ~(1U << 1); // AES/DMA
    }
}

u16 hal_aesdma_get_pa_init(void)
{
    return (RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] & (1U << 0) && RIU[(AESDMA2_BASE_ADDR + (0x21 << 1))] & (1U << 1));
}
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_AESDMA_SCA
void hal_aesdma_sca_init(int enable)
{
    if (enable)
    {
        // Enable sca function used with default value
        RIU[(AESDMA2_BASE_ADDR + (0x20 << 1))] = 0x4021;
    }
    else
    {
        // Disable sca function
        RIU[(AESDMA2_BASE_ADDR + (0x20 << 1))] = 0x8300;
    }
}

u16 hal_aesdma_get_sca_init(void)
{
    return ((RIU[(AESDMA2_BASE_ADDR + (0x20 << 1))] & 0x4021) == 0x4021);
}

u16 hal_aesdma_sca_rng_done(void)
{
    return (RIU[(AESDMA2_BASE_ADDR + (0x24 << 1))] & AESDMA_CTRL_SCA_RNG_DONE) == AESDMA_CTRL_SCA_RNG_DONE;
}

u16 hal_aesdma_polling_sca_rng(void)
{
    int i = 0;
    while (!hal_aesdma_sca_rng_done() && (i <= 25))
    {
        i++;
        hal_aesdma_dummy_read(0x50, DUMMY_CNT_COMMON);
    }
    if (hal_aesdma_sca_rng_done())
    {
        return DRV_AESDMA_SUCCESS;
    }
    else
    {
        return DRV_AESDMA_FAIL;
    }
}

void hal_aesdma_regenerate_sca_rng(void)
{
    unsigned int mcg_init_status = 0;

#ifdef SUPPORT_DRV_AESDMA_MCG
    mcg_init_status = RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] & (1U << 1);
    if (mcg_init_status != 0)
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] & ~(1U << 1); // AES/DMA mcg->0;
    }
#endif /* SUPPORT_DRV_AESDMA_MCG */

    RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] & (~AESDMA_CTRL_AES_EN);
    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] | (AESDMA_CTRL_SW_RST);
    // reset done bit 7f[4], wait for aes reset done
    while ((RIU[(AESDMA_BASE_ADDR + (0x7f << 1))] & 0x10) != 0x10)
    {
        ;
    }
    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] & (~AESDMA_CTRL_SW_RST);
    RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] | (AESDMA_CTRL_AES_EN);

    while (!hal_aesdma_sca_rng_done())
    {
        ;
    }

#ifdef SUPPORT_DRV_AESDMA_MCG
    if (mcg_init_status != 0)
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] | (1U << 1); // AES/DMA mcg->1;
    }
#endif /* SUPPORT_DRV_AESDMA_MCG */

    (void)mcg_init_status;
}
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
void hal_skcipher_set_multi_round(u8 u8_mround)
{
    RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] =
        (RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] & (~(0x3 << 14))) | ((u8_mround & 0x3) << 14);
}

u16 hal_skcipher_get_multi_round(void)
{
    return ((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] & 0xC000) >> 14);
}
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

//***********************************************************************************************************
// Skcipher
//***********************************************************************************************************
void hal_skcipher_set_int_enable(u8 enable)
{
    if (enable)
    {
        RIU[(AESDMA_BASE_ADDR + (0x5e << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x5e << 1))]) | (1 << 7));
    }
    else
    {
        RIU[(AESDMA_BASE_ADDR + (0x5e << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x5e << 1))]) & ~(1 << 7));
    }
}

void hal_skcipher_set_xiu_length(u64 u64_size)
{
    unsigned int value;
    value = (RIU[(AESDMA_BASE_ADDR + (0x5A << 1))]) & 0xF0FF;

    // AESDMA XIU length (byte):54~55
    RIU[(AESDMA_BASE_ADDR + (0x54 << 1))] = (u16)((0x0000ffff) & (u64_size));
    RIU[(AESDMA_BASE_ADDR + (0x55 << 1))] = (u16)(((0xffff0000) & (u64_size)) >> 16);
    RIU[(AESDMA_BASE_ADDR + (0x5A << 1))] = value | ((((u64_size) >> 32) & 0xf) << 8);
}

u16 hal_skcipher_set_op_dir(drv_skcipher_op_dir op_dir)
{
    switch (op_dir)
    {
        case DRV_SKCIPHER_OP_DIR_ENCRYPT:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] =
                ((RIU[(AESDMA_BASE_ADDR + (0x51 << 1))]) & (~AESDMA_CTRL_CIPHER_DECRYPT));
            break;

        case DRV_SKCIPHER_OP_DIR_DECRYPT:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] =
                ((RIU[(AESDMA_BASE_ADDR + (0x51 << 1))]) | (AESDMA_CTRL_CIPHER_DECRYPT));
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

u16 hal_skcipher_set_alg_type(drv_skcipher_alg_type alg_type)
{
    switch (alg_type)
    {
        case DRV_SKCIPHER_ALG_TYPE_AES:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x51 << 1))]) | AESDMA_CTRL_AES_EN);
            break;
        case DRV_SKCIPHER_ALG_TYPE_DES:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x51 << 1))]) | AESDMA_CTRL_DES_EN);
            break;
        case DRV_SKCIPHER_ALG_TYPE_TDES:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x51 << 1))]) | AESDMA_CTRL_TDES_EN);
            break;
        case DRV_SKCIPHER_ALG_TYPE_SM4:
            RIU[(AESDMA_BASE_ADDR + (0x5d << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x5d << 1))]) | AESDMA_CTRL_SM4_EN);
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

void hal_skcipher_file_out_enable(u8 enable)
{
    if (enable == 1)
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x50 << 1))]) | AESDMA_CTRL_FOUT_EN);
        /*MCM*/
        // RIU[(AESDMA_BASE_ADDR+(0x50<<1))]= ((RIU[(AESDMA_BASE_ADDR+(0x50<<1))]) | 0x1000);
        // RIU[(AESDMA_BASE_ADDR+(0x77<<1))]= ((RIU[(AESDMA_BASE_ADDR+(0x77<<1))]) | 0x003F);
    }
    else
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x50 << 1))]) & (~AESDMA_CTRL_FOUT_EN));
    }
}

void hal_skcipher_set_filein_addr(u64 u64_addr)
{
    unsigned int value;
    value = (RIU[(AESDMA_BASE_ADDR + (0x5A << 1))]) & 0xFFF0;
    // u64_addr = u64_addr & (~0xF0000000); //mask bit to avoid MIU/IMI wrap

    // SHA_SetLength:5c~5d(sha_message_length)
    RIU[(AESDMA_BASE_ADDR + (0x52 << 1))] = (u16)((0x0000ffff) & (u64_addr));
    RIU[(AESDMA_BASE_ADDR + (0x53 << 1))] = (u16)(((0xffff0000) & (u64_addr)) >> 16);
    RIU[(AESDMA_BASE_ADDR + (0x5A << 1))] = value | (((u64_addr) >> 32) & 0xf);
}

void hal_skcipher_set_fileout_addr(u64 u64_addr, u32 u32_size)
{
    unsigned int value1, value2;

    value1 = (RIU[(AESDMA_BASE_ADDR + (0x5B << 1))]) & 0xFFF0;
    // u64_addr = u64_addr & (~0xF0000000); //mask bit to avoid MIU/IMI wrap

    // SHA_SetLength:5c~5d(sha_message_length)
    RIU[(AESDMA_BASE_ADDR + (0x56 << 1))] = (u16)((0x0000ffff) & (u64_addr));
    RIU[(AESDMA_BASE_ADDR + (0x57 << 1))] = (u16)(((0xffff0000) & (u64_addr)) >> 16);
    RIU[(AESDMA_BASE_ADDR + (0x5B << 1))] = value1 | (((u64_addr) >> 32) & 0xf);

    value2                                = (RIU[(AESDMA_BASE_ADDR + (0x5B << 1))]) & 0xF0FF;
    RIU[(AESDMA_BASE_ADDR + (0x58 << 1))] = (u16)((0x0000ffff) & (u64_addr + u32_size - 1));
    RIU[(AESDMA_BASE_ADDR + (0x59 << 1))] = (u16)(((0xffff0000) & (u64_addr + u32_size - 1)) >> 16);
    RIU[(AESDMA_BASE_ADDR + (0x5B << 1))] = value2 | ((((u64_addr) >> 32) & 0xf) << 8);
}

void hal_skcipher_set_cipher_key(u16 *pu16_key, u32 u32_len)
{
    int i;

    RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))]) & (~0x800));

    for (i = 0; i < 8; i++)
    {
        RIU[(AESDMA_BASE_ADDR + ((0x67 - i) << 1))] = ((pu16_key[i] & 0x00FF) << 8) | ((pu16_key[i] & 0xFF00) >> 8);
    }

    if (u32_len == DRV_SKCIPHER_KEY_LEN_192)
    {
        RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))]) | (0x800));
        for (i = 0; i < 4; i++)
        {
            RIU[(AESDMA_BASE_ADDR + ((0x67 - i) << 1))] =
                ((pu16_key[i + 8] & 0x00FF) << 8) | ((pu16_key[i + 8] & 0xFF00) >> 8);
        }
        for (i = 4; i < 8; i++)
        {
            RIU[(AESDMA_BASE_ADDR + ((0x67 - i) << 1))] = 0;
        }
    }
    else if (u32_len == DRV_SKCIPHER_KEY_LEN_256)
    {
        RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))]) | (0x800));
        for (i = 0; i < 8; i++)
        {
            RIU[(AESDMA_BASE_ADDR + ((0x67 - i) << 1))] =
                ((pu16_key[i + 8] & 0x00FF) << 8) | ((pu16_key[i + 8] & 0xFF00) >> 8);
        }
    }
}

void hal_skcipher_set_iv(u16 *pu16_IV)
{
    int i;

    for (i = 0; i < 8; i++)
    {
        RIU[(AESDMA_BASE_ADDR + ((0x6F - i) << 1))] = ((pu16_IV[i] & 0x00FF) << 8) | ((pu16_IV[i] & 0xFF00) >> 8);
    }
}

void hal_skcipher_reset(void)
{
    int i;

    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x52 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x53 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x54 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x55 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x56 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x57 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x58 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x59 << 1))] = 0;
    RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))]) & (0x3 << 14));
    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x79 << 1))]) & (~(0x7 << 5 | 0x1 << 10)));
    RIU[(AESDMA_BASE_ADDR + (0x5d << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x5d << 1))]) & (~(0x1 << 5 | 0x1 << 4)));
    RIU[(AESDMA_BASE_ADDR + (0x5d << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x5d << 1))]) & (~(AESDMA_CTRL_SM4_EN)));
    RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))]) & (~(AESDMA_KEY_LEN_MASK)));

    for (i = 0; i < 8; i++)
    {
        RIU[(AESDMA_BASE_ADDR + ((0x67 - i) << 1))] = 0;
    }
    for (i = 0; i < 8; i++)
    {
        RIU[(AESDMA_BASE_ADDR + ((0x6F - i) << 1))] = 0;
    }
    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] | (AESDMA_CTRL_SW_RST);
    hal_aesdma_dummy_read(0x79, DUMMY_CNT_RST);
    // reset done bit 7f[4], wait for aes reset done
    while ((RIU[(AESDMA_BASE_ADDR + (0x7f << 1))] & 0x10) != 0x10)
    {
        ;
    }
    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] = RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] & (~AESDMA_CTRL_SW_RST);
}

void hal_skcipher_start(u8 u8_start)
{
    int i = 0;
    // AESDMA file start
    if (u8_start == 1)
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x50 << 1))]) | (AESDMA_CTRL_FILE_ST));
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x50 << 1))]) & (~AESDMA_CTRL_FILE_ST));
    }
    else
    {
        RIU[(AESDMA_BASE_ADDR + (0x50 << 1))] = ((RIU[(AESDMA_BASE_ADDR + (0x50 << 1))]) & (~AESDMA_CTRL_FILE_ST));
    }
    /*
     * Phenomena: when open AESDMA MCG or miupll clk too low(200M). sm4 will failure of probability
     * rootcause: After mcg is enabled and sm4 is enabled, wait for dma_done after the internal dma clk starts
     * patch: Polling AESDMA Done and Waiting time for reading the register five times
     */
    while (hal_skcipher_done() && (i <= 25))
    {
        i++;
        hal_aesdma_dummy_read(0x50, DUMMY_CNT_COMMON);
    }
}

u16 hal_skcipher_get_status(void)
{
    return RIU[(AESDMA_BASE_ADDR + (0x7F << 1))];
}

u16 hal_skcipher_set_op_mode(drv_skcipher_op_mode op_mode)
{
    switch (op_mode)
    {
        case DRV_SKCIPHER_OP_MODE_ECB:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] =
                (RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] & (~(0x7000))) | AESDMA_CTRL_CHAINMODE_ECB;
            break;
        case DRV_SKCIPHER_OP_MODE_CBC:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] =
                (RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] & (~(0x7000))) | AESDMA_CTRL_CHAINMODE_CBC;
            break;
        case DRV_SKCIPHER_OP_MODE_CTR:
            RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] =
                (RIU[(AESDMA_BASE_ADDR + (0x51 << 1))] & (~(0x7000))) | AESDMA_CTRL_CHAINMODE_CTR;
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

u16 hal_skcipher_set_key_sel(drv_skcipher_key_sel key_sel)
{
    // key_sel mapping
    u16 reg_val = 0;
    switch (key_sel)
    {
        case DRV_SKCIPHER_KEY_SEL_SW:
            reg_val = 0;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_1:
            reg_val = 1 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_2:
            reg_val = 2 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_3:
            reg_val = 3 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_4:
            reg_val = 4 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_5:
            reg_val = 5 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_6:
            reg_val = 6 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_7:
            reg_val = 7 << 5;
            break;
        case DRV_SKCIPHER_KEY_SEL_HW_8:
            reg_val = 1 << 10;
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    RIU[(AESDMA_BASE_ADDR + (0x79 << 1))] =
        (((RIU[(AESDMA_BASE_ADDR + (0x79 << 1))]) & (~(0x7 << 5 | 0x1 << 10))) | reg_val);

    return DRV_AESDMA_SUCCESS;
}

u16 hal_skcipher_set_key_len(drv_skcipher_key_len key_len)
{
    u16 reg_val = 0;
    switch (key_len)
    {
        case DRV_SKCIPHER_KEY_LEN_64:
        case DRV_SKCIPHER_KEY_LEN_128:
            reg_val = AESDMA_KEY_LEN_128;
            break;
        case DRV_SKCIPHER_KEY_LEN_192:
            reg_val = AESDMA_KEY_LEN_192;
            break;
        case DRV_SKCIPHER_KEY_LEN_256:
            reg_val = AESDMA_KEY_LEN_256;
            break;
        default:
            return DRV_AESDMA_FAIL;
            break;
    }
    RIU[(AESDMA_BASE_ADDR + (0x77 << 1))] =
        (((RIU[(AESDMA_BASE_ADDR + (0x77 << 1))]) & ~AESDMA_KEY_LEN_MASK) | reg_val);

    return DRV_AESDMA_SUCCESS;
}

u16 hal_skcipher_done(void)
{
    return (hal_skcipher_get_status() & AESDMA_CTRL_DMA_DONE) == AESDMA_CTRL_DMA_DONE;
}

void hal_skcipher_clear_int(void)
{
    // RSA interrupt clear
    RIU[(RSA_BASE_ADDR + (0x5e << 1))] = ((RIU[(RSA_BASE_ADDR + (0x5e << 1))]) | (AESDMA_INT_CLR));
    RIU[(RSA_BASE_ADDR + (0x5e << 1))] = ((RIU[(RSA_BASE_ADDR + (0x5e << 1))]) & ~(AESDMA_INT_CLR));
}

//***********************************************************************************************************
// Hash
//***********************************************************************************************************

void hal_hash_set_address(u64 u64_addr)
{
    u32 value;
    /**/
    // u64_addr = u64_addr & (~0xF0000000); //mask bit to avoid MIU/IMI wrap

    RIU[(SHA_BASE_ADDR + (0x0E << 1))] = 0x80;

    value = (RIU[(SHA_BASE_ADDR + (0x0E << 1))]) & 0xF0FF;

    // SHA_SetLength:5c~5d(sha_message_length)
    RIU[(SHA_BASE_ADDR + (0x0A << 1))] = (u16)((0x0000ffff) & (u64_addr));
    RIU[(SHA_BASE_ADDR + (0x0B << 1))] = (u16)(((0xffff0000) & (u64_addr)) >> 16);
    RIU[(SHA_BASE_ADDR + (0x0E << 1))] = (u16)(value | ((((u64_addr) >> 32) & 0xf) << 8));

    // Bypass scatter & gather address
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (1 << 11));
}

void hal_hash_set_length(u32 u32_size)
{
    // SHA_SetLength:5c~5d(sha_message_length)
    RIU[(SHA_BASE_ADDR + (0x0C << 1))] = (u16)((0x0000ffff) & (u32_size));
    RIU[(SHA_BASE_ADDR + (0x0D << 1))] = (u16)(((0xffff0000) & (u32_size)) >> 16);
}

u16 hal_hash_get_status(void)
{
    return RIU[(SHA_BASE_ADDR + (0x0F << 1))];
}

void hal_hash_clear_reset(void)
{
    // clear alg_type setting
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_SHA_SEL_SHA256));

#ifdef SUPPORT_DRV_AESDMA_SM
    RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (~SHA_CTRL_SEL_SM3));
#endif /* SUPPORT_DRV_AESDMA_SM */

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (~SHA_CTRL_SEL_SHA512_224));
    RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (~SHA_CTRL_SHA_READ_LOW));
#endif /* SUPPORT_DRV_AESDMA_SHA2_512 */

    // Set "1" to idle state after reg_read_sha_ready = 1
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_SHA_FIRE_ONCE));
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_SHA_CLR));
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (SHA_CTRL_SHA_CLR));

    RIU[(SHA_BASE_ADDR + (0x0F << 1))] = ((RIU[(SHA_BASE_ADDR + (0x0F << 1))]) & (~SHA_CTRL_SHA_BUSY));
    // SHA_Reset
    RIU[SHA_BASE_ADDR + (0x08 << 1)] = (RIU[SHA_BASE_ADDR + (0x08 << 1)] | (SHA_CTRL_SHA_RST));
    hal_aesdma_dummy_read(0x08, DUMMY_CNT_RST);
    RIU[SHA_BASE_ADDR + (0x08 << 1)] = (RIU[SHA_BASE_ADDR + (0x08 << 1)] & (~SHA_CTRL_SHA_RST));
    hal_aesdma_dummy_read(0x08, DUMMY_CNT_RST);

    // Clear reg_dma4_ctrl_s
    RIU[SHA_BASE_ADDR + (0x5d << 1)] = (RIU[SHA_BASE_ADDR + (0x5d << 1)] & (~SHA_CTRL_SHA_SRC_IMI));

    // clear manual mode bit
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_WORK_MODE_MANUAL));

    // clear init hash mode bit
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_SHA_INIT_HASH));
}

void hal_hash_start(void)
{
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (SHA_CTRL_SHA_FIRE_ONCE));
}

void hal_hash_read_out(u32 *pu32_buf)
{
    u32 index;

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    drv_hash_alg_type alg_type;

    alg_type = hal_hash_get_alg_type();
    if (alg_type == DRV_HASH_ALG_TYPE_SHA512 || alg_type == DRV_HASH_ALG_TYPE_SHA384
        || alg_type == DRV_HASH_ALG_TYPE_SHA512_256 || alg_type == DRV_HASH_ALG_TYPE_SHA512_224)
    {
        RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SHA_READ_LOW));
        for (index = 0; index < 16; index++)
        {
            *((u16 *)pu32_buf + index) = RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)];
        }
        RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (~SHA_CTRL_SHA_READ_LOW));
        for (index = 0; index < 16; index++)
        {
            *((u16 *)pu32_buf + index + 16) = RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)];
        }
    }
    else
    {
        for (index = 0; index < 16; index++)
        {
            *((u16 *)pu32_buf + index + 16) = RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)];
        }
    }
#else
    for (index = 0; index < 16; index++)
    {
        *((u16 *)pu32_buf + index) = RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)];
    }
#endif /* SUPPORT_DRV_AESDMA_SHA2_512 */
}

void hal_hash_set_init_hash_mode(u8 u8_mode)
{
    if (u8_mode)
    {
        RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (SHA_CTRL_SHA_INIT_HASH));
    }
    else
    {
        RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_SHA_INIT_HASH));
    }
}

void hal_hash_write_init_value(u32 *pu32_buf)
{
    u32 index;

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    drv_hash_alg_type alg_type;

    alg_type = hal_hash_get_alg_type();
    if (alg_type == DRV_HASH_ALG_TYPE_SHA512 || alg_type == DRV_HASH_ALG_TYPE_SHA384
        || alg_type == DRV_HASH_ALG_TYPE_SHA512_256 || alg_type == DRV_HASH_ALG_TYPE_SHA512_224)
    {
        RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SHA_READ_LOW));
        for (index = 0; index < 16; index++)
        {
            RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)] = *((u16 *)pu32_buf + index);
            hal_aesdma_dummy_read(0x10, 1);
        }
        RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (~SHA_CTRL_SHA_READ_LOW));
        for (index = 0; index < 16; index++)
        {
            RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)] = *((u16 *)pu32_buf + index + 16);
            hal_aesdma_dummy_read(0x10, 1);
        }
    }
    else
    {
        for (index = 0; index < 16; index++)
        {
            RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)] = *((u16 *)pu32_buf + index + 16);
            hal_aesdma_dummy_read(0x10, 1);
        }
    }
#else
    for (index = 0; index < 16; index++)
    {
        RIU[(SHA_BASE_ADDR + (0x10 << 1) + index * 2)] = *((u16 *)pu32_buf + index);
        hal_aesdma_dummy_read(0x10, 1);
    }
#endif /* SUPPORT_DRV_AESDMA_SHA2_512 */
}

u32 hal_hash_read_word_cnt(void)
{
    return RIU[(SHA_BASE_ADDR + (0x2E << 1))] | (RIU[(SHA_BASE_ADDR + (0x2F << 1))] << 16);
}

void hal_hash_write_word_cnt(u32 u32_count)
{
    RIU[(SHA_BASE_ADDR + (0x2E << 1))] = (u16)(u32_count & 0xFFFF);
    RIU[(SHA_BASE_ADDR + (0x2F << 1))] = (u16)(u32_count >> 16);
}

u8 hal_hash_set_alg_type(drv_hash_alg_type alg_type)
{
    switch (alg_type)
    {
        case DRV_HASH_ALG_TYPE_SHA1:
            RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_SHA_SEL_SHA256));
            break;
        case DRV_HASH_ALG_TYPE_SHA256:
            RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (SHA_CTRL_SHA_SEL_SHA256));
            break;

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
        case DRV_HASH_ALG_TYPE_SHA384:
            RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SEL_SHA384));
            break;
        case DRV_HASH_ALG_TYPE_SHA512:
            RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SEL_SHA512));
            break;
        case DRV_HASH_ALG_TYPE_SHA512_256:
            RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SEL_SHA512_256));
            break;
        case DRV_HASH_ALG_TYPE_SHA512_224:
            RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SEL_SHA512_224));
            break;
#endif /* SUPPORT_DRV_AESDMA_SHA2_512 */

#ifdef SUPPORT_DRV_AESDMA_SM
        case DRV_HASH_ALG_TYPE_SM3:
            RIU[(SHA_BASE_ADDR + (0x07 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) | (SHA_CTRL_SEL_SM3));
            break;
#endif /* SUPPORT_DRV_AESDMA_SM */

        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

u8 hal_hash_get_alg_type(void)
{
    u8 alg_type;

    if (((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (SHA_CTRL_SHA_SEL_SHA256)) == SHA_CTRL_SHA_SEL_SHA256)
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA256;
    }
#ifdef SHA_CTRL_SEL_SM3
    else if (((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (SHA_CTRL_SEL_SM3)) == SHA_CTRL_SEL_SM3)
    {
        alg_type = DRV_HASH_ALG_TYPE_SM3;
    }
#endif /* SHA_CTRL_SEL_SM3 */

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    else if (((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (SHA_CTRL_SEL_SHA512_224)) == SHA_CTRL_SEL_SHA512_224)
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA512_224;
    }
    else if (((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (SHA_CTRL_SEL_SHA512_256)) == SHA_CTRL_SEL_SHA512_256)
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA512_256;
    }
    else if (((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (SHA_CTRL_SEL_SHA512)) == SHA_CTRL_SEL_SHA512)
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA512;
    }
    else if (((RIU[(SHA_BASE_ADDR + (0x07 << 1))]) & (SHA_CTRL_SEL_SHA384)) == SHA_CTRL_SEL_SHA384)
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA384;
    }
#endif /* SUPPORT_DRV_AESDMA_SHA2_512 */

    else if (((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (SHA_CTRL_SHA_SEL_SHA256)) == 0)
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA1;
    }
    else
    {
        alg_type = DRV_HASH_ALG_TYPE_SHA1;
    }

    return alg_type;
}

u8 hal_hash_set_work_mode(drv_hash_work_mode work_mode)
{
    switch (work_mode)
    {
        case DRV_HASH_WORK_MODE_AUTO:
            RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~SHA_CTRL_WORK_MODE_MANUAL));
            break;
        case DRV_HASH_WORK_MODE_MANUAL:
            RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (SHA_CTRL_WORK_MODE_MANUAL));
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

u8 hal_hash_done(void)
{
    return (hal_hash_get_status() & SHA_CTRL_SHA_READY) == SHA_CTRL_SHA_READY;
}

void hal_hash_set_int_enable(u8 enable)
{
    if (enable)
    {
        RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (1 << 8));
    }
    else
    {
        RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & ~(1 << 8));
    }
}

void hal_hash_clear_int(void)
{
    // RSA interrupt clear
    RIU[(RSA_BASE_ADDR + (0x8 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x8 << 1))]) & ~(SHA_INT_CLR));
    hal_aesdma_dummy_read(0x08, DUMMY_CNT_RST);
    RIU[(RSA_BASE_ADDR + (0x8 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x8 << 1))]) | (SHA_INT_CLR));
    hal_aesdma_dummy_read(0x08, DUMMY_CNT_RST);
}

u8 hal_hash_busy(void)
{
    return (hal_hash_get_status() & SHA_CTRL_SHA_BUSY) == SHA_CTRL_SHA_BUSY;
}

//***********************************************************************************************************
// Akcipher
//***********************************************************************************************************

void hal_akcipher_clear_int(void)
{
    // RSA interrupt clear
    RIU[(RSA_BASE_ADDR + (0x27 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x27 << 1))]) | (RSA_INT_CLR));
    RIU[(RSA_BASE_ADDR + (0x27 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x27 << 1))]) & ~(RSA_INT_CLR));
}

void hal_akcipher_reset(void)
{
    // clear rsa key settings
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~(0x7f << 8)));
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~RSA_SEL_HW_KEY));
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~RSA_SEL_PUBLIC_KEY));

    // RSA Rst
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) | (RSA_CTRL_RSA_RST));
    hal_aesdma_dummy_read(0x28, DUMMY_CNT_RST);
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~RSA_CTRL_RSA_RST));

    // wait RSA RST Done
    while ((RIU[(RSA_BASE_ADDR + (0x29 << 1))] & 0x4) == 0x4)
    {
        ;
    }
    while ((RIU[(RSA_BASE_ADDR + (0x29 << 1))] & 0x8) != 0x8)
    {
        ;
    }
}

void hal_akcipher_ind32_ctrl(u8 u8_direction)
{
    //[1] reg_ind32_direction 0: Read. 1: Write
    if (u8_direction == 1)
    {
        RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) | (RSA_IND32_CTRL_DIRECTION_WRITE));
    }
    else
    {
        RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) & (~RSA_IND32_CTRL_DIRECTION_WRITE));
    }
    //[2] reg_addr_auto_inc : Set 1 to enable address auto-increment after finishing read/write
    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) | (RSA_IND32_CTRL_ADDR_AUTO_INC));

    //[3] Set 1 to enable access auto-start after writing Data[31:16]
    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) | (RSA_IND32_CTRL_ACCESS_AUTO_START));
}

void hal_akcipher_load_data(u16 u16_addr, u8 *pu8_data, u16 u16_datalen, u16 u16_keylen)
{
    u16 i      = 0;
    u16 len    = u16_datalen / 4;
    u16 offset = 0;

    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) | (RSA_IND32_CTRL_DIRECTION_WRITE));
    //[2] reg_addr_auto_inc : Set 1 to enable address auto-increment after finishing read/write
    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) & (~RSA_IND32_CTRL_ADDR_AUTO_INC));
    //[3] Set 1 to enable access auto-start after writing Data[31:16]
    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) | (RSA_IND32_CTRL_ACCESS_AUTO_START));

    for (i = 0; i < len; i++)
    {
        offset                             = (u16_datalen - 1) - 4 * i;
        RIU[(RSA_BASE_ADDR + (0x22 << 1))] = u16_addr + i + (u16_keylen - u16_datalen) / 4;
        RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) | (RSA_IND32_START)); // RSA start

        RIU[(RSA_BASE_ADDR + (0x23 << 1))] = (u16)((*(pu8_data + offset - 1)) << 8 | (*(pu8_data + offset)));
        hal_aesdma_dummy_read(0x23, DUMMY_CNT_RST);

        RIU[(RSA_BASE_ADDR + (0x24 << 1))] = (u16)((*(pu8_data + offset - 3)) << 8 | (*(pu8_data + offset - 2)));
        hal_aesdma_dummy_read(0x23, DUMMY_CNT_RST);
    }

    RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) & (~RSA_IND32_START)); // RSA stop
}

int hal_akcipher_set_key_sel(drv_akcipher_key_sel key_sel)
{
    switch (key_sel)
    {
        case DRV_AKCIPHER_KEY_SEL_HW:
            RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) | (RSA_SEL_HW_KEY));
            break;
        case DRV_AKCIPHER_KEY_SEL_SW:
            RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~RSA_SEL_HW_KEY));
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

int hal_akcipher_set_key_type(drv_akcipher_key_type key_type)
{
    switch (key_type)
    {
        case DRV_AKCIPHER_KEY_TYPE_PRI:
            RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~RSA_SEL_PUBLIC_KEY));
            break;
        case DRV_AKCIPHER_KEY_TYPE_PUB:
            RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) | (RSA_SEL_PUBLIC_KEY));
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

int hal_akcipher_set_alg_type(drv_akcipher_alg_type alg_type)
{
    switch (alg_type)
    {
        case DRV_AKCIPHER_ALG_TYPE_RSA:
            RIU[(SHA_BASE_ADDR + (0x27 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x27 << 1))]) & (~0x70));
            break;
#ifdef SUPPORT_DRV_AESDMA_SM
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT:
            RIU[(SHA_BASE_ADDR + (0x27 << 1))] =
                (((RIU[(SHA_BASE_ADDR + (0x27 << 1))]) & (~0x70)) | (u16)((ECC_MODE_POINT_MULT & 0x7) << 4));
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD:
            RIU[(SHA_BASE_ADDR + (0x27 << 1))] =
                (((RIU[(SHA_BASE_ADDR + (0x27 << 1))]) & (~0x70)) | (u16)((ECC_MODE_POINT_MULT_AND_ADD & 0x7) << 4));
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY:
            RIU[(SHA_BASE_ADDR + (0x27 << 1))] =
                (((RIU[(SHA_BASE_ADDR + (0x27 << 1))]) & (~0x70)) | (u16)((ECC_MODE_POINT_VERIFY & 0x7) << 4));
            break;
#endif /* SUPPORT_DRV_AESDMA_SM */
        default:
            return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

void hal_akcipher_start(void)
{
    RIU[(RSA_BASE_ADDR + (0x27 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x27 << 1))]) | (RSA_EXP_START));
}

u16 hal_akcipher_get_status(void)
{
    return RIU[(RSA_BASE_ADDR + (0x29 << 1))];
}

void hal_akcipher_file_out_start(void)
{
    RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) | (RSA_IND32_START));
}

void hal_akcipher_file_out_end(void)
{
    RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) & (~RSA_IND32_START));
}

void hal_akcipher_set_file_out_addr(u32 u32_addr)
{
    RIU[(RSA_BASE_ADDR + (0x22 << 1))] = (u16)(RSA_Z_BASE_ADDR + u32_addr);
}

u32 hal_akcipher_file_out(void)
{
    u32 output  = 0;
    u32 tmp_val = 0;

    tmp_val = RIU[(RSA_BASE_ADDR + (0x26 << 1))];
    hal_aesdma_dummy_read(0x50, DUMMY_CNT_RST);
    output = (u16)(((tmp_val >> 8) & 0xFF) | ((tmp_val << 8) & 0xFF00));

    tmp_val = RIU[(RSA_BASE_ADDR + (0x25 << 1))];
    hal_aesdma_dummy_read(0x50, DUMMY_CNT_RST);
    output = output | ((((tmp_val >> 8) & 0xFF) | ((tmp_val << 8) & 0xFF00)) << 16);

    return output;
}

u8 hal_akcipher_set_key_len(drv_akcipher_key_len key_len)
{
    u16 reg_val = 0;
    switch (key_len)
    {
        case DRV_AKCIPHER_KEY_LEN_RSA2048:
            reg_val = 0x3f;
            break;
        case DRV_AKCIPHER_KEY_LEN_RSA4096:
            reg_val = 0x7f;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_160:
            reg_val = 0x04;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_192:
            reg_val = 0x05;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_224:
            reg_val = 0x06;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_255:
            reg_val = 0x07;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_320:
            reg_val = 0x09;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_384:
            reg_val = 0x0b;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_512:
            reg_val = 0x0f;
            break;
        case DRV_AKCIPHER_KEY_LEN_ECC_521:
            reg_val = 0x10;
            break;
        default:
            return DRV_AESDMA_FAIL;
    }
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = (((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & (~(0x7f << 8))) | (reg_val << 8));
    return DRV_AESDMA_SUCCESS;
}

u8 hal_akcipher_done(void)
{
    return hal_akcipher_get_status() & RSA_STATUS_RSA_DONE;
}

u8 hal_akcipher_save_result(u32 *pu32_data, u16 u16_len)
{
    u16 i = 0;

    for (i = 0; i < u16_len; i += 1)
    {
        hal_akcipher_set_file_out_addr(i);
        hal_akcipher_file_out_start();
        *(pu32_data + (u16_len - 1) - i) = hal_akcipher_file_out();
    }
    return DRV_AESDMA_SUCCESS;
}

void hal_akcipher_set_int_enable(u8 enable)
{
    if (enable)
    {
        RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) | 0x0010);
    }
    else
    {
        RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) & ~0x0010);
    }
}

u8 hal_akcipher_busy(void)
{
    return (hal_akcipher_get_status() & RSA_STATUS_RSA_BUSY) == RSA_STATUS_RSA_BUSY;
}

#ifdef SUPPORT_DRV_AESDMA_SM
void hal_ecc_load_input(u16 u16_addr, u32 *pu32_data, u32 u32_precision)
{
    u32 i;
    u8 *pu8_data = (u8 *)pu32_data;

    RIU[(RSA_BASE_ADDR + (0x22 << 1))] = u16_addr * u32_precision + ECC_A_BASE_ADDR;
    RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) | (RSA_IND32_START));

    for (i = 0; i < u32_precision; i++)
    {
        RIU[(RSA_BASE_ADDR + (0x23 << 1))] = (u16)((*(pu8_data + 4 * i + 1)) << 8 | (*(pu8_data + 4 * i)));
        RIU[(RSA_BASE_ADDR + (0x24 << 1))] = (u16)((*(pu8_data + 4 * i + 3)) << 8 | (*(pu8_data + 4 * i + 2)));
    }

    RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) & (~RSA_IND32_START));
}

void hal_ecc_set_file_out_addr(u16 u16_addr)
{
    RIU[(RSA_BASE_ADDR + (0x22 << 1))] = u16_addr;
}

u32 hal_ecc_file_out(void)
{
    u32 u32_output;
    u32 u32_temp;

    u32_temp   = RIU[(RSA_BASE_ADDR + (0x25 << 1))];
    u32_output = (u32_temp & 0xFFFF);

    u32_temp = RIU[(RSA_BASE_ADDR + (0x26 << 1))];
    u32_output |= ((u32_temp & 0xFFFF) << 16);

    return u32_output;
}

u32 hal_ecc_point_verify_res(void)
{
    return ((RIU[(RSA_BASE_ADDR + (0x29 << 1))] >> 4) & 0x1);
}
#endif

//***********************************************************************************************************
// Rng
//***********************************************************************************************************

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT

void hal_rng_init(unsigned char enable)
{
    if (enable)
    {
        RIU[(RNG_BASE_ADDR + (0x09 << 1))] = 0x4321;
        RIU[(RNG_BASE_ADDR + (0x0A << 1))] = 0xFF00;
        RIU[(RNG_BASE_ADDR + (0x0D << 1))] = 0xFFFF;

        // SW set clk_rc set = 12M,if clk_rng=12M. set aesdma2_0x0[15]=1
        // if clk_rng=480M. set aesdma2_0x0[15]=0
        if ((RIU[(RNG_CLK_ADDR + (0x77 << 1))] & 0x40) == 0x040)
        {
            RIU[(RNG_BASE_ADDR + (0x00 << 1))] = RIU[(RNG_BASE_ADDR + (0x00 << 1))] & (0X7FFF);
        }
        else
        {
            RIU[(RNG_BASE_ADDR + (0x00 << 1))] = RIU[(RNG_BASE_ADDR + (0x00 << 1))] | (0X8000);
        }
        hal_rng_reset();
    }
    else
    {
        RIU[(RNG_BASE_ADDR + (0x09 << 1))] = 0;
        RIU[(RNG_BASE_ADDR + (0x0A << 1))] = 0;
        RIU[(RNG_BASE_ADDR + (0x0D << 1))] = 0;
        hal_rng_reset();
    }
}

u16 hal_get_rng_init(void)
{
    return ((RIU[(RNG_BASE_ADDR + (0x09 << 1))] == 0x4321) && (RIU[(RNG_BASE_ADDR + (0x0A << 1))] == 0xFF00)
            && (RIU[(RNG_BASE_ADDR + (0x0D << 1))] == 0xFFFF) && hal_rng_ready());
}
#endif

u16 hal_rng_ready(void)
{
    return ((RIU[(RNG_BASE_ADDR + (0x23 << 1))] & HAL_RNG_READY) == HAL_RNG_READY);
}

u16 hal_rng_read(void)
{
    return RIU[(RNG_BASE_ADDR + (0x22 << 1))];
}

void hal_rng_reset(void)
{
    RIU[(RNG_BASE_ADDR + (0x23 << 1))] = 0x0001; // reset rng
    hal_aesdma_dummy_read(0x23, DUMMY_CNT_RST);
    RIU[(RNG_BASE_ADDR + (0x23 << 1))] = 0x0000; // restart rng
}

#ifdef CONFIG_SGS_AESDMA_YMY_TEST

const u8 g_digestsize[] = {[DRV_HASH_ALG_TYPE_SHA1]   = DRV_HASH_DIGEST_SIZE_SHA1,
                           [DRV_HASH_ALG_TYPE_SHA256] = DRV_HASH_DIGEST_SIZE_SHA256,
                           [DRV_HASH_ALG_TYPE_SM3]    = DRV_HASH_DIGEST_SIZE_SM3};

void hal_akcipher_read_data(u16 addr, u16 u16_len, u32 *read_data)
{
    u16 i      = 0;
    u16 lentgh = u16_len / 4;
    u16 val_l, val_h;

    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) & (~RSA_IND32_CTRL_DIRECTION_WRITE));
    //[2] reg_addr_auto_inc : Set 1 to enable address auto-increment after finishing read/write
    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) & (~RSA_IND32_CTRL_ADDR_AUTO_INC));
    //[3] Set 1 to enable access auto-start after writing Data[31:16]
    RIU[(RSA_BASE_ADDR + (0x21 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x21 << 1))]) | (RSA_IND32_CTRL_ACCESS_AUTO_START));

    for (i = 0; i < lentgh; i++)
    {
        RIU[(RSA_BASE_ADDR + (0x22 << 1))] = addr + i;
        RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) | (RSA_IND32_START)); // RSA start

        val_l = RIU[(RSA_BASE_ADDR + (0x25 << 1))];
        hal_aesdma_dummy_read(0x25, DUMMY_CNT_RST);

        val_h = RIU[(RSA_BASE_ADDR + (0x26 << 1))];
        hal_aesdma_dummy_read(0x26, DUMMY_CNT_RST);
        ((u32 *)read_data)[i] = (val_h << 16 | val_l);
        // printk("0x%X : 0x%08X", addr + i, ((u32 *)read_data)[i]);
    }

    RIU[(RSA_BASE_ADDR + (0x20 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x20 << 1))]) & (~RSA_IND32_START)); // RSA stop
}

u32 hal_rsa_sram2sha(u16 addr, u16 len, u8 *data, u8 alg_type, u8 *sha_out)
{
    int index, digest_size = 0;
    u32 result = 0;

    hal_akcipher_reset();
    hal_akcipher_ind32_ctrl(1); // write

    hal_akcipher_load_data(addr, (u8 *)data, CAM_OS_ALIGN_UP(len, 4), len);
    hal_akcipher_set_int_enable(0);

    // set sram start addr
    RIU[(AESDMA2_BASE_ADDR + (0x25 << 1))] = (RIU[(AESDMA2_BASE_ADDR + (0x25 << 1))] & (~0x03FF)) | (addr);

    hal_hash_clear_reset();
    hal_hash_set_length(len);

    // set RSA2SHA sub lenth, In units of 4 bytes
    RIU[(AESDMA2_BASE_ADDR + (0x26 << 1))] = (RIU[(AESDMA2_BASE_ADDR + (0x26 << 1))] & (~0x007F)) | (len / 4 - 1);

    RIU[(AESDMA2_BASE_ADDR + (0x28 << 1))] = (RIU[(AESDMA2_BASE_ADDR + (0x28 << 1))] & (~0x000F)) | (0x00);
    RIU[(AESDMA2_BASE_ADDR + (0x31 << 1))] = (RIU[(AESDMA2_BASE_ADDR + (0x31 << 1))] & (~0x0001)) | (0x00);

    // set SHA Form RSA
    RIU[(SHA_BASE_ADDR + (0x5F << 1))] = (RIU[(SHA_BASE_ADDR + (0x5F << 1))] & (~0x03F0)) | ((1 << 7));

    // set bypass table
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) | (1 << 11));

    hal_hash_set_alg_type(alg_type);
    hal_hash_set_int_enable(0);

    // set rsa2sha total length, In units of 4 bytes
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = (RIU[(RSA_BASE_ADDR + (0x28 << 1))] | (((len / 4 - 1) & 0x7f) << 8));

    // RSA fire
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = ((RIU[(RSA_BASE_ADDR + (0x28 << 1))]) | (1 << 15));

    // Wait for SHA done.
    while (!hal_hash_done())
    {
        ;
    }

    digest_size = g_digestsize[alg_type];

    // Read out the SHA
    for (index = 0; index < digest_size / 2; index++)
    {
        *((u16 *)sha_out + index) = RIU[(SHA_BASE_ADDR + ((0x1F - digest_size / 2 + 1) << 1) + index * 2)];
    }

    hal_hash_clear_reset();
    hal_akcipher_reset();

    // RSA fire clear
    RIU[(RSA_BASE_ADDR + (0x28 << 1))] = 0;

    // clear SHA Form RSA
    RIU[(SHA_BASE_ADDR + (0x5F << 1))] = (RIU[(SHA_BASE_ADDR + (0x5F << 1))] & (~0x03F0));

    // clear RSA2SHA sub lenth
    RIU[(AESDMA2_BASE_ADDR + (0x26 << 1))] = (RIU[(AESDMA2_BASE_ADDR + (0x26 << 1))] & (~0x007F));

    // clear sram start addr
    RIU[(AESDMA2_BASE_ADDR + (0x25 << 1))] = (RIU[(AESDMA2_BASE_ADDR + (0x25 << 1))] & (~0x03FF));

    result = ((u32 *)sha_out)[0];
    for (index = 1; index < digest_size / 4; index++)
    {
        result ^= ((u32 *)sha_out)[index];
    }

    hal_hash_set_length(0);
    RIU[(SHA_BASE_ADDR + (0x08 << 1))] = ((RIU[(SHA_BASE_ADDR + (0x08 << 1))]) & (~(1 << 11)));

    return result;
}
EXPORT_SYMBOL(hal_rsa_sram2sha);

void hal_skcipher_set_in_imi(u8 enable)
{
    if (enable)
    {
        RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] = (RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] | (0x0010));
    }
    else
    {
        RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] = (RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] & (~0x0010));
    }
}

void hal_skcipher_set_out_imi(u8 enable)
{
    if (enable)
    {
        RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] = (RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] | (0x0020));
    }
    else
    {
        RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] = (RIU[(AESDMA_BASE_ADDR + (0x5D << 1))] & (~0x0020));
    }
}

void hal_set_imi_to_top(void)
{
    // set imi to top
    RIU[(0x101E00 + (0x28 << 1))] = 0x0001;
    RIU[(0x101E00 + (0x29 << 1))] = 0x0001;

    // set imi idle
    RIU[(0x112100 + (0x37 << 1))] = RIU[(0x112100 + (0x37 << 1))] & (~0x2);
}
EXPORT_SYMBOL(hal_set_imi_to_top);

void hal_rsa_sram_load_read(u16 addr, u16 len, u8 *load_data, u8 *read_data)
{
    hal_akcipher_reset();
    hal_akcipher_ind32_ctrl(1); // write

    hal_akcipher_load_data(addr, (u8 *)load_data, CAM_OS_ALIGN_UP(len, 4), len);
    hal_akcipher_ind32_ctrl(0); // read
    hal_akcipher_read_data(addr, len, (u32 *)read_data);
    hal_akcipher_reset();
}
EXPORT_SYMBOL(hal_rsa_sram_load_read);

void hal_aes_move_data(u32 in_addr, u8 in_imi, u32 dst_addr, u8 dst_imi, u32 len)
{
    hal_skcipher_reset();
    CamOsMiuPipeFlush();

    hal_skcipher_set_filein_addr(in_addr);
    hal_skcipher_set_xiu_length(len);
    hal_skcipher_set_fileout_addr(dst_addr, len);
    hal_skcipher_set_in_imi(in_imi);
    hal_skcipher_set_out_imi(dst_imi);

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    hal_skcipher_set_multi_round(3);
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

    hal_skcipher_file_out_enable(1);
    hal_skcipher_set_int_enable(0);

    hal_skcipher_start(1);
    while (!hal_skcipher_done())
    {
        ;
    }
    CamOsMiuPipeFlush();
    hal_skcipher_reset();
}
EXPORT_SYMBOL(hal_aes_move_data);

#endif
