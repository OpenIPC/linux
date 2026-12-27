// SPDX-License-Identifier: GPL-2.0-only
/*
 * Real time clock of Molchip's FY01 (MC6630, MC6830)
 *
 * The clock is a core of its own supply, behind a wrapper that passes commands
 * to it. The core counts days, hours, minutes and seconds, and corrects its
 * crystal by the temperature, with a table.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/math64.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeirq.h>
#include <linux/rtc.h>

/* The wrapper */
#define RTC_INT_STATUS		0x00
#define  RTC_WRAPPER_BUSY	BIT(8)
#define  RTC_CORE_BUSY		BIT(16)
#define RTC_INT_EN		0x04
#define  RTC_INT_CORE		BIT(6)
#define RTC_CMD			0x14
#define  RTC_CMD_READ		1
#define  RTC_CMD_WRITE		2
#define  RTC_CMD_REG		GENMASK(8, 4)
#define RTC_RD_DATA		0x18
#define RTC_WR_DATA		0x1c

/* The core's registers */
#define CORE_COUNTER		0
#define CORE_OFFSET		1
#define  CORE_OFFSET_EN		BIT(0)
#define  CORE_OFFSET_AUTO	BIT(1)
#define CORE_ALARM		2
#define CORE_INT_STATUS		6
#define CORE_INT_EN		7
#define  CORE_INT_ALARM		BIT(4)
#define CORE_OFFSET_LUT(n)	(9 + (n))

/* Of the counter and the alarm */
#define CORE_TIME_SEC		GENMASK(5, 0)
#define CORE_TIME_MIN		GENMASK(11, 6)
#define CORE_TIME_HOUR		GENMASK(16, 12)
#define CORE_TIME_DAY		GENMASK(31, 17)

#define SECS_PER_DAY		86400

/* The correction, a byte for each step of temperature, from Molchip's driver */
static const u32 fy01_rtc_lut[] = {
	0x1517191c, 0x0c0e1012, 0x0607090a, 0x01020304,
	0x00000001, 0x01000000, 0x05040302, 0x0e0b0907,
	0x1a161310, 0x2b26221e, 0x403a3530, 0x5b544d47,
};

struct fy01_rtc {
	void __iomem *base;
	struct rtc_device *rtc;
};

/* Callers hold the RTC's lock, or are in probe */
static int fy01_rtc_wait(struct fy01_rtc *rtc)
{
	u32 val;

	return readl_poll_timeout(rtc->base + RTC_INT_STATUS, val,
				  !(val & (RTC_WRAPPER_BUSY | RTC_CORE_BUSY)),
				  1500, 100000);
}

static int fy01_rtc_read(struct fy01_rtc *rtc, unsigned int reg, u32 *val)
{
	int ret;

	writel(RTC_CMD_READ | FIELD_PREP(RTC_CMD_REG, reg),
	       rtc->base + RTC_CMD);
	ret = fy01_rtc_wait(rtc);
	if (ret)
		return ret;

	*val = readl(rtc->base + RTC_RD_DATA);

	return 0;
}

static int fy01_rtc_write(struct fy01_rtc *rtc, unsigned int reg, u32 val)
{
	int ret;

	writel(val, rtc->base + RTC_WR_DATA);
	ret = fy01_rtc_wait(rtc);
	if (ret)
		return ret;

	writel(RTC_CMD_WRITE | FIELD_PREP(RTC_CMD_REG, reg),
	       rtc->base + RTC_CMD);

	return fy01_rtc_wait(rtc);
}

static int fy01_rtc_get(struct fy01_rtc *rtc, unsigned int reg,
			struct rtc_time *tm)
{
	u32 val;
	int ret;

	ret = fy01_rtc_read(rtc, reg, &val);
	if (ret)
		return ret;

	rtc_time64_to_tm((time64_t)FIELD_GET(CORE_TIME_DAY, val) * SECS_PER_DAY +
			 FIELD_GET(CORE_TIME_HOUR, val) * 3600 +
			 FIELD_GET(CORE_TIME_MIN, val) * 60 +
			 FIELD_GET(CORE_TIME_SEC, val), tm);

	return 0;
}

static int fy01_rtc_set(struct fy01_rtc *rtc, unsigned int reg,
			struct rtc_time *tm)
{
	u32 days = div_u64(rtc_tm_to_time64(tm), SECS_PER_DAY);

	return fy01_rtc_write(rtc, reg,
			      FIELD_PREP(CORE_TIME_DAY, days) |
			      FIELD_PREP(CORE_TIME_HOUR, tm->tm_hour) |
			      FIELD_PREP(CORE_TIME_MIN, tm->tm_min) |
			      FIELD_PREP(CORE_TIME_SEC, tm->tm_sec));
}

static int fy01_rtc_read_time(struct device *dev, struct rtc_time *tm)
{
	return fy01_rtc_get(dev_get_drvdata(dev), CORE_COUNTER, tm);
}

static int fy01_rtc_set_time(struct device *dev, struct rtc_time *tm)
{
	return fy01_rtc_set(dev_get_drvdata(dev), CORE_COUNTER, tm);
}

static int fy01_rtc_alarm_irq_enable(struct device *dev, unsigned int enabled)
{
	struct fy01_rtc *rtc = dev_get_drvdata(dev);

	return fy01_rtc_write(rtc, CORE_INT_EN, enabled ? CORE_INT_ALARM : 0);
}

static int fy01_rtc_read_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
	struct fy01_rtc *rtc = dev_get_drvdata(dev);
	u32 val;
	int ret;

	ret = fy01_rtc_get(rtc, CORE_ALARM, &alrm->time);
	if (ret)
		return ret;

	ret = fy01_rtc_read(rtc, CORE_INT_EN, &val);
	if (ret)
		return ret;
	alrm->enabled = !!(val & CORE_INT_ALARM);

	ret = fy01_rtc_read(rtc, CORE_INT_STATUS, &val);
	if (ret)
		return ret;
	alrm->pending = !!(val & CORE_INT_ALARM);

	return 0;
}

static int fy01_rtc_set_alarm(struct device *dev, struct rtc_wkalrm *alrm)
{
	struct fy01_rtc *rtc = dev_get_drvdata(dev);
	int ret;

	ret = fy01_rtc_set(rtc, CORE_ALARM, &alrm->time);
	if (ret)
		return ret;

	return fy01_rtc_alarm_irq_enable(dev, alrm->enabled);
}

static const struct rtc_class_ops fy01_rtc_ops = {
	.read_time = fy01_rtc_read_time,
	.set_time = fy01_rtc_set_time,
	.read_alarm = fy01_rtc_read_alarm,
	.set_alarm = fy01_rtc_set_alarm,
	.alarm_irq_enable = fy01_rtc_alarm_irq_enable,
};

static irqreturn_t fy01_rtc_irq(int irq, void *data)
{
	struct fy01_rtc *rtc = data;
	u32 status = 0;

	rtc_lock(rtc->rtc);
	fy01_rtc_read(rtc, CORE_INT_STATUS, &status);
	/* Writing zero clears them, the core's first */
	fy01_rtc_write(rtc, CORE_INT_STATUS, 0);
	writel(0, rtc->base + RTC_INT_STATUS);
	rtc_unlock(rtc->rtc);

	if (!(status & CORE_INT_ALARM))
		return IRQ_NONE;

	rtc_update_irq(rtc->rtc, 1, RTC_IRQF | RTC_AF);

	return IRQ_HANDLED;
}

static int fy01_rtc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct fy01_rtc *rtc;
	struct clk *clk;
	int i, irq, ret;

	rtc = devm_kzalloc(dev, sizeof(*rtc), GFP_KERNEL);
	if (!rtc)
		return -ENOMEM;
	platform_set_drvdata(pdev, rtc);

	rtc->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(rtc->base))
		return PTR_ERR(rtc->base);

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;

	clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no clock\n");

	rtc->rtc = devm_rtc_allocate_device(dev);
	if (IS_ERR(rtc->rtc))
		return PTR_ERR(rtc->rtc);

	ret = fy01_rtc_write(rtc, CORE_OFFSET, CORE_OFFSET_EN | CORE_OFFSET_AUTO);
	for (i = 0; !ret && i < ARRAY_SIZE(fy01_rtc_lut); i++)
		ret = fy01_rtc_write(rtc, CORE_OFFSET_LUT(i), fy01_rtc_lut[i]);
	if (!ret)
		ret = fy01_rtc_write(rtc, CORE_INT_EN, 0);
	if (!ret)
		ret = fy01_rtc_write(rtc, CORE_INT_STATUS, 0);
	if (ret)
		return dev_err_probe(dev, ret, "the clock does not answer\n");

	writel(0, rtc->base + RTC_INT_STATUS);
	writel(RTC_INT_CORE, rtc->base + RTC_INT_EN);

	ret = devm_request_threaded_irq(dev, irq, NULL, fy01_rtc_irq,
					IRQF_ONESHOT, dev_name(dev), rtc);
	if (ret)
		return ret;

	ret = devm_device_init_wakeup(dev);
	if (ret)
		return ret;

	ret = devm_pm_set_wake_irq(dev, irq);
	if (ret)
		return ret;

	rtc->rtc->ops = &fy01_rtc_ops;
	rtc->rtc->range_max = (time64_t)(FIELD_MAX(CORE_TIME_DAY) + 1) *
			      SECS_PER_DAY - 1;

	return devm_rtc_register_device(rtc->rtc);
}

static const struct of_device_id fy01_rtc_of_match[] = {
	{ .compatible = "molchip,fy01-rtc" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_rtc_of_match);

static struct platform_driver fy01_rtc_driver = {
	.probe = fy01_rtc_probe,
	.driver = {
		.name = "fy01-rtc",
		.of_match_table = fy01_rtc_of_match,
	},
};
module_platform_driver(fy01_rtc_driver);

MODULE_DESCRIPTION("Molchip FY01 RTC driver");
MODULE_LICENSE("GPL");
