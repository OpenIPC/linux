// SPDX-License-Identifier: GPL-2.0-only
/*
 * Grain Media GM8126 I2S: the audio FTSSP010 (SSP2), an I2S consumer of
 * the in-package ADDA300 codec, with the FTDMAC020 moving the samples.
 * This SSP's enable runs both directions at once.
 */

#include <linux/clk.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>
#include <sound/dmaengine_pcm.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>

#define SSP_CR0			0x00
#define   CR0_STEREO		BIT(2)
#define   CR0_FSPO		BIT(5)
#define   CR0_FSDIST(n)		((n) << 8)
#define   CR0_FFMT_I2S		(3 << 12)
#define SSP_CR1			0x04
#define   CR1_SDL(n)		(((n) - 1) << 16)
#define   CR1_PDL(n)		((n) << 24)
#define SSP_CR2			0x08
#define   CR2_SSPEN		BIT(0)
#define   CR2_TXDOE		BIT(1)
#define   CR2_RXFCLR		BIT(2)
#define   CR2_TXFCLR		BIT(3)
#define   CR2_SSPRST		BIT(6)
#define SSP_ICR			0x10
#define   ICR_RFDMAEN		BIT(4)
#define   ICR_TFDMAEN		BIT(5)
#define   ICR_RFTHOD(n)		((n) << 8)
#define   ICR_TFTHOD(n)		((n) << 12)
#define SSP_DR			0x18

#define I2S_FIFO		16
#define I2S_BURST		4
#define I2S_BITS		16
/* the ADDA300 sends 25 bit clocks a channel */
#define I2S_PAD			(25 - I2S_BITS)

#define I2S_RATES		(SNDRV_PCM_RATE_8000 | SNDRV_PCM_RATE_16000 | \
				 SNDRV_PCM_RATE_32000 | SNDRV_PCM_RATE_44100)

struct gm8126_i2s {
	void __iomem *base;
	spinlock_t lock;
	unsigned int running;
	struct snd_dmaengine_dai_dma_data playback, capture;
};

static u32 gm8126_i2s_dma_bits(int stream)
{
	return stream == SNDRV_PCM_STREAM_PLAYBACK ?
	       ICR_TFDMAEN | ICR_TFTHOD(I2S_FIFO - I2S_BURST) :
	       ICR_RFDMAEN | ICR_RFTHOD(I2S_BURST);
}

static int gm8126_i2s_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	if ((fmt & SND_SOC_DAIFMT_FORMAT_MASK) != SND_SOC_DAIFMT_I2S ||
	    (fmt & SND_SOC_DAIFMT_INV_MASK) != SND_SOC_DAIFMT_NB_NF ||
	    (fmt & SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK) != SND_SOC_DAIFMT_BC_FC)
		return -EINVAL;
	return 0;
}

static int gm8126_i2s_hw_params(struct snd_pcm_substream *substream,
				struct snd_pcm_hw_params *params,
				struct snd_soc_dai *dai)
{
	struct gm8126_i2s *i2s = snd_soc_dai_get_drvdata(dai);

	writel(CR0_FFMT_I2S | CR0_FSDIST(1) | CR0_FSPO |
	       (params_channels(params) == 2 ? CR0_STEREO : 0),
	       i2s->base + SSP_CR0);
	writel(CR1_SDL(I2S_BITS) | CR1_PDL(I2S_PAD), i2s->base + SSP_CR1);
	return 0;
}

static int gm8126_i2s_prepare(struct snd_pcm_substream *substream,
			      struct snd_soc_dai *dai)
{
	struct gm8126_i2s *i2s = snd_soc_dai_get_drvdata(dai);
	unsigned long flags;

	/* the other direction may run: clear only this one's FIFO */
	spin_lock_irqsave(&i2s->lock, flags);
	writel(readl(i2s->base + SSP_CR2) |
	       (substream->stream == SNDRV_PCM_STREAM_PLAYBACK ?
		CR2_TXFCLR : CR2_RXFCLR), i2s->base + SSP_CR2);
	spin_unlock_irqrestore(&i2s->lock, flags);
	return 0;
}

static int gm8126_i2s_trigger(struct snd_pcm_substream *substream, int cmd,
			      struct snd_soc_dai *dai)
{
	struct gm8126_i2s *i2s = snd_soc_dai_get_drvdata(dai);
	const u32 bits = gm8126_i2s_dma_bits(substream->stream);
	unsigned long flags;
	u32 icr;

	spin_lock_irqsave(&i2s->lock, flags);
	icr = readl(i2s->base + SSP_ICR);
	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
	case SNDRV_PCM_TRIGGER_RESUME:
	case SNDRV_PCM_TRIGGER_PAUSE_RELEASE:
		writel(icr | bits, i2s->base + SSP_ICR);
		i2s->running |= BIT(substream->stream);
		writel(CR2_SSPEN | CR2_TXDOE, i2s->base + SSP_CR2);
		break;
	case SNDRV_PCM_TRIGGER_STOP:
	case SNDRV_PCM_TRIGGER_SUSPEND:
	case SNDRV_PCM_TRIGGER_PAUSE_PUSH:
		writel(icr & ~bits, i2s->base + SSP_ICR);
		i2s->running &= ~BIT(substream->stream);
		if (!i2s->running)
			writel(0, i2s->base + SSP_CR2);
		break;
	default:
		spin_unlock_irqrestore(&i2s->lock, flags);
		return -EINVAL;
	}
	spin_unlock_irqrestore(&i2s->lock, flags);
	return 0;
}

static int gm8126_i2s_dai_probe(struct snd_soc_dai *dai)
{
	struct gm8126_i2s *i2s = snd_soc_dai_get_drvdata(dai);

	snd_soc_dai_init_dma_data(dai, &i2s->playback, &i2s->capture);
	return 0;
}

static const struct snd_soc_dai_ops gm8126_i2s_ops = {
	.probe		= gm8126_i2s_dai_probe,
	.set_fmt	= gm8126_i2s_set_fmt,
	.hw_params	= gm8126_i2s_hw_params,
	.prepare	= gm8126_i2s_prepare,
	.trigger	= gm8126_i2s_trigger,
};

static struct snd_soc_dai_driver gm8126_i2s_dai = {
	.playback = {
		.stream_name	= "Playback",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= I2S_RATES,
		.formats	= SNDRV_PCM_FMTBIT_S16_LE,
	},
	.capture = {
		.stream_name	= "Capture",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= I2S_RATES,
		.formats	= SNDRV_PCM_FMTBIT_S16_LE,
	},
	.ops = &gm8126_i2s_ops,
	.symmetric_rate = 1,
	.symmetric_channels = 1,
};

static const struct snd_soc_component_driver gm8126_i2s_component = {
	.name = "gm8126-i2s",
	.legacy_dai_naming = 1,
};

static int gm8126_i2s_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct gm8126_i2s *i2s;
	struct resource *res;
	struct clk *clk;
	int ret;

	i2s = devm_kzalloc(dev, sizeof(*i2s), GFP_KERNEL);
	if (!i2s)
		return -ENOMEM;
	spin_lock_init(&i2s->lock);
	i2s->base = devm_platform_get_and_ioremap_resource(pdev, 0, &res);
	if (IS_ERR(i2s->base))
		return PTR_ERR(i2s->base);
	clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no clock\n");

	writel(CR2_SSPRST, i2s->base + SSP_CR2);
	writel(0, i2s->base + SSP_CR1);
	writel(0, i2s->base + SSP_ICR);

	i2s->playback.addr = res->start + SSP_DR;
	i2s->playback.addr_width = DMA_SLAVE_BUSWIDTH_2_BYTES;
	i2s->playback.maxburst = I2S_BURST;
	i2s->capture = i2s->playback;
	dev_set_drvdata(dev, i2s);

	ret = devm_snd_soc_register_component(dev, &gm8126_i2s_component,
					      &gm8126_i2s_dai, 1);
	if (ret)
		return ret;
	return devm_snd_dmaengine_pcm_register(dev, NULL, 0);
}

static const struct of_device_id gm8126_i2s_of_match[] = {
	{ .compatible = "grainmedia,gm8126-i2s" },
	{ }
};
MODULE_DEVICE_TABLE(of, gm8126_i2s_of_match);

static struct platform_driver gm8126_i2s_driver = {
	.probe = gm8126_i2s_probe,
	.driver = {
		.name = "gm8126-i2s",
		.of_match_table = gm8126_i2s_of_match,
	},
};
module_platform_driver(gm8126_i2s_driver);

MODULE_DESCRIPTION("Grain Media GM8126 I2S");
MODULE_LICENSE("GPL");
