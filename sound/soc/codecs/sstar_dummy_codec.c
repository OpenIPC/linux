/*
* sstar_dummy_codec.c- Sigmastar
*
* Copyright (c) [2019~2022] SigmaStar Technology.
*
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
*/

#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/slab.h>
#include <sound/soc.h>
#include <sound/pcm.h>
#include <sound/initval.h>
#include <linux/of.h>
#include <sound/jack.h>
#include <linux/gpio.h>

#define DRV_NAME "sstar-dummy-codec"

#define CODEC_RATES	SNDRV_PCM_RATE_8000_192000
#define CODEC_FORMATS	SNDRV_PCM_FMTBIT_S16_LE
#define DUMMY_CODEC		1
#define DUMMY_CODEC2	2
#define HEADSET_INSERT	0x1
#define HEADSET_PULL_OUT	0x0

struct sstar_codec_priv {
	struct snd_soc_component *component;
	struct regmap *regmap;
	struct clk *mclk;
	struct device dev;
	u32 headset_det_gpio;
	u32 irq_id;
	int plugged;
	struct work_struct jack_work;
	struct snd_soc_jack *jack;
};

static const struct snd_soc_dapm_widget sstar_dummy_widgets[] = {
	SND_SOC_DAPM_OUTPUT("dummy-out"),
	SND_SOC_DAPM_INPUT("dummy-in"),
};

static int sstar_set_jack(struct snd_soc_component *component,
			   struct snd_soc_jack *jack, void *data)
{
	struct sstar_codec_priv *codec = snd_soc_component_get_drvdata(component);

	codec->jack = jack;
	codec->component = component;
	return 0;
}

static struct snd_soc_component_driver soc_sstar_dummy_codec = {
	.dapm_widgets = sstar_dummy_widgets,
	.set_jack = sstar_set_jack,
	.num_dapm_widgets = ARRAY_SIZE(sstar_dummy_widgets),
};

static const struct of_device_id sstar_dummy_codec_dt_ids[] = {
	{
		.compatible = "sstar,dummy-codec1",
		.data = (void *)DUMMY_CODEC
	},
	{
		.compatible = "sstar,dummy-codec2",
		.data = (void *)DUMMY_CODEC2
	},
	{},
};

#if 0
static irqreturn_t sstar_headset_irq_handler(int irq_id, void *data)
{
	struct sstar_codec_priv *codec = data;

	if (codec->jack)
		queue_work(system_long_wq, &codec->jack_work);

	return IRQ_HANDLED;
}

static bool sstar_jack_inserted(struct snd_soc_component *component)
{
	struct sstar_codec_priv *codec = snd_soc_component_get_drvdata(component);
	int val = 1;

	val = gpio_get_value(codec->headset_det_gpio);

	dev_dbg(component->dev, "headphone det status is %#04x\n", val);
	return (val & HEADSET_INSERT);
}

static void sstar_jack_work(struct work_struct *work)
{
	struct sstar_codec_priv *codec = container_of(work, struct sstar_codec_priv, jack_work);
    struct snd_soc_component *component = codec->component;

	if (!sstar_jack_inserted(component)) {
		snd_soc_jack_report(codec->jack, 0, SND_JACK_HEADSET);
		dev_dbg(component->dev, "jack unplugged\n");
	} else {
		snd_soc_jack_report(codec->jack, SND_JACK_HEADSET, SND_JACK_HEADSET);
		dev_dbg(component->dev, "jack insert\n");
	}
}

int sstar_enable_jack_detect(struct snd_soc_component *component,
				struct snd_soc_jack *jack)
{
	struct sstar_codec_priv *codec = snd_soc_component_get_drvdata(component);

	codec->jack = jack;
	codec->component = component;

	return 0;
}
#endif
static struct snd_soc_dai_driver soc_sstar_dummy_codec_dai = {
	.name = "sstar-dummy-codec",
	.playback = {
		.stream_name	= "Playback",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= CODEC_RATES,
		.formats	= CODEC_FORMATS,
	},
	.capture = {
		.stream_name	= "Capture",
		.channels_min	= 1,
		.channels_max	= 16,
		.rates		= CODEC_RATES,
		.formats	= CODEC_FORMATS,
	},
};

static struct snd_soc_dai_driver soc_sstar_dummy_codec2_dai = {
	.name = "sstar-dummy-codec2",
	.playback = {
		.stream_name	= "Playback",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= CODEC_RATES,
		.formats	= CODEC_FORMATS,
	},
	.capture = {
		.stream_name	= "Capture",
		.channels_min	= 1,
		.channels_max	= 16,
		.rates		= CODEC_RATES,
		.formats	= CODEC_FORMATS,
	},
};

static int sstar_dummy_codec_probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;
	const struct of_device_id *match;
	#if 0
	struct sstar_codec_priv *codec = NULL;
	int ret;

	codec = devm_kzalloc(&pdev->dev, sizeof(struct sstar_codec_priv), GFP_KERNEL);

	if (codec == NULL)
		return -ENOMEM;

	of_property_read_s32(np, "headset-det-gpio", &codec->headset_det_gpio);
	#endif
	match = of_match_node(sstar_dummy_codec_dt_ids, np);

	if (!match->data) {
		dev_err(&pdev->dev, "sstar dummy codec get match info fail\n");
		return -EINVAL;
	}

	if (match->data == (void *)DUMMY_CODEC) {
		#if 0
		if (gpio_is_valid(codec->headset_det_gpio)) {
			if (gpio_request(codec->headset_det_gpio, "headset_det_irq") < 0) {
				dev_err(&pdev->dev, "request  gpio [%d] fail\n", codec->headset_det_gpio);
			}

			if (gpio_direction_input(codec->headset_det_gpio) < 0) {
				dev_err(&pdev->dev, "set  gpio[%d] _direction_input\n", codec->headset_det_gpio);
			}
			codec->irq_id = gpio_to_irq(codec->headset_det_gpio);
			ret = devm_request_irq(&pdev->dev, codec->irq_id, sstar_headset_irq_handler,
			        IRQF_TRIGGER_FALLING , "sstar_headset_det", codec);

			if (ret) {
			    dev_warn(&pdev->dev, "Failed to request irq[%d] err=%d \n", codec->irq_id, ret);
			    return ret;
			}

			codec->dev = pdev->dev;
			platform_set_drvdata(pdev, codec);
			INIT_WORK(&codec->jack_work, sstar_jack_work);
    	}
		#endif
		return devm_snd_soc_register_component(&pdev->dev,
				&soc_sstar_dummy_codec,
				&soc_sstar_dummy_codec_dai, 1);
	} else {
		return devm_snd_soc_register_component(&pdev->dev,
			&soc_sstar_dummy_codec,
			&soc_sstar_dummy_codec2_dai, 1);
	}
}

MODULE_DEVICE_TABLE(of, sstar_dummy_codec_dt_ids);

static struct platform_driver sstar_dummy_codec_driver = {
	.probe = sstar_dummy_codec_probe,
	.driver = {
		.name		= DRV_NAME,
		.of_match_table	= of_match_ptr(sstar_dummy_codec_dt_ids),
	},
};

module_platform_driver(sstar_dummy_codec_driver);

MODULE_AUTHOR("xiao.lin@sigmastar.com.cn");
MODULE_DESCRIPTION("SigmaStar dummy codec driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:" DRV_NAME);
