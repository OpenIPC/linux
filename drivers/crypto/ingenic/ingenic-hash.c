// SPDX-License-Identifier: GPL-2.0-only
/*
 * MD5 and SHA engine of the Ingenic A1
 *
 * Copyright (c) 2026 Dmitry Ermakov <7954832+dimerr@users.noreply.github.com>
 */

#include <crypto/engine.h>
#include <crypto/internal/hash.h>
#include <crypto/md5.h>
#include <crypto/scatterwalk.h>
#include <crypto/sha1.h>
#include <crypto/sha2.h>
#include <linux/bottom_half.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sizes.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/unaligned.h>

#define HSCR			0x00
#define HSCR_EN			BIT(0)
#define HSCR_SEL(x)		((x) << 1)
#define HSCR_INIT		BIT(4)
#define HSCR_DMAE		BIT(5)
#define HSCR_DMAS		BIT(6)
#define HSCR_DIRVS		BIT(7)
#define HSCR_DORVS		BIT(8)
#define HSCR_PS_4K		(3 << 28)
#define HSSR			0x04
#define HSINTM			0x08
#define HS_ORD			BIT(0)
#define HS_MRD			BIT(1)
#define HSSA			0x0c
#define HSTC			0x10
#define HSTC_UNIT		64
#define HSDO			0x18
#define HSCG			0x1c
#define HSCG_EN			BIT(0)

#define INGENIC_HASH_BUF	SZ_16K
#define INGENIC_HASH_TIMEOUT_MS	1000

static unsigned int min_len = 2048;
module_param(min_len, uint, 0644);
MODULE_PARM_DESC(min_len, "Messages shorter than this are hashed in software (bytes)");

struct ingenic_hash {
	struct device *dev;
	void __iomem *base;
	struct clk *clk;
	struct crypto_engine *engine;
	struct completion done;
	int irq;
	u8 *buf;
	dma_addr_t buf_dma;
	bool broken;
};

struct ingenic_hash_alg {
	struct ahash_engine_alg alg;
	struct ingenic_hash *hash;
	void (*sw)(const u8 *data, size_t len, u8 *out);
	u32 mode;
};

struct ingenic_hash_ctx {
	struct ingenic_hash_alg *alg;
	struct crypto_ahash *fallback;
};

struct ingenic_hash_reqctx {
	struct ahash_request fallback_req;	/* must be last */
};

static irqreturn_t ingenic_hash_irq(int irq, void *data)
{
	struct ingenic_hash *hash = data;
	u32 pending = readl(hash->base + HSSR) & readl(hash->base + HSINTM);

	if (!(pending & HS_MRD))
		return IRQ_NONE;

	writel(0, hash->base + HSINTM);
	writel(HS_ORD | HS_MRD, hash->base + HSSR);
	complete(&hash->done);

	return IRQ_HANDLED;
}

static void ingenic_hash_stop(struct ingenic_hash *hash)
{
	writel(0, hash->base + HSINTM);
	writel(HSCR_PS_4K, hash->base + HSCR);
	writel(HS_ORD | HS_MRD, hash->base + HSSR);
}

static int ingenic_hash_block(struct ingenic_hash *hash, u32 cr,
			      unsigned int len)
{
	dma_sync_single_for_device(hash->dev, hash->buf_dma, len,
				   DMA_TO_DEVICE);

	reinit_completion(&hash->done);

	writel(HS_ORD | HS_MRD, hash->base + HSSR);
	writel(cr | HSCR_DMAE, hash->base + HSCR);
	writel(len / HSTC_UNIT, hash->base + HSTC);
	writel(hash->buf_dma, hash->base + HSSA);
	writel(HS_MRD, hash->base + HSINTM);
	writel(cr | HSCR_DMAE | HSCR_DMAS, hash->base + HSCR);

	if (!wait_for_completion_timeout(&hash->done,
					 msecs_to_jiffies(INGENIC_HASH_TIMEOUT_MS))) {
		writel(0, hash->base + HSINTM);
		synchronize_irq(hash->irq);
		return -ETIMEDOUT;
	}

	return 0;
}

static int ingenic_hash_run(struct ingenic_hash *hash,
			    const struct ingenic_hash_alg *alg,
			    struct scatterlist *sg, unsigned int nbytes,
			    u8 *out)
{
	const struct hash_alg_common *halg = &alg->alg.base.halg;
	unsigned int bs = halg->base.cra_blocksize;
	u32 cr = HSCR_PS_4K | HSCR_EN | alg->mode;
	u64 total, pos, bits = (u64)nbytes << 3;
	unsigned int i, len, data;
	int ret;

	total = round_up((u64)nbytes + 1 + bs / 8, bs);

	ingenic_hash_stop(hash);
	writel(HSCG_EN, hash->base + HSCG);
	writel(cr, hash->base + HSCR);
	writel(cr | HSCR_INIT, hash->base + HSCR);

	for (pos = 0; pos < total; pos += len) {
		len = min(total - pos, INGENIC_HASH_BUF);
		data = pos < nbytes ? min(nbytes - (unsigned int)pos, len) : 0;

		if (data)
			memcpy_from_sglist(hash->buf, sg, pos, data);
		memset(hash->buf + data, 0, len - data);
		if (pos <= nbytes && nbytes - pos < len)
			hash->buf[nbytes - pos] = 0x80;
		if (pos + len == total) {
			if (alg->mode & HSCR_DIRVS)
				put_unaligned_be64(bits, hash->buf + len - 8);
			else
				put_unaligned_le64(bits, hash->buf + len - 8);
		}

		ret = ingenic_hash_block(hash, cr, len);
		if (ret)
			goto out_stop;
	}

	for (i = 0; i < halg->digestsize; i += 4)
		put_unaligned_le32(readl(hash->base + HSDO), out + i);

out_stop:
	ingenic_hash_stop(hash);

	return ret;
}

static int ingenic_hash_check(struct ingenic_hash *hash,
			      const struct ingenic_hash_alg *alg,
			      const u8 *msg, unsigned int len)
{
	u8 want[SHA512_DIGEST_SIZE], got[SHA512_DIGEST_SIZE];
	struct scatterlist sg;
	int ret;

	sg_init_one(&sg, msg, len);
	ret = ingenic_hash_run(hash, alg, &sg, len, got);
	if (ret)
		return ret;

	alg->sw(msg, len, want);

	return memcmp(want, got, alg->alg.base.halg.digestsize) ? -EBADMSG : 0;
}

static struct ingenic_hash_alg ingenic_hash_algs[6];

static int ingenic_hash_selftest(struct ingenic_hash *hash)
{
	static const unsigned int lens[] = {
		3, 111, 119, INGENIC_HASH_BUF + 200,
	};
	unsigned int i, j;
	int ret = 0;
	u8 *msg;

	msg = kmalloc(INGENIC_HASH_BUF + 200, GFP_KERNEL);
	if (!msg)
		return -ENOMEM;
	for (i = 0; i < INGENIC_HASH_BUF + 200; i++)
		msg[i] = i * 7 + (i >> 8);

	for (i = 0; !ret && i < ARRAY_SIZE(ingenic_hash_algs); i++)
		for (j = 0; !ret && j < ARRAY_SIZE(lens); j++)
			ret = ingenic_hash_check(hash, &ingenic_hash_algs[i],
						 msg, lens[j]);
	kfree(msg);

	return ret;
}

static struct ahash_request *ingenic_hash_fallback(struct ahash_request *req)
{
	struct ingenic_hash_ctx *ctx =
		crypto_ahash_ctx(crypto_ahash_reqtfm(req));
	struct ingenic_hash_reqctx *rctx = ahash_request_ctx(req);
	struct ahash_request *fb = &rctx->fallback_req;

	ahash_request_set_tfm(fb, ctx->fallback);
	ahash_request_set_callback(fb, req->base.flags & CRYPTO_TFM_REQ_MAY_SLEEP,
				   NULL, NULL);
	ahash_request_set_crypt(fb, req->src, req->result, req->nbytes);

	return fb;
}

static int ingenic_hash_init(struct ahash_request *req)
{
	return crypto_ahash_init(ingenic_hash_fallback(req));
}

static int ingenic_hash_update(struct ahash_request *req)
{
	return crypto_ahash_update(ingenic_hash_fallback(req));
}

static int ingenic_hash_final(struct ahash_request *req)
{
	return crypto_ahash_final(ingenic_hash_fallback(req));
}

static int ingenic_hash_finup(struct ahash_request *req)
{
	return crypto_ahash_finup(ingenic_hash_fallback(req));
}

static int ingenic_hash_export(struct ahash_request *req, void *out)
{
	return crypto_ahash_export(ingenic_hash_fallback(req), out);
}

static int ingenic_hash_import(struct ahash_request *req, const void *in)
{
	return crypto_ahash_import(ingenic_hash_fallback(req), in);
}

static int ingenic_hash_digest(struct ahash_request *req)
{
	struct ingenic_hash_ctx *ctx =
		crypto_ahash_ctx(crypto_ahash_reqtfm(req));
	struct ingenic_hash *hash = ctx->alg->hash;

	if (req->nbytes < READ_ONCE(min_len) || READ_ONCE(hash->broken))
		return crypto_ahash_digest(ingenic_hash_fallback(req));

	return crypto_transfer_hash_request_to_engine(hash->engine, req);
}

static int ingenic_hash_do_one(struct crypto_engine *engine, void *areq)
{
	struct ahash_request *req = container_of(areq, struct ahash_request,
						 base);
	struct ingenic_hash_ctx *ctx =
		crypto_ahash_ctx(crypto_ahash_reqtfm(req));
	struct ingenic_hash *hash = ctx->alg->hash;
	int ret;

	ret = hash->broken ? -EIO : clk_prepare_enable(hash->clk);
	if (ret)
		goto out_software;

	ret = ingenic_hash_run(hash, ctx->alg, req->src, req->nbytes,
			       req->result);
	if (ret) {
		dev_err(hash->dev, "no answer from the engine: %d\n", ret);
		ret = ingenic_hash_selftest(hash);
		if (ret) {
			dev_err(hash->dev, "self-test failed: %d, using software from now on\n",
				ret);
			WRITE_ONCE(hash->broken, true);
		}
		ret = -EIO;
	}
	clk_disable_unprepare(hash->clk);

out_software:
	if (ret)
		ret = crypto_ahash_digest(ingenic_hash_fallback(req));

	local_bh_disable();
	crypto_finalize_hash_request(engine, req, ret);
	local_bh_enable();

	return 0;
}

static int ingenic_hash_init_tfm(struct crypto_ahash *tfm)
{
	struct ingenic_hash_ctx *ctx = crypto_ahash_ctx(tfm);

	ctx->alg = container_of(crypto_ahash_alg(tfm), struct ingenic_hash_alg,
				alg.base);
	ctx->fallback = crypto_alloc_ahash(crypto_ahash_alg_name(tfm), 0,
					   CRYPTO_ALG_ASYNC |
					   CRYPTO_ALG_NEED_FALLBACK);
	if (IS_ERR(ctx->fallback))
		return PTR_ERR(ctx->fallback);

	crypto_ahash_set_statesize(tfm, crypto_ahash_statesize(ctx->fallback));
	crypto_ahash_set_reqsize(tfm, sizeof(struct ingenic_hash_reqctx) +
				 crypto_ahash_reqsize(ctx->fallback));

	return 0;
}

static void ingenic_hash_exit_tfm(struct crypto_ahash *tfm)
{
	struct ingenic_hash_ctx *ctx = crypto_ahash_ctx(tfm);

	crypto_free_ahash(ctx->fallback);
}

#define INGENIC_HASH_ALG(_name, _NAME, _state, _mode) {			\
	.alg.base = {							\
		.init		= ingenic_hash_init,			\
		.update		= ingenic_hash_update,			\
		.final		= ingenic_hash_final,			\
		.finup		= ingenic_hash_finup,			\
		.digest		= ingenic_hash_digest,			\
		.export		= ingenic_hash_export,			\
		.import		= ingenic_hash_import,			\
		.init_tfm	= ingenic_hash_init_tfm,		\
		.exit_tfm	= ingenic_hash_exit_tfm,		\
		.halg = {						\
			.digestsize	= _NAME ## _DIGEST_SIZE,	\
			.statesize	= sizeof(struct _state),	\
			.base = {					\
				.cra_name	 = #_name,		\
				.cra_driver_name = #_name "-ingenic",	\
				.cra_priority	 = 300,			\
				.cra_flags	 = CRYPTO_ALG_ASYNC |	\
						   CRYPTO_ALG_NEED_FALLBACK | \
						   CRYPTO_ALG_KERN_DRIVER_ONLY, \
				.cra_blocksize	 = _NAME ## _BLOCK_SIZE, \
				.cra_ctxsize	 = sizeof(struct ingenic_hash_ctx), \
				.cra_module	 = THIS_MODULE,		\
			},						\
		},							\
	},								\
	.alg.op.do_one_request = ingenic_hash_do_one,			\
	.sw = _name,							\
	.mode = _mode,							\
}

#define INGENIC_SHA_MODE(x)	(HSCR_SEL(x) | HSCR_DIRVS | HSCR_DORVS)

static struct ingenic_hash_alg ingenic_hash_algs[6] = {
	INGENIC_HASH_ALG(md5, MD5, md5_state, HSCR_SEL(0)),
	INGENIC_HASH_ALG(sha1, SHA1, sha1_state, INGENIC_SHA_MODE(1)),
	INGENIC_HASH_ALG(sha224, SHA224, sha256_state, INGENIC_SHA_MODE(2)),
	INGENIC_HASH_ALG(sha256, SHA256, sha256_state, INGENIC_SHA_MODE(3)),
	INGENIC_HASH_ALG(sha384, SHA384, sha512_state, INGENIC_SHA_MODE(4)),
	INGENIC_HASH_ALG(sha512, SHA512, sha512_state, INGENIC_SHA_MODE(5)),
};

static void ingenic_hash_free(void *data)
{
	struct ingenic_hash *hash = data;

	dma_free_noncoherent(hash->dev, INGENIC_HASH_BUF, hash->buf,
			     hash->buf_dma, DMA_TO_DEVICE);
}

static void ingenic_hash_unregister(void *data)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(ingenic_hash_algs); i++)
		crypto_engine_unregister_ahash(&ingenic_hash_algs[i].alg);
}

static void ingenic_hash_engine_exit(void *data)
{
	crypto_engine_exit(data);
}

static int ingenic_hash_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct ingenic_hash *hash;
	unsigned int i;
	int ret;

	hash = devm_kzalloc(dev, sizeof(*hash), GFP_KERNEL);
	if (!hash)
		return -ENOMEM;

	hash->dev = dev;
	init_completion(&hash->done);

	hash->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(hash->base))
		return PTR_ERR(hash->base);

	hash->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(hash->clk))
		return dev_err_probe(dev, PTR_ERR(hash->clk), "no clock\n");

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;

	hash->buf = dma_alloc_noncoherent(dev, INGENIC_HASH_BUF, &hash->buf_dma,
					  DMA_TO_DEVICE, GFP_KERNEL);
	if (!hash->buf)
		return -ENOMEM;
	ret = devm_add_action_or_reset(dev, ingenic_hash_free, hash);
	if (ret)
		return ret;

	hash->irq = platform_get_irq(pdev, 0);
	if (hash->irq < 0)
		return hash->irq;

	ret = clk_prepare_enable(hash->clk);
	if (ret)
		return ret;
	ingenic_hash_stop(hash);
	ret = devm_request_irq(dev, hash->irq, ingenic_hash_irq, 0,
			       dev_name(dev), hash);
	if (!ret) {
		ret = ingenic_hash_selftest(hash);
		if (ret)
			dev_err(dev, "self-test failed: %d\n", ret);
	}
	clk_disable_unprepare(hash->clk);
	if (ret)
		return ret;

	hash->engine = crypto_engine_alloc_init(dev, false);
	if (!hash->engine)
		return -ENOMEM;
	ret = devm_add_action_or_reset(dev, ingenic_hash_engine_exit,
				       hash->engine);
	if (ret)
		return ret;
	ret = crypto_engine_start(hash->engine);
	if (ret)
		return ret;

	for (i = 0; i < ARRAY_SIZE(ingenic_hash_algs); i++) {
		ingenic_hash_algs[i].hash = hash;
		ret = crypto_engine_register_ahash(&ingenic_hash_algs[i].alg);
		if (ret) {
			while (i--)
				crypto_engine_unregister_ahash(&ingenic_hash_algs[i].alg);
			return ret;
		}
	}

	return devm_add_action_or_reset(dev, ingenic_hash_unregister, NULL);
}

static const struct of_device_id ingenic_hash_of_match[] = {
	{ .compatible = "ingenic,a1-hash" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, ingenic_hash_of_match);

static struct platform_driver ingenic_hash_driver = {
	.probe = ingenic_hash_probe,
	.driver = {
		.name = "ingenic-hash",
		.of_match_table = ingenic_hash_of_match,
		.suppress_bind_attrs = true,
	},
};
module_platform_driver(ingenic_hash_driver);

MODULE_DESCRIPTION("MD5 and SHA engine of the Ingenic A1");
MODULE_AUTHOR("Dmitry Ermakov <7954832+dimerr@users.noreply.github.com>");
MODULE_LICENSE("GPL");
