/*
 * Anyka AK3918EV300L / AK3918AV100 SAR ADC general-purpose inputs (AIN0,
 * AIN1) as IIO channels.
 *
 * Userspace reads in_voltage0_input and in_voltage1_input, in millivolts,
 * from the platform driver "ak39-saradc" -- the interface of the AK39EV330
 * and AK3918EV300 driver of the same name, so that majestic's ADC night
 * mode finds a camera's photocell the same way on these chips.
 *
 * The SDK has no source for this converter, only the module ak_saradc.ko
 * (1.0.09, GPL). The sequence below is that module's, read back from its
 * object code: per conversion it resets the block, powers the analog part
 * up, enables one input, starts, polls for the end, takes the 12-bit code
 * and powers down again. It sets the clock itself to 24 MHz / 6 each time;
 * here the clock framework does that once (OSC24_FACTOR_SAR_ADC_CLK, the
 * node's clock). Fields the SDK does not name keep the values it writes.
 *
 * Registers outside the node's reg (0x0800005c, 0x44 bytes) are the system
 * controller's: the module reset at 0x20, shared with the watchdog, and the
 * analog controls at 0xa0 and 0xa4, shared with the audio codec. They are
 * only ever changed bit by bit, with interrupts off.
 *
 * Licensed under GPLv2.
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/iio/iio.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>

#include <mach/map.h>

/* The node's registers, from 0x0800005c */
#define SAR_CFG			0x00
#define  SAR_CFG_START		BIT(0)
#define  SAR_CFG_BIT1		BIT(1)
#define  SAR_CFG_THR_EN(ch)	BIT((ch) + 2)
#define  SAR_CFG_THR_EN_ALL	(0x7 << 2)
#define  SAR_CFG_CH_EN(ch)	BIT((ch) + 5)
#define  SAR_CFG_CH_EN_ALL	(0x7 << 5)
#define  SAR_CFG_AVG_MASK	(0x7 << 8)
#define  SAR_CFG_THR_INT(ch)	BIT((ch) + 11)
#define  SAR_CFG_WAIT_MASK	(0xff << 14)
#define  SAR_CFG_WAIT		(2 << 14)
#define SAR_TIMING		0x04
#define  SAR_TIMING_FIXED	0x180000
#define SAR_THRESHOLD		0x08
#define  SAR_THRESHOLD_SDK	100
#define SAR_DATA		0x0c
#define SAR_STATUS		0x10
#define  SAR_STATUS_DONE	BIT(0)

/* The system controller's, from 0x08000000 */
#define SYS_RESET		0x20
#define  SYS_RESET_SAR		BIT(30)
#define SYS_ANALOG		0xa0
#define  SYS_ANALOG_SAR_PD	BIT(0)
#define  SYS_ANALOG_BIT1	BIT(1)
#define  SYS_ANALOG_BIT3	BIT(3)
#define SYS_ANALOG2		0xa4
#define  SYS_ANALOG2_VREF_3V0	BIT(27)

#define SAR_CLK_RATE		4000000
#define SAR_SAMPLE_RATE		5000
#define SAR_TIMEOUT_US		100000

struct ak39_saradc {
	void __iomem *base;
	void __iomem *sys;
	struct clk *clk;
	struct mutex lock;
	u32 timing;
	u32 avg;
	bool vref_3v0;
	unsigned int vref_mv;
};

static DEFINE_SPINLOCK(ak39_saradc_sys_lock);

static void ak39_saradc_sys_rmw(struct ak39_saradc *sar, u32 reg,
				u32 clear, u32 set)
{
	unsigned long flags;

	spin_lock_irqsave(&ak39_saradc_sys_lock, flags);
	writel((readl(sar->sys + reg) & ~clear) | set, sar->sys + reg);
	spin_unlock_irqrestore(&ak39_saradc_sys_lock, flags);
}

static void ak39_saradc_rmw(struct ak39_saradc *sar, u32 reg,
			    u32 clear, u32 set)
{
	writel((readl(sar->base + reg) & ~clear) | set, sar->base + reg);
}

static int ak39_saradc_convert(struct ak39_saradc *sar, unsigned int ch,
			       unsigned int *code)
{
	unsigned int shift = ch * 12;
	u32 status;
	int ret;

	ak39_saradc_sys_rmw(sar, SYS_RESET, 0, SYS_RESET_SAR);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_START | SAR_CFG_CH_EN_ALL, 0);
	ak39_saradc_sys_rmw(sar, SYS_RESET, SYS_RESET_SAR, 0);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_START | SAR_CFG_CH_EN_ALL, 0);
	writel(0, sar->base + SAR_STATUS);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_BIT1 | SAR_CFG_THR_EN_ALL, 0);

	ak39_saradc_sys_rmw(sar, SYS_ANALOG, SYS_ANALOG_SAR_PD, 0);
	ak39_saradc_sys_rmw(sar, SYS_ANALOG, SYS_ANALOG_BIT1, 0);
	ak39_saradc_sys_rmw(sar, SYS_ANALOG, 0, SYS_ANALOG_BIT1);
	ak39_saradc_sys_rmw(sar, SYS_ANALOG, SYS_ANALOG_BIT3, 0);
	ak39_saradc_sys_rmw(sar, SYS_ANALOG2, SYS_ANALOG2_VREF_3V0,
			    sar->vref_3v0 ? SYS_ANALOG2_VREF_3V0 : 0);

	writel(0, sar->base + SAR_STATUS);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_WAIT_MASK | SAR_CFG_AVG_MASK,
			SAR_CFG_CH_EN(ch) | SAR_CFG_WAIT | sar->avg);
	writel(0, sar->base + SAR_TIMING);
	writel(sar->timing, sar->base + SAR_TIMING);
	ak39_saradc_rmw(sar, SAR_THRESHOLD, 0xfff << shift,
			SAR_THRESHOLD_SDK << shift);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_BIT1,
			SAR_CFG_THR_INT(ch) | SAR_CFG_THR_EN(ch));

	ak39_saradc_rmw(sar, SAR_STATUS, SAR_STATUS_DONE, 0);
	ak39_saradc_rmw(sar, SAR_CFG, 0, SAR_CFG_START);
	ret = readl_poll_timeout(sar->base + SAR_STATUS, status,
				 status & SAR_STATUS_DONE, 100, SAR_TIMEOUT_US);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_START, 0);
	if (!ret)
		*code = (readl(sar->base + SAR_DATA) >> shift) & 0xfff;

	ak39_saradc_rmw(sar, SAR_STATUS, BIT(ch + 1) | SAR_STATUS_DONE, 0);
	ak39_saradc_rmw(sar, SAR_CFG, SAR_CFG_CH_EN(ch), 0);
	ak39_saradc_sys_rmw(sar, SYS_ANALOG, 0, SYS_ANALOG_SAR_PD);

	return ret;
}

#define AK39_SARADC_CHANNEL(ch) {					\
	.type = IIO_VOLTAGE,						\
	.indexed = 1,							\
	.channel = (ch),						\
	.info_mask_separate = BIT(IIO_CHAN_INFO_PROCESSED),		\
	.datasheet_name = "AIN" #ch,					\
}

static const struct iio_chan_spec ak39_saradc_channels[] = {
	AK39_SARADC_CHANNEL(0),
	AK39_SARADC_CHANNEL(1),
};

static int ak39_saradc_read_raw(struct iio_dev *indio_dev,
				struct iio_chan_spec const *chan,
				int *val, int *val2, long mask)
{
	struct ak39_saradc *sar = iio_priv(indio_dev);
	unsigned int code;
	int ret;

	if (mask != IIO_CHAN_INFO_PROCESSED)
		return -EINVAL;

	mutex_lock(&sar->lock);
	ret = ak39_saradc_convert(sar, chan->channel, &code);
	mutex_unlock(&sar->lock);
	if (ret) {
		dev_err(indio_dev->dev.parent, "AIN%d: no conversion\n",
			chan->channel);
		return ret;
	}

	*val = code * sar->vref_mv / 4095;
	return IIO_VAL_INT;
}

static const struct iio_info ak39_saradc_info = {
	.read_raw = ak39_saradc_read_raw,
	.driver_module = THIS_MODULE,
};

static int ak39_saradc_probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;
	struct iio_dev *indio_dev;
	struct ak39_saradc *sar;
	struct resource *res;
	unsigned long rate;
	u32 vref = 0, avg = 3, spl;
	int ret;

	indio_dev = devm_iio_device_alloc(&pdev->dev, sizeof(*sar));
	if (!indio_dev)
		return -ENOMEM;
	sar = iio_priv(indio_dev);
	mutex_init(&sar->lock);

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	sar->base = devm_ioremap_resource(&pdev->dev, res);
	if (IS_ERR(sar->base))
		return PTR_ERR(sar->base);
	sar->sys = AK_VA_SYSCTRL;

	/* 0: the 3.3 V HPVDD, 1: 3.0 V from the DDR supply */
	of_property_read_u32(np, "vref-select", &vref);
	sar->vref_3v0 = vref == 1;
	sar->vref_mv = sar->vref_3v0 ? 3000 : 3300;

	/* the hardware averages 1..7 samples per conversion */
	of_property_read_u32(np, "sampling-num", &avg);
	sar->avg = clamp_t(u32, avg, 1, 7) << 8;

	sar->clk = devm_clk_get(&pdev->dev, NULL);
	if (IS_ERR(sar->clk))
		return PTR_ERR(sar->clk);
	ret = clk_set_rate(sar->clk, SAR_CLK_RATE);
	if (ret)
		return ret;
	ret = clk_prepare_enable(sar->clk);
	if (ret)
		return ret;

	rate = clk_get_rate(sar->clk);
	spl = rate / SAR_SAMPLE_RATE;
	if (spl < 25 || spl > 0xffff) {
		dev_err(&pdev->dev, "clock %lu Hz out of range\n", rate);
		ret = -EINVAL;
		goto err_clk;
	}
	sar->timing = SAR_TIMING_FIXED | spl;

	platform_set_drvdata(pdev, indio_dev);
	indio_dev->name = dev_name(&pdev->dev);
	indio_dev->dev.parent = &pdev->dev;
	indio_dev->dev.of_node = np;
	indio_dev->info = &ak39_saradc_info;
	indio_dev->modes = INDIO_DIRECT_MODE;
	indio_dev->channels = ak39_saradc_channels;
	indio_dev->num_channels = ARRAY_SIZE(ak39_saradc_channels);

	ret = iio_device_register(indio_dev);
	if (ret)
		goto err_clk;
	return 0;

err_clk:
	clk_disable_unprepare(sar->clk);
	return ret;
}

static int ak39_saradc_remove(struct platform_device *pdev)
{
	struct iio_dev *indio_dev = platform_get_drvdata(pdev);
	struct ak39_saradc *sar = iio_priv(indio_dev);

	iio_device_unregister(indio_dev);
	clk_disable_unprepare(sar->clk);
	return 0;
}

static const struct of_device_id ak39_saradc_of_match[] = {
	{ .compatible = "anyka,ak3918ev300l-sar-adc" },
	{ .compatible = "anyka,ak3918av100-sar-adc" },
	{ }
};
MODULE_DEVICE_TABLE(of, ak39_saradc_of_match);

static struct platform_driver ak39_saradc_driver = {
	.probe = ak39_saradc_probe,
	.remove = ak39_saradc_remove,
	.driver = {
		.name = "ak39-saradc",
		.of_match_table = ak39_saradc_of_match,
	},
};
module_platform_driver(ak39_saradc_driver);

MODULE_DESCRIPTION("Anyka AK3918EV300L/AV100 SAR ADC general-purpose inputs");
MODULE_LICENSE("GPL v2");
