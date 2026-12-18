// SPDX-License-Identifier: GPL-2.0-only
/*
 * Grain Media GM8126 ADDA300: the in-package audio codec, five PMU
 * registers. It is the I2S clock provider, from a master clock the PMU
 * divides from PLL2, and codes the sample rate as a ratio of it (code 4:
 * 1500, code 1: 750, as measured). 48 kHz is not offered: from PLL2's
 * 594 MHz no divider comes within 3 %.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include <sound/tlv.h>

#define PMU_I2S			0x6c
#define   I2S_SEPARATE		BIT(26)
#define ADDA_CTRL		0x8c
#define   CTRL_APPLY		BIT(0)
#define   CTRL_ON		0x4442
#define   CTRL_FS		0xf0f0
#define ADDA_IN			0x90
#define   IN_MIC		GENMASK(4, 1)
#define   IN_RIM		5
#define   IN_LIM		6
#define   IN_RIV		7
#define   IN_LIV		13
#define   IN_ON			GENMASK(24, 23)
#define   IN_ALC		26
#define   IN_ALC_GATE		GENMASK(31, 29)
#define ADDA_ADC		0x94
#define   ADC_RADV		0
#define   ADC_LADV		7
#define ADDA_DAC		0x98
#define   DAC_RDAV		0
#define   DAC_LDAV		6
#define   DAC_ON		BIT(12)
#define   DAC_RHM		16
#define   DAC_LHM		17
#define   DAC_SINGLE		BIT(18)
#define ADDA_OUT		0x9c
#define   OUT_ON		0x7e79
#define   OUT_SPV		16
#define   OUT_MODE		GENMASK(23, 22)
#define   OUT_MODE_BTL		2
#define   OUT_MODE_SINGLE	3
#define   OUT_BIAS		GENMASK(27, 25)

/* 0 dB in each gain field */
#define IN_0DB			27
#define ADC_0DB			97
#define DAC_0DB			63
#define SPV_0DB			57

struct adda300 {
	struct regmap *pmu;
	struct clk *mclk;
	bool btl;
};

#define ADDA300_RATES		(SNDRV_PCM_RATE_8000 | SNDRV_PCM_RATE_16000 | \
				 SNDRV_PCM_RATE_32000 | SNDRV_PCM_RATE_44100)

static const struct {
	unsigned int rate, mclk, code, ratio;
} adda300_rates[] = {
	{  8000, 12000000, 4, 1500 },
	{ 16000, 12000000, 1, 750 },
	{ 32000, 24000000, 1, 750 },
	{ 44100, 33075000, 1, 750 },
};

static const DECLARE_TLV_DB_SCALE(in_tlv, -2700, 100, 0);
static const DECLARE_TLV_DB_SCALE(adc_tlv, -9700, 100, 0);
static const DECLARE_TLV_DB_SCALE(dac_tlv, -6300, 100, 0);
static const DECLARE_TLV_DB_SCALE(spk_tlv, -5700, 100, 0);

static const struct snd_kcontrol_new adda300_controls[] = {
	SOC_DOUBLE_TLV("Mic Capture Volume", ADDA_IN, IN_LIV, IN_RIV, 63, 0,
		       in_tlv),
	SOC_DOUBLE("Mic Capture Switch", ADDA_IN, IN_LIM, IN_RIM, 1, 1),
	SOC_DOUBLE_TLV("ADC Capture Volume", ADDA_ADC, ADC_LADV, ADC_RADV, 127,
		       0, adc_tlv),
	SOC_SINGLE("ALC Capture Switch", ADDA_IN, IN_ALC, 1, 0),
	SOC_DOUBLE_TLV("DAC Playback Volume", ADDA_DAC, DAC_LDAV, DAC_RDAV, 63,
		       0, dac_tlv),
	SOC_DOUBLE("Line Playback Switch", ADDA_DAC, DAC_LHM, DAC_RHM, 1, 1),
	SOC_SINGLE_TLV("Speaker Playback Volume", ADDA_OUT, OUT_SPV, 63, 0,
		       spk_tlv),
};

static int adda300_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	if ((fmt & SND_SOC_DAIFMT_FORMAT_MASK) != SND_SOC_DAIFMT_I2S ||
	    (fmt & SND_SOC_DAIFMT_INV_MASK) != SND_SOC_DAIFMT_NB_NF ||
	    (fmt & SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK) != SND_SOC_DAIFMT_CBP_CFP)
		return -EINVAL;
	return 0;
}

static int adda300_hw_params(struct snd_pcm_substream *substream,
			     struct snd_pcm_hw_params *params,
			     struct snd_soc_dai *dai)
{
	struct adda300 *adda = snd_soc_component_get_drvdata(dai->component);
	const unsigned int rate = params_rate(params);
	unsigned int i, fs;
	int ret;

	for (i = 0; i < ARRAY_SIZE(adda300_rates); i++)
		if (adda300_rates[i].rate == rate)
			break;
	if (i == ARRAY_SIZE(adda300_rates))
		return -EINVAL;
	ret = clk_set_rate(adda->mclk, adda300_rates[i].mclk);
	if (ret)
		return ret;
	/* the dividers of PLL2 give what they can */
	fs = clk_get_rate(adda->mclk) / adda300_rates[i].ratio;
	if (abs((int)fs - (int)rate) > rate / 64) {
		dev_err(dai->dev, "%u Hz comes out at %u\n", rate, fs);
		return -EINVAL;
	}
	return regmap_update_bits(adda->pmu, ADDA_CTRL, CTRL_FS,
				  adda300_rates[i].code * 0x1010);
}

static const struct snd_soc_dai_ops adda300_dai_ops = {
	.set_fmt	= adda300_set_fmt,
	.hw_params	= adda300_hw_params,
};

static struct snd_soc_dai_driver adda300_dai = {
	.name = "adda300",
	.playback = {
		.stream_name	= "Playback",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= ADDA300_RATES,
		.formats	= SNDRV_PCM_FMTBIT_S16_LE,
	},
	.capture = {
		.stream_name	= "Capture",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= ADDA300_RATES,
		.formats	= SNDRV_PCM_FMTBIT_S16_LE,
	},
	.ops = &adda300_dai_ops,
	.symmetric_rate = 1,
};

/* Everything on, as the vendor's driver leaves it, at 0 dB. */
static int adda300_probe(struct snd_soc_component *component)
{
	struct adda300 *adda = snd_soc_component_get_drvdata(component);
	const unsigned int mode = adda->btl ? OUT_MODE_BTL : OUT_MODE_SINGLE;
	int ret;

	snd_soc_component_init_regmap(component, adda->pmu);
	ret = clk_set_rate(adda->mclk, adda300_rates[0].mclk);
	if (!ret)
		ret = clk_prepare_enable(adda->mclk);
	if (ret)
		return ret;

	regmap_clear_bits(adda->pmu, PMU_I2S, I2S_SEPARATE);
	regmap_set_bits(adda->pmu, ADDA_CTRL, CTRL_ON);
	regmap_update_bits(adda->pmu, ADDA_CTRL, CTRL_FS,
			   adda300_rates[0].code * 0x1010);
	regmap_write(adda->pmu, ADDA_IN, IN_MIC | IN_0DB << IN_RIV |
		     IN_0DB << IN_LIV | IN_ON | IN_ALC_GATE);
	regmap_write(adda->pmu, ADDA_ADC,
		     ADC_0DB << ADC_RADV | ADC_0DB << ADC_LADV);
	regmap_write(adda->pmu, ADDA_DAC, DAC_0DB << DAC_RDAV |
		     DAC_0DB << DAC_LDAV | DAC_ON | (adda->btl ? 0 : DAC_SINGLE));
	regmap_write(adda->pmu, ADDA_OUT, OUT_ON | SPV_0DB << OUT_SPV |
		     FIELD_PREP(OUT_MODE, mode) | OUT_BIAS);

	regmap_set_bits(adda->pmu, ADDA_CTRL, CTRL_APPLY);
	usleep_range(10000, 15000);
	regmap_clear_bits(adda->pmu, ADDA_CTRL, CTRL_APPLY);
	return 0;
}

static void adda300_remove(struct snd_soc_component *component)
{
	struct adda300 *adda = snd_soc_component_get_drvdata(component);

	clk_disable_unprepare(adda->mclk);
}

static const struct snd_soc_component_driver adda300_component = {
	.probe			= adda300_probe,
	.remove			= adda300_remove,
	.controls		= adda300_controls,
	.num_controls		= ARRAY_SIZE(adda300_controls),
};

static int adda300_platform_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct adda300 *adda;

	adda = devm_kzalloc(dev, sizeof(*adda), GFP_KERNEL);
	if (!adda)
		return -ENOMEM;
	adda->pmu = syscon_regmap_lookup_by_phandle(dev->of_node,
						    "grainmedia,pmu");
	if (IS_ERR(adda->pmu))
		return dev_err_probe(dev, PTR_ERR(adda->pmu), "no PMU\n");
	adda->mclk = devm_clk_get(dev, NULL);
	if (IS_ERR(adda->mclk))
		return dev_err_probe(dev, PTR_ERR(adda->mclk), "no clock\n");
	adda->btl = of_property_read_bool(dev->of_node, "grainmedia,speaker-btl");
	dev_set_drvdata(dev, adda);

	return devm_snd_soc_register_component(dev, &adda300_component,
					       &adda300_dai, 1);
}

static const struct of_device_id adda300_of_match[] = {
	{ .compatible = "grainmedia,gm8126-adda300" },
	{ }
};
MODULE_DEVICE_TABLE(of, adda300_of_match);

static struct platform_driver adda300_driver = {
	.probe = adda300_platform_probe,
	.driver = {
		.name = "gm8126-adda300",
		.of_match_table = adda300_of_match,
	},
};
module_platform_driver(adda300_driver);

MODULE_DESCRIPTION("Grain Media GM8126 ADDA300 codec");
MODULE_LICENSE("GPL");
