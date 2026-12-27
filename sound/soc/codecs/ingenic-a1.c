// SPDX-License-Identifier: GPL-2.0
/*
 * Internal codec of the Ingenic A1: stereo line out, mono microphone.
 */

#include <linux/delay.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include <sound/tlv.h>

#define REG(n)			((n) << 2)

#define A1_RESET		REG(0x00)
#define A1_ADC_FMT		REG(0x02)
#define A1_MODE			REG(0x03)
#define A1_DAC_FMT		REG(0x04)
#define A1_DAC_CTL		REG(0x05)
#define A1_DAC_VOL		REG(0x06)
#define A1_ADC_VOL		REG(0x08)
#define A1_ADC_FILTER		REG(0x0a)
#define A1_DAC_BIAS		REG(0x20)
#define A1_PRECHARGE		REG(0x21)
#define A1_ADC_BIAS		REG(0x22)
#define A1_MIC			REG(0x23)
#define A1_MIC_GAIN		REG(0x24)
#define A1_ALC			REG(0x25)
#define A1_ALC_GAIN		REG(0x26)
#define A1_ADC_POWER		REG(0x28)
#define A1_DACL			REG(0x29)
#define A1_OUTL			REG(0x2a)
#define A1_OUTL_GAIN		REG(0x2b)
#define A1_OUTR			REG(0x2c)
#define A1_OUTR_GAIN		REG(0x2d)
#define A1_DACR			REG(0x2e)
#define A1_AGC_RATE		REG(0x44)
#define A1_AGC_GAIN		REG(0x4a)

#define FMT_MONO		BIT(0)
#define FMT_IFACE		GENMASK(4, 3)
#define FMT_IFACE_I2S		(2 << 3)
#define FMT_LEN			GENMASK(6, 5)
#define FMT_LEN_SHIFT		5

#define DAC_POP			GENMASK(5, 4)

struct a1_step {
	u8 reg;
	u8 mask;
	u8 val;
};

/* Left and right have the same bits in two registers each */
static const struct a1_step a1_dac_on[] = {
	{ 0x29, BIT(6), BIT(6) }, { 0x2e, BIT(6), BIT(6) },
	{ 0x29, DAC_POP, 2 << 4 }, { 0x2e, DAC_POP, 2 << 4 },
	{ 0x2a, BIT(4), BIT(4) }, { 0x2c, BIT(4), BIT(4) },
	{ 0x2a, BIT(5), BIT(5) }, { 0x2c, BIT(5), BIT(5) },
	{ 0x29, BIT(3), BIT(3) }, { 0x2e, BIT(3), BIT(3) },
	{ 0x29, BIT(2), BIT(2) }, { 0x2e, BIT(2), BIT(2) },
	{ 0x29, BIT(1), BIT(1) }, { 0x2e, BIT(1), BIT(1) },
	{ 0x29, BIT(0), BIT(0) }, { 0x2e, BIT(0), BIT(0) },
	{ 0x2a, BIT(6), BIT(6) }, { 0x2c, BIT(6), BIT(6) },
};

static const struct a1_step a1_dac_off[] = {
	{ 0x2a, BIT(6), 0 }, { 0x2c, BIT(6), 0 },
	{ 0x2a, BIT(5), 0 }, { 0x2c, BIT(5), 0 },
	{ 0x2a, BIT(4), 0 }, { 0x2c, BIT(4), 0 },
	{ 0x29, BIT(1), 0 }, { 0x2e, BIT(1), 0 },
	{ 0x29, BIT(2), 0 }, { 0x2e, BIT(2), 0 },
	{ 0x29, BIT(3), 0 }, { 0x2e, BIT(3), 0 },
	{ 0x29, DAC_POP, 1 << 4 }, { 0x2e, DAC_POP, 1 << 4 },
	{ 0x29, BIT(6), 0 }, { 0x2e, BIT(6), 0 },
	{ 0x29, BIT(7), 0 },
	{ 0x29, BIT(0), 0 }, { 0x2e, BIT(0), 0 },
};

static const struct a1_step a1_adc_on[] = {
	{ 0x23, BIT(7), BIT(7) },
	{ 0x22, BIT(4), BIT(4) },
	{ 0x22, BIT(3), BIT(3) },
	{ 0x22, GENMASK(2, 0), 7 },
	{ 0x23, BIT(5), BIT(5) },
	{ 0x25, BIT(2), BIT(2) },
	{ 0x25, BIT(3), BIT(3) },
	{ 0x28, BIT(6), BIT(6) },
	{ 0x28, BIT(5), BIT(5) },
	{ 0x28, BIT(4), BIT(4) },
	{ 0x28, BIT(7), BIT(7) },
	{ 0x23, BIT(6), BIT(6) },
	{ 0x23, BIT(4), 0 },
	{ 0x4a, GENMASK(7, 0), 0xf },
	{ 0x0a, BIT(2), 0 },
};

static const struct a1_step a1_adc_off[] = {
	{ 0x23, BIT(4), 0 },
	{ 0x28, BIT(5), 0 },
	{ 0x28, BIT(6), 0 },
	{ 0x25, BIT(3), 0 },
	{ 0x25, BIT(2), 0 },
	{ 0x23, BIT(5), 0 },
	{ 0x22, BIT(4), 0 },
	{ 0x28, BIT(4), 0 },
	{ 0x28, BIT(7), 0 },
	{ 0x23, BIT(6), 0 },
};

static void a1_run(struct snd_soc_component *component,
		   const struct a1_step *step, unsigned int count)
{
	for (; count; count--, step++) {
		snd_soc_component_update_bits(component, REG(step->reg),
					      step->mask, step->val);
		usleep_range(1000, 1500);
	}
}

static int a1_dac_event(struct snd_soc_dapm_widget *w,
			struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *component = snd_soc_dapm_to_component(w->dapm);

	if (SND_SOC_DAPM_EVENT_ON(event)) {
		snd_soc_component_update_bits(component, A1_DAC_BIAS,
					      GENMASK(3, 0), 5);
		msleep(20);
		snd_soc_component_update_bits(component, A1_DACL, BIT(7), BIT(7));
		usleep_range(1000, 1500);
		a1_run(component, a1_dac_on, ARRAY_SIZE(a1_dac_on));
		msleep(20);
	} else {
		a1_run(component, a1_dac_off, ARRAY_SIZE(a1_dac_off));
	}

	return 0;
}

static int a1_adc_event(struct snd_soc_dapm_widget *w,
			struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_component *component = snd_soc_dapm_to_component(w->dapm);

	if (SND_SOC_DAPM_EVENT_ON(event)) {
		snd_soc_component_update_bits(component, A1_MIC_GAIN,
					      GENMASK(3, 0), 7);
		msleep(20);
		a1_run(component, a1_adc_on, ARRAY_SIZE(a1_adc_on));
		msleep(20);
	} else {
		a1_run(component, a1_adc_off, ARRAY_SIZE(a1_adc_off));
	}

	return 0;
}

static const DECLARE_TLV_DB_MINMAX_MUTE(a1_dac_tlv, -12000, 700);
static const DECLARE_TLV_DB_MINMAX_MUTE(a1_adc_tlv, -9700, 3000);
static const DECLARE_TLV_DB_SCALE(a1_out_tlv, -3600, 150, 0);
static const DECLARE_TLV_DB_SCALE(a1_alc_tlv, -1800, 150, 0);
static const DECLARE_TLV_DB_RANGE(a1_mic_tlv,
	0, 1, TLV_DB_SCALE_ITEM(0, 600, 0),
	2, 3, TLV_DB_SCALE_ITEM(2000, 1000, 0),
);

static const struct snd_kcontrol_new a1_controls[] = {
	SOC_SINGLE_TLV("Master Playback Volume", A1_DAC_VOL, 0, 255, 0,
		       a1_dac_tlv),
	SOC_DOUBLE_R_TLV("Line Out Playback Volume", A1_OUTL_GAIN,
			 A1_OUTR_GAIN, 0, 31, 0, a1_out_tlv),
	SOC_SINGLE_TLV("Capture Volume", A1_ADC_VOL, 0, 255, 0, a1_adc_tlv),
	SOC_SINGLE_TLV("ADC Capture Volume", A1_ALC_GAIN, 0, 31, 0, a1_alc_tlv),
	SOC_SINGLE_TLV("Mic Boost Volume", A1_MIC_GAIN, 6, 3, 0, a1_mic_tlv),
};

static const struct snd_soc_dapm_widget a1_widgets[] = {
	SND_SOC_DAPM_DAC_E("DAC", "Playback", SND_SOC_NOPM, 0, 0, a1_dac_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_ADC_E("ADC", "Capture", SND_SOC_NOPM, 0, 0, a1_adc_event,
			   SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_OUTPUT("LOUT"),
	SND_SOC_DAPM_OUTPUT("ROUT"),
	SND_SOC_DAPM_INPUT("MIC"),
};

static const struct snd_soc_dapm_route a1_routes[] = {
	{ "LOUT", NULL, "DAC" },
	{ "ROUT", NULL, "DAC" },
	{ "ADC", NULL, "MIC" },
};

static int a1_codec_probe(struct snd_soc_component *component)
{
	unsigned int i;

	snd_soc_component_update_bits(component, A1_RESET, 3, 0);
	usleep_range(1000, 1500);
	snd_soc_component_update_bits(component, A1_RESET, 3, 3);
	usleep_range(1000, 1500);

	snd_soc_component_update_bits(component, A1_DACL, DAC_POP, 1 << 4);
	snd_soc_component_update_bits(component, A1_DACR, DAC_POP, 1 << 4);
	snd_soc_component_write(component, A1_PRECHARGE, 1);
	msleep(20);
	snd_soc_component_update_bits(component, A1_ADC_BIAS, BIT(5), BIT(5));
	for (i = 0; i < 8; i++) {
		snd_soc_component_write(component, A1_PRECHARGE, GENMASK(i, 0));
		msleep(20);
	}
	snd_soc_component_write(component, A1_PRECHARGE, 2);

	snd_soc_component_update_bits(component, A1_MODE, GENMASK(7, 0), 0xfe);
	snd_soc_component_update_bits(component, A1_DAC_FMT,
				      BIT(7) | FMT_IFACE | GENMASK(2, 0),
				      FMT_IFACE_I2S);
	snd_soc_component_write(component, A1_DAC_CTL, 0xe);
	snd_soc_component_update_bits(component, A1_ADC_FMT,
				      FMT_IFACE | FMT_MONO,
				      FMT_IFACE_I2S | FMT_MONO);

	snd_soc_component_update_bits(component, A1_OUTL_GAIN,
				      GENMASK(4, 0), 0x18);
	snd_soc_component_update_bits(component, A1_OUTR_GAIN,
				      GENMASK(4, 0), 0x18);
	snd_soc_component_update_bits(component, A1_MIC_GAIN,
				      GENMASK(7, 6), 2 << 6);
	snd_soc_component_update_bits(component, A1_ALC_GAIN,
				      GENMASK(4, 0), 0x10);

	return 0;
}

static const struct snd_soc_component_driver a1_codec_component = {
	.probe			= a1_codec_probe,
	.controls		= a1_controls,
	.num_controls		= ARRAY_SIZE(a1_controls),
	.dapm_widgets		= a1_widgets,
	.num_dapm_widgets	= ARRAY_SIZE(a1_widgets),
	.dapm_routes		= a1_routes,
	.num_dapm_routes	= ARRAY_SIZE(a1_routes),
	.use_pmdown_time	= 1,
	.endianness		= 1,
};

static int a1_codec_hw_params(struct snd_pcm_substream *substream,
			      struct snd_pcm_hw_params *params,
			      struct snd_soc_dai *dai)
{
	static const unsigned int rates[] = {
		96000, 48000, 44100, 32000, 24000, 16000, 12000, 8000,
	};
	struct snd_soc_component *component = dai->component;
	bool playback = substream->stream == SNDRV_PCM_STREAM_PLAYBACK;
	unsigned int len, i;

	switch (params_width(params)) {
	case 16:
		len = 0;
		break;
	case 20:
		len = 1;
		break;
	case 24:
		len = 2;
		break;
	default:
		return -EINVAL;
	}

	snd_soc_component_update_bits(component,
				      playback ? A1_DAC_FMT : A1_ADC_FMT,
				      FMT_LEN, len << FMT_LEN_SHIFT);
	if (playback)
		return 0;

	for (i = ARRAY_SIZE(rates) - 1; i; i--)
		if (params_rate(params) <= rates[i])
			break;
	snd_soc_component_update_bits(component, A1_AGC_RATE, GENMASK(2, 0), i);

	return 0;
}

static const struct snd_soc_dai_ops a1_codec_dai_ops = {
	.hw_params	= a1_codec_hw_params,
};

#define A1_FORMATS	(SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S20_LE | \
			 SNDRV_PCM_FMTBIT_S24_LE)

static struct snd_soc_dai_driver a1_codec_dai = {
	.name = "ingenic-a1-hifi",
	.playback = {
		.stream_name = "Playback",
		.channels_min = 1,
		.channels_max = 2,
		.rates = SNDRV_PCM_RATE_8000_96000,
		.formats = A1_FORMATS,
	},
	.capture = {
		.stream_name = "Capture",
		.channels_min = 1,
		.channels_max = 1,
		.rates = SNDRV_PCM_RATE_8000_96000,
		.formats = A1_FORMATS,
	},
	.ops = &a1_codec_dai_ops,
};

static const struct regmap_config a1_codec_regmap = {
	.reg_bits	= 32,
	.reg_stride	= 4,
	.val_bits	= 32,
	.max_register	= REG(0x4c),
};

static int a1_codec_dev_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct regmap *regmap;
	void __iomem *base;

	base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(base))
		return PTR_ERR(base);

	regmap = devm_regmap_init_mmio_clk(dev, "aic", base, &a1_codec_regmap);
	if (IS_ERR(regmap))
		return dev_err_probe(dev, PTR_ERR(regmap), "no registers\n");

	return devm_snd_soc_register_component(dev, &a1_codec_component,
					       &a1_codec_dai, 1);
}

static const struct of_device_id a1_codec_of_match[] = {
	{ .compatible = "ingenic,a1-codec" },
	{ }
};
MODULE_DEVICE_TABLE(of, a1_codec_of_match);

static struct platform_driver a1_codec_driver = {
	.probe	= a1_codec_dev_probe,
	.driver	= {
		.name		= "ingenic-a1-codec",
		.of_match_table	= a1_codec_of_match,
	},
};
module_platform_driver(a1_codec_driver);

MODULE_DESCRIPTION("Ingenic A1 internal codec driver");
MODULE_LICENSE("GPL");
