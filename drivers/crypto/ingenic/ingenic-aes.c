// SPDX-License-Identifier: GPL-2.0-only
/*
 * AES engine of the Ingenic A1
 *
 * Copyright (c) 2026 Dmitry Ermakov <7954832+dimerr@users.noreply.github.com>
 */

#include <crypto/aes.h>
#include <crypto/engine.h>
#include <crypto/internal/skcipher.h>
#include <crypto/scatterwalk.h>
#include <linux/bottom_half.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/iopoll.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/sizes.h>
#include <linux/string.h>
#include <linux/swab.h>
#include <linux/unaligned.h>

#define ASCR			0x00
#define ASCR_EN			BIT(0)
#define ASCR_INIT_IV		BIT(1)
#define ASCR_KEYS		BIT(2)
#define ASCR_DECRYPT		BIT(4)
#define ASCR_CBC		BIT(5)
#define ASCR_KEYL_192		BIT(6)
#define ASCR_KEYL_256		BIT(7)
#define ASCR_DMAE		BIT(8)
#define ASCR_DMAS		BIT(9)
#define ASCR_CLR		BIT(10)
#define ASCR_PS_4K		(3 << 28)
#define ASSR			0x04
#define ASINTM			0x08
#define AS_KEYD			BIT(0)
#define AS_AESD			BIT(1)
#define AS_DMAD			BIT(2)
#define ASSA			0x0c
#define ASDA			0x10
#define ASTC			0x14
#define ASKY			0x20
#define ASIV			0x24

#define INGENIC_AES_BUF		SZ_16K
#define INGENIC_AES_TIMEOUT_MS	1000
#define INGENIC_AES_CANARY	0xa5

static unsigned int min_len = 1024;
module_param(min_len, uint, 0644);
MODULE_PARM_DESC(min_len, "Requests shorter than this are done in software (bytes)");

struct ingenic_aes {
	struct device *dev;
	void __iomem *base;
	struct clk *clk;
	struct crypto_engine *engine;
	struct completion done;
	int irq;
	u8 *in;
	u8 *out;
	dma_addr_t in_dma;
	dma_addr_t out_dma;
	bool broken;
};

struct ingenic_aes_alg {
	struct skcipher_engine_alg alg;
	struct ingenic_aes *aes;
	u32 mode;
};

struct ingenic_aes_ctx {
	struct ingenic_aes *aes;
	struct crypto_skcipher *fallback;
	u32 mode;
	unsigned int keylen;
	u8 key[AES_MAX_KEY_SIZE];
};

struct ingenic_aes_reqctx {
	bool decrypt;
	struct scatterlist src[2];
	struct scatterlist dst[2];
	struct skcipher_request fallback_req;	/* must be last */
};

static irqreturn_t ingenic_aes_irq(int irq, void *data)
{
	struct ingenic_aes *aes = data;
	u32 pending = readl(aes->base + ASSR) & readl(aes->base + ASINTM);

	if (!(pending & AS_DMAD))
		return IRQ_NONE;

	writel(0, aes->base + ASINTM);
	writel(AS_DMAD, aes->base + ASSR);
	complete(&aes->done);

	return IRQ_HANDLED;
}

static void ingenic_aes_stop(struct ingenic_aes *aes)
{
	writel(0, aes->base + ASINTM);
	writel(ASCR_PS_4K | ASCR_CLR | ASCR_EN, aes->base + ASCR);
	writel(ASCR_PS_4K, aes->base + ASCR);
}

/* The engine takes each word of memory with its most significant byte first. */
static int ingenic_aes_run(struct ingenic_aes *aes, u32 mode, const u8 *key,
			   unsigned int keylen, const u8 *iv, unsigned int len)
{
	u32 cr = ASCR_PS_4K | ASCR_EN | ASCR_DMAE | mode;
	unsigned int i;
	u32 val;
	int ret;

	if (keylen == AES_KEYSIZE_192)
		cr |= ASCR_KEYL_192;
	else if (keylen == AES_KEYSIZE_256)
		cr |= ASCR_KEYL_256;

	swab32_array((u32 *)aes->in, len / 4);
	dma_sync_single_for_device(aes->dev, aes->in_dma, len, DMA_TO_DEVICE);
	dma_sync_single_for_device(aes->dev, aes->out_dma, len,
				   DMA_BIDIRECTIONAL);

	reinit_completion(&aes->done);

	writel(0, aes->base + ASINTM);
	writel(AS_KEYD | AS_AESD | AS_DMAD, aes->base + ASSR);
	writel(ASCR_PS_4K | ASCR_CLR | ASCR_EN, aes->base + ASCR);
	writel(cr, aes->base + ASCR);

	if (mode & ASCR_CBC) {
		for (i = 0; i < AES_BLOCK_SIZE; i += 4)
			writel(get_unaligned_be32(iv + i), aes->base + ASIV);
		writel(cr | ASCR_INIT_IV, aes->base + ASCR);
	}

	for (i = 0; i < keylen; i += 4)
		writel(get_unaligned_be32(key + i), aes->base + ASKY);
	writel(cr | ASCR_KEYS, aes->base + ASCR);

	ret = readl_poll_timeout(aes->base + ASSR, val, val & AS_KEYD, 1, 1000);
	if (ret)
		goto out_stop;
	writel(AS_KEYD, aes->base + ASSR);

	writel(aes->in_dma, aes->base + ASSA);
	writel(aes->out_dma, aes->base + ASDA);
	writel(len / AES_BLOCK_SIZE, aes->base + ASTC);
	writel(AS_DMAD, aes->base + ASINTM);
	writel(cr | ASCR_DMAS, aes->base + ASCR);

	if (!wait_for_completion_timeout(&aes->done,
					 msecs_to_jiffies(INGENIC_AES_TIMEOUT_MS))) {
		writel(0, aes->base + ASINTM);
		synchronize_irq(aes->irq);
		ret = -ETIMEDOUT;
	}

out_stop:
	ingenic_aes_stop(aes);
	dma_sync_single_for_cpu(aes->dev, aes->out_dma, len, DMA_BIDIRECTIONAL);
	if (!ret)
		swab32_array((u32 *)aes->out, len / 4);

	return ret;
}

static u8 ingenic_aes_pattern(unsigned int i)
{
	return i * 7 + (i >> 8);
}

static int ingenic_aes_check(struct ingenic_aes *aes, u32 mode,
			     unsigned int keylen, unsigned int len)
{
	u8 key[AES_MAX_KEY_SIZE], chain[AES_BLOCK_SIZE];
	u8 in[AES_BLOCK_SIZE], out[AES_BLOCK_SIZE];
	struct aes_key sw;
	unsigned int i, j;
	int ret;

	for (i = 0; i < keylen; i++)
		key[i] = ingenic_aes_pattern(i + 1);
	for (i = 0; i < AES_BLOCK_SIZE; i++)
		chain[i] = ingenic_aes_pattern(i + 100);
	for (i = 0; i < INGENIC_AES_BUF; i++)
		aes->in[i] = ingenic_aes_pattern(i);

	ret = aes_preparekey(&sw, key, keylen);
	if (ret)
		return ret;

	memset(aes->out, INGENIC_AES_CANARY, INGENIC_AES_BUF);
	dma_sync_single_for_device(aes->dev, aes->out_dma, INGENIC_AES_BUF,
				   DMA_BIDIRECTIONAL);
	ret = ingenic_aes_run(aes, mode, key, keylen, chain, len);
	dma_sync_single_for_cpu(aes->dev, aes->out_dma, INGENIC_AES_BUF,
				DMA_BIDIRECTIONAL);
	if (ret)
		return ret;

	for (i = 0; i < len; i += AES_BLOCK_SIZE) {
		for (j = 0; j < AES_BLOCK_SIZE; j++)
			in[j] = ingenic_aes_pattern(i + j);

		if (mode & ASCR_DECRYPT) {
			aes_decrypt(&sw, out, in);
			if (mode & ASCR_CBC)
				crypto_xor(out, chain, AES_BLOCK_SIZE);
			memcpy(chain, in, AES_BLOCK_SIZE);
		} else {
			if (mode & ASCR_CBC)
				crypto_xor(in, chain, AES_BLOCK_SIZE);
			aes_encrypt(&sw, out, in);
			memcpy(chain, out, AES_BLOCK_SIZE);
		}

		if (memcmp(aes->out + i, out, AES_BLOCK_SIZE))
			return -EBADMSG;
	}

	if (memchr_inv(aes->out + len, INGENIC_AES_CANARY,
		       INGENIC_AES_BUF - len))
		return -EOVERFLOW;

	return 0;
}

static int ingenic_aes_selftest(struct ingenic_aes *aes)
{
	static const unsigned int keylens[] = {
		AES_KEYSIZE_128, AES_KEYSIZE_192, AES_KEYSIZE_256,
	};
	static const u32 modes[] = {
		0, ASCR_DECRYPT, ASCR_CBC, ASCR_CBC | ASCR_DECRYPT,
	};
	unsigned int i, j;
	int ret;

	for (i = 0; i < ARRAY_SIZE(keylens); i++) {
		for (j = 0; j < ARRAY_SIZE(modes); j++) {
			ret = ingenic_aes_check(aes, modes[j], keylens[i], 80);
			if (ret)
				return ret;
		}
	}

	return ingenic_aes_check(aes, ASCR_CBC, AES_KEYSIZE_128,
				 INGENIC_AES_BUF);
}

static int ingenic_aes_fallback(struct skcipher_request *req,
				struct scatterlist *src,
				struct scatterlist *dst, unsigned int len)
{
	struct ingenic_aes_ctx *ctx =
		crypto_skcipher_ctx(crypto_skcipher_reqtfm(req));
	struct ingenic_aes_reqctx *rctx = skcipher_request_ctx(req);
	struct skcipher_request *fb = &rctx->fallback_req;

	skcipher_request_set_tfm(fb, ctx->fallback);
	skcipher_request_set_callback(fb,
				      req->base.flags & CRYPTO_TFM_REQ_MAY_SLEEP,
				      NULL, NULL);
	skcipher_request_set_crypt(fb, src, dst, len, req->iv);

	return rctx->decrypt ? crypto_skcipher_decrypt(fb) :
			       crypto_skcipher_encrypt(fb);
}

static int ingenic_aes_finish_in_software(struct skcipher_request *req,
					  unsigned int done)
{
	struct ingenic_aes_reqctx *rctx = skcipher_request_ctx(req);
	struct scatterlist *src, *dst;

	src = scatterwalk_ffwd(rctx->src, req->src, done);
	dst = src;
	if (req->src != req->dst)
		dst = scatterwalk_ffwd(rctx->dst, req->dst, done);

	return ingenic_aes_fallback(req, src, dst, req->cryptlen - done);
}

static int ingenic_aes_do_one(struct crypto_engine *engine, void *areq)
{
	struct skcipher_request *req =
		container_of(areq, struct skcipher_request, base);
	struct ingenic_aes_ctx *ctx =
		crypto_skcipher_ctx(crypto_skcipher_reqtfm(req));
	struct ingenic_aes_reqctx *rctx = skcipher_request_ctx(req);
	struct ingenic_aes *aes = ctx->aes;
	u32 mode = ctx->mode | (rctx->decrypt ? ASCR_DECRYPT : 0);
	unsigned int done = 0, len;
	u8 iv[AES_BLOCK_SIZE];
	int ret;

	ret = aes->broken ? -EIO : clk_prepare_enable(aes->clk);
	if (ret)
		goto out_software;

	while (done < req->cryptlen) {
		len = min(req->cryptlen - done, INGENIC_AES_BUF);

		memcpy_from_sglist(aes->in, req->src, done, len);
		if (rctx->decrypt)
			memcpy(iv, aes->in + len - AES_BLOCK_SIZE,
			       AES_BLOCK_SIZE);

		ret = ingenic_aes_run(aes, mode, ctx->key, ctx->keylen,
				      req->iv, len);
		if (ret)
			break;

		memcpy_to_sglist(req->dst, done, aes->out, len);
		if (!rctx->decrypt)
			memcpy(iv, aes->out + len - AES_BLOCK_SIZE,
			       AES_BLOCK_SIZE);
		if (mode & ASCR_CBC)
			memcpy(req->iv, iv, AES_BLOCK_SIZE);
		done += len;
	}

	if (ret) {
		dev_err(aes->dev, "no answer from the engine: %d\n", ret);
		ret = ingenic_aes_selftest(aes);
		if (ret) {
			dev_err(aes->dev, "self-test failed: %d, using software from now on\n",
				ret);
			WRITE_ONCE(aes->broken, true);
		}
		ret = -EIO;
	}
	clk_disable_unprepare(aes->clk);

out_software:
	if (ret)
		ret = ingenic_aes_finish_in_software(req, done);

	local_bh_disable();
	crypto_finalize_skcipher_request(engine, req, ret);
	local_bh_enable();

	return 0;
}

static int ingenic_aes_crypt(struct skcipher_request *req, bool decrypt)
{
	struct ingenic_aes_ctx *ctx =
		crypto_skcipher_ctx(crypto_skcipher_reqtfm(req));
	struct ingenic_aes_reqctx *rctx = skcipher_request_ctx(req);

	if (!req->cryptlen)
		return 0;
	if (!IS_ALIGNED(req->cryptlen, AES_BLOCK_SIZE))
		return -EINVAL;

	rctx->decrypt = decrypt;

	if (req->cryptlen < READ_ONCE(min_len) || READ_ONCE(ctx->aes->broken))
		return ingenic_aes_fallback(req, req->src, req->dst,
					    req->cryptlen);

	return crypto_transfer_skcipher_request_to_engine(ctx->aes->engine, req);
}

static int ingenic_aes_encrypt(struct skcipher_request *req)
{
	return ingenic_aes_crypt(req, false);
}

static int ingenic_aes_decrypt(struct skcipher_request *req)
{
	return ingenic_aes_crypt(req, true);
}

static int ingenic_aes_setkey(struct crypto_skcipher *tfm, const u8 *key,
			      unsigned int keylen)
{
	struct ingenic_aes_ctx *ctx = crypto_skcipher_ctx(tfm);
	int ret;

	ret = aes_check_keylen(keylen);
	if (ret)
		return ret;

	crypto_skcipher_clear_flags(ctx->fallback, CRYPTO_TFM_REQ_MASK);
	crypto_skcipher_set_flags(ctx->fallback, crypto_skcipher_get_flags(tfm) &
						 CRYPTO_TFM_REQ_MASK);
	ret = crypto_skcipher_setkey(ctx->fallback, key, keylen);
	if (ret)
		return ret;

	memcpy(ctx->key, key, keylen);
	ctx->keylen = keylen;

	return 0;
}

static int ingenic_aes_init_tfm(struct crypto_skcipher *tfm)
{
	struct ingenic_aes_ctx *ctx = crypto_skcipher_ctx(tfm);
	struct ingenic_aes_alg *alg = container_of(crypto_skcipher_alg(tfm),
						   struct ingenic_aes_alg,
						   alg.base);

	ctx->aes = alg->aes;
	ctx->mode = alg->mode;
	ctx->fallback = crypto_alloc_skcipher(crypto_tfm_alg_name(&tfm->base), 0,
					      CRYPTO_ALG_ASYNC |
					      CRYPTO_ALG_NEED_FALLBACK);
	if (IS_ERR(ctx->fallback))
		return PTR_ERR(ctx->fallback);

	crypto_skcipher_set_reqsize(tfm, sizeof(struct ingenic_aes_reqctx) +
				    crypto_skcipher_reqsize(ctx->fallback));

	return 0;
}

static void ingenic_aes_exit_tfm(struct crypto_skcipher *tfm)
{
	struct ingenic_aes_ctx *ctx = crypto_skcipher_ctx(tfm);

	crypto_free_skcipher(ctx->fallback);
	memzero_explicit(ctx->key, sizeof(ctx->key));
}

#define INGENIC_AES_ALG(_name, _driver, _ivsize, _mode) {		\
	.alg.base = {							\
		.base = {						\
			.cra_name	 = _name,			\
			.cra_driver_name = _driver,			\
			.cra_priority	 = 300,				\
			.cra_flags	 = CRYPTO_ALG_ASYNC |		\
					   CRYPTO_ALG_NEED_FALLBACK |	\
					   CRYPTO_ALG_KERN_DRIVER_ONLY,	\
			.cra_blocksize	 = AES_BLOCK_SIZE,		\
			.cra_ctxsize	 = sizeof(struct ingenic_aes_ctx), \
			.cra_module	 = THIS_MODULE,			\
		},							\
		.init		= ingenic_aes_init_tfm,			\
		.exit		= ingenic_aes_exit_tfm,			\
		.setkey		= ingenic_aes_setkey,			\
		.encrypt	= ingenic_aes_encrypt,			\
		.decrypt	= ingenic_aes_decrypt,			\
		.min_keysize	= AES_MIN_KEY_SIZE,			\
		.max_keysize	= AES_MAX_KEY_SIZE,			\
		.ivsize		= _ivsize,				\
	},								\
	.alg.op.do_one_request = ingenic_aes_do_one,			\
	.mode = _mode,							\
}

static struct ingenic_aes_alg ingenic_aes_algs[] = {
	INGENIC_AES_ALG("ecb(aes)", "ecb-aes-ingenic", 0, 0),
	INGENIC_AES_ALG("cbc(aes)", "cbc-aes-ingenic", AES_BLOCK_SIZE, ASCR_CBC),
};

static void ingenic_aes_free(void *data)
{
	struct ingenic_aes *aes = data;

	if (aes->in)
		dma_free_noncoherent(aes->dev, INGENIC_AES_BUF, aes->in,
				     aes->in_dma, DMA_TO_DEVICE);
	if (aes->out)
		dma_free_noncoherent(aes->dev, INGENIC_AES_BUF, aes->out,
				     aes->out_dma, DMA_BIDIRECTIONAL);
}

static void ingenic_aes_unregister(void *data)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(ingenic_aes_algs); i++)
		crypto_engine_unregister_skcipher(&ingenic_aes_algs[i].alg);
}

static void ingenic_aes_engine_exit(void *data)
{
	crypto_engine_exit(data);
}

static int ingenic_aes_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct ingenic_aes *aes;
	unsigned int i;
	int ret;

	aes = devm_kzalloc(dev, sizeof(*aes), GFP_KERNEL);
	if (!aes)
		return -ENOMEM;

	aes->dev = dev;
	init_completion(&aes->done);

	aes->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(aes->base))
		return PTR_ERR(aes->base);

	aes->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(aes->clk))
		return dev_err_probe(dev, PTR_ERR(aes->clk), "no clock\n");

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;

	aes->in = dma_alloc_noncoherent(dev, INGENIC_AES_BUF, &aes->in_dma,
					DMA_TO_DEVICE, GFP_KERNEL);
	aes->out = dma_alloc_noncoherent(dev, INGENIC_AES_BUF, &aes->out_dma,
					 DMA_BIDIRECTIONAL, GFP_KERNEL);
	ret = devm_add_action_or_reset(dev, ingenic_aes_free, aes);
	if (ret)
		return ret;
	if (!aes->in || !aes->out)
		return -ENOMEM;

	aes->irq = platform_get_irq(pdev, 0);
	if (aes->irq < 0)
		return aes->irq;

	ret = clk_prepare_enable(aes->clk);
	if (ret)
		return ret;
	ingenic_aes_stop(aes);
	ret = devm_request_irq(dev, aes->irq, ingenic_aes_irq, 0,
			       dev_name(dev), aes);
	if (!ret) {
		ret = ingenic_aes_selftest(aes);
		if (ret)
			dev_err(dev, "self-test failed: %d\n", ret);
	}
	clk_disable_unprepare(aes->clk);
	if (ret)
		return ret;

	aes->engine = crypto_engine_alloc_init(dev, false);
	if (!aes->engine)
		return -ENOMEM;
	ret = devm_add_action_or_reset(dev, ingenic_aes_engine_exit, aes->engine);
	if (ret)
		return ret;
	ret = crypto_engine_start(aes->engine);
	if (ret)
		return ret;

	for (i = 0; i < ARRAY_SIZE(ingenic_aes_algs); i++) {
		ingenic_aes_algs[i].aes = aes;
		ret = crypto_engine_register_skcipher(&ingenic_aes_algs[i].alg);
		if (ret) {
			while (i--)
				crypto_engine_unregister_skcipher(&ingenic_aes_algs[i].alg);
			return ret;
		}
	}

	return devm_add_action_or_reset(dev, ingenic_aes_unregister, NULL);
}

static const struct of_device_id ingenic_aes_of_match[] = {
	{ .compatible = "ingenic,a1-aes" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, ingenic_aes_of_match);

static struct platform_driver ingenic_aes_driver = {
	.probe = ingenic_aes_probe,
	.driver = {
		.name = "ingenic-aes",
		.of_match_table = ingenic_aes_of_match,
		.suppress_bind_attrs = true,
	},
};
module_platform_driver(ingenic_aes_driver);

MODULE_DESCRIPTION("AES engine of the Ingenic A1");
MODULE_AUTHOR("Dmitry Ermakov <7954832+dimerr@users.noreply.github.com>");
MODULE_LICENSE("GPL");
