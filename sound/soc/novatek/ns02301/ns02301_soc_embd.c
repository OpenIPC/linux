/**
    NVT ALSA SoC Codec Driver
    @file na51102_soc_embd_r.c
    @ingroup
    @note
    Copyright Novatek Microelectronics Corp. 2023. All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/


#include <linux/module.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/sizes.h>
#include <linux/pm_runtime.h>
#include <linux/clk.h>

#include <sound/soc.h>
#include <sound/tlv.h>

#include "nvt_alsa.h"
#include "eac.h"
#include "eac_int.h"
#include "eac_reg.h"
#include "plat/pad.h"

static DEFINE_SPINLOCK(my_lock);
#define loc_cpu(myflags)   spin_lock_irqsave(&my_lock, myflags)
#define unl_cpu(myflags)   spin_unlock_irqrestore(&my_lock, myflags)

#define DBG_WRN(fmt, args...) 	//printk(fmt, ##args)
#define ENABLE					1
#define DISABLE					0

#define EAC_REG_BASE 0xF0640000

#define EAC_SPK_OUT_VOL           0xAC
#define EAC_MIC_IN_VOL            0x30
#define EAC_MIC_IN_PGA_VOL        0x20
#define EAC_ALC_EN                0x30
#define EAC_ALC_MAX               0x34
#define EAC_ALC_MIN               0x34
#define EAC_ALC_NG_EN             0x30
#define EAC_ALC_NG_THRESHOLD      0x40
#define EAC_DMIC_IN_VOL           0x24
#define EAC_DMIC2_IN_VOL          0x208


/*				DECLARE_TLV_DB_SCALE(name,  min,step, mute) */
static const DECLARE_TLV_DB_SCALE(spk_tlv, -9750,  50, 1);// -97 ~ +30dB
static const DECLARE_TLV_DB_SCALE(mic_tlv, -2850, 150, 0);// -28.5 ~ -1.5dBFS, ALC
static const DECLARE_TLV_DB_SCALE(mic_pga_tlv, -2100, 150, 0); // PGA
static const DECLARE_TLV_DB_SCALE(mic_alc_max_tlv, -2100, 150, 0);
static const DECLARE_TLV_DB_SCALE(mic_alc_min_tlv, -2100, 150, 0);
static const DECLARE_TLV_DB_SCALE(mic_alc_ng_threshold_tlv, -7650, 150, 0);
static const DECLARE_TLV_DB_SCALE(dmic1_in_tlv, -9700, 50, 0);
static const DECLARE_TLV_DB_SCALE(dmic2_in_tlv, -5700, 50, 0);

static struct snd_kcontrol_new nvt_embedded_controls[] = {
//SOC_DOUBLE_TLV("Lineout Playback Volume",EAC_SPK_OUT_VOL, 0, 8, 255, 0, spk_tlv),
SOC_SINGLE("MIC_L PGA Gain",EAC_MIC_IN_PGA_VOL, 0, 31, 0),
SOC_SINGLE("MIC_R PGA Gain",EAC_MIC_IN_PGA_VOL, 8, 31, 0),
SOC_SINGLE("SPK_L Gain",EAC_SPK_OUT_VOL, 0, 255, 0),
SOC_SINGLE("SPK_R Gain",EAC_SPK_OUT_VOL, 8, 255, 0),
SOC_SINGLE("ALC Enable",EAC_ALC_EN, 0, 1, 0),
SOC_SINGLE("MIC_L ALC Target Gain",EAC_MIC_IN_VOL, 16, 18, 0),
SOC_SINGLE("MIC_R ALC Target Gain",EAC_MIC_IN_VOL, 24, 18, 0),
SOC_SINGLE("MIC_L ALC Max Gain",EAC_ALC_MAX, 0, 31, 0),
SOC_SINGLE("MIC_R ALC Max Gain",EAC_ALC_MAX, 16, 31, 0),
SOC_SINGLE("MIC_L ALC Min Gain",EAC_ALC_MIN, 8, 31, 0),
SOC_SINGLE("MIC_R ALC Min Gain",EAC_ALC_MIN, 24, 31, 0),
SOC_SINGLE("MIC_L ALC NG Threshold Gain",EAC_ALC_NG_THRESHOLD, 0, 31, 0),
SOC_SINGLE("MIC_R ALC NG Threshold Gain",EAC_ALC_NG_THRESHOLD, 16, 31, 0),
SOC_SINGLE("ALC NG Enable",EAC_ALC_EN, 1, 1, 0),
SOC_SINGLE_TLV("DMIC1 Gain",EAC_DMIC_IN_VOL, 0, 255, 0, dmic1_in_tlv),
SOC_SINGLE_TLV("DMIC2 Gain",EAC_DMIC_IN_VOL, 8, 255, 0, dmic1_in_tlv),
SOC_SINGLE_TLV("DMIC3 Gain",EAC_DMIC2_IN_VOL, 16, 255, 0, dmic1_in_tlv),
SOC_SINGLE_TLV("DMIC4 Gain",EAC_DMIC2_IN_VOL, 24, 255, 0, dmic1_in_tlv),
};

static int nvt_embedded_probe(struct snd_soc_component *codec)
{
	int status;

	status = snd_soc_add_component_controls(codec, nvt_embedded_controls,ARRAY_SIZE(nvt_embedded_controls));

	DBG_WRN("nvt_embedded_probe\n");
	if (status < 0) {
		DBG_WRN("%s: failed to add nvt_embedded_controls (%d).\n",__func__, status);
		return status;
	}

	return 0;
}

static void nvt_embedded_remove(struct snd_soc_component *codec)
{
	//struct adau1701 *adau1701 = snd_soc_codec_get_drvdata(codec);
	DBG_WRN("nvt_embedded_remove\n");
	return;
}

static int nvt_embedded_set_bias_level(struct snd_soc_component *codec, enum snd_soc_bias_level level)
{
	//struct adau1701 *adau1701 = snd_soc_codec_get_drvdata(codec);

	DBG_WRN("nvt_embedded_set_bias_level %d\n",(int)level);

	switch (level) {
	case SND_SOC_BIAS_ON:
		break;
	case SND_SOC_BIAS_PREPARE:
		break;
	case SND_SOC_BIAS_STANDBY:
		break;
	case SND_SOC_BIAS_OFF:
		break;
	}

	return 0;
}
#define AUDCODEC_STATE_STOP         0
#define AUDCODEC_STATE_PLAY         1
#define AUDCODEC_STATE_RECORD       2

UINT32 power_state = 0;
UINT32 audio_state = 0;


static void audcodec_enable_adcpwr(BOOL en)
{
	unsigned long flag;

	if (en) {
		loc_cpu(flag);
		power_state |= AUDCODEC_STATE_RECORD;
		unl_cpu(flag);

		eac_set_ad_config(EAC_CONFIG_AD_MICBIAS_EN,       ENABLE);
		eac_set_ad_config(EAC_CONFIG_AD_MICBIAS_LVL,       TRUE);

		// Enable AD power

		eac_set_ad_config(EAC_CONFIG_AD_POWER_EN_L,   TRUE);
		eac_set_ad_config(EAC_CONFIG_AD_POWER_EN_R,   TRUE);

        eac_set_ad_config(EAC_CONFIG_AD_PDREF_BUF,        FALSE);
        eac_set_ad_config(EAC_CONFIG_AD_PDREF_BIAS,       FALSE);
        eac_set_ad_config(EAC_CONFIG_AD_PD_VCMBIAS,       FALSE);

		eac_set_phypower(0, ENABLE);
	} else {
		eac_set_ad_config(EAC_CONFIG_AD_POWER_EN_L,   FALSE);
		eac_set_ad_config(EAC_CONFIG_AD_POWER_EN_R,   FALSE);
        eac_set_ad_config(EAC_CONFIG_AD_PDREF_BUF,         TRUE);

		if(!(audio_state& AUDCODEC_STATE_PLAY)){
        	eac_set_ad_config(EAC_CONFIG_AD_PDREF_BIAS,        TRUE);
		}

		eac_set_ad_config(EAC_CONFIG_AD_MICBIAS_EN,       DISABLE);
	 	eac_set_ad_config(EAC_CONFIG_AD_MICBIAS_LVL,       FALSE);

		loc_cpu(flag);
		power_state &= ~AUDCODEC_STATE_RECORD;
		if (power_state == AUDCODEC_STATE_STOP) {
			eac_set_ad_config(EAC_CONFIG_AD_PD_VCMBIAS,       TRUE);
			eac_set_phypower(0, DISABLE);
		}
		unl_cpu(flag);
	}
}

/*
    Enable/Disable DA Analog Power
*/
static void audcodec_enable_dacpwr(BOOL en)
{
	unsigned long flag;

	if (en) {
		loc_cpu(flag);
		power_state |= AUDCODEC_STATE_PLAY;
		unl_cpu(flag);

		// Enable DA power
		eac_set_da_config(EAC_CONFIG_DA_POWER_EN_L, TRUE);
		eac_set_da_config(EAC_CONFIG_DA_POWER_EN_R, TRUE);

        eac_set_ad_config(EAC_CONFIG_AD_PDREF_BIAS,       FALSE);
        eac_set_ad_config(EAC_CONFIG_AD_PD_VCMBIAS,       FALSE);
        eac_set_phypower(1, ENABLE);
		eac_set_da_config(EAC_CONFIG_DA_RESET, FALSE);

	} else {
		eac_set_da_config(EAC_CONFIG_DA_POWER_EN_L, FALSE);
		eac_set_da_config(EAC_CONFIG_DA_POWER_EN_R, FALSE);
        if(!(audio_state & AUDCODEC_STATE_RECORD)){
			eac_set_ad_config(EAC_CONFIG_AD_PDREF_BIAS,       TRUE);
        }
		eac_set_da_config(EAC_CONFIG_DA_RESET, TRUE);
		eac_set_phypower(1, DISABLE);

		loc_cpu(flag);
		power_state &= ~AUDCODEC_STATE_PLAY;
		if (power_state == AUDCODEC_STATE_STOP) {
			eac_set_ad_config(EAC_CONFIG_AD_PD_VCMBIAS,       TRUE);
			eac_set_phypower(2, DISABLE);
		}
		unl_cpu(flag);
	}
}

static int nvt_embedded_trigger(struct snd_soc_component *component, struct snd_pcm_substream *substream, int cmd)
{
	int ret;
	unsigned long flag;
	//u32 loops = 1000;

	struct snd_pcm_runtime *runtime = substream->runtime;
	//struct snd_soc_pcm_runtime *prtd = substream->private_data;
	struct audio_substream_data *rtd = runtime->private_data;

	DBG_WRN("nvt_dma_trigger %d\r\n", cmd);

	if (!rtd)
		return -EINVAL;

	switch (cmd) {
	case SNDRV_PCM_TRIGGER_PAUSE_RELEASE:
		if (substream->stream == SNDRV_PCM_STREAM_PLAYBACK) {
			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(1);
				eac_enableadcclk(1);
				eac_enabledacclk(1);
			}*/

			eac_set_dac_output(EAC_OUTPUT_ALL, TRUE);

			// enable DAC power
			audcodec_enable_dacpwr(TRUE);

			// disable DAC reset
			eac_set_da_config(EAC_CONFIG_DA_RESET, FALSE);
			eac_set_da_enable(TRUE);
			eac_set_da_config(EAC_CONFIG_DA_DATAMIXER, EAC_DA_MIXER_LR_INDEPENDENT);

			loc_cpu(flag);
			audio_state |= AUDCODEC_STATE_PLAY;
			unl_cpu(flag);

			eac_set_load();
		} else {
			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(1);
				eac_enableadcclk(1);
				eac_enabledacclk(1);
			}*/


			loc_cpu(flag);
			audio_state |= AUDCODEC_STATE_RECORD;
			unl_cpu(flag);

			// Enable AD power
			audcodec_enable_adcpwr(TRUE);

			// Disable AD reset
			eac_set_ad_config(EAC_CONFIG_AD_RESET, FALSE);
			eac_set_ad_enable(TRUE);
		}
		ret = 0;
		break;

	case SNDRV_PCM_TRIGGER_START:
	case SNDRV_PCM_TRIGGER_RESUME:
		if (substream->stream == SNDRV_PCM_STREAM_PLAYBACK) {
			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(1);
				eac_enableadcclk(1);
				eac_enabledacclk(1);
			}*/

			eac_set_dac_output(EAC_OUTPUT_ALL, TRUE);

			// enable DAC power
			audcodec_enable_dacpwr(TRUE);

			// disable DAC reset
			eac_set_da_config(EAC_CONFIG_DA_RESET, FALSE);
			eac_set_da_enable(TRUE);
			eac_set_da_config(EAC_CONFIG_DA_DATAMIXER, EAC_DA_MIXER_LR_INDEPENDENT);

			loc_cpu(flag);
			audio_state |= AUDCODEC_STATE_PLAY;
			unl_cpu(flag);

			eac_set_load();
		} else {
			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(1);
				eac_enableadcclk(1);
				eac_enabledacclk(1);
			}*/


			loc_cpu(flag);
			audio_state |= AUDCODEC_STATE_RECORD;
			unl_cpu(flag);

			// Enable AD power
			audcodec_enable_adcpwr(TRUE);

			// Disable AD reset
			eac_set_ad_config(EAC_CONFIG_AD_RESET, FALSE);
			eac_set_ad_enable(TRUE);
		}
		ret = 0;
		break;

	case SNDRV_PCM_TRIGGER_PAUSE_PUSH:
		if (substream->stream == SNDRV_PCM_STREAM_PLAYBACK) {

			// disable DAC LINE output path
			eac_set_dac_output(EAC_OUTPUT_ALL,       FALSE);

			// disable DAC power
			audcodec_enable_dacpwr(FALSE);

			// enable DAC reset
			eac_set_da_config(EAC_CONFIG_DA_RESET, TRUE);

			eac_set_da_enable(FALSE);

			loc_cpu(flag);
			audio_state &= ~AUDCODEC_STATE_PLAY;
			unl_cpu(flag);

			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(0);
				eac_enableadcclk(0);
				eac_enabledacclk(0);
			}*/
		} else {

			// Enable AD reset
			eac_set_ad_config(EAC_CONFIG_AD_RESET, TRUE);

			// Disable AD power
			audcodec_enable_adcpwr(FALSE);
			// Turn Off AD Digital
			eac_set_ad_enable(FALSE);

			// After AD Disabled, We can Toggle ALC Enable to Reset ALC State Machine.
			// This can make ALC start from 0dB-PGA gain at next record start.
			// Otherwise, the ALC would start from final PGA-gain value from previous record end.
			if (eac_get_ad_config(EAC_CONFIG_AD_ALC_EN)) {
				eac_set_ad_config(EAC_CONFIG_AD_ALC_EN, DISABLE);
				eac_set_ad_config(EAC_CONFIG_AD_ALC_EN, ENABLE);
			}

			loc_cpu(flag);
			audio_state &= ~AUDCODEC_STATE_RECORD;
			unl_cpu(flag);

			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(0);
				eac_enableadcclk(0);
				eac_enabledacclk(0);
			}*/
		}
		ret = 0;
		break;

	case SNDRV_PCM_TRIGGER_STOP:
	case SNDRV_PCM_TRIGGER_SUSPEND:
		if (substream->stream == SNDRV_PCM_STREAM_PLAYBACK) {

			// disable DAC LINE output path
			eac_set_dac_output(EAC_OUTPUT_ALL,       FALSE);

			// disable DAC power
			audcodec_enable_dacpwr(FALSE);

			// enable DAC reset
			eac_set_da_config(EAC_CONFIG_DA_RESET, TRUE);

			eac_set_da_enable(FALSE);

			loc_cpu(flag);
			audio_state &= ~AUDCODEC_STATE_PLAY;
			unl_cpu(flag);

			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(0);
				eac_enableadcclk(0);
				eac_enabledacclk(0);
			}*/
		} else {

			// Enable AD reset
			eac_set_ad_config(EAC_CONFIG_AD_RESET, TRUE);

			// Disable AD power
			audcodec_enable_adcpwr(FALSE);
			// Turn Off AD Digital
			eac_set_ad_enable(FALSE);

			// After AD Disabled, We can Toggle ALC Enable to Reset ALC State Machine.
			// This can make ALC start from 0dB-PGA gain at next record start.
			// Otherwise, the ALC would start from final PGA-gain value from previous record end.
			if (eac_get_ad_config(EAC_CONFIG_AD_ALC_EN)) {
				eac_set_ad_config(EAC_CONFIG_AD_ALC_EN, DISABLE);
				eac_set_ad_config(EAC_CONFIG_AD_ALC_EN, ENABLE);
			}

			loc_cpu(flag);
			audio_state &= ~AUDCODEC_STATE_RECORD;
			unl_cpu(flag);

			/*if (audio_state == AUDCODEC_STATE_STOP) {
				eac_enableclk(0);
				eac_enableadcclk(0);
				eac_enabledacclk(0);
			}*/
		}
		ret = 0;
		break;

	default:
		ret = -EINVAL;

	}
	return ret;
}


static int nvt_embedded_read_reg(void *context, unsigned int reg,
				 unsigned int *value)
{

	*value = (unsigned int)ioread32((volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+reg));

	//DBG_WRN("nvt_embedded_read_reg\n");

	return 0;
}

/* Write to a register in the audio-bank of AB8500 */
static int nvt_embedded_write_reg(void *context, unsigned int reg,
				  unsigned int value)
{

	iowrite32(value, (volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+reg));

	//set load
	iowrite32(0x1,  (volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+0x4));

	DBG_WRN("nvt_embedded_write_reg 0x%08x = 0x%x\n",_EAC_REG_BASE_ADDR[0]+reg,value);

	return 0;
}

static const struct regmap_config nvt_embedded_regmap = {
	.reg_bits = 64,
	.val_bits = 32,
	.reg_read = nvt_embedded_read_reg,
	.reg_write = nvt_embedded_write_reg,
};


//! codec
static struct snd_soc_component_driver nvt_embedded_codec = {
	.probe			= nvt_embedded_probe,
	.remove			= nvt_embedded_remove,
	//.resume		= adau1701_resume,
	//.suspend		= adau1701_suspend,
	.set_bias_level		= nvt_embedded_set_bias_level,
	.idle_bias_on		= false,
	.trigger 	= nvt_embedded_trigger,


	/*
	.component_driver = {
		.controls		= adau1701_controls,
		.num_controls		= ARRAY_SIZE(adau1701_controls),
		.dapm_widgets		= adau1701_dapm_widgets,
		.num_dapm_widgets	= ARRAY_SIZE(adau1701_dapm_widgets),
		.dapm_routes		= adau1701_dapm_routes,
		.num_dapm_routes	= ARRAY_SIZE(adau1701_dapm_routes),
	},
	*/

	//.set_sysclk		= adau1701_set_sysclk,
	//.set_pll
};




static int nvt_embd_hw_params(struct snd_pcm_substream *substream,
	struct snd_pcm_hw_params *params, struct snd_soc_dai *dai)
{
	//struct adau1373 *adau1373 = snd_soc_codec_get_drvdata(codec);
	DBG_WRN("nvt_embd_hw_params\n");

	return 0;
}


static int nvt_embd_prepare(struct snd_pcm_substream *substream, struct snd_soc_dai *dai)
{
	//struct snd_pcm_runtime *runtime = substream->runtime;
	//struct audio_substream_data *rtd = runtime->private_data;

	DBG_WRN("nvt_embd_prepare\r\n");

	//DBG_WRN("rt2 format=%d rate=%d ch=%d frmbits=%d\r\n", (int)runtime->format, (int)runtime->rate, (int)runtime->channels, (int)runtime->frame_bits);
	//DBG_WRN("rt2 addr=0x%08X bufsz=%d-frames prdsz=%d-frames\r\n", (int)runtime->dma_addr, (int)runtime->buffer_size, (int)runtime->period_size);

	/*if (runtime->channels == 2) {
		iowrite32(ioread32((volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+0xA4))|0x4,  (volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+0xA4));
	} else if (runtime->channels == 1) {
		iowrite32(ioread32((volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+0xA4)) & ~0x4,  (volatile void __iomem *)(_EAC_REG_BASE_ADDR[0]+0xA4));
	}*/


	return 0;
}


static const struct snd_soc_dai_ops nvt_embd_dai_ops = {
	.hw_params		= nvt_embd_hw_params,
	.prepare        = nvt_embd_prepare,
	//.set_sysclk	= adau1373_set_dai_sysclk,
	//.set_fmt		= adau1373_set_dai_fmt,
	//.set_bclk_ratio
};


static struct snd_soc_dai_driver nvt_embd_codec_dais[] = {

	{
		.name = "nvt,codec_dai",
		.id = 0,

		.playback = {
			.stream_name 	= "lineout",
			.channels_min 	= 1,
			.channels_max 	= 2,
			.rates 			= SNDRV_PCM_RATE_8000_48000,
			.rate_min 		= 8000,
			.rate_max 		= 48000,
			.formats 		= SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_U8,
		},

		.capture = {
			.stream_name 	= "mic",
			.channels_min 	= 1,
			.channels_max 	= 4,
			.rates 			= SNDRV_PCM_RATE_8000_48000,
			.rate_min 		= 8000,
			.rate_max 		= 48000,
			.formats 		= SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_U8,
		},
		.ops = &nvt_embd_dai_ops,
	},
};


static int nvt_embd_codec_device_probe(struct platform_device *pdev)
{
	struct regmap *embbed_regmap;
	int status;
	void __iomem *eac_mmio;


	eac_mmio = ioremap(EAC_REG_BASE, 0x200);

	_EAC_REG_BASE_ADDR[0] = eac_mmio;

	eac_enableclk(1);

	eac_enableadcclk(1);

	eac_enabledacclk(1);

	//iowrite32(0x31, (volatile void __iomem *)0xFD030078);

	eac_init();

	//eac_set_ad_config(EAC_CONFIG_AD_POWER_EN_L,ENABLE);
	//eac_set_ad_config(EAC_CONFIG_AD_POWER_EN_R,ENABLE);
	//eac_set_ad_config(EAC_CONFIG_AD_RESET,   DISABLE);
	//eac_set_ad_config(EAC_CONFIG_AD_PDREF_BUF, DISABLE);
	//eac_set_ad_config(EAC_CONFIG_AD_PDREF_BIAS, DISABLE);
	eac_set_ad_config(EAC_CONFIG_AD_ALC_EN, FALSE);
	eac_set_ad_config(EAC_CONFIG_AD_PGABOOST_L, EAC_PGABOOST_SEL_20DB);
	eac_set_ad_config(EAC_CONFIG_AD_PGABOOST_R, EAC_PGABOOST_SEL_20DB);
#if ENABLE_DMIC
	eac_set_ad_config(EAC_CONFIG_AD_DMIC_EN,          ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_DMIC_CLK_EN,      ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_ALC_MODE_DGAIN,   ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_DMIC_PATH_MUX,    ENABLE);

	/*eac_set_ad_config(EAC_CONFIG_AD_IIR_ALC_L, ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_IIR_ALC_R, ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_IIR_OUT_L, ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_IIR_OUT_R, ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_IIR2_OUT_L, ENABLE);
	eac_set_ad_config(EAC_CONFIG_AD_IIR2_OUT_R, ENABLE);*/

	//eac_set_ad_config(EAC_CONFIG_AD_DCCAN_TYPE, EAC_DCCAN_TYPE_AUTO_RESET);
#endif
	//eac_init_adc();
	//eac_set_phypower(2, ENABLE);

	//eac_set_da_config(EAC_CONFIG_DA_RESET, DISABLE);

	//eac_set_dac_output(EAC_OUTPUT_ALL,ENABLE);

	//eac_set_load();


#if(1)
	{
		PAD_POWER_STRUCT    pad_power;

		pad_power.pad_power_id     = PAD_POWERID_ADC;
		pad_power.pad_power		   = PAD_1P8V;
		pad_power.bias_current	   = FALSE;
		pad_power.opa_gain		   = FALSE;
		pad_power.pull_down		   = FALSE;
		pad_power.enable		   = ENABLE;
		pad_power.pad_vad		   = PAD_VAD_3P0V;
		pad_set_power(&pad_power);
	}
#endif

	embbed_regmap = devm_regmap_init(&pdev->dev, NULL, &pdev->dev,
					   &nvt_embedded_regmap);
	if (IS_ERR(embbed_regmap)) {
		status = PTR_ERR(embbed_regmap);
		dev_err(&pdev->dev, "%s: Failed to allocate regmap: %d\n",
			__func__, status);
		return status;
	}

	return snd_soc_register_component(&pdev->dev, &nvt_embedded_codec, nvt_embd_codec_dais, ARRAY_SIZE(nvt_embd_codec_dais));
}

static int nvt_embd_codec_device_remove (struct platform_device *pdev)
{
	DBG_WRN( "nvt_embd_codec_device_remove\n");

	snd_soc_unregister_component(&pdev->dev);
	return 0;
}


static struct platform_driver nvt_embd_codec_driver = {
	.driver		= {
		.name		= "nvt,embd_codec",
		.owner		= THIS_MODULE,
	},
	.probe		= nvt_embd_codec_device_probe,
	.remove		= nvt_embd_codec_device_remove,
};


static struct platform_device *nvt_pdev;


int __init nvt_alsa_embd_module_init(void)
{
	int iRet;
	struct platform_device *pdev;

	DBG_WRN("nvt_alsa_embd_module_init\r\n");

	iRet = platform_driver_register(&nvt_embd_codec_driver);
	if (iRet) {
		printk("nvt_alsa_embd_module_init platform_driver_register error\n");
	}

	pdev = platform_device_alloc("nvt,embd_codec",-1);
	if (!pdev)
	{
		printk("platform_device_alloc failed!!\n");
	}

	iRet = platform_device_add(pdev);
	if (iRet)
	{
		platform_device_put(pdev);
		printk( "platform_device_add failed(%d)! \n", iRet);
	}
	nvt_pdev = pdev;

	return 0;
}

void __exit nvt_alsa_embd_module_exit(void)
{
	DBG_WRN("nvt_alsa_embd_module_exit\r\n");

	platform_device_unregister(nvt_pdev);
	platform_driver_unregister(&nvt_embd_codec_driver);
}

module_init(nvt_alsa_embd_module_init);
module_exit(nvt_alsa_embd_module_exit);


//module_platform_driver(nvt_dma_driver);

MODULE_AUTHOR("klins_chen@novatek.com.tw");
MODULE_DESCRIPTION("NOVATEK ALSA Embedded Codec Driver");
MODULE_LICENSE("GPL v2");
MODULE_ALIAS("platform:snd-soc-nvt-embd");
