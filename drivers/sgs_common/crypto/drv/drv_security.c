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

#include "cam_os_wrapper.h"
#include "drv_aesdma_internal.h"
#include "drv_aesdma.h"
#include "hal_aesdma.h"

#ifdef __KERNEL__
#include "ms_platform.h"
#endif

#define DBLEN       223
#define RSA_SIG_LEN 256

void run_decrypt(u64 u64ImageAddr, u32 u32ImageSize, u32 u32KeySel, u16 *pu16Key, u32 keylen)
{
    drv_skcipher_config config = {0};
    config.key_sel             = u32KeySel;
    config.key_len             = keylen;
    config.alg_type            = DRV_SKCIPHER_ALG_TYPE_AES;
    config.op_mode             = DRV_SKCIPHER_OP_MODE_ECB;
    config.op_dir              = DRV_SKCIPHER_OP_DIR_DECRYPT;
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    config.mround_num = drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MROUND);
#endif
    config.src_phys = CamOsMemVirtToPhys((void *)(unsigned long)u64ImageAddr); // phys
    config.dst_phys = CamOsMemVirtToPhys((void *)(unsigned long)u64ImageAddr); // phys
    config.src_virt = (void *)(unsigned long)u64ImageAddr;
    config.dst_virt = (void *)(unsigned long)u64ImageAddr;
    config.len      = u32ImageSize;

    if (config.key_sel == DRV_SKCIPHER_KEY_SEL_SW)
    {
        CamOsMemcpy(config.swkey, pu16Key, keylen);
    }
    drv_skcipher_run(&config);
}

/**
    @param[in] pu8Dig The SHA256 digest of the being verified image, 32 byte.
    @param[in] pu8Sig The RSA decoded signature, 256 byte. It's expected to
               be in the following format:
               | 0x00 | 0x01 | PS (221byte) | 0x00 | Digest |

    @return 1 for valid, 0 for invalid
*/
u8 pkcs_verify(u8 *pu8Dig, u8 *pu8Sig)
{
    return !CamOsMemcmp(pu8Dig, pu8Sig + 255 - 31, 32);
}

/** mgf - Mask Generation Function.
    @param[in]  pu8Seed Used to generate the mask.
    @param[out] pu8MaskDb Mask.
    @param[in]  u8MaskLen the size of the mask.

    @return Nothing
*/
void mgf(u8 *pu8Seed, u8 *pu8MaskDb, u8 u8MaskLen)
{
    u8              i, u8_round;
    u8              au8_sha_out[32] __attribute__((aligned(16)));
    u8              au8_sha_src[36] __attribute__((aligned(16)));
    drv_hash_config config = {0};

    config.alg_type  = DRV_HASH_ALG_TYPE_SHA256;
    config.work_mode = DRV_HASH_WORK_MODE_AUTO;
    config.src_phys  = (u64)CamOsMemVirtToPhys((void *)au8_sha_src);
    config.src_virt  = (void *)au8_sha_src;
    config.digest    = au8_sha_out;
    config.len       = 36;

    u8_round = (u8MaskLen + 31) >> 5;
    CamOsMemcpy((void *)au8_sha_src, (void *)pu8Seed, 32);
    CamOsMemset(au8_sha_src + 32, 0x00, 3);

    for (i = 0; i < u8_round; i++)
    {
        au8_sha_src[35] = i;

        drv_hash_run(&config);

        if (u8MaskLen > 32)
        {
            CamOsMemcpy((void *)pu8MaskDb, (void *)au8_sha_out, 32);
            u8MaskLen -= 32;
            pu8MaskDb += 32;
        }
    }

    CamOsMemcpy((void *)pu8MaskDb, (void *)au8_sha_out, u8MaskLen);
}

/**
    @param[in] pu8Dig The SHA256 digest of the being verified image, 32 byte.
    @param[in] pu8Sig The RSA decoded signature, 256 byte. It's expected to
               be in the following format:
               | MaskedDb (223 byte) | Seed (32 byte) | 0xbc |

    @return 1 for valid, 0 for invalid
*/
u8 pss_verify(u8 *pu8Dig, u8 *pu8Sig)
{
    u8              i, u8_salt_len = 0, u8_em_len, au8_db_mask[DBLEN];
    u8 *            pu8_mgf_seed, *pu8_masked_db;
    u8              au8_em[32] __attribute__((aligned(16)));
    u8              au8_sha_src[256] __attribute__((aligned(16)));
    drv_hash_config config = {0};

    if (*(pu8Sig + 255) != 0xbc)
    {
        return 0;
    }

    pu8_mgf_seed = pu8Sig + DBLEN;
    mgf(pu8_mgf_seed, au8_db_mask, DBLEN);
    pu8_masked_db = pu8Sig;

    for (i = 0; i < DBLEN; i++)
    {
        au8_db_mask[i] ^= *(pu8_masked_db + i);
        if (!u8_salt_len && au8_db_mask[i] == 0x01)
        {
            u8_salt_len = DBLEN - i - 1;
        }
    }

    if (u8_salt_len)
    {
        CamOsMemcpy((void *)(au8_sha_src + 40), (void *)(&au8_db_mask[DBLEN - u8_salt_len]), u8_salt_len);
    }

    CamOsMemset(au8_sha_src, 0x00, 8);
    CamOsMemcpy((void *)(au8_sha_src + 8), pu8Dig, 32);
    u8_em_len = 40 + u8_salt_len;

    CamOsMemFlush((void *)au8_sha_src, (u32)(unsigned long)au8_sha_src + 128);
    CamOsMiuPipeFlush();

    config.alg_type  = DRV_HASH_ALG_TYPE_SHA256;
    config.work_mode = DRV_HASH_WORK_MODE_AUTO;
    config.src_phys  = CamOsMemVirtToPhys((void *)au8_sha_src); // phy
    config.src_virt  = (void *)au8_sha_src;
    config.digest    = (void *)au8_em;
    config.len       = u8_em_len;
    drv_hash_run(&config);

    return !CamOsMemcmp(pu8_mgf_seed, au8_em, 32);
}

/**
    @return 1 for pass, 0 for fail
*/
u8 run_authenticate2(u64 u64ImageAddr, u32 u32ImageSize, u64 u32Key, u32 u32KeySize, u32 u32Sig, u32 u32SigSize)
{
    drv_hash_config     hash_config     = {0};
    drv_akcipher_config akcipher_config = {0};

    u8 rsa_out[DRV_AKCIPHER_KEY_LEN_RSA4096];
    u8 __attribute__((aligned(16))) sha_out[DRV_HASH_DIGEST_SIZE_SHA256] = {0};

    CamOsMemset(&sha_out, 0xff, sizeof(sha_out));
    CamOsMemset(&rsa_out, 0x80, sizeof(rsa_out));

    hash_config.alg_type  = DRV_HASH_ALG_TYPE_SHA256;
    hash_config.work_mode = DRV_HASH_WORK_MODE_AUTO;
    hash_config.src_phys  = CamOsMemVirtToPhys((void *)(unsigned long)u64ImageAddr); // phy
    hash_config.src_virt  = (void *)(unsigned long)u64ImageAddr;
    hash_config.digest    = (void *)sha_out;
    hash_config.len       = u32ImageSize;
    drv_hash_run(&hash_config);

    akcipher_config.key_sel       = DRV_AKCIPHER_KEY_SEL_SW;
    akcipher_config.rsa.key_type  = DRV_AKCIPHER_KEY_TYPE_PUB;
    akcipher_config.alg_type      = DRV_AKCIPHER_ALG_TYPE_RSA;
    akcipher_config.rsa.key_n     = (void *)(unsigned long)u32Key;
    akcipher_config.rsa.dst_virt  = (void *)rsa_out;
    akcipher_config.key_n_len     = u32SigSize;
    akcipher_config.rsa.key_e     = (unsigned char *)"\x00\x01\x00\x01";
    akcipher_config.rsa.key_e_len = 4;
    akcipher_config.rsa.src_virt  = (void *)(unsigned long)u32Sig;
    akcipher_config.rsa.data_len  = u32SigSize;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        akcipher_config.async = 1;
    }
    drv_akcipher_run(&akcipher_config);

    if (!pkcs_verify((u8 *)sha_out, (u8 *)rsa_out) && !pss_verify((u8 *)sha_out, (u8 *)rsa_out))
    {
        drv_aesdma_log_error("[%s,%d] Digest check failed\r\n", __FUNCTION__, __LINE__);
        drv_aesdma_log_error_dump_data(sha_out, sizeof(sha_out));
        drv_aesdma_log_error_dump_data(rsa_out, u32SigSize);
        return 0;
    }

    return 1;
}

/**
    @return 1 for pass, 0 for fail
*/
u8 run_authenticate(u64 u32ImageAddr, u32 u32ImageSize, u32 *pu32Key)
{
    return run_authenticate2(u32ImageAddr, u32ImageSize, (unsigned long)pu32Key, RSA_SIG_LEN,
                             u32ImageAddr + u32ImageSize, RSA_SIG_LEN);
}

#ifdef SUPPORT_DRV_AESDMA_SM

static u32 drv_sm2_encrypt_chk(drv_sm2_config *sm2_cfg)
{
#ifdef SECRET_MSG_PRINT
    drv_sm2_curve *curve     = drv_get_curve(sm2_cfg->curve);
    u32            precision = curve->precision;

    drv_aesdma_log_debug("[%s] sm2_cfg = %px\r\n", __FUNCTION__, sm2_cfg);
    drv_aesdma_log_debug("[%s] sm2_cfg->mode = %d\r\n", __FUNCTION__, sm2_cfg->mode);
    drv_aesdma_log_debug("[%s] sm2_cfg->pubkey = %px\r\n", __FUNCTION__, sm2_cfg->pubkey);
    if (sm2_cfg->pubkey)
    {
        PRINT_BIG_NUM("PUBKEY X", sm2_cfg->pubkey->X, precision);
        PRINT_BIG_NUM("PUBKEY Y", sm2_cfg->pubkey->Y, precision);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->curve = %d\r\n", __FUNCTION__, sm2_cfg->curve);
    drv_aesdma_log_debug("[%s] sm2_cfg->in = %px\r\n", __FUNCTION__, sm2_cfg->in);
    if (sm2_cfg->in)
    {
        drv_aesdma_log_debug_dump_data(sm2_cfg->in, sm2_cfg->len);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->len = %d\r\n", __FUNCTION__, sm2_cfg->len);
#endif
    if (sm2_cfg->mode != DRV_SM2_MODE_ENC)
    {
        drv_aesdma_log_error("[%s] mode not ENC, but run sm2_encrypt!!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->pubkey)
    {
        drv_aesdma_log_error("[%s] pubkey is NULL!!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (sm2_cfg->curve >= E_DRV_SM2_CURVE_MAX)
    {
        drv_aesdma_log_error("[%s] curve out of MAX range\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->in)
    {
        drv_aesdma_log_error("[%s] input point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->out)
    {
        drv_aesdma_log_error("[%s] output point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }

    return DRV_AESDMA_SUCCESS;
}

u32 drv_sm2_encrypt(drv_sm2_config *sm2_cfg)
{
    drv_sm2_curve *     curve                            = drv_get_curve(sm2_cfg->curve);
    u32                 precision                        = curve->precision;
    u32                 k[SM2_MAX_PRECISION]             = {0};
    drv_sm2_point       point_c1                         = {0};
    drv_sm2_point       point_c2                         = {0};
    drv_hash_config     sm3_cfg                          = {0};
    drv_akcipher_config akc_cfg                          = {0};
    int                 i                                = 0;
    u8 *                c2                               = NULL;
    u8 *                t                                = NULL;
    u8                  digest[DRV_HASH_DIGEST_SIZE_MAX] = {0};

    u32 c1_x_offset = 0;
    u32 c1_y_offset = 4 * curve->precision;
    u32 c3_offset   = 4 * curve->precision * 2;
    u32 c2_offset   = 4 * curve->precision * 2 + DRV_HASH_DIGEST_SIZE_SM3;

    u32 x2_offset = 0;
    // u32 m_offset  = 4 * curve->precision;
    u32 y2_offset = 4 * curve->precision + sm2_cfg->len;

    if (drv_sm2_encrypt_chk(sm2_cfg))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    c2 = CamOsMemAlloc(SM2_MAX_PRECISION * 4 * 2 + 4);
    if (!c2)
    {
        drv_aesdma_log_error("[%s,%d] c2 alloc FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    t = CamOsMemAlloc(sm2_cfg->len);
    if (!t)
    {
        drv_aesdma_log_error("[%s,%d] t alloc FAIL\r\n", __FUNCTION__, __LINE__);
        CamOsMemRelease(c2);
        return DRV_AESDMA_FAIL;
    }

    sm2_cfg->async = 0;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        sm2_cfg->async = 1;
    }

    // step A1: rand k in range[1, n-1]
    bignum_randrange(k, curve->N, precision);

#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("K", k, precision);
#endif

    // step A2: C1 = [k]G
    CamOsMemset(&akc_cfg, 0, sizeof(akc_cfg));
    akc_cfg.key_sel       = DRV_AKCIPHER_KEY_SEL_SW;
    akc_cfg.alg_type      = DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT;
    akc_cfg.ecc.curve     = curve;
    akc_cfg.key_n_len     = curve->precision;
    akc_cfg.ecc.K         = k;
    akc_cfg.ecc.point_g   = &curve->G;
    akc_cfg.ecc.point_out = &point_c1;
    akc_cfg.async         = sm2_cfg->async;
    drv_akcipher_run(&akc_cfg);

    bignum_to_bytes(point_c1.X, precision, sm2_cfg->out + c1_x_offset);
    bignum_to_bytes(point_c1.Y, precision, sm2_cfg->out + c1_y_offset);

#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("C1_Ox", point_c1.X, precision);
    PRINT_BIG_NUM("C1_Oy", point_c1.Y, precision);
#endif

    // step A3: according to open source SM2 implementation, this step is not needed.
    // Because the curve param h = 1, and S = [h]Pb is not a infinity point.

    // step A4: (x2, y2) = [k]Pb
    CamOsMemset(&akc_cfg, 0, sizeof(akc_cfg));
    akc_cfg.key_sel       = DRV_AKCIPHER_KEY_SEL_SW;
    akc_cfg.alg_type      = DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT;
    akc_cfg.ecc.curve     = curve;
    akc_cfg.key_n_len     = curve->precision;
    akc_cfg.ecc.K         = k;
    akc_cfg.ecc.point_g   = sm2_cfg->pubkey;
    akc_cfg.ecc.point_out = &point_c2;
    akc_cfg.async         = sm2_cfg->async;
    drv_akcipher_run(&akc_cfg);

#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("C2_Ox", point_c2.X, precision);
    PRINT_BIG_NUM("C2_Oy", point_c2.Y, precision);
#endif

    // step A5: t = KDF(x2 || y2, klen)
    bignum_to_bytes(point_c2.X, precision, c2);
    bignum_to_bytes(point_c2.Y, precision, c2 + precision * 4);

    // klen = the length of M
    kdf(c2, CamOsMemVirtToPhys(c2), precision * 4 * 2, t, sm2_cfg->len, sm2_cfg->async);

    // step A6: C2 = M xor t
    for (i = 0; i < sm2_cfg->len; i++)
    {
        *(sm2_cfg->out + c2_offset + i) = sm2_cfg->in[i] ^ ((u8 *)t)[i];
    }

    // step A7: C3 = Sm3Hash(x2 || M || y2)
    bignum_to_bytes(point_c2.X, precision, (u8 *)sm2_cfg->buf + x2_offset);
    bignum_to_bytes(point_c2.Y, precision, (u8 *)sm2_cfg->buf + y2_offset);

    sm3_cfg.alg_type = DRV_HASH_ALG_TYPE_SM3;
    sm3_cfg.src_phys = CamOsMemVirtToPhys((u8 *)sm2_cfg->buf);
    sm3_cfg.src_virt = (u8 *)sm2_cfg->buf;
    sm3_cfg.digest   = digest;
    sm3_cfg.len      = precision * 4 * 2 + sm2_cfg->len;
    sm3_cfg.async    = sm2_cfg->async;
    if (drv_hash_manual_run(&sm3_cfg) == DRV_AESDMA_FAIL)
    {
        goto fail;
    }
    CamOsMemcpy(sm2_cfg->out + c3_offset, digest, DRV_HASH_DIGEST_SIZE_SM3);

    // step A8: C = C1 || C3 || C2
    if (c2 != NULL)
    {
        CamOsMemRelease(c2);
    }
    if (t != NULL)
    {
        CamOsMemRelease(t);
    }
#ifdef SECRET_MSG_PRINT
    if (sm2_cfg->out)
    {
        drv_aesdma_log_debug("[%s %d] sm2_cfg->out = %px\r\n", __FUNCTION__, __LINE__, sm2_cfg->out);
        drv_aesdma_log_debug_dump_data(sm2_cfg->out,
                                       4 * curve->precision * 2 + DRV_HASH_DIGEST_SIZE_SM3 + sm2_cfg->len);
    }
#endif
    return DRV_AESDMA_SUCCESS;
fail:
    if (c2 != NULL)
    {
        CamOsMemRelease(c2);
    }
    if (t != NULL)
    {
        CamOsMemRelease(t);
    }
    return DRV_AESDMA_FAIL;
}

static u32 drv_sm2_decrypt_chk(drv_sm2_config *sm2_cfg)
{
#ifdef SECRET_MSG_PRINT
    drv_sm2_curve *curve     = drv_get_curve(sm2_cfg->curve);
    u32            precision = curve->precision;

    drv_aesdma_log_debug("[%s] sm2_cfg = %px\r\n", __FUNCTION__, sm2_cfg);
    drv_aesdma_log_debug("[%s] sm2_cfg->mode = %d\r\n", __FUNCTION__, sm2_cfg->mode);
    drv_aesdma_log_debug("[%s] sm2_cfg->pubkey = %px\r\n", __FUNCTION__, sm2_cfg->pubkey);
    if (sm2_cfg->pubkey)
    {
        PRINT_BIG_NUM("PUBKEY X", sm2_cfg->pubkey->X, precision);
        PRINT_BIG_NUM("PUBKEY Y", sm2_cfg->pubkey->Y, precision);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->prikey = %px\r\n", __FUNCTION__, sm2_cfg->prikey);
    if (sm2_cfg->prikey)
    {
        PRINT_BIG_NUM("PRIKEY", sm2_cfg->prikey, precision);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->curve = %d\r\n", __FUNCTION__, sm2_cfg->curve);
    drv_aesdma_log_debug("[%s] sm2_cfg->in = %px\r\n", __FUNCTION__, sm2_cfg->in);
    if (sm2_cfg->in)
    {
        drv_aesdma_log_debug_dump_data(sm2_cfg->in, sm2_cfg->len);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->len = %d\r\n", __FUNCTION__, sm2_cfg->len);
#endif
    if (sm2_cfg->mode != DRV_SM2_MODE_DEC)
    {
        drv_aesdma_log_error("[%s] mode not DEC, but run sm2_decrypt!!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->prikey)
    {
        drv_aesdma_log_error("[%s] prikey is NULL !!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (sm2_cfg->curve >= E_DRV_SM2_CURVE_MAX)
    {
        drv_aesdma_log_error("[%s] curve out of MAX range\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->in)
    {
        drv_aesdma_log_error("[%s] input point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->out)
    {
        drv_aesdma_log_error("[%s] output point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

u32 drv_sm2_decrypt(drv_sm2_config *sm2_cfg)
{
    drv_sm2_curve *     curve                                = drv_get_curve(sm2_cfg->curve);
    u32                 precision                            = curve->precision;
    drv_sm2_point       point_c1                             = {0};
    drv_sm2_point       point_c2                             = {0};
    int                 i                                    = 0;
    drv_hash_config     sm3_cfg                              = {0};
    drv_akcipher_config akc_cfg                              = {0};
    u8 *                sm3_digest[DRV_HASH_DIGEST_SIZE_MAX] = {0};
    u32                 ecc_verify                           = 0;
    u8 *                c2                                   = NULL;
    u8 *                t                                    = NULL;

    u32 c3_offset = 4 * precision * 2;
    u32 c2_offset = 4 * precision * 2 + DRV_HASH_DIGEST_SIZE_SM3;
    u32 c2_len    = sm2_cfg->len - precision * 4 * 2 - DRV_HASH_DIGEST_SIZE_SM3;

    u32 x2_offset = 0;
    // u32 m_offset  = 4 * precision;
    u32 y2_offset = sm2_cfg->len - precision * 4 - DRV_HASH_DIGEST_SIZE_SM3;

    if (drv_sm2_decrypt_chk(sm2_cfg))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    c2 = CamOsMemAlloc(SM2_MAX_PRECISION * 4 * 2 + 4);
    if (!c2)
    {
        drv_aesdma_log_error("[%s,%d] c2 alloc FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    t = CamOsMemAlloc(c2_len);
    if (!t)
    {
        drv_aesdma_log_error("[%s,%d] t alloc FAIL\r\n", __FUNCTION__, __LINE__);
        CamOsMemRelease(c2);
        return DRV_AESDMA_FAIL;
    }

    sm2_cfg->async = 0;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        sm2_cfg->async = 1;
    }
    sm2_get_c1(sm2_cfg->in, &point_c1, precision);

#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("C1_X", point_c1.X, precision);
    PRINT_BIG_NUM("C1_Y", point_c1.Y, precision);
#endif

    // step B1: check C1 is in curve or not.
    CamOsMemset(&akc_cfg, 0, sizeof(akc_cfg));
    akc_cfg.key_sel      = DRV_AKCIPHER_KEY_SEL_SW;
    akc_cfg.alg_type     = DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY;
    akc_cfg.ecc.curve    = curve;
    akc_cfg.key_n_len    = curve->precision;
    akc_cfg.ecc.point_g  = &point_c1;
    akc_cfg.ecc.in_curve = &ecc_verify;
    akc_cfg.async        = sm2_cfg->async;
    drv_akcipher_run(&akc_cfg);

    if (!akc_cfg.ecc.in_curve)
    {
        drv_aesdma_log_error("[%s,%d]decrypt error: C1 verify failed\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    // step B2: according to open source SM2 implementation, this step is not needed.
    // See details in drv_sm2_encrypt step A3.

    // step B3: (x2, y2) = [db]C1
    CamOsMemset(&akc_cfg, 0, sizeof(akc_cfg));
    akc_cfg.key_sel       = DRV_AKCIPHER_KEY_SEL_SW;
    akc_cfg.alg_type      = DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT;
    akc_cfg.ecc.curve     = curve;
    akc_cfg.key_n_len     = curve->precision;
    akc_cfg.ecc.K         = sm2_cfg->prikey;
    akc_cfg.ecc.point_g   = &point_c1;
    akc_cfg.ecc.point_out = &point_c2;
    akc_cfg.async         = sm2_cfg->async;
    drv_akcipher_run(&akc_cfg);

#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("C2_X", point_c2.X, precision);
    PRINT_BIG_NUM("C2_Y", point_c2.Y, precision);
#endif

    // step B4: t = KDF(x2 || y2, klen)
    bignum_to_bytes(point_c2.X, precision, c2);
    bignum_to_bytes(point_c2.Y, precision, c2 + precision * 4);
    // klen = the length of C2
    kdf(c2, CamOsMemVirtToPhys(c2), precision * 4 * 2, t, c2_len, sm2_cfg->async);

    // step B5: M = C2 xor t
    for (i = 0; i < c2_len; i++)
    {
        *(sm2_cfg->out + i) = sm2_cfg->in[c2_offset + i] ^ ((u8 *)t)[i];
    }

    // step B6: u = Sm3Hash(x2 || M || y2)
    bignum_to_bytes(point_c2.X, precision, (u8 *)sm2_cfg->buf + x2_offset);
    bignum_to_bytes(point_c2.Y, precision, (u8 *)sm2_cfg->buf + y2_offset);

    sm3_cfg.alg_type = DRV_HASH_ALG_TYPE_SM3;
    sm3_cfg.src_phys = CamOsMemVirtToPhys((u8 *)sm2_cfg->buf);
    sm3_cfg.src_virt = (u8 *)sm2_cfg->buf;
    sm3_cfg.digest   = (u8 *)sm3_digest;
    sm3_cfg.len      = (sm2_cfg->len - DRV_HASH_DIGEST_SIZE_SM3);
    sm3_cfg.async    = sm2_cfg->async;
    if (drv_hash_manual_run(&sm3_cfg) == DRV_AESDMA_FAIL)
    {
        goto fail;
    }

    // if u = C3, decryption verify pass, and else failed.
    if (CamOsMemcmp(sm2_cfg->in + c3_offset, sm3_digest, DRV_HASH_DIGEST_SIZE_SM3) != 0)
    {
        drv_aesdma_log_error("[%s,%d]decrypt error: C3 verify failed\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (c2 != NULL)
    {
        CamOsMemRelease(c2);
    }
    if (t != NULL)
    {
        CamOsMemRelease(t);
    }

#ifdef SECRET_MSG_PRINT
    if (sm2_cfg->out)
    {
        drv_aesdma_log_debug("[%s] sm2_cfg->out = %px\r\n", __FUNCTION__, sm2_cfg->out);
        drv_aesdma_log_debug_dump_data(sm2_cfg->out, sm2_cfg->len - DRV_HASH_DIGEST_SIZE_SM3 - 8 * precision);
    }
#endif

    return DRV_AESDMA_SUCCESS;
fail:
    if (c2 != NULL)
    {
        CamOsMemRelease(c2);
    }
    if (t != NULL)
    {
        CamOsMemRelease(t);
    }
    return DRV_AESDMA_FAIL;
}

static u32 drv_sm2_sign_chk(drv_sm2_config *sm2_cfg)
{
#ifdef SECRET_MSG_PRINT
    drv_sm2_curve *curve     = drv_get_curve(sm2_cfg->curve);
    u32            precision = curve->precision;

    drv_aesdma_log_debug("[%s] sm2_cfg = %px\r\n", __FUNCTION__, sm2_cfg);
    drv_aesdma_log_debug("[%s] sm2_cfg->mode = %d\r\n", __FUNCTION__, sm2_cfg->mode);
    drv_aesdma_log_debug("[%s] sm2_cfg->prikey = %px\r\n", __FUNCTION__, sm2_cfg->prikey);
    if (sm2_cfg->prikey)
    {
        PRINT_BIG_NUM("PRIKEY", sm2_cfg->prikey, precision);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->curve = %d\r\n", __FUNCTION__, sm2_cfg->curve);
    drv_aesdma_log_debug("[%s] sm2_cfg->in = %px\r\n", __FUNCTION__, sm2_cfg->in);
    if (sm2_cfg->in)
    {
        drv_aesdma_log_debug_dump_data(sm2_cfg->in, sm2_cfg->len);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->len = %d\r\n", __FUNCTION__, sm2_cfg->len);
#endif
    if (sm2_cfg->mode != DRV_SM2_MODE_SIGN)
    {
        drv_aesdma_log_error("[%s] mode not SIGN, but run sm2_sign!!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->prikey)
    {
        drv_aesdma_log_error("[%s] prikey is NULL !!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (sm2_cfg->curve >= E_DRV_SM2_CURVE_MAX)
    {
        drv_aesdma_log_error("[%s] curve out of MAX range\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->in)
    {
        drv_aesdma_log_error("[%s] input point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->out)
    {
        drv_aesdma_log_error("[%s] output point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

u32 drv_sm2_sign(drv_sm2_config *sm2_cfg)
{
    drv_sm2_curve *curve = drv_get_curve(sm2_cfg->curve);

    u32                 precision                        = curve->precision;
    const char *        id                               = SM2_SIGN_ID_DEFAULT;
    const u16           id_len                           = CamOsStrlen(SM2_SIGN_ID_DEFAULT);
    const u16           id_bits                          = id_len << 3;
    u32                 sm3_buf_offset                   = 0;
    u32                 out_offset                       = 0;
    drv_hash_config     sm3_cfg                          = {0};
    drv_sm2_point       point_c1                         = {0};
    u32                 k[SM2_MAX_PRECISION]             = {0};
    u32                 e[SM2_MAX_PRECISION]             = {0};
    u32                 r[SM2_MAX_PRECISION]             = {0};
    u32                 s[SM2_MAX_PRECISION]             = {0};
    u32                 t[SM2_MAX_PRECISION]             = {0};
    u32                 inv[SM2_MAX_PRECISION]           = {0};
    u32                 one[SM2_MAX_PRECISION]           = {1};
    u8                  za[DRV_HASH_DIGEST_SIZE_SM3]     = {0};
    u8                  digest[DRV_HASH_DIGEST_SIZE_MAX] = {0};
    drv_akcipher_config akc_cfg                          = {0};
    u8 __attribute__((aligned(64))) sm3_buf[1024]        = {0};

    if (drv_sm2_sign_chk(sm2_cfg))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    sm2_cfg->async = 0;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        sm2_cfg->async = 1;
    }

    CamOsMemset(&point_c1, 0, sizeof(drv_sm2_point));

    sm3_cfg.alg_type  = DRV_HASH_ALG_TYPE_SM3;
    sm3_cfg.work_mode = DRV_HASH_WORK_MODE_AUTO;

    // Append ENTLA/ID/A/B/Gx/Gy/PAx/PAy
    ((u8 *)sm3_buf)[0] = (u8)((id_bits >> 8) & 0xFF);
    ((u8 *)sm3_buf)[1] = (u8)((id_bits >> 0) & 0xFF);
    sm3_buf_offset += 2;
    CamOsMemcpy(sm3_buf + sm3_buf_offset, id, id_len);
    sm3_buf_offset += id_len;
    bignum_to_bytes(curve->A, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(curve->B, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(curve->G.X, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(curve->G.Y, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(sm2_cfg->pubkey->X, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(sm2_cfg->pubkey->Y, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;

    // Za = Sm3Hash(ENTLA || ID || A || B || Gx || Gy || PAx || PAy)
    sm3_cfg.src_phys = CamOsMemVirtToPhys(sm3_buf);
    sm3_cfg.src_virt = sm3_buf;
    sm3_cfg.digest   = (u8 *)digest;
    sm3_cfg.len      = SM2_ENTLA_LEN + id_len + precision * 4 * 6;
    sm3_cfg.async    = sm2_cfg->async;
    drv_hash_run(&sm3_cfg);
    CamOsMemcpy((u8 *)za, digest, DRV_HASH_DIGEST_SIZE_SM3);

    // step A1: M' = Za || M
    hash_to_bytes((u32 *)za, DRV_HASH_DIGEST_SIZE_SM3 / 4, sm2_cfg->buf);

    // step A2: e = Sm3Hash(M')
    sm3_cfg.alg_type = DRV_HASH_ALG_TYPE_SM3;
    sm3_cfg.src_phys = CamOsMemVirtToPhys((u8 *)sm2_cfg->buf);
    sm3_cfg.src_virt = (u8 *)sm2_cfg->buf;
    sm3_cfg.digest   = (u8 *)digest;
    sm3_cfg.len      = DRV_HASH_DIGEST_SIZE_SM3 + sm2_cfg->len;
    sm3_cfg.async    = sm2_cfg->async;
    if (drv_hash_manual_run(&sm3_cfg) == DRV_AESDMA_FAIL)
    {
        return DRV_AESDMA_FAIL;
    }
    CamOsMemcpy((u8 *)za, digest, DRV_HASH_DIGEST_SIZE_SM3);

    hash_to_bignum((u32 *)za, DRV_HASH_DIGEST_SIZE_SM3 / 4, e);
#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("E", e, precision);
#endif
    bignum_mod(e, e, curve->N, precision);

    while (1)
    {
        // step A3: rand k in range[1, n-1]
        bignum_randrange(k, curve->N, precision);
#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("k", k, precision);
#endif

        // step A4: (x1, y1)=[k]G
        CamOsMemset(&akc_cfg, 0, sizeof(akc_cfg));
        akc_cfg.key_sel       = DRV_AKCIPHER_KEY_SEL_SW;
        akc_cfg.alg_type      = DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT;
        akc_cfg.ecc.curve     = curve;
        akc_cfg.key_n_len     = curve->precision;
        akc_cfg.ecc.K         = k;
        akc_cfg.ecc.point_g   = &curve->G;
        akc_cfg.ecc.point_out = &point_c1;
        akc_cfg.async         = sm2_cfg->async;
        drv_akcipher_run(&akc_cfg);

#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("X1", point_c1.X, precision);
        PRINT_BIG_NUM("Y1", point_c1.Y, precision);
#endif

        // step A5: r = (e + x1) mod n
        bignum_mod(point_c1.X, point_c1.X, curve->N, precision);
        bignum_modadd(r, e, point_c1.X, curve->N, precision);
#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("R", r, precision);
#endif

        // if r = 0 or r + k = n, goto step A3 again.
        bignum_add(t, r, k, precision);
        if (bignum_iszero(r, precision) || bignum_cmp(t, curve->N, precision) == 0)
        {
#ifdef SECRET_MSG_PRINT
            drv_aesdma_log_debug("[%s,%d]r=0 or r+k=n, retry to rand k\r\n", __FUNCTION__, __LINE__);
#endif
            continue;
        }

        // step A6: s = ((1 + da) ^ -1 * (k - r * da)) mod n
        // (r * da) mod n
        bignum_modmult(t, r, sm2_cfg->prikey, curve->N, curve->Mu, precision);
#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("T", t, precision);
#endif
        // (k - r * da) mod n
        bignum_modsub(t, k, t, curve->N, precision);
#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("k-r*da", t, precision);
#endif

        // ((1 + da) ^ -1) mod n
        bignum_modadd(inv, sm2_cfg->prikey, one, curve->N, precision);
        bignum_modinv(inv, inv, curve->N, precision);
#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("inv", inv, precision);
#endif

        // s = ((1 + da) ^ -1 * (k - r * da)) mod n
        bignum_modmult(s, inv, t, curve->N, curve->Mu, precision);
#ifdef SECRET_MSG_PRINT
        PRINT_BIG_NUM("S", s, precision);
#endif

        // if s = 0, goto step A3 again.
        if (bignum_iszero(s, precision))
        {
#ifdef SECRET_MSG_PRINT
            drv_aesdma_log_debug("[%s,%d]s=0, retry to rand k\r\n", __FUNCTION__, __LINE__);
#endif
            continue;
        }
        break;
    }

    // output (r, s)
    bignum_to_bytes(r, precision, sm2_cfg->out + out_offset);
    out_offset += precision * 4;
    bignum_to_bytes(s, precision, sm2_cfg->out + out_offset);
    out_offset += precision * 4;

#ifdef SECRET_MSG_PRINT
    drv_aesdma_log_debug("[%s] sm2_cfg->out = %px\r\n", __FUNCTION__, sm2_cfg->out);
    if (sm2_cfg->out)
    {
        drv_aesdma_log_debug_dump_data(sm2_cfg->out, precision * 4 * 2);
    }
#endif

    return DRV_AESDMA_SUCCESS;
}

static u32 drv_sm2_verify_chk(drv_sm2_config *sm2_cfg)
{
#ifdef SECRET_MSG_PRINT
    drv_sm2_curve *curve     = drv_get_curve(sm2_cfg->curve);
    u32            precision = curve->precision;

    drv_aesdma_log_debug("[%s] sm2_cfg = %px\r\n", __FUNCTION__, sm2_cfg);
    drv_aesdma_log_debug("[%s] sm2_cfg->mode = %d\r\n", __FUNCTION__, sm2_cfg->mode);
    drv_aesdma_log_debug("[%s] sm2_cfg->pubkey = %px\r\n", __FUNCTION__, sm2_cfg->pubkey);
    if (sm2_cfg->pubkey)
    {
        PRINT_BIG_NUM("PUBKEY X", sm2_cfg->pubkey->X, precision);
        PRINT_BIG_NUM("PUBKEY Y", sm2_cfg->pubkey->Y, precision);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->curve = %d\r\n", __FUNCTION__, sm2_cfg->curve);
    drv_aesdma_log_debug("[%s] sm2_cfg->in = %px\r\n", __FUNCTION__, sm2_cfg->in);
    if (sm2_cfg->in)
    {
        drv_aesdma_log_debug_dump_data(sm2_cfg->in, sm2_cfg->len);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->sign = %px\r\n", __FUNCTION__, sm2_cfg->sign);
    if (sm2_cfg->sign)
    {
        drv_aesdma_log_debug_dump_data(sm2_cfg->sign, 8 * precision);
    }
    drv_aesdma_log_debug("[%s] sm2_cfg->len = %d\r\n", __FUNCTION__, sm2_cfg->len);
#endif
    if (sm2_cfg->mode != DRV_SM2_MODE_VERIFY)
    {
        drv_aesdma_log_error("[%s] mode not VERIFY, but run sm2_verify!!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->pubkey)
    {
        drv_aesdma_log_error("[%s] pubkey is NULL !!!\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (sm2_cfg->curve >= E_DRV_SM2_CURVE_MAX)
    {
        drv_aesdma_log_error("[%s] curve out of MAX range\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->in)
    {
        drv_aesdma_log_error("[%s] input point is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    if (!sm2_cfg->sign)
    {
        drv_aesdma_log_error("[%s] input sign is NULL\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

/**
    @return 0 for pass, 1 for fail
*/
u8 drv_sm2_verify(drv_sm2_config *sm2_cfg)
{
    drv_sm2_curve * curve                            = drv_get_curve(sm2_cfg->curve);
    u32             precision                        = curve->precision;
    char *          id                               = SM2_SIGN_ID_DEFAULT;
    const u16       id_len                           = CamOsStrlen(SM2_SIGN_ID_DEFAULT);
    const u16       id_bits                          = id_len << 3;
    drv_sm2_point   point_c1                         = {0};
    u32             e[SM2_MAX_PRECISION]             = {0};
    u32             r[SM2_MAX_PRECISION]             = {0};
    u32             s[SM2_MAX_PRECISION]             = {0};
    u32             t[SM2_MAX_PRECISION]             = {0};
    u32             r2[SM2_MAX_PRECISION]            = {0};
    drv_hash_config sm3_cfg                          = {0};
    u32             sm3_len                          = 0;
    u32             sm3_buf_offset                   = 0;
    u8              za[DRV_HASH_DIGEST_SIZE_SM3]     = {0};
    u8              digest[DRV_HASH_DIGEST_SIZE_MAX] = {0};
    u8 __attribute__((aligned(64))) sm3_buf[1024]    = {0};

    drv_akcipher_config akc_cfg = {0};

    sm3_len = sm3_len;
    if (drv_sm2_verify_chk(sm2_cfg))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    sm2_cfg->async = 0;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        sm2_cfg->async = 1;
    }

    CamOsMemset(&point_c1, 0, sizeof(drv_sm2_point));

    sm3_cfg.alg_type  = DRV_HASH_ALG_TYPE_SM3;
    sm3_cfg.work_mode = DRV_HASH_WORK_MODE_AUTO;

    bytes_to_bignum(sm2_cfg->sign, r, precision);
#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("R", r, precision);
#endif
    bytes_to_bignum(sm2_cfg->sign + precision * 4, s, precision);
#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("S", s, precision);
#endif
    // step B1: if r' not in range[1, n-1], verify failed.
    if (bignum_iszero(r, precision) || bignum_cmp(r, curve->N, precision) >= 0)
    {
        drv_aesdma_log_error("[%s,%d]sm2 verify failed: r' not in range[1,n-1]\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    // step B2: if s' not in range[1, n-1], verify failed.
    if (bignum_iszero(s, precision) || bignum_cmp(s, curve->N, precision) >= 0)
    {
        drv_aesdma_log_error("[%s,%d]sm2 verify failed: s' not in range[1,n-1]\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    sm3_len = SM2_ENTLA_LEN + id_len + precision * 4 * 6; // 6 for A/B/Gx/Gy/PAx/PAy

    // Append ENTLA/ID/A/B/Gx/Gy/PAx/PAy
    ((u8 *)sm3_buf)[0] = (u8)((id_bits >> 8) & 0xFF);
    ((u8 *)sm3_buf)[1] = (u8)((id_bits >> 0) & 0xFF);
    sm3_buf_offset += 2;
    CamOsMemcpy(sm3_buf + sm3_buf_offset, id, id_len);
    sm3_buf_offset += id_len;
    bignum_to_bytes(curve->A, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(curve->B, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(curve->G.X, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(curve->G.Y, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(sm2_cfg->pubkey->X, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;
    bignum_to_bytes(sm2_cfg->pubkey->Y, precision, sm3_buf + sm3_buf_offset);
    sm3_buf_offset += precision * 4;

    // Za = Sm3Hash(ENTLA || ID || A || B || Gx || Gy || PAx || PAy)
    sm3_cfg.src_phys = CamOsMemVirtToPhys(sm3_buf);
    sm3_cfg.src_virt = sm3_buf;
    sm3_cfg.digest   = (u8 *)digest;
    sm3_cfg.len      = SM2_ENTLA_LEN + id_len + precision * 4 * 6;
    sm3_cfg.async    = sm2_cfg->async;
    drv_hash_run(&sm3_cfg);
    CamOsMemcpy((u8 *)za, digest, DRV_HASH_DIGEST_SIZE_SM3);

    // step B3: M' = Za || M
    hash_to_bytes((u32 *)za, DRV_HASH_DIGEST_SIZE_SM3 / 4, sm2_cfg->buf);

    // step B4: e = Sm3Hash(M')
    sm3_cfg.alg_type = DRV_HASH_ALG_TYPE_SM3;
    sm3_cfg.src_phys = CamOsMemVirtToPhys((u8 *)sm2_cfg->buf);
    sm3_cfg.src_virt = (u8 *)sm2_cfg->buf;
    sm3_cfg.digest   = (u8 *)digest;
    sm3_cfg.len      = DRV_HASH_DIGEST_SIZE_SM3 + sm2_cfg->len;
    sm3_cfg.async    = sm2_cfg->async;
    if (drv_hash_manual_run(&sm3_cfg) == DRV_AESDMA_FAIL)
    {
        return DRV_AESDMA_FAIL;
    }
    CamOsMemcpy((u8 *)za, digest, DRV_HASH_DIGEST_SIZE_SM3);

    hash_to_bignum((u32 *)za, DRV_HASH_DIGEST_SIZE_SM3 / 4, e);
#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("e", e, precision);
#endif
    bignum_mod(e, e, curve->N, precision);

    // step B5: t = (r' + s') mod n
    bignum_modadd(t, r, s, curve->N, precision);
    if (bignum_iszero(t, precision))
    {
        drv_aesdma_log_error("[%s,%d]sm2 verify failed: t = 0\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    // step B6: (x1, y1) = [s']G + [t]Pa  (use HW to calculate)
    CamOsMemset(&akc_cfg, 0, sizeof(akc_cfg));
    akc_cfg.key_sel       = DRV_AKCIPHER_KEY_SEL_SW;
    akc_cfg.alg_type      = DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD;
    akc_cfg.ecc.curve     = curve;
    akc_cfg.key_n_len     = curve->precision;
    akc_cfg.ecc.S         = s;
    akc_cfg.ecc.point_g   = &curve->G;
    akc_cfg.ecc.T         = t;
    akc_cfg.ecc.point_p   = sm2_cfg->pubkey;
    akc_cfg.ecc.point_out = &point_c1;
    akc_cfg.async         = sm2_cfg->async;
    drv_akcipher_run(&akc_cfg);

#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("X1", point_c1.X, precision);
    PRINT_BIG_NUM("Y1", point_c1.Y, precision);
#endif

    // step B7: R = (e + x1) mod n
    bignum_mod(point_c1.X, point_c1.X, curve->N, precision);
    bignum_modadd(r2, e, point_c1.X, curve->N, precision);
#ifdef SECRET_MSG_PRINT
    PRINT_BIG_NUM("R2", r2, precision);
#endif
    // if R = r', verify pass, and else failed.
    if (bignum_cmp(r, r2, precision) != 0)
    {
        drv_aesdma_log_error("[%s,%d]sm2 verify failed: R != r'\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}
#endif /* SUPPORT_DRV_AESDMA_SM */
#ifdef __KERNEL__
EXPORT_SYMBOL(run_decrypt);
EXPORT_SYMBOL(run_authenticate2);
EXPORT_SYMBOL(run_authenticate);
#ifdef SUPPORT_DRV_AESDMA_SM
EXPORT_SYMBOL(drv_sm2_encrypt);
EXPORT_SYMBOL(drv_sm2_decrypt);
EXPORT_SYMBOL(drv_sm2_sign);
EXPORT_SYMBOL(drv_sm2_verify);
#endif /* SUPPORT_DRV_AESDMA_SM */
#endif /* __KERNEL__ */
