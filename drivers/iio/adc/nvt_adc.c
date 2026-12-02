/*
 * Copyright (C) 2016 Novatek MicroElectronics Corp.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/err.h>
#include <linux/module.h>
#include <linux/iio/iio.h>
#include <linux/iio/sysfs.h>
#include <linux/iio/machine.h>
#include <linux/iio/driver.h>
#include <linux/platform_device.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/slab.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/thermal.h>

#include <plat/adc_reg.h>
#include <plat/efuse_protected.h>
#include <plat/top.h>

#define DRV_VERSION "1.02.312"

#ifdef CONFIG_NVT_FPGA_EMULATION
#define CALI_VDDADC 1800
#else

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
#define CALI_VDDADC 2700
#else
#define CALI_VDDADC 1800
#endif

#endif

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	#define PRECISION	9
	// 52x ADC embeds thermal sensor
	#define DEFAULT_THERMAL_LEVEL 259
	#define DEFAULT_THERMAL_528_LEVEL 231
#elif (defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
	#define PRECISION	9
	#define EFUSE_DEFAULT_ATRIM 226
	#define EFUSE_ATRIM_LOW_MARGIN 222
	#define EFUSE_ATRIM_HIGH_MARGIN 231
#else
	#define PRECISION	8
#endif

#define CALI_OFFSET 0

#define ADC_CHANNEL(num, id)                    \
	{                           \
		.type = IIO_VOLTAGE,                \
		.indexed = 1,                   \
		.channel = num,                 \
		.address = num,                 \
		.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),   \
		.info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE),\
		.scan_index = num,              \
		.scan_type = {                  \
			.sign = 's',                \
			.realbits = PRECISION,      \
			.storagebits = PRECISION,   \
			.endianness = IIO_CPU,          \
		},                      \
		.datasheet_name = id,			\
	}

static uint nvt_adc_poll_mode = 1;
module_param(nvt_adc_poll_mode, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(nvt_adc_poll_mode, "1:poll mode, 0:irq mode");

static uint nvt_adc_pow2div = 1;
module_param(nvt_adc_pow2div, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(nvt_adc_pow2div, "adc sample clock pow2 div");

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
static uint nvt_adc_plusdiv = 0;
module_param(nvt_adc_plusdiv, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(nvt_adc_plusdiv, "adc sample clock fine tune plus div");
#endif

#if (defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
#define BANDGAP_SUPPORT
static UINT32 g_efuseA = 0;
static UINT32 g_bandgap = 0;
#endif

struct nvt_adc_state {
	u32 sample_rate;
	struct completion data_complete;
	u32 interrupt_status;
	void __iomem *base;
	struct clk *clk;
	unsigned long trim_value;
	u32 cali_value;
#ifdef ADC_DATA_AVERAGE_CONFIGURE_REG_OFS
	u8 average_enabled;
#endif
};

static void adc_set_default_hw(struct nvt_adc_state *adc);

static u32 adc_getreg(struct nvt_adc_state *adc, u32 offset)
{
	return nvt_readl(adc->base + offset);
}

static void adc_setreg(struct nvt_adc_state *adc, u32 offset, u32 value)
{
	nvt_writel(value, adc->base + offset);
}

static int adc_chk_enable(struct nvt_adc_state *adc)
{
	union ADC_CTRL_REG ctrl_reg;

	ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);

	return ctrl_reg.bit.adc_en;
}

static void adc_set_enable(struct nvt_adc_state *adc,  bool is_enable)
{
	union ADC_CTRL_REG ctrl_reg;

	if (is_enable) {
#if (! defined(CONFIG_NVT_IVOT_PLAT_NA51055))
		ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);

		ctrl_reg.bit.pd = 0;
		adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);

		//wait PD LOW
		do {
			ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
		} while( ctrl_reg.bit.pd == 1 );

		// set RST high
		ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
		ctrl_reg.bit.adc_rst = 1;

		//wait RST LOW
		do {
			ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
		} while( ctrl_reg.bit.adc_rst == 1 );
#endif

		ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
		ctrl_reg.bit.adc_en = 1;
		adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);
	} else {
#if (!defined(CONFIG_NVT_IVOT_PLAT_NA51055))
		ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
		ctrl_reg.bit.pd = 1;
		adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);
#endif
		ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
		ctrl_reg.bit.adc_en = 0;
		adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);
	}
}

static void adc_set_default_hw(struct nvt_adc_state *adc)
{
	union ADC_CTRL_REG ctrl_reg;
	union ADC_INTCTRL_REG intctrl_reg;
	
#if (defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
	union ADC_DEST_REG intdest_reg;
	//set interrupt destination
	intdest_reg.reg = 0xFF;
	adc_setreg(adc, ADC_DEST_REG_OFS, intdest_reg.reg);
#endif

	intctrl_reg.reg = 0xFF;
	adc_setreg(adc, ADC_INTCTRL_REG_OFS, intctrl_reg.reg);

	ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
	ctrl_reg.bit.ain0_mode = 1; //continuous mode
	ctrl_reg.bit.ain1_mode = 1; //continuous mode
	ctrl_reg.bit.ain2_mode = 1; //continuous mode
	ctrl_reg.bit.ain3_mode = 1; //continuous mode
#ifdef BANDGAP_SUPPORT
	ctrl_reg.bit.bandgap_mode = 1; //continuous mode
#endif
	ctrl_reg.bit.clkdiv = nvt_adc_pow2div;
	ctrl_reg.bit.sampavg = 0;   //sampling with 2 data
#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	ctrl_reg.bit.extsamp_cnt = nvt_adc_plusdiv;
#endif
	ctrl_reg.bit.adc_en = 0;
	adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);
}

static u32 nvt_adc_get_value(struct nvt_adc_state *adc, u8 channel)
{
	u16 adc_data;

	adc_data = adc_getreg(adc, ADC_AIN0_DATA_REG_OFS + channel * 4);
	return (adc_data + CALI_OFFSET) * (adc->cali_value) / (( 1 << PRECISION) - 1);
}

#ifdef ADC_DATA_AVERAGE_CONFIGURE_REG_OFS
// Get average value of 64 samples.
static int nvt_adc_get_avg_raw(struct nvt_adc_state *adc, u8 channel)
{
	union ADC_STATUS_REG sts_reg;
	union ADC_DATA_AVERAGE_CONFIGURE_REG avg_reg;
	unsigned long sample_period_us = 64 * 1000000 / adc->sample_rate;
	u32 sts_offset;
	u32 count = 0;

	avg_reg.reg = adc_getreg(adc, ADC_DATA_AVERAGE_CONFIGURE_REG_OFS);

	// bandgap channel
	if (channel == 4)
		sts_offset = 7;
	else
		sts_offset = channel;

	// Re-enable ADC if the averaged channel is different to the previous read.
	if (!(avg_reg.bit.ain_avg_id == channel && avg_reg.bit.ain_avg_cnt == 0x5)) {
		// Disable adc to clear average data register
		adc_set_enable(adc, false);

		// Clear status of the selected channel
		sts_reg.reg = 1 << channel;
		adc_setreg(adc, ADC_STATUS_REG_OFS, sts_reg.reg);

		// Setup average data register
		avg_reg.reg = adc_getreg(adc, ADC_DATA_AVERAGE_CONFIGURE_REG_OFS);
		avg_reg.bit.ain_avg_cnt = 0x5; // 64 times average
		avg_reg.bit.ain_avg_id = channel;
		adc_setreg(adc, ADC_DATA_AVERAGE_CONFIGURE_REG_OFS, avg_reg.reg);

		adc_set_enable(adc, true);
	}

	// Wait until acquire the average data
	avg_reg.reg = adc_getreg(adc, ADC_DATA_AVERAGE_CONFIGURE_REG_OFS);
	while (avg_reg.bit.ain_avg_out == 0) {		
		sts_reg.reg = adc_getreg(adc, ADC_STATUS_REG_OFS);
		// The average value may actually be 0. Using the single sample value to verify.
		if ((sts_reg.reg & (1 << channel)) != 0) {
			if (avg_reg.bit.ain_avg_out == 0 && nvt_adc_get_value(adc, channel) == 0)
				break;
		}

		count++;
		if (count == 10) {
			pr_err("Wait ADC average data ready timeout\n");
			return -EINVAL;
		}

		if (nvt_adc_poll_mode)
			usleep_range(sample_period_us, sample_period_us + 50);
		else
			wait_for_completion(&adc->data_complete);

		avg_reg.reg = adc_getreg(adc, ADC_DATA_AVERAGE_CONFIGURE_REG_OFS);
	}

	return avg_reg.bit.ain_avg_out;
}

static int nvt_adc_get_avg(struct nvt_adc_state *adc, u8 channel)
{
	int raw_data = nvt_adc_get_avg_raw(adc, channel);

	if (raw_data < 0)
		return raw_data;

	return (raw_data + CALI_OFFSET) * (adc->cali_value) / (( 1 << PRECISION) - 1);
}
#endif

#ifdef BANDGAP_SUPPORT
static void adc_bandgapAdjust(struct nvt_adc_state *adc)
{
	union ADC_STATUS_REG sts_reg;
	union ADC_CTRL_REG ctrl_reg;

	// Set bandgap powerdown to low
	ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
	ctrl_reg.bit.bandgap_pd = 0;
	adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);

	// Wait bandgap PD low
	do {
		ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
	} while( ctrl_reg.bit.bandgap_pd == 1 );

	// Clear bandgap data ready
	sts_reg.reg = 0;
	sts_reg.bit.bandgap_datardy = 1;
	adc_setreg(adc, ADC_STATUS_REG_OFS, sts_reg.reg);

	#ifdef ADC_DATA_AVERAGE_CONFIGURE_REG_OFS
	if (adc->average_enabled) {
		g_bandgap = nvt_adc_get_avg_raw(adc, 4);
	} else {
		while(1) {
			sts_reg.reg = adc_getreg(adc, ADC_STATUS_REG_OFS);
			if (sts_reg.bit.bandgap_datardy == 1) {
				break;
			}
		}	
	}
	#else
	// Wait bandgap data ready
	while(1) {
		sts_reg.reg = adc_getreg(adc, ADC_STATUS_REG_OFS);
		if (sts_reg.bit.bandgap_datardy == 1) {
			break;
		}
	}
	g_bandgap = adc_getreg(adc, ADC_BANDGAP_DATA_REG_OFS);
	#endif

	// Power down the bandgap
	ctrl_reg.bit.bandgap_pd = 1;
	adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);

	adc->cali_value = (1800 * g_efuseA) / g_bandgap;
}
#endif

static int nvt_adc_read_raw(struct iio_dev *iio,
				struct iio_chan_spec const *channel, int *value,
				int *shift, long mask)
{
	struct nvt_adc_state *adc = iio_priv(iio);
	union ADC_STATUS_REG sts_reg;
	u32 count = 0;

	if (!adc_chk_enable(adc)) {
		adc_set_enable(adc, true);

#ifdef BANDGAP_SUPPORT
		if (adc->cali_value == 0 && g_efuseA != 0) {
			adc_bandgapAdjust(adc);
		}
#endif

		// wait adc data ready firstly 
		if (nvt_adc_poll_mode) {
			// Clear Data Ready
			sts_reg.reg = 0;
			sts_reg.bit.ain0_datardy = 1;
			sts_reg.bit.ain1_datardy = 1;
			sts_reg.bit.ain2_datardy = 1;
			sts_reg.bit.ain3_datardy = 1;
			adc_setreg(adc, ADC_STATUS_REG_OFS, sts_reg.reg);

			for (count = 0; count < 10 ;count++) {
				sts_reg.reg = adc_getreg(adc, ADC_STATUS_REG_OFS);
				if( (sts_reg.bit.ain0_datardy & sts_reg.bit.ain1_datardy 
					& sts_reg.bit.ain2_datardy & sts_reg.bit.ain3_datardy) == 1 ) {
					break;
				}
				usleep_range(2000, 3000);
			}

			if (count == 10) {
				pr_err("Wait ADC data ready timeout\n");
				return -EINVAL;
			}
		}
	}

	switch (mask) {
		case IIO_CHAN_INFO_RAW:
			if (!nvt_adc_poll_mode) {
				wait_for_completion(&adc->data_complete);
			}

#ifdef ADC_DATA_AVERAGE_CONFIGURE_REG_OFS
			if (adc->average_enabled) {
				*value = nvt_adc_get_avg(adc, channel->address);
				if (*value < 0)
					return *value;
			} else {
				*value = nvt_adc_get_value(adc, channel->address);	
			}
#else
			*value = nvt_adc_get_value(adc, channel->address);
#endif
			return IIO_VAL_INT;

		case IIO_CHAN_INFO_SCALE:
			*value = 1;
			return IIO_VAL_FRACTIONAL_LOG2;

		default:
			break;
	}

	return -EINVAL;
}

static irqreturn_t nvt_adc_irq(int irq, void *devid)
{
	struct nvt_adc_state *adc = devid;

	adc->interrupt_status = adc_getreg(adc, ADC_STATUS_REG_OFS);

	if (adc->interrupt_status) {
		adc_setreg(adc, ADC_STATUS_REG_OFS, adc->interrupt_status);
		complete(&adc->data_complete);
		return IRQ_HANDLED;
	} else {
		return IRQ_NONE;
	}
}

static ssize_t nvt_adc_enable(struct device *dev,
		struct device_attribute *attr,
		const char *buf,
		size_t len)
{
	struct iio_dev *iio = dev_to_iio_dev(dev);
	struct nvt_adc_state *adc  = iio_priv(iio);
	unsigned long input;
	int ret;

	ret = kstrtoul(buf, 10, &input);
	if (ret < 0) {
		return ret;
	}

	if (input == 0) {
		adc_set_enable(adc, false);
	} else {
		adc_set_enable(adc, true);
	}

	return len;
}

static ssize_t nvt_adc_is_enable(struct device *dev,
				 struct device_attribute *attr,
				 char *buf)
{
	struct iio_dev *iio = dev_to_iio_dev(dev);
	struct nvt_adc_state *adc  = iio_priv(iio);

	return sprintf(buf, "%d\n", adc_chk_enable(adc));
}

static ssize_t nvt_adc_get_poll_mode(struct device *dev,
				 struct device_attribute *attr,
				 char *buf)
{
	return sprintf(buf, "%d\n", nvt_adc_poll_mode);
}

static u32 nvt_adc_set_frequency(struct nvt_adc_state *adc, u32 frequency)
{
	int ret = 0;
	union ADC_CTRL_REG ctrl_reg;

	if (frequency > 38461) {
		pr_err("\nmax frequency is 38461 Hz, set value is %d\n", frequency);
		ret = -1;
		return ret;
	}

	ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);

	if (ctrl_reg.bit.adc_en) {
		pr_err("\nplease disable adc first\n");
		ret = -1;
		return ret;
	}

	nvt_adc_pow2div = (clk_get_rate(adc->clk) / (frequency * 328));

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	nvt_adc_plusdiv = ((clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (frequency * 4) - 26);
	adc->sample_rate = (clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (4 * (26 + nvt_adc_plusdiv));
	ctrl_reg.bit.extsamp_cnt = nvt_adc_plusdiv;
#elif (defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
	adc->sample_rate = (clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (5 * (26));
#else
	adc->sample_rate = (clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (4 * (20));
#endif

	pr_info("\nset frequency is %d\n", adc->sample_rate);

	ctrl_reg.bit.clkdiv = nvt_adc_pow2div;
	adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);

	return ret;
}

static ssize_t nvt_adc_set_in_clk(struct device *dev,
		struct device_attribute *attr,
		const char *buf,
		size_t len)
{
	struct iio_dev *iio = dev_to_iio_dev(dev);
	struct nvt_adc_state *adc  = iio_priv(iio);
	unsigned long input;
	int ret;

	ret = kstrtoul(buf, 10, &input);
	if (ret < 0) {
		return ret;
	}

	nvt_adc_set_frequency(adc, input);

	return len;
}

static ssize_t nvt_adc_get_in_clk(struct device *dev,
				 struct device_attribute *attr,
				 char *buf)
{
	struct iio_dev *iio = dev_to_iio_dev(dev);
	struct nvt_adc_state *adc  = iio_priv(iio);

	return sprintf(buf, "%d\n", adc->sample_rate);
}

static const struct iio_chan_spec nvt_adc_channels[] = {
	ADC_CHANNEL(0, "adc0"),
	ADC_CHANNEL(1, "adc1"),
	ADC_CHANNEL(2, "adc2"),
#if (!defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	ADC_CHANNEL(3, "adc3"),
	IIO_CHAN_SOFT_TIMESTAMP(4)
#else
	IIO_CHAN_SOFT_TIMESTAMP(3)
#endif
};

/* for consumer drivers */
static struct iio_map nvt_adc_default_maps[] = {
	IIO_MAP("adc0", "nvt-adc0", "adc0"),
	IIO_MAP("adc1", "nvt-adc1", "adc1"),
	IIO_MAP("adc2", "nvt-adc2", "adc2"),
#if (!defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	IIO_MAP("adc3", "nvt-adc3", "adc3"),
#endif
	{},
};

static IIO_DEVICE_ATTR(enable, S_IRUGO | S_IWUSR, nvt_adc_is_enable, nvt_adc_enable, 0);
static IIO_DEVICE_ATTR(poll_mode, S_IRUGO, nvt_adc_get_poll_mode, 0, 0);
static IIO_DEVICE_ATTR(frequency, S_IRUGO | S_IWUSR, nvt_adc_get_in_clk, nvt_adc_set_in_clk, 0);

static struct attribute *nvt_adc_attributes[] = {
	&iio_dev_attr_enable.dev_attr.attr,
	&iio_dev_attr_poll_mode.dev_attr.attr,
	&iio_dev_attr_frequency.dev_attr.attr,
	NULL,
};

static const struct attribute_group nvt_attribute_group = {
	.attrs = nvt_adc_attributes,
};

static const struct iio_info nvt_adc_info = {
	.read_raw = &nvt_adc_read_raw,
	.attrs = &nvt_attribute_group,
};

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
static void thermal_get_trimdata(struct nvt_adc_state *adc)
{
	u16 data = 0x0;

	if (efuse_readParamOps(EFUSE_THERMAL_TRIM_DATA, &data)) {
		if (nvt_get_chip_id() == CHIP_NA51055) {
			adc->trim_value = DEFAULT_THERMAL_LEVEL;
		} else {
			adc->trim_value = DEFAULT_THERMAL_528_LEVEL;
		}
	} else {
		adc->trim_value = data;
	}
}

static int thermal_get_temp(struct thermal_zone_device *thermal, int *temp)
{
	struct nvt_adc_state *adc = thermal->devdata;
	union THERMAL_SENSOR_CONFIGURE_REG thermal_reg;
	union ADC_CTRL_REG ctrl_reg;
	signed long temp_value;

	ctrl_reg.reg = adc_getreg(adc, ADC_CTRL_REG_OFS);
	if (!ctrl_reg.bit.adc_en) {
		ctrl_reg.bit.adc_en = 1;
		adc_setreg(adc, ADC_CTRL_REG_OFS, ctrl_reg.reg);
	}

	thermal_reg.reg = adc_getreg(adc, THERMAL_SENSOR_CONFIGURE_REG_OFS);
	temp_value = thermal_reg.bit.ain_avg_out;

	if (nvt_get_chip_id() == CHIP_NA51055) {
		*temp = (temp_value - adc->trim_value) * 13;
		*temp = *temp / 10 + 30;
	} else {
		*temp = (temp_value - adc->trim_value) * 1319;
		*temp = *temp / 1000 + 30;
	}

	return 0;
}

static struct thermal_zone_device_ops ops = {
	.get_temp = thermal_get_temp,
};
#endif

#ifdef CONFIG_OF
static const struct of_device_id nvt_adc_of_dt_ids[] = {
	{ .compatible = "nvt,nvt_adc", },
	{},
};

MODULE_DEVICE_TABLE(of, nvt_adc_of_dt_ids);
#endif

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055) || defined(CONFIG_NVT_IVOT_PLAT_NA51089))
static void nvt_adc_get_trimdata(struct nvt_adc_state *adc)
{
	u16 data0, data1 = 0x0;
	u32 slope, cali_value = 0x0;
	u32 upper_bound = CALI_VDDADC + 200;
	u32 lower_bound = CALI_VDDADC - 200;

#if defined(CONFIG_NVT_IVOT_PLAT_NA51055)
    if (efuse_readParamOps(EFUSE_ADC_TRIM_A_DATA, &data0)) {
		adc->cali_value = CALI_VDDADC;
	} else {
	    data0 = ((data0 & 0x3F80) >> 7); //Trim A @ bit[13..7]

        if (efuse_readParamOps(EFUSE_ADC_TRIM_B_DATA, &data1) ) {
    	    adc->cali_value = CALI_VDDADC;
        } else {
    	    data1 = (data1 & 0x1FF); //Trim B @ bit[8..0]
            slope = data1 - data0;
            cali_value = (511 - data0) * 1000;
            cali_value = 2 * (cali_value/slope) + 500;

            if ((cali_value > upper_bound) || (cali_value < lower_bound)) {
				adc->cali_value = CALI_VDDADC;
			} else {
				adc->cali_value = cali_value;
			}
        }
	}
#elif defined(CONFIG_NVT_IVOT_PLAT_NA51089)
	if (efuse_readParamOps(EFUSE_ADC_TRAM_A_DATA, &data0)) {
		adc->cali_value = CALI_VDDADC;
	} else {
		if (efuse_readParamOps(EFUSE_ADC_TRAM_B_DATA, &data1)) {
			adc->cali_value = CALI_VDDADC;
		} else {
			slope = data1 - data0;
			cali_value = (511 - data0) * 1000;
			cali_value = 2 * (cali_value/slope) + 500;

			if ((cali_value > upper_bound) || (cali_value < lower_bound)) {
				adc->cali_value = CALI_VDDADC;
			} else {
				adc->cali_value = cali_value;
			}
		}
	}
#endif
}
#elif (defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
static void nvt_adc_get_trimdata(struct nvt_adc_state *adc)
{
	u16 data0;
	if (efuse_readParamOps(EFUSE_ADC_TRIM_A_DATA, &data0)) {
		//pr_err("Not trimed before, use default trim value\r\n");
		g_efuseA = 0;
		adc->cali_value = CALI_VDDADC;
	} else {
		if (data0 >= EFUSE_ATRIM_LOW_MARGIN && data0 <= EFUSE_ATRIM_HIGH_MARGIN) {
			g_efuseA = data0;
			//pr_err("Trim data = %d\r\n", g_efuseA);
		} else {
			pr_err("Efuse A excced range, use default instead = %d\r\n", EFUSE_DEFAULT_ATRIM);
			g_efuseA = EFUSE_DEFAULT_ATRIM;
		}
	}
}

#endif

static int nvt_adc_probe(struct platform_device *pdev)
{
	struct iio_dev *iio;
	struct nvt_adc_state *adc;
	int err = 0, irq;
	struct resource *res;
	int ret;
#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	struct thermal_zone_device *thermal_zone = NULL;
#endif

#ifdef CONFIG_OF
	const struct of_device_id *of_id;

	of_id = of_match_device(nvt_adc_of_dt_ids, &pdev->dev);
	if (!of_id) {
		dev_err(&pdev->dev, "[NVT ADC] OF not found\n");
		return -EINVAL;
	}
	//pr_info("%s %d: of_id->compatible = %s\n", __func__, __LINE__,  of_id->compatible);
#endif

	iio = devm_iio_device_alloc(&pdev->dev, sizeof(struct nvt_adc_state));
	if (!iio) {
		return -ENOMEM;
	}
		
	adc = iio_priv(iio);

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		pr_err("%s: get IO resource fail\n", __func__);
		goto iio_free;
	}

	adc->base = devm_ioremap_resource(&pdev->dev, res);
	if (IS_ERR(adc->base)) {
		ret = PTR_ERR(adc->base);
		dev_err(&pdev->dev, "devm_ioremap_resource failed: %d\n", ret);
	}
		
	adc->clk = devm_clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (!IS_ERR(adc->clk)) {
		clk_prepare(adc->clk);
		clk_enable(adc->clk);
	} else {
		pr_err("%s: %s clk not found\n", __func__, dev_name(&pdev->dev));
		goto iio_free;
	}

	if (nvt_adc_poll_mode == 0) {
		irq = platform_get_irq(pdev, 0);
		if (irq < 0) {
			pr_err("%s: get irq fail %d\n", __func__, irq);
			goto iio_free;
		}

		init_completion(&adc->data_complete);

		err = request_irq(irq, nvt_adc_irq, 0, pdev->name, adc);
		if (err < 0) {
		dev_err(&pdev->dev, "failed to request IRQ\n");
			goto iio_free;
		}
	}

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055) || defined(CONFIG_NVT_IVOT_PLAT_NA51089) || defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
    nvt_adc_get_trimdata(adc);
#else
	if (of_property_read_u32(pdev->dev.of_node, "cali_value", &adc->cali_value)) {
		adc->cali_value = CALI_VDDADC;
	}
#endif

#if ADC_DATA_AVERAGE_CONFIGURE_REG_OFS
	if (device_property_present(&pdev->dev, "disable-average")) {
		adc->average_enabled = 0;
	} else {
		adc->average_enabled = 1;
	}
#endif

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	adc->sample_rate = (clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (4 * (26 + nvt_adc_plusdiv));
#elif (defined(CONFIG_NVT_IVOT_PLAT_NS02301)  || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
	adc->sample_rate = (clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (5 * (26));
#else
	adc->sample_rate = (clk_get_rate(adc->clk) / (2 * (nvt_adc_pow2div + 1))) / (4 * 20);
#endif

	pr_info("\nset frequency is %d\n", adc->sample_rate);
	adc_set_default_hw(adc);

	iio->name = "nvt_adc";
	iio->modes = INDIO_DIRECT_MODE;
	iio->info = &nvt_adc_info;
	iio->dev.parent = &pdev->dev;
	iio->dev.of_node = pdev->dev.of_node;
	iio->channels = (void *)&nvt_adc_channels;
	iio->num_channels = sizeof(nvt_adc_channels) / sizeof(nvt_adc_channels[0]);
	err = iio_map_array_register(iio, nvt_adc_default_maps);
	if (err < 0) {
		goto iio_free;
	}
		
	err = iio_device_register(iio);
	if (err) {
		goto iio_free;
	}
	pr_info("%s: %s done voltage %d ver %s\n", __func__, dev_name(&pdev->dev), adc->cali_value, DRV_VERSION);

#if (defined(CONFIG_NVT_IVOT_PLAT_NA51055))
	thermal_zone = thermal_zone_device_register("nvt_thermal", 0, 0, adc, &ops, NULL, 0, 0);
	if (IS_ERR(thermal_zone)) {
		dev_err(&pdev->dev, "thermal zone device is NULL\n");
		return PTR_ERR(thermal_zone);
	}

	thermal_get_trimdata(adc);

	dev_info(&thermal_zone->device, "Thermal Sensor probe\n");

	platform_set_drvdata(pdev, thermal_zone);
#endif

	platform_set_drvdata(pdev, iio);

iio_free:
	return err;
}

static int nvt_adc_remove(struct platform_device *pdev)
{
	int irq;
	struct iio_dev *iio = platform_get_drvdata(pdev);
	struct nvt_adc_state *adc = iio_priv(iio);

	if (!nvt_adc_poll_mode) {
		irq = platform_get_irq(pdev, 0);

		free_irq(irq, adc);
	}

	if (adc_chk_enable(adc)) {
		adc_set_enable(adc, false);
		clk_disable(adc->clk);
		clk_unprepare(adc->clk);
	}

	adc->cali_value = 0;

	iio_device_unregister(iio);

	return 0;
}

#ifdef CONFIG_PM

static int nvt_adc_suspend(struct device *dev)
{
	struct iio_dev *iio = dev_get_drvdata(dev);
	struct nvt_adc_state *adc = iio_priv(iio) ;

	#if (defined(CONFIG_NVT_IVOT_PLAT_NS02301)  || defined(CONFIG_NVT_IVOT_PLAT_NS02501))
	//clear interrupt destination
	adc_setreg(adc, ADC_DEST_REG_OFS, 0x0);
	#endif

	//clear interrupt enable
	adc_setreg(adc, ADC_INTCTRL_REG_OFS, 0x0);

	//clear interrupt status
	adc_setreg(adc, ADC_STATUS_REG_OFS, 0xFFFFFFFF);
	
	if (adc == NULL) {
		printk("nvt_adc is null !! \r\n ");
		return -ENODEV;
	}

	if (adc_chk_enable(adc)){
		adc_set_enable(adc, false);
		clk_disable(adc->clk);
		clk_unprepare(adc->clk);
	}

	return 0;
}

static int nvt_adc_resume(struct device *dev)
{
	struct iio_dev *iio = dev_get_drvdata(dev);
	struct nvt_adc_state *adc = iio_priv(iio);

	if (adc == NULL) {
		printk("nvt_adc is null !! \r\n ");
		return -ENODEV;
	}
	clk_prepare(adc->clk);

	if (!adc_chk_enable(adc)) {
		clk_enable(adc->clk);
		adc_set_enable(adc, true);
		adc_set_default_hw(adc);
	}

	return 0;
}

static const struct dev_pm_ops nvt_adc_pm = {
	.suspend        = nvt_adc_suspend,
	.resume         = nvt_adc_resume,
};

#define nvt_adc_pm_ops (&nvt_adc_pm)
#else
#define nvt_adc_pm_ops NULL
#endif


static struct platform_driver nvt_adc_driver = {
	.driver = {
		.name = "nvt_adc",
		.owner = THIS_MODULE,
		.pm	= nvt_adc_pm_ops,
#ifdef CONFIG_OF
		.of_match_table = nvt_adc_of_dt_ids,
#endif
	},
	.probe = nvt_adc_probe,
	.remove = nvt_adc_remove,
};

static int __init nvt_adc_init_driver(void)
{
	return platform_driver_register(&nvt_adc_driver);
}
module_init(nvt_adc_init_driver);

static void __exit nvt_adc_exit_driver(void)
{
	platform_driver_unregister(&nvt_adc_driver);
}
module_exit(nvt_adc_exit_driver);

MODULE_AUTHOR("Novatek");
MODULE_VERSION(DRV_VERSION);
MODULE_DESCRIPTION("NVT ADC driver");
MODULE_LICENSE("GPL v2");
