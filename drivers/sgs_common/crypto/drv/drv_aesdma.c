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
#include "hal_aesdma.h"

#ifdef __KERNEL__
#include "ms_platform.h"
#endif

#ifdef CONFIG_SGS_AESDMA_OPTEE
#include "drv_aesdma_tee.h"
#endif

//***********************************************************************************************************
// Aesdma
//***********************************************************************************************************

CamOsMutex_t skcipher_lock;
CamOsMutex_t hash_lock;
CamOsMutex_t akcipher_lock;

//***********************************************************************************************************
// Skcipher
//***********************************************************************************************************
static u32 skcipher_timeout_ms = 5000;

u32 drv_aesdma_set_skcipher_timeout(u32 timeout)
{
    skcipher_timeout_ms = timeout;
    return 0;
}

u32 drv_aesdma_get_skcipher_timeout(void)
{
    return skcipher_timeout_ms;
}

const u8 g_skcipher_blocksize[] = {[DRV_SKCIPHER_ALG_TYPE_AES]  = 16,
                                   [DRV_SKCIPHER_ALG_TYPE_DES]  = 8,
                                   [DRV_SKCIPHER_ALG_TYPE_TDES] = 8,
                                   [DRV_SKCIPHER_ALG_TYPE_SM4]  = 16};

static u8 drv_skcipher_config_chk(drv_skcipher_config *config)
{
#ifdef SECRET_MSG_PRINT
    drv_aesdma_log_debug("[%s] config = %px\r\n", __FUNCTION__, config);
    drv_aesdma_log_debug("[%s] config->key_sel = %d\r\n", __FUNCTION__, config->key_sel);
    drv_aesdma_log_debug("[%s] config->key_len = %d\r\n", __FUNCTION__, config->key_len);
    drv_aesdma_log_debug("[%s] config->alg_type = %d\r\n", __FUNCTION__, config->alg_type);
    drv_aesdma_log_debug("[%s] config->op_mode = %d\r\n", __FUNCTION__, config->op_mode);
    drv_aesdma_log_debug("[%s] config->op_dir = %d\r\n", __FUNCTION__, config->op_dir);
    drv_aesdma_log_debug("[%s] config->mround_n = %d\r\n", __FUNCTION__, config->mround_num);
    drv_aesdma_log_debug("[%s] config->len = %d\r\n", __FUNCTION__, config->len);
    drv_aesdma_log_debug("[%s] config->async = %d\r\n", __FUNCTION__, config->async);
    drv_aesdma_log_debug("[%s] config->src_phys = 0x%llx\r\n", __FUNCTION__, config->src_phys);
    drv_aesdma_log_debug("[%s] config->src_virt = 0x%px\r\n", __FUNCTION__, config->src_virt);
    if (config->src_virt)
    {
        drv_aesdma_log_debug("[%s] config->src_virt, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data(config->src_virt, config->len);
    }
    drv_aesdma_log_debug("[%s] config->dst_phys = 0x%llx\r\n", __FUNCTION__, config->dst_phys);
    drv_aesdma_log_debug("[%s] config->dst_virt = 0x%px\r\n", __FUNCTION__, config->dst_virt);
    drv_aesdma_log_debug("[%s] config->swkey = 0x%px\r\n", __FUNCTION__, config->swkey);
    drv_aesdma_log_debug("[%s] config->swkey, data = \r\n", __FUNCTION__);
    drv_aesdma_log_debug_dump_data(config->swkey, config->key_len);
    drv_aesdma_log_debug("[%s] config->iv = 0x%px\r\n", __FUNCTION__, config->iv);
    if (config->iv)
    {
        drv_aesdma_log_debug("[%s] config->iv, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data(config->iv, g_skcipher_blocksize[config->alg_type]);
    }
#endif /* SECRET_MSG_PRINT */
    if (config->op_mode == DRV_SKCIPHER_OP_MODE_CTR && config->op_dir == DRV_SKCIPHER_OP_DIR_DECRYPT)
    {
        config->op_dir = DRV_SKCIPHER_OP_DIR_ENCRYPT;
    }

    if (config->src_phys == 0 || config->dst_phys == 0 || config->src_virt == NULL || config->dst_virt == NULL
        || config->len == 0)
    {
        drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    if (config->iv == NULL
        && ((unsigned int)config->op_mode == DRV_SKCIPHER_OP_MODE_CBC
            || (unsigned int)config->op_mode == DRV_SKCIPHER_OP_MODE_CTR))
    {
        drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    if ((unsigned int)config->op_mode == DRV_SKCIPHER_OP_MODE_ECB)
    {
        int block_size = g_skcipher_blocksize[config->alg_type];
        if (config->len % block_size != 0)
        {
            drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }

    if (config->alg_type == DRV_SKCIPHER_ALG_TYPE_DES && config->key_len != DRV_SKCIPHER_KEY_LEN_64)
    {
        return DRV_AESDMA_FAIL;
    }

    if (config->alg_type == DRV_SKCIPHER_ALG_TYPE_TDES && config->key_len != DRV_SKCIPHER_KEY_LEN_192)
    {
        return DRV_AESDMA_FAIL;
    }

    if (config->alg_type == DRV_SKCIPHER_ALG_TYPE_SM4 && config->key_len != DRV_SKCIPHER_KEY_LEN_128)
    {
        return DRV_AESDMA_FAIL;
    }

    return DRV_AESDMA_SUCCESS;
}

u32 drv_skcipher_run(drv_skcipher_config *config)
{
#ifndef CONFIG_SGS_AESDMA_OPTEE
    CamOsTimespec_t start = {0}, end = {0};
    u32             timeout_ms = drv_aesdma_get_skcipher_timeout();
#endif /* CONFIG_SGS_AESDMA_OPTEE */
    if (CAM_OS_UNLIKELY(drv_skcipher_config_chk(config)))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return 0;
    }

    CamOsMutexLock(&skcipher_lock);
    CamOsMiuPipeFlush();
#ifdef CONFIG_SGS_AESDMA_OPTEE
    CamOsMemFlush((void *)CAM_OS_ALIGN_DOWN((unsigned long)config->src_virt, 64), CAM_OS_ALIGN_UP(config->len, 64));
    CamOsMemFlush((void *)CAM_OS_ALIGN_DOWN((unsigned long)config->dst_virt, 64), CAM_OS_ALIGN_UP(config->len, 64));
    if (drv_skcipher_tee_run(config))
    {
        drv_aesdma_log_error("[%s,%d] drv_skcipher_tee_run FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }
#else
    hal_skcipher_set_filein_addr(CamOsMemPhysToMiu((ss_phys_addr_t)config->src_phys));
    hal_skcipher_set_xiu_length(config->len);
    hal_skcipher_set_fileout_addr(CamOsMemPhysToMiu((ss_phys_addr_t)config->dst_phys), config->len);

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    hal_skcipher_set_multi_round(config->mround_num);
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

    if (CAM_OS_UNLIKELY(hal_skcipher_set_key_sel(config->key_sel)))
    {
        drv_aesdma_log_error("[%s,%d] set key FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (config->alg_type == DRV_SKCIPHER_ALG_TYPE_AES && CAM_OS_UNLIKELY(hal_skcipher_set_key_len(config->key_len)))
    {
        drv_aesdma_log_error("[%s,%d] set keylen FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (config->key_sel == DRV_SKCIPHER_KEY_SEL_SW)
    {
        hal_skcipher_set_cipher_key((u16 *)config->swkey, config->key_len);
    }

    if (config->iv)
    {
        hal_skcipher_set_iv((u16 *)config->iv);
    }

    if (CAM_OS_UNLIKELY(hal_skcipher_set_op_mode(config->op_mode)))
    {
        drv_aesdma_log_error("[%s,%d] set opmode FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (CAM_OS_UNLIKELY(hal_skcipher_set_op_dir(config->op_dir)))
    {
        drv_aesdma_log_error("[%s,%d] set opdir FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (CAM_OS_UNLIKELY(hal_skcipher_set_alg_type(config->alg_type)))
    {
        drv_aesdma_log_error("[%s,%d] set algtype FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

#ifdef SUPPORT_DRV_AESDMA_SCA
    if ((config->alg_type == DRV_SKCIPHER_ALG_TYPE_AES) && hal_aesdma_get_sca_init() && hal_aesdma_polling_sca_rng())
    {
        hal_aesdma_regenerate_sca_rng();
    }
#endif /* SUPPORT_DRV_AESDMA_SCA */

    hal_skcipher_file_out_enable(1);
    if (config->async)
    {
        hal_skcipher_set_int_enable(1);
    }
    else
    {
        hal_skcipher_set_int_enable(0);
    }

    CamOsGetMonotonicTime(&start);

    // flush src & invalid dst
    CamOsMemFlush((void *)CAM_OS_ALIGN_DOWN((unsigned long)config->src_virt, 64), CAM_OS_ALIGN_UP(config->len, 64));
    CamOsMemFlush((void *)CAM_OS_ALIGN_DOWN((unsigned long)config->dst_virt, 64), CAM_OS_ALIGN_UP(config->len, 64));

    hal_skcipher_start(1);

    if (config->async)
    {
        if (!drv_skcipher_wait_done_timeout(timeout_ms))
        {
            drv_aesdma_log_error("[%s] timeout,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
            goto fail;
        }
        CamOsGetMonotonicTime(&end);
        drv_aesdma_skcipher_record(config->len, CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_US));
    }
    else
    {
        while (!hal_skcipher_done())
        {
            CamOsGetMonotonicTime(&end);
            if (CAM_OS_UNLIKELY(CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_MS) > timeout_ms))
            {
                drv_aesdma_log_error("[%s] timeout,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
                goto fail;
            }
        }
        drv_aesdma_skcipher_record(config->len, CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_US));
    }

    hal_skcipher_reset();
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    if (CAM_OS_UNLIKELY(drv_aesdma_add_skcipher_count_one()))
    {
        drv_aesdma_log_info("[%s,%d] count overflow\r\n", __FUNCTION__, __LINE__);
    }

    CamOsMutexUnlock(&skcipher_lock);

#ifdef SECRET_MSG_PRINT
    drv_aesdma_log_debug("[%s] config->dst_phys = 0x%llx\r\n", __FUNCTION__, config->dst_phys);
    drv_aesdma_log_debug("[%s] config->dst_virt = 0x%px\r\n", __FUNCTION__, config->dst_virt);
    if (config->dst_virt)
    {
        drv_aesdma_log_debug("[%s] config->dst_virt, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data(config->dst_virt, config->len);
    }
#endif /* SECRET_MSG_PRINT */

    return config->len;

fail:
#ifndef CONFIG_SGS_AESDMA_OPTEE
    hal_skcipher_reset();
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    CamOsMutexUnlock(&skcipher_lock);

    return 0;
}

//***********************************************************************************************************
// Hash
//***********************************************************************************************************
static u32 hash_timeout_ms     = 5000;
const u8   g_hash_digestsize[] = {[DRV_HASH_ALG_TYPE_SHA1]   = DRV_HASH_DIGEST_SIZE_SHA1,
                                [DRV_HASH_ALG_TYPE_SHA256] = DRV_HASH_DIGEST_SIZE_SHA256,
#ifdef SUPPORT_DRV_AESDMA_SHA2_512
                                [DRV_HASH_ALG_TYPE_SHA384]     = DRV_HASH_DIGEST_SIZE_SHA384,
                                [DRV_HASH_ALG_TYPE_SHA512]     = DRV_HASH_DIGEST_SIZE_SHA512,
                                [DRV_HASH_ALG_TYPE_SHA512_224] = DRV_HASH_DIGEST_SIZE_SHA512_224,
                                [DRV_HASH_ALG_TYPE_SHA512_256] = DRV_HASH_DIGEST_SIZE_SHA512_256,
#endif
                                [DRV_HASH_ALG_TYPE_SM3] = DRV_HASH_DIGEST_SIZE_SM3};

u32 drv_aesdma_set_hash_timeout(u32 timeout)
{
    hash_timeout_ms = timeout;
    return 0;
}

u32 drv_aesdma_get_hash_timeout(void)
{
    return hash_timeout_ms;
}

static u8 drv_hash_config_chk(drv_hash_config *config)
{
#ifdef SECRET_MSG_PRINT
    drv_aesdma_log_debug("[%s] config = %px\r\n", __FUNCTION__, config);
    drv_aesdma_log_debug("[%s] config->alg_type = %d\r\n", __FUNCTION__, config->alg_type);
    drv_aesdma_log_debug("[%s] config->work_mode = %d\r\n", __FUNCTION__, config->work_mode);
    drv_aesdma_log_debug("[%s] config->len = %d\r\n", __FUNCTION__, config->len);
    drv_aesdma_log_debug("[%s] config->async = %d\r\n", __FUNCTION__, config->async);
    drv_aesdma_log_debug("[%s] config->ctx = %px\r\n", __FUNCTION__, config->ctx);
    if (config->ctx)
    {
        drv_aesdma_log_debug("[%s] config->ctx->hw_count = %llu\r\n", __FUNCTION__, config->ctx->hw_count);
    }
    drv_aesdma_log_debug("[%s] config->src_phys = 0x%llx\r\n", __FUNCTION__, config->src_phys);
    drv_aesdma_log_debug("[%s] config->src_virt = %px\r\n", __FUNCTION__, config->src_virt);
    if (config->src_virt)
    {
        drv_aesdma_log_debug("[%s] config->src_virt, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data(config->src_virt, config->len);
    }
#endif
    if (config->ctx == NULL && (unsigned int)config->work_mode == DRV_HASH_WORK_MODE_MANUAL)
    {
        drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }
    if (config->src_phys == 0 || config->src_virt == NULL)
    {
        drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    return DRV_AESDMA_SUCCESS;
}

u32 drv_hash_manual_init(drv_hash_state *ctx)
{
    if (ctx)
    {
        CamOsMemset(ctx, 0, sizeof(drv_hash_state));
    }
    else
    {
        drv_aesdma_log_error("[%s,%d] FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

// auto mode:get result from config->digest directly
// manuel mode:need call drv_hash_manual_final soon,then get result from config->digest
u32 drv_hash_run(drv_hash_config *config)
{
#ifndef CONFIG_SGS_AESDMA_OPTEE
    CamOsTimespec_t start = {0}, end = {0};
    u32             timeout_ms = drv_aesdma_get_hash_timeout();
#endif /* CONFIG_SGS_AESDMA_OPTEE */
    int digest_size = 0;
    if (CAM_OS_UNLIKELY(drv_hash_config_chk(config)))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    CamOsMutexLock(&hash_lock);
    CamOsMiuPipeFlush();
    digest_size = g_hash_digestsize[config->alg_type];
#ifdef CONFIG_SGS_AESDMA_OPTEE
    CamOsMemFlush((void *)CAM_OS_ALIGN_DOWN((unsigned long)config->src_virt, 64), CAM_OS_ALIGN_UP(config->len, 64));
    if (drv_hash_tee_run(config))
    {
        drv_aesdma_log_error("[%s,%d] drv_hash_tee_run FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }
#else
    if (hal_hash_set_alg_type((u32)config->alg_type))
    {
        drv_aesdma_log_error("[%s,%d] set algtype FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (config->ctx && config->ctx->hw_count)
    {
        hal_hash_write_init_value((u32 *)config->ctx->state);
        hal_hash_write_word_cnt(config->ctx->hw_count >> 2); // in unit of 4-bytes
        hal_hash_set_init_hash_mode(1);
    }
    else
    {
        hal_hash_set_init_hash_mode(0);
    }

    hal_hash_set_address(CamOsMemPhysToMiu((ss_phys_addr_t)config->src_phys));
    hal_hash_set_length(config->len);

    if (CAM_OS_UNLIKELY(hal_hash_set_work_mode((u16)config->work_mode)))
    {
        drv_aesdma_log_error("[%s,%d] set workmode FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (config->async)
    {
        hal_hash_set_int_enable(1);
    }
    else
    {
        hal_hash_set_int_enable(0);
    }

    CamOsGetMonotonicTime(&start);
    CamOsMemFlush((void *)CAM_OS_ALIGN_DOWN((unsigned long)config->src_virt, 64), CAM_OS_ALIGN_UP(config->len, 64));

    hal_hash_start();

    if (config->async)
    {
        if (!drv_hash_wait_done_timeout(timeout_ms))
        {
            drv_aesdma_log_error("[%s] timeout,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
            goto fail;
        }
        CamOsGetMonotonicTime(&end);
        drv_aesdma_hash_record(config->len, CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_US));
    }
    else
    {
        while (!hal_hash_done())
        {
            CamOsGetMonotonicTime(&end);
            if (CAM_OS_UNLIKELY(CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_MS) > timeout_ms))
            {
                drv_aesdma_log_error("[%s] timeout,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
                goto fail;
            }
        }
        drv_aesdma_hash_record(config->len, CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_US));
    }

    if (config->work_mode == DRV_HASH_WORK_MODE_AUTO)
    {
        u8 *data                           = NULL;
        u8  temp[DRV_HASH_DIGEST_SIZE_MAX] = {0};
        int i                              = 0;

        if (config->async)
        {
            data = drv_aesdma_get_async_buf();
        }
        else
        {
            data = temp;
            hal_hash_read_out((u32 *)data);
        }

        for (i = 0; i < digest_size; i++)
        {
            config->digest[i] = data[DRV_HASH_DIGEST_SIZE_MAX - 1 - i];
        }
    }
    else if (config->work_mode == DRV_HASH_WORK_MODE_MANUAL)
    {
        if (config->async)
        {
            CamOsMemcpy((void *)config->ctx->state, drv_aesdma_get_async_buf(), DRV_HASH_DIGEST_SIZE_MAX);
        }
        else
        {
            hal_hash_read_out((u32 *)config->ctx->state);
        }
    }
    else
    {
        drv_aesdma_log_error("[%s,%d] work_mode not support\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    hal_hash_clear_reset();
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    if (CAM_OS_UNLIKELY(drv_aesdma_add_hash_count_one()))
    {
        drv_aesdma_log_info("[%s,%d] count overflow\r\n", __FUNCTION__, __LINE__);
    }

    CamOsMutexUnlock(&hash_lock);
    if (config->ctx)
    {
        config->ctx->hw_count += config->len;
    }

    if (config->ctx && config->ctx->hw_count)
    {
        drv_aesdma_log_debug("[%s] config->ctx->hw_count_new = %llu\r\n", __FUNCTION__, config->ctx->hw_count);
        drv_aesdma_log_debug("[%s] config->ctx = %px\r\n", __FUNCTION__, config->ctx);
        drv_aesdma_log_debug("[%s] config->ctx->state, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data((void *)config->ctx->state, digest_size);
    }

    if (config->digest)
    {
        drv_aesdma_log_debug("[%s] config->digest = %px\r\n", __FUNCTION__, config->digest);
        drv_aesdma_log_debug("[%s] config->digest, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data(config->digest, digest_size);
    }

    return DRV_AESDMA_SUCCESS;
fail:
#ifndef CONFIG_SGS_AESDMA_OPTEE
    hal_hash_clear_reset();
#endif /* SUPPORT_DRV_AESDMA_SCA */

    CamOsMutexUnlock(&hash_lock);
    return DRV_AESDMA_FAIL;
}

// only manuel mode use
u32 drv_hash_manual_final(drv_hash_config *config)
{
    u8 i = 0, count = 0;

    drv_aesdma_log_debug("[%s] config = %px\r\n", __FUNCTION__, config);
    drv_aesdma_log_debug("[%s] config->alg_type = %d\r\n", __FUNCTION__, config->alg_type);
    drv_aesdma_log_debug("[%s] config->work_mode = %d\r\n", __FUNCTION__, config->work_mode);
    drv_aesdma_log_debug("[%s] config->ctx = %px\r\n", __FUNCTION__, config->ctx);
    if (config->ctx)
    {
        drv_aesdma_log_debug("[%s] config->ctx->state, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data((void *)config->ctx->state, DRV_HASH_DIGEST_SIZE_MAX);
    }
    else
    {
        drv_aesdma_log_error("[%s] config->ctx is null.\r\n", __FUNCTION__);
        return DRV_AESDMA_FAIL;
    }
    drv_aesdma_log_debug("[%s] config->ctx->hw_count = %llu\r\n", __FUNCTION__, config->ctx->hw_count);

    count = g_hash_digestsize[config->alg_type];

    for (i = 0; i < count; i++)
    {
        config->digest[i] = config->ctx->state[DRV_HASH_DIGEST_SIZE_MAX - 1 - i];
    }

    drv_aesdma_log_debug("[%s] config->digest = %px\r\n", __FUNCTION__, config->digest);
    if (config->digest)
    {
        drv_aesdma_log_debug("[%s] config->digest, data = \r\n", __FUNCTION__);
        drv_aesdma_log_debug_dump_data(config->digest, count);
    }

    return DRV_AESDMA_SUCCESS;
}

u32 drv_hash_manual_run(drv_hash_config *config)
{
    u32 write_size = 0, buf_size = 0, buf_offset = 0, left_data = 0;
    u64 total_bits    = 0;
    u8 *manual_buf    = NULL;
    u8 *in_buf        = config->src_virt;
    u32 auto_max_size = HASH_AUTO_SIZE_MAX;
    u32 block_size    = 128;
    if (config->alg_type == DRV_HASH_ALG_TYPE_SHA1 || config->alg_type == DRV_HASH_ALG_TYPE_SHA256
        || config->alg_type == DRV_HASH_ALG_TYPE_SM3)
    {
        block_size = 64;
    }

    if (config->len <= auto_max_size)
    {
        config->work_mode = DRV_HASH_WORK_MODE_AUTO;
        return drv_hash_run(config);
    }
    else
    {
        drv_hash_state ctx = {0};

        config->ctx = &ctx;
        left_data   = config->len;
        total_bits  = (config->len << 3);
        buf_size    = auto_max_size + block_size;
        manual_buf  = CamOsMemAlloc(buf_size);
        if (manual_buf == NULL)
        {
            drv_aesdma_log_error("[%s,%d] CamOsMemAlloc FAIL\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }

        config->work_mode = DRV_HASH_WORK_MODE_MANUAL;
        drv_hash_manual_init(&ctx);

        while (left_data >= auto_max_size)
        {
            CamOsMemcpy(manual_buf, in_buf + buf_offset, auto_max_size);

            config->src_phys = CamOsMemVirtToPhys(manual_buf);
            config->src_virt = manual_buf;
            config->len      = auto_max_size;
            if (drv_hash_run(config))
            {
                CamOsMemRelease(manual_buf);
                return DRV_AESDMA_FAIL;
            }

            left_data -= auto_max_size;
            buf_offset += auto_max_size;
        }

        CamOsMemset(manual_buf, 0, buf_size);

        if (left_data > 0)
        {
            CamOsMemcpy(manual_buf, in_buf + buf_offset, left_data);
            write_size += left_data;
        }

        if ((left_data % block_size) < block_size - 8)
        {
            *((u8 *)manual_buf + write_size) = 0x80;
            write_size += (block_size - (left_data % block_size));
        }
        else
        {
            *((u8 *)manual_buf + write_size) = 0x80;
            write_size += (left_data / block_size + 1) * block_size + block_size;
        }
        *((u8 *)manual_buf + write_size - 1) = (total_bits >> 0) & 0xFF;
        *((u8 *)manual_buf + write_size - 2) = (total_bits >> 8) & 0xFF;
        *((u8 *)manual_buf + write_size - 3) = (total_bits >> 16) & 0xFF;
        *((u8 *)manual_buf + write_size - 4) = (total_bits >> 24) & 0xFF;
        *((u8 *)manual_buf + write_size - 5) = (total_bits >> 32) & 0xFF;
        *((u8 *)manual_buf + write_size - 6) = (total_bits >> 40) & 0xFF;
        *((u8 *)manual_buf + write_size - 7) = (total_bits >> 48) & 0xFF;
        *((u8 *)manual_buf + write_size - 8) = (total_bits >> 56) & 0xFF;

        config->src_phys = CamOsMemVirtToPhys(manual_buf);
        config->src_virt = manual_buf;
        config->len      = write_size;
        if (drv_hash_run(config))
        {
            CamOsMemRelease(manual_buf);
            return DRV_AESDMA_FAIL;
        }
        drv_hash_manual_final(config);
        if (manual_buf)
        {
            CamOsMemRelease(manual_buf);
        }
    }

    return DRV_AESDMA_SUCCESS;
}

//***********************************************************************************************************
// Akcipher
//***********************************************************************************************************
static u32 akcipher_timeout_ms = 5000;

u32 drv_aesdma_set_akcipher_timeout(u32 timeout)
{
    akcipher_timeout_ms = timeout;
    return 0;
}

u32 drv_aesdma_get_akcipher_timeout(void)
{
    return akcipher_timeout_ms;
}

static u8 drv_akcipher_config_chk(drv_akcipher_config *config)
{
#ifdef SECRET_MSG_PRINT
    drv_aesdma_log_debug("[%s] config = %px\r\n", __FUNCTION__, config);
    drv_aesdma_log_debug("[%s] config->key_sel = %d\r\n", __FUNCTION__, config->key_sel);
    drv_aesdma_log_debug("[%s] config->alg_type = %d\r\n", __FUNCTION__, config->alg_type);
    drv_aesdma_log_debug("[%s] config->key_n_len = %d\r\n", __FUNCTION__, config->key_n_len);
    drv_aesdma_log_debug("[%s] config->async = %d\r\n", __FUNCTION__, config->async);
    switch (config->alg_type)
    {
        case DRV_AKCIPHER_ALG_TYPE_RSA:
            drv_aesdma_log_debug("[%s] config->rsa.key_type = %d\r\n", __FUNCTION__, config->rsa.key_type);
            drv_aesdma_log_debug("[%s] config->rsa.key_e_len = %d\r\n", __FUNCTION__, config->rsa.key_e_len);
            drv_aesdma_log_debug("[%s] config->rsa.data_len = %d\r\n", __FUNCTION__, config->rsa.data_len);
            drv_aesdma_log_debug("[%s] config->rsa.key_n = %px\r\n", __FUNCTION__, config->rsa.key_n);
            if (config->rsa.key_n)
            {
                drv_aesdma_log_debug("[%s] config->rsa.key_n, data = \r\n", __FUNCTION__);
                drv_aesdma_log_debug_dump_data(config->rsa.key_n, config->key_n_len);
            }
            drv_aesdma_log_debug("[%s] config->rsa.key_e = %px\r\n", __FUNCTION__, config->rsa.key_e);
            if (config->rsa.key_e)
            {
                drv_aesdma_log_debug("[%s] config->rsa.key_e, data = \r\n", __FUNCTION__);
                drv_aesdma_log_debug_dump_data(config->rsa.key_e, config->rsa.key_e_len);
            }
            drv_aesdma_log_debug("[%s] config->rsa.src_virt = %px\r\n", __FUNCTION__, config->rsa.src_virt);
            if (config->rsa.src_virt)
            {
                drv_aesdma_log_debug("[%s] config->rsa.src_virt, data = \r\n", __FUNCTION__);
                drv_aesdma_log_debug_dump_data(config->rsa.src_virt, config->rsa.data_len);
            }
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT:
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD:
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY:
            drv_aesdma_log_debug("[%s] config->ecc.curve = %px\r\n", __FUNCTION__, config->ecc.curve);
            drv_aesdma_log_debug("[%s] config->ecc.point_g = %px\r\n", __FUNCTION__, config->ecc.point_g);
            if (config->ecc.point_g && config->ecc.curve)
            {
                PRINT_BIG_NUM("point g X", config->ecc.point_g->X, config->ecc.curve->precision);
                PRINT_BIG_NUM("point g Y", config->ecc.point_g->Y, config->ecc.curve->precision);
            }
            drv_aesdma_log_debug("[%s] config->ecc.point_p = %px\r\n", __FUNCTION__, config->ecc.point_p);
            if (config->ecc.point_p && config->ecc.curve)
            {
                PRINT_BIG_NUM("point p X", config->ecc.point_p->X, config->ecc.curve->precision);
                PRINT_BIG_NUM("point p Y", config->ecc.point_p->Y, config->ecc.curve->precision);
            }
            drv_aesdma_log_debug("[%s] config->ecc.K = %px\r\n", __FUNCTION__, config->ecc.K);
            if (config->ecc.K && config->ecc.curve)
            {
                PRINT_BIG_NUM("K", config->ecc.K, config->ecc.curve->precision);
            }
            drv_aesdma_log_debug("[%s] config->ecc.S = %px\r\n", __FUNCTION__, config->ecc.S);
            if (config->ecc.S && config->ecc.curve)
            {
                PRINT_BIG_NUM("S", config->ecc.S, config->ecc.curve->precision);
            }
            drv_aesdma_log_debug("[%s] config->ecc.T = %px\r\n", __FUNCTION__, config->ecc.T);
            if (config->ecc.T && config->ecc.curve)
            {
                PRINT_BIG_NUM("T", config->ecc.T, config->ecc.curve->precision);
            }
            drv_aesdma_log_debug("[%s] config->ecc.in_curve = %px\r\n", __FUNCTION__, config->ecc.in_curve);
            if (config->ecc.in_curve && config->ecc.curve)
            {
                drv_aesdma_log_debug("[%s] config->ecc.in_curve = %d\r\n", __FUNCTION__, *config->ecc.in_curve);
            }
            break;
        default:
            drv_aesdma_log_error("[%s] alg type not support\r\n", __FUNCTION__);
    }
#endif /* SECRET_MSG_PRINT */
    if ((u16)config->key_n_len == 0)
    {
        drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    if (config->alg_type == DRV_AKCIPHER_ALG_TYPE_RSA)
    {
        if (config->rsa.key_n == NULL || config->rsa.key_e == NULL || config->rsa.src_virt == NULL
            || config->rsa.dst_virt == NULL)
        {
            drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }
    else if (config->alg_type == DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT)
    {
        if (config->ecc.curve == NULL || config->ecc.point_out == NULL || config->ecc.point_g == NULL
            || config->ecc.K == NULL)
        {
            drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }
    else if (config->alg_type == DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD)
    {
        if (config->ecc.curve == NULL || config->ecc.point_out == NULL || config->ecc.point_g == NULL
            || config->ecc.S == NULL || config->ecc.T == NULL)
        {
            drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }
    else if (config->alg_type == DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY)
    {
        if (config)
        {
            if (config->ecc.curve == NULL || config->ecc.in_curve == NULL || config->ecc.point_g == NULL)
            {
                drv_aesdma_log_error("[%s,%d] config error\r\n", __FUNCTION__, __LINE__);
                return DRV_AESDMA_FAIL;
            }
        }
    }

    return DRV_AESDMA_SUCCESS;
}

u32 drv_akcipher_run(drv_akcipher_config *config)
{
#ifndef CONFIG_SGS_AESDMA_OPTEE
    CamOsTimespec_t start = {0}, end = {0};
    u32             timeout_ms = drv_aesdma_get_akcipher_timeout();
#endif /* CONFIG_SGS_AESDMA_OPTEE */
    u16 i = 0;
    i     = i; // to avoid unused variable check

    if (CAM_OS_UNLIKELY(drv_akcipher_config_chk(config)))
    {
        drv_aesdma_log_error("[%s,%d] check config FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    CamOsMutexLock(&akcipher_lock);
#ifdef CONFIG_SGS_AESDMA_OPTEE
    if (drv_akcipher_tee_run(config))
    {
        drv_aesdma_log_error("[%s,%d] drv_akcipher_tee_run FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }
#else
    hal_akcipher_reset();

    if (CAM_OS_UNLIKELY(hal_akcipher_set_key_len((u16)config->key_n_len)))
    {
        drv_aesdma_log_error("[%s,%d] set keylen or precision FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (CAM_OS_UNLIKELY(hal_akcipher_set_key_sel((u16)config->key_sel)))
    {
        drv_aesdma_log_error("[%s,%d] set keysel FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    if (CAM_OS_UNLIKELY(hal_akcipher_set_alg_type((u16)config->alg_type)))
    {
        drv_aesdma_log_error("[%s,%d] set algtype FAIL\r\n", __FUNCTION__, __LINE__);
        goto fail;
    }

    hal_akcipher_ind32_ctrl(1); // write

    switch (config->alg_type)
    {
        case DRV_AKCIPHER_ALG_TYPE_RSA:
            if (CAM_OS_UNLIKELY(hal_akcipher_set_key_type((u16)config->rsa.key_type)))
            {
                drv_aesdma_log_error("[%s,%d] set keytype FAIL\r\n", __FUNCTION__, __LINE__);
                goto fail;
            }
            // if key_n_len,key_e_len is not 4*n,align it
            hal_akcipher_load_data(RSA_A_BASE_ADDR, (u8 *)config->rsa.src_virt,
                                   CAM_OS_ALIGN_UP(config->rsa.data_len, 4), config->key_n_len);
            hal_akcipher_load_data(RSA_E_BASE_ADDR, (u8 *)config->rsa.key_e, CAM_OS_ALIGN_UP(config->rsa.key_e_len, 4),
                                   config->key_n_len);
            hal_akcipher_load_data(RSA_N_BASE_ADDR, (u8 *)config->rsa.key_n, CAM_OS_ALIGN_UP(config->key_n_len, 4),
                                   config->key_n_len);
            break;
#ifdef SUPPORT_DRV_AESDMA_SM
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT:
            hal_ecc_load_input(AESDMA_ECC_START_BASE_GX, config->ecc.point_g->X, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_GY, config->ecc.point_g->Y, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_K, config->ecc.K, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_A, config->ecc.curve->A, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_R_SQR, config->ecc.curve->RSqr, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_N, config->ecc.curve->P, config->ecc.curve->precision);
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD:
            hal_ecc_load_input(AESDMA_ECC_START_BASE_GX, config->ecc.point_g->X, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_GY, config->ecc.point_g->Y, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_S, config->ecc.S, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_PX, config->ecc.point_p->X, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_PY, config->ecc.point_p->Y, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_T, config->ecc.T, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_A, config->ecc.curve->A, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_R_SQR, config->ecc.curve->RSqr, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_N, config->ecc.curve->P, config->ecc.curve->precision);
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY:
            hal_ecc_load_input(AESDMA_ECC_START_BASE_GX, config->ecc.point_g->X, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_GY, config->ecc.point_g->Y, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_A, config->ecc.curve->A, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_B, config->ecc.curve->B, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_R_SQR, config->ecc.curve->RSqr, config->ecc.curve->precision);
            hal_ecc_load_input(AESDMA_ECC_START_BASE_N, config->ecc.curve->P, config->ecc.curve->precision);
            break;
#endif /* SUPPORT_DRV_AESDMA_SM */
        default:
            drv_aesdma_log_error("[%s,%d] alg_type not support\r\n", __FUNCTION__, __LINE__);
            goto fail;
    }

    if (config->async)
    {
        hal_akcipher_set_int_enable(1);
    }
    else
    {
        hal_akcipher_set_int_enable(0);
    }

    CamOsGetMonotonicTime(&start);
    // rsa_run
    hal_akcipher_start();

    if (config->async)
    {
        if (!drv_akcipher_wait_done_timeout(timeout_ms))
        {
            drv_aesdma_log_error("[%s] timeout,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
            goto fail;
        }
        CamOsGetMonotonicTime(&end);
        drv_aesdma_akcipher_record(config->key_n_len, CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_US));
    }
    else
    {
        while (!hal_akcipher_done())
        {
            CamOsGetMonotonicTime(&end);
            if (CAM_OS_UNLIKELY(CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_MS) > timeout_ms))
            {
                drv_aesdma_log_error("[%s] timeout,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
                goto fail;
            }
        }
        drv_aesdma_akcipher_record(config->key_n_len, CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_US));
    }

    hal_akcipher_ind32_ctrl(0); // read

    switch (config->alg_type)
    {
        case DRV_AKCIPHER_ALG_TYPE_RSA:
            if (CAM_OS_UNLIKELY(hal_akcipher_save_result((u32 *)config->rsa.dst_virt, config->key_n_len / 4)))
            {
                drv_aesdma_log_error("[%s,%d] save result FAIL\r\n", __FUNCTION__, __LINE__);
                goto fail;
            }
            break;
#ifdef SUPPORT_DRV_AESDMA_SM
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT:
            for (i = 0; i < config->ecc.curve->precision; i++)
            {
                hal_ecc_set_file_out_addr(ECC_D_BASE_ADDR + AESDMA_ECC_START_BASE_OX * config->ecc.curve->precision
                                          + i);
                hal_akcipher_file_out_start();
                config->ecc.point_out->X[i] = hal_ecc_file_out();
            }
            for (i = 0; i < config->ecc.curve->precision; i++)
            {
                hal_ecc_set_file_out_addr(ECC_D_BASE_ADDR + AESDMA_ECC_START_BASE_OY * config->ecc.curve->precision
                                          + i);
                hal_akcipher_file_out_start();
                config->ecc.point_out->Y[i] = hal_ecc_file_out();
            }
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD:
            for (i = 0; i < config->ecc.curve->precision; i++)
            {
                hal_ecc_set_file_out_addr(ECC_D_BASE_ADDR + AESDMA_ECC_START_BASE_OX * config->ecc.curve->precision
                                          + i);
                hal_akcipher_file_out_start();
                config->ecc.point_out->X[i] = hal_ecc_file_out();
            }
            for (i = 0; i < config->ecc.curve->precision; i++)
            {
                hal_ecc_set_file_out_addr(ECC_D_BASE_ADDR + AESDMA_ECC_START_BASE_OY * config->ecc.curve->precision
                                          + i);
                hal_akcipher_file_out_start();
                config->ecc.point_out->Y[i] = hal_ecc_file_out();
            }
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY:
            *config->ecc.in_curve = hal_ecc_point_verify_res();
            break;
#endif /* SUPPORT_DRV_AESDMA_SM */
        default:
            drv_aesdma_log_error("[%s,%d] alg_type not support\r\n", __FUNCTION__, __LINE__);
    }

    hal_akcipher_file_out_end();
    hal_akcipher_reset();
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    if (CAM_OS_UNLIKELY(drv_aesdma_add_akcipher_count_one()))
    {
        drv_aesdma_log_info("[%s,%d] count overflow\r\n", __FUNCTION__, __LINE__);
    }

    CamOsMutexUnlock(&akcipher_lock);

#ifdef SECRET_MSG_PRINT
    switch (config->alg_type)
    {
        case DRV_AKCIPHER_ALG_TYPE_RSA:
            if (config->rsa.dst_virt)
            {
                drv_aesdma_log_debug("[%s] config->rsa.dst_virt = %px\r\n", __FUNCTION__, config->rsa.dst_virt);
                drv_aesdma_log_debug("[%s] config->rsa.dst_virt, data = \r\n", __FUNCTION__);
                drv_aesdma_log_debug_dump_data(config->rsa.dst_virt, config->key_n_len);
            }
            break;
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT:
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_MULT_AND_ADD:
        case DRV_AKCIPHER_ALG_TYPE_ECC_POINT_VERIFY:
            drv_aesdma_log_debug("[%s] config->ecc.point_out = %px\r\n", __FUNCTION__, config->ecc.point_out);
            if (config->ecc.point_out && config->ecc.curve)
            {
                PRINT_BIG_NUM("point out X", config->ecc.point_out->X, config->ecc.curve->precision);
                PRINT_BIG_NUM("point out Y", config->ecc.point_out->Y, config->ecc.curve->precision);
            }
            break;
        default:
            drv_aesdma_log_error("[%s,%d] alg_type not support\r\n", __FUNCTION__, __LINE__);
    }
#endif /* SECRET_MSG_PRINT */

    return DRV_AESDMA_SUCCESS;
fail:
#ifndef CONFIG_SGS_AESDMA_OPTEE
    hal_akcipher_reset();
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    CamOsMutexUnlock(&akcipher_lock);

    return DRV_AESDMA_FAIL;
}

//***********************************************************************************************************
// Rng
//***********************************************************************************************************
#define DRV_RNG_TIMEOUT_MS 5000

u16 drv_rng_read(void)
{
    u16 ret = 0;
#ifdef CONFIG_SGS_AESDMA_OPTEE
    if (drv_rng_tee_run(2, (u8 *)&ret))
    {
        ret = 0;
    }
#else
    if (hal_rng_ready())
    {
        ret = hal_rng_read();
    }
    else
    {
        ret = 0;
        drv_aesdma_log_error("[%s,%d] hwrng not ready\r\n", __FUNCTION__, __LINE__);
    }
#endif /* CONFIG_SGS_AESDMA_OPTEE */
    if (CAM_OS_UNLIKELY(drv_aesdma_add_rng_count_one()))
    {
        drv_aesdma_log_info("[%s,%d] count overflow\r\n", __FUNCTION__, __LINE__);
    }

    return ret;
}

//***********************************************************************************************************
// AESDMA FEATURE FUNC
//***********************************************************************************************************
unsigned int drv_aesdma_get_feature(drv_aesdma_feature func)
{
    int ret       = 0;
    int clk_index = 0;

    clk_index = HAL_AESDMA_CLK_INDEX_AESDMA;
    clk_index = clk_index;
    if (func == DRV_AESDMA_FEATURE_RNG_INIT)
    {
        clk_index = HAL_AESDMA_CLK_INDEX_RNG;
    }
    if (drv_aesdma_set_clk_state_index(clk_index, DRV_AESDMA_ENABLE))
    {
        drv_aesdma_log_error("[%s,%d] set clk state fail\r\n", __FUNCTION__, __LINE__);
        return 0;
    }

#ifdef CONFIG_SGS_AESDMA_OPTEE
    {
        drv_tee_feature_config config;
        CamOsMemset(&config, 0, sizeof(drv_tee_feature_config));
        switch (func)
        {
#ifdef SUPPORT_DRV_AESDMA_SCA
            case DRV_AESDMA_FEATURE_SCA:
                config.sca_init[0] = 1;
                drv_fearture_tee_run(&config);
                ret = config.sca_init[0];
                break;
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_AESDMA_MCG
            case DRV_AESDMA_FEATURE_MCG:
                config.mcg_init[0] = 1;
                drv_fearture_tee_run(&config);
                ret = config.mcg_init[0];
                break;
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
            case DRV_AESDMA_FEATURE_PA:
                config.pa_init[0] = 1;
                drv_fearture_tee_run(&config);
                ret = config.pa_init[0];
                break;
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
            case DRV_AESDMA_FEATURE_RNG_INIT:
                config.rng_init[0] = 1;
                drv_fearture_tee_run(&config);
                ret = config.rng_init[0];
                break;
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
            case DRV_AESDMA_FEATURE_MROUND:
                config.mround[0] = 1;
                drv_fearture_tee_run(&config);
                ret = config.mround[0];
                break;
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

            default:
                drv_aesdma_log_error("[%s,%d] get feature fail\r\n", __FUNCTION__, __LINE__);
                ret = 0;
                break;
        }
    }
#else
    switch (func)
    {
#ifdef SUPPORT_DRV_AESDMA_SCA
        case DRV_AESDMA_FEATURE_SCA:
            ret = hal_aesdma_get_sca_init();
            break;
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_AESDMA_MCG
        case DRV_AESDMA_FEATURE_MCG:
            ret = hal_aesdma_get_mcg_init();
            break;
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
        case DRV_AESDMA_FEATURE_PA:
            ret = hal_aesdma_get_pa_init();
            break;
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
        case DRV_AESDMA_FEATURE_RNG_INIT:
            ret = hal_get_rng_init();
            break;
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
        case DRV_AESDMA_FEATURE_MROUND:
            ret = hal_skcipher_get_multi_round();
            break;
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

        default:
            drv_aesdma_log_error("[%s,%d] get feature fail\r\n", __FUNCTION__, __LINE__);
            ret = 0;
            break;
    }
#endif /* CONFIG_SGS_AESDMA_OPTEE */
    if (drv_aesdma_set_clk_state_index(clk_index, DRV_AESDMA_DISABLE))
    {
        drv_aesdma_log_error("[%s,%d] set clk state fail\r\n", __FUNCTION__, __LINE__);
        return 0;
    }

    return ret;
}

unsigned int drv_aesdma_set_feature(drv_aesdma_feature func, unsigned int enable)
{
    int clk_index = 0;

    clk_index = HAL_AESDMA_CLK_INDEX_AESDMA;
    clk_index = clk_index;
    if (func == DRV_AESDMA_FEATURE_RNG_INIT)
    {
        clk_index = HAL_AESDMA_CLK_INDEX_RNG;
    }

    if (drv_aesdma_set_clk_state_index(clk_index, DRV_AESDMA_ENABLE))
    {
        drv_aesdma_log_error("[%s,%d] set clk state fail\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }
#ifdef CONFIG_SGS_AESDMA_OPTEE
    {
        drv_tee_feature_config config;
        CamOsMemset(&config, 0, sizeof(drv_tee_feature_config));
        switch (func)
        {
#ifdef SUPPORT_DRV_AESDMA_SCA
            case DRV_AESDMA_FEATURE_SCA:
                config.sca_init[1] = 1;
                config.sca_init[2] = enable;
                drv_fearture_tee_run(&config);
                break;
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_AESDMA_MCG
            case DRV_AESDMA_FEATURE_MCG:
                config.mcg_init[1] = 1;
                config.mcg_init[2] = enable;
                drv_fearture_tee_run(&config);
                break;
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
            case DRV_AESDMA_FEATURE_PA:
                config.pa_init[1] = 1;
                config.pa_init[2] = enable;
                drv_fearture_tee_run(&config);
                break;
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
            case DRV_AESDMA_FEATURE_MROUND:
                config.mround[1] = 1;
                config.mround[2] = enable;
                drv_fearture_tee_run(&config);
                break;
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
            case DRV_AESDMA_FEATURE_RNG_INIT:
                config.rng_init[1] = 1;
                config.rng_init[2] = enable;
                drv_fearture_tee_run(&config);
                break;
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

            default:
                drv_aesdma_log_error("[%s,%d] set feature fail\r\n", __FUNCTION__, __LINE__);
                break;
        }
    }
#else
    switch (func)
    {
#ifdef SUPPORT_DRV_AESDMA_SCA
        case DRV_AESDMA_FEATURE_SCA:
            hal_aesdma_sca_init(enable);
            break;
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_AESDMA_MCG
        case DRV_AESDMA_FEATURE_MCG:
            hal_aesdma_mcg_init(enable);
            break;
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
        case DRV_AESDMA_FEATURE_PA:
            hal_aesdma_pa_init(enable);
            break;
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
        case DRV_AESDMA_FEATURE_MROUND:
            hal_skcipher_set_multi_round(enable);
            break;
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
        case DRV_AESDMA_FEATURE_RNG_INIT:
            hal_rng_init(enable);
            break;
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

        default:
            drv_aesdma_log_error("[%s,%d] set feature fail\r\n", __FUNCTION__, __LINE__);
            break;
    }

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    if (func == DRV_AESDMA_FEATURE_RNG_INIT)
    {
        CamOsTimespec_t start = {0}, end = {0};
        CamOsGetMonotonicTime(&start);
        while (!hal_rng_ready())
        {
            CamOsGetMonotonicTime(&end);
            if (CAM_OS_UNLIKELY(CamOsTimeDiff(&start, &end, CAM_OS_TIME_DIFF_MS) > DRV_RNG_TIMEOUT_MS))
            {
                drv_aesdma_log_error("[%s,%d] rng init timeout\r\n", __FUNCTION__, __LINE__);
                return DRV_AESDMA_FAIL;
            }
        }
    }
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

#endif /* CONFIG_SGS_AESDMA_OPTEE */
    if (drv_aesdma_set_clk_state_index(clk_index, DRV_AESDMA_DISABLE))
    {
        drv_aesdma_log_error("[%s,%d] set clk state fail\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }

    return DRV_AESDMA_SUCCESS;
}

unsigned int drv_aesdma_reset(void)
{
    int i = 0;
    for (i = 0; i < HAL_AESDMA_CLKS_NUM_MAX; i++)
    {
        if (drv_aesdma_set_clk_state_index(i, DRV_AESDMA_ENABLE))
        {
            drv_aesdma_log_error("[%s,%d] set clk state FAIL\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }
#ifdef CONFIG_SGS_AESDMA_OPTEE
    {
        drv_tee_feature_config config;

        CamOsMemset(&config, 0, sizeof(drv_tee_feature_config));
        config.skciphxer_reset = 1;
        config.akcipher_reset  = 1;
        config.hash_reset      = 1;
        config.rng_reset       = 1;
        drv_fearture_tee_run(&config);
    }
#else
    hal_skcipher_reset();
    hal_hash_clear_reset();
    hal_akcipher_reset();
    hal_rng_reset();
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    for (i = 0; i < HAL_AESDMA_CLKS_NUM_MAX; i++)
    {
        if (drv_aesdma_set_clk_state_index(i, DRV_AESDMA_DISABLE))
        {
            drv_aesdma_log_error("[%s,%d] set clk state FAIL\r\n", __FUNCTION__, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }

    return DRV_AESDMA_SUCCESS;
}

#ifdef __KERNEL__
EXPORT_SYMBOL(drv_skcipher_run);
EXPORT_SYMBOL(drv_hash_manual_init);
EXPORT_SYMBOL(drv_hash_run);
EXPORT_SYMBOL(drv_hash_manual_final);
EXPORT_SYMBOL(drv_akcipher_run);
EXPORT_SYMBOL(drv_rng_read);
#endif /* __KERNEL__ */