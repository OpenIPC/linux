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

#include <linux/platform_device.h>
#include <linux/spinlock.h>
#include <linux/scatterlist.h>
#include <linux/version.h>
#include <crypto/hash.h>
#include <crypto/internal/hash.h>
#include <crypto/scatterwalk.h>
#include "drv_aesdma_internal.h"
#include "hal_aesdma.h"
#include "drv_aesdma.h"
#if (LINUX_VERSION_CODE > KERNEL_VERSION(5, 1, 0))
#include <crypto/sm3.h>
#endif
#if (LINUX_VERSION_CODE < KERNEL_VERSION(6, 1, 0))
#include <crypto/sha.h>
#else
#include <crypto/sha1.h>
#include <crypto/sha2.h>
#endif

//***********************************************************************************************************
// Common
//***********************************************************************************************************

#if (LINUX_VERSION_CODE < KERNEL_VERSION(5, 1, 0))
#define SM3_DIGEST_SIZE (32)
#define SM3_BLOCK_SIZE  (64)
#endif

#define HASH_BUF_SIZE 4096

static u8 *                    drv_hash_buf_raw = NULL;
static u8 *                    drv_hash_buf     = NULL;
static int                     registered       = 0;
extern struct platform_device *g_drv_aesdma_pdev;

DEFINE_MUTEX(hash_buf_lock);

static int drv_hash_cra_init(struct crypto_tfm *tfm)
{
    crypto_ahash_set_reqsize(__crypto_ahash_cast(tfm), sizeof(drv_hash_state));
    drv_aesdma_set_clk_state_index(HAL_AESDMA_CLK_INDEX_AESDMA, DRV_AESDMA_ENABLE);
    return 0;
}

static void drv_hash_cra_exit(struct crypto_tfm *tfm)
{
    drv_aesdma_set_clk_state_index(HAL_AESDMA_CLK_INDEX_AESDMA, DRV_AESDMA_DISABLE);
}

static drv_hash_alg_type algname_to_type(const char *name)
{
    if (!strncmp(name, "sha1", strlen("sha1")) && strlen(name) == strlen("sha1"))
    {
        return DRV_HASH_ALG_TYPE_SHA1;
    }
    if (!strncmp(name, "sha256", strlen("sha256")) && strlen(name) == strlen("sha256"))
    {
        return DRV_HASH_ALG_TYPE_SHA256;
    }

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    if (!strncmp(name, "sha384", strlen("sha384")) && strlen(name) == strlen("sha384"))
    {
        return DRV_HASH_ALG_TYPE_SHA384;
    }
    if (!strncmp(name, "sha512", strlen("sha512")) && strlen(name) == strlen("sha512"))
    {
        return DRV_HASH_ALG_TYPE_SHA512;
    }
    if (!strncmp(name, "sha512_224", strlen("sha512_224")) && strlen(name) == strlen("sha512_224"))
    {
        return DRV_HASH_ALG_TYPE_SHA512_224;
    }
    if (!strncmp(name, "sha512_256", strlen("sha512_256")) && strlen(name) == strlen("sha512_256"))
    {
        return DRV_HASH_ALG_TYPE_SHA512_256;
    }
#endif // SUPPORT_DRV_AESDMA_SHA2_512

    if (!strncmp(name, "sm3", strlen("sm3")) && strlen(name) == strlen("sm3"))
    {
        return DRV_HASH_ALG_TYPE_SM3;
    }

    drv_aesdma_log_error("[%s,%d] not found algnames : %s\r\n", __FUNCTION__, __LINE__, name);

    return -1;
}

static int drv_ahash_init(struct ahash_request *req)
{
    drv_hash_state *actx = ahash_request_ctx(req);

    if (drv_hash_manual_init(actx))
    {
        drv_aesdma_log_error("[%s,%d] FAIL\r\n", __FUNCTION__, __LINE__);
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

static int drv_ahash_update(struct ahash_request *req)
{
    struct scatterlist *sg         = req->src;
    drv_hash_state *    actx       = ahash_request_ctx(req);
    drv_hash_config     config     = {0};
    u32                 buf_offset = 0;
    u32                 req_offset = 0;
    u32                 block_size = 0;

    actx->nbytes += req->nbytes;
    block_size       = crypto_ahash_blocksize(crypto_ahash_reqtfm(req));
    config.alg_type  = algname_to_type(crypto_ahash_alg_name(crypto_ahash_reqtfm(req)));
    config.work_mode = DRV_HASH_WORK_MODE_MANUAL;
    config.src_phys  = virt_to_phys(drv_hash_buf);
    config.src_virt  = drv_hash_buf;
    config.ctx       = actx;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        config.async = 1;
    }

    drv_aesdma_log_debug("[%s]req->nbytes : %d\r\n", __FUNCTION__, req->nbytes);
    drv_aesdma_log_debug("[%s]block_size : %d\r\n", __FUNCTION__, block_size);

    mutex_lock(&hash_buf_lock);
    // copy private to global buf
    if (actx->count)
    {
        memcpy(drv_hash_buf, actx->buf, actx->count);
        buf_offset = actx->count;
    }

    // traversal sglist
    while (sg && req_offset < req->nbytes)
    {
        u32 sg_offset = 0;
        u32 len       = 0;

        // data check,single sg length should not > 4096
        if (sg->length > HASH_BUF_SIZE)
        {
            drv_aesdma_log_error("[%s,%d] sg->length out of limit\r\n", __FUNCTION__, __LINE__);
            goto fail;
        }

        while (sg_offset < sg->length)
        {
            // copy data from sg until buf is full
            len = (sg->length - sg_offset) < (HASH_BUF_SIZE - buf_offset) ? sg->length - sg_offset
                                                                          : HASH_BUF_SIZE - buf_offset;
            scatterwalk_map_and_copy(drv_hash_buf + buf_offset, sg, sg_offset, len, 0);
            drv_aesdma_log_debug("[%s]copy from sg len=%d\r\n", __FUNCTION__, len);
            buf_offset += len;
            sg_offset += len;
            req_offset += len;
            // force trig
            if ((buf_offset == HASH_BUF_SIZE) || (req_offset >= req->nbytes && buf_offset >= block_size))
            {
                config.len = CAM_OS_ALIGN_DOWN(buf_offset, block_size);
                drv_hash_run(&config);
                if (buf_offset == HASH_BUF_SIZE)
                {
                    buf_offset = 0;
                }
            }
        }
        sg = sg_next(sg);
    }

    // copy partical to private buf
    if ((buf_offset - CAM_OS_ALIGN_DOWN(buf_offset, block_size)) > 0)
    {
        memcpy(actx->buf, drv_hash_buf + CAM_OS_ALIGN_DOWN(buf_offset, block_size),
               buf_offset - CAM_OS_ALIGN_DOWN(buf_offset, block_size));
    }
    actx->count = buf_offset - CAM_OS_ALIGN_DOWN(buf_offset, block_size);
    drv_aesdma_log_debug("[%s] actx->count = %lld \r\n", __FUNCTION__, actx->count);
    drv_aesdma_log_debug("[%s] actx->buf, data =\r\n", __FUNCTION__);
    drv_aesdma_log_debug_dump_data(actx->buf, actx->count);
    mutex_unlock(&hash_buf_lock);
    return DRV_AESDMA_SUCCESS;

fail:
    mutex_unlock(&hash_buf_lock);
    return DRV_AESDMA_FAIL;
}

static int drv_ahash_final(struct ahash_request *req)
{
    drv_hash_state *actx       = ahash_request_ctx(req);
    drv_hash_config config     = {0};
    u32             offset     = 0;
    u32             block_size = crypto_ahash_blocksize(crypto_ahash_reqtfm(req));
    u8              i          = (block_size == 64 ? 8 : 16);

    __be64 bit_lens = cpu_to_be64(actx->nbytes << 3);
    u32    rest     = actx->nbytes % block_size;
    u32    padlen   = (rest < block_size - i) ? (block_size - rest) : (block_size * 2 - rest);

    config.alg_type  = algname_to_type(crypto_ahash_alg_name(crypto_ahash_reqtfm(req)));
    config.work_mode = DRV_HASH_WORK_MODE_MANUAL;
    config.src_phys  = virt_to_phys(drv_hash_buf);
    config.src_virt  = drv_hash_buf;
    config.ctx       = actx;
    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
    {
        config.async = 1;
    }

    mutex_lock(&hash_buf_lock);
    // copy private to global buf
    if (actx->count)
    {
        drv_aesdma_log_debug("[%s,%d] actx->count = %llx \r\n", __FUNCTION__, __LINE__, actx->count);
        drv_aesdma_log_debug("[%s,%d] actx->buf, data =\r\n", __FUNCTION__, __LINE__);
        drv_aesdma_log_debug_dump_data(actx->buf, actx->count);
        memcpy(drv_hash_buf, actx->buf, actx->count);
        offset = actx->count;
    }

    // padding
    drv_hash_buf[offset] = 0x80;
    offset += 1;
    memset(drv_hash_buf + offset, 0, padlen);
    offset += padlen - 9;
    memcpy(drv_hash_buf + offset, &bit_lens, 8);

    // trig hash run
    config.len = rest + padlen;
    drv_hash_run(&config);
    mutex_unlock(&hash_buf_lock);

    // get final result
    config.digest = req->result;
    drv_hash_manual_final(&config);
    return DRV_AESDMA_SUCCESS;
}

static int drv_ahash_digest(struct ahash_request *req)
{
    if (drv_ahash_init(req))
    {
        return DRV_AESDMA_FAIL;
    }
    if (drv_ahash_update(req))
    {
        return DRV_AESDMA_FAIL;
    }
    if (drv_ahash_final(req))
    {
        return DRV_AESDMA_FAIL;
    }
    return DRV_AESDMA_SUCCESS;
}

static int drv_ahash_export(struct ahash_request *req, void *out)
{
    const drv_hash_state *ctx = ahash_request_ctx(req);

    memcpy(out, ctx, sizeof(*ctx));
    return 0;
}

static int drv_ahash_import(struct ahash_request *req, const void *in)
{
    drv_hash_state *ctx = ahash_request_ctx(req);

    memcpy(ctx, in, sizeof(*ctx));
    return 0;
}

//***********************************************************************************************************
// SHA256
//***********************************************************************************************************

static struct ahash_alg drv_ahash_sha256_alg = {.init            = drv_ahash_init,
                                                .update          = drv_ahash_update,
                                                .final           = drv_ahash_final,
                                                .digest          = drv_ahash_digest,
                                                .export          = drv_ahash_export,
                                                .import          = drv_ahash_import,
                                                .halg.statesize  = sizeof(drv_hash_state),
                                                .halg.digestsize = SHA256_DIGEST_SIZE,
                                                .halg.base       = {
                                                    .cra_name        = "sha256",
                                                    .cra_driver_name = "sha256-sgs-async",
                                                    .cra_priority    = 400,
                                                    .cra_flags       = CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
                                                    .cra_blocksize   = SHA256_BLOCK_SIZE,
                                                    .cra_ctxsize     = sizeof(drv_hash_state),
                                                    .cra_module      = THIS_MODULE,
                                                    .cra_init        = drv_hash_cra_init,
                                                    .cra_exit        = drv_hash_cra_exit,
                                                }};

//***********************************************************************************************************
// SHA1
//***********************************************************************************************************

static struct ahash_alg drv_ahash_sha1_alg = {
    .init            = drv_ahash_init,
    .update          = drv_ahash_update,
    .final           = drv_ahash_final,
    .digest          = drv_ahash_digest,
    .export          = drv_ahash_export,
    .import          = drv_ahash_import,
    .halg.statesize  = sizeof(drv_hash_state),
    .halg.digestsize = SHA1_DIGEST_SIZE,
    .halg.base       = {
        .cra_name        = "sha1",
        .cra_driver_name = "sha1-sgs-async",
        .cra_priority    = 400,
        .cra_flags       = CRYPTO_NOLOAD | CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
        .cra_blocksize   = SHA1_BLOCK_SIZE,
        .cra_ctxsize     = sizeof(drv_hash_state),
        .cra_module      = THIS_MODULE,
        .cra_init        = drv_hash_cra_init,
        .cra_exit        = drv_hash_cra_exit,
    }};

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
//***********************************************************************************************************
// SHA384
//***********************************************************************************************************

static struct ahash_alg drv_ahash_sha384_alg = {
    .init            = drv_ahash_init,
    .update          = drv_ahash_update,
    .final           = drv_ahash_final,
    .digest          = drv_ahash_digest,
    .export          = drv_ahash_export,
    .import          = drv_ahash_import,
    .halg.statesize  = sizeof(drv_hash_state),
    .halg.digestsize = SHA384_DIGEST_SIZE,
    .halg.base       = {
        .cra_name        = "sha384",
        .cra_driver_name = "sha384-sgs-async",
        .cra_priority    = 400,
        .cra_flags       = CRYPTO_NOLOAD | CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
        .cra_blocksize   = SHA384_BLOCK_SIZE,
        .cra_ctxsize     = sizeof(drv_hash_state),
        .cra_module      = THIS_MODULE,
        .cra_init        = drv_hash_cra_init,
        .cra_exit        = drv_hash_cra_exit,
    }};

//***********************************************************************************************************
// SHA512
//***********************************************************************************************************

static struct ahash_alg drv_ahash_sha512_alg = {
    .init            = drv_ahash_init,
    .update          = drv_ahash_update,
    .final           = drv_ahash_final,
    .digest          = drv_ahash_digest,
    .export          = drv_ahash_export,
    .import          = drv_ahash_import,
    .halg.statesize  = sizeof(drv_hash_state),
    .halg.digestsize = SHA512_DIGEST_SIZE,
    .halg.base       = {
        .cra_name        = "sha512",
        .cra_driver_name = "sha512-sgs-async",
        .cra_priority    = 400,
        .cra_flags       = CRYPTO_NOLOAD | CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
        .cra_blocksize   = SHA512_BLOCK_SIZE,
        .cra_ctxsize     = sizeof(drv_hash_state),
        .cra_module      = THIS_MODULE,
        .cra_init        = drv_hash_cra_init,
        .cra_exit        = drv_hash_cra_exit,
    }};

//***********************************************************************************************************
// SHA512_256
//***********************************************************************************************************

static struct ahash_alg drv_ahash_sha512_256_alg = {
    .init            = drv_ahash_init,
    .update          = drv_ahash_update,
    .final           = drv_ahash_final,
    .digest          = drv_ahash_digest,
    .export          = drv_ahash_export,
    .import          = drv_ahash_import,
    .halg.statesize  = sizeof(drv_hash_state),
    .halg.digestsize = SHA256_DIGEST_SIZE,
    .halg.base       = {
        .cra_name        = "sha512_256",
        .cra_driver_name = "sha512_256-sgs-async",
        .cra_priority    = 400,
        .cra_flags       = CRYPTO_NOLOAD | CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
        .cra_blocksize   = SHA512_BLOCK_SIZE,
        .cra_ctxsize     = sizeof(drv_hash_state),
        .cra_module      = THIS_MODULE,
        .cra_init        = drv_hash_cra_init,
        .cra_exit        = drv_hash_cra_exit,
    }};

//***********************************************************************************************************
// SHA512_224
//***********************************************************************************************************

static struct ahash_alg drv_ahash_sha512_224_alg = {
    .init            = drv_ahash_init,
    .update          = drv_ahash_update,
    .final           = drv_ahash_final,
    .digest          = drv_ahash_digest,
    .export          = drv_ahash_export,
    .import          = drv_ahash_import,
    .halg.statesize  = sizeof(drv_hash_state),
    .halg.digestsize = SHA224_DIGEST_SIZE,
    .halg.base       = {
        .cra_name        = "sha512_224",
        .cra_driver_name = "sha512_224-sgs-async",
        .cra_priority    = 400,
        .cra_flags       = CRYPTO_NOLOAD | CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
        .cra_blocksize   = SHA512_BLOCK_SIZE,
        .cra_ctxsize     = sizeof(drv_hash_state),
        .cra_module      = THIS_MODULE,
        .cra_init        = drv_hash_cra_init,
        .cra_exit        = drv_hash_cra_exit,
    }};

#endif // SUPPORT_DRV_AESDMA_SHA2_512

//***********************************************************************************************************
// SM3
//***********************************************************************************************************

#ifdef SUPPORT_DRV_AESDMA_SM

static struct ahash_alg drv_ahash_sm3_alg = {
    .init            = drv_ahash_init,
    .update          = drv_ahash_update,
    .final           = drv_ahash_final,
    .digest          = drv_ahash_digest,
    .export          = drv_ahash_export,
    .import          = drv_ahash_import,
    .halg.statesize  = sizeof(drv_hash_state),
    .halg.digestsize = SM3_DIGEST_SIZE,
    .halg.base       = {
        .cra_name        = "sm3",
        .cra_driver_name = "sm3-sgs-async",
        .cra_priority    = 400,
        .cra_flags       = CRYPTO_NOLOAD | CRYPTO_ALG_ASYNC | CRYPTO_ALG_KERN_DRIVER_ONLY,
        .cra_blocksize   = SM3_BLOCK_SIZE,
        .cra_ctxsize     = sizeof(drv_hash_state),
        .cra_module      = THIS_MODULE,
        .cra_init        = drv_hash_cra_init,
        .cra_exit        = drv_hash_cra_exit,
    }};
#endif

//***********************************************************************************************************
// REGISTER
//***********************************************************************************************************

int drv_hash_alg_register(void)
{
    drv_hash_buf_raw = kmalloc(HASH_BUF_SIZE + 63, GFP_KERNEL);
    drv_hash_buf     = (unsigned char *)CAM_OS_ALIGN_UP((unsigned long)drv_hash_buf_raw, 64);

    if (crypto_register_ahash(&drv_ahash_sha256_alg))
    {
        goto fail0;
    }
    if (crypto_register_ahash(&drv_ahash_sha1_alg))
    {
        goto fail1;
    }

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    if (crypto_register_ahash(&drv_ahash_sha384_alg))
    {
        goto fail2;
    }
    if (crypto_register_ahash(&drv_ahash_sha512_alg))
    {
        goto fail3;
    }
    if (crypto_register_ahash(&drv_ahash_sha512_256_alg))
    {
        goto fail4;
    }
    if (crypto_register_ahash(&drv_ahash_sha512_224_alg))
    {
        goto fail5;
    }
#endif // SUPPORT_DRV_AESDMA_SHA2_512

#ifdef SUPPORT_DRV_AESDMA_SM
    if (crypto_register_ahash(&drv_ahash_sm3_alg))
    {
        goto fail6;
    }
#endif
    registered = 1;
    return DRV_AESDMA_SUCCESS;
#ifdef SUPPORT_DRV_AESDMA_SM
    crypto_unregister_ahash(&drv_ahash_sm3_alg);
fail6:
#endif

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    crypto_unregister_ahash(&drv_ahash_sha512_224_alg);
fail5:
    crypto_unregister_ahash(&drv_ahash_sha512_256_alg);
fail4:
    crypto_unregister_ahash(&drv_ahash_sha512_alg);
fail3:
    crypto_unregister_ahash(&drv_ahash_sha384_alg);
fail2:
#endif // SUPPORT_DRV_AESDMA_SHA2_512

    crypto_unregister_ahash(&drv_ahash_sha1_alg);
fail1:
    crypto_unregister_ahash(&drv_ahash_sha256_alg);
fail0:
    return DRV_AESDMA_FAIL;
}

void drv_hash_alg_unregister(void)
{
    crypto_unregister_ahash(&drv_ahash_sha256_alg);
    crypto_unregister_ahash(&drv_ahash_sha1_alg);

#ifdef SUPPORT_DRV_AESDMA_SHA2_512
    crypto_unregister_ahash(&drv_ahash_sha384_alg);
    crypto_unregister_ahash(&drv_ahash_sha512_alg);
    crypto_unregister_ahash(&drv_ahash_sha512_224_alg);
    crypto_unregister_ahash(&drv_ahash_sha512_256_alg);
#endif // SUPPORT_DRV_AESDMA_SHA2_512

#ifdef SUPPORT_DRV_AESDMA_SM
    crypto_unregister_ahash(&drv_ahash_sm3_alg);
#endif
    kfree(drv_hash_buf_raw);
    registered = 0;
}

int drv_hash_alg_state(void)
{
    return registered;
}
