// SPDX-License-Identifier: GPL-2.0
/*
 * RTC of the Ingenic A1: a seconds counter on the battery that can only be
 * read. The date is the counter plus an offset, which user space keeps.
 */

#include <linux/clk.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/rtc.h>

#define RTC_SECONDS	0x04
#define RTC_ENABLE	0x10

struct a1_rtc {
	void __iomem *base;
	struct rtc_device *rtc;
	time64_t offset;
	bool valid;
};

static u32 a1_rtc_seconds(struct a1_rtc *priv)
{
	u32 now = readl(priv->base + RTC_SECONDS), last;

	do {
		last = now;
		now = readl(priv->base + RTC_SECONDS);
	} while (now != last);

	return now;
}

static int a1_rtc_read_time(struct device *dev, struct rtc_time *tm)
{
	struct a1_rtc *priv = dev_get_drvdata(dev);

	if (!priv->valid)
		return -EINVAL;

	rtc_time64_to_tm(priv->offset + a1_rtc_seconds(priv), tm);

	return 0;
}

static int a1_rtc_set_time(struct device *dev, struct rtc_time *tm)
{
	struct a1_rtc *priv = dev_get_drvdata(dev);

	priv->offset = rtc_tm_to_time64(tm) - a1_rtc_seconds(priv);
	priv->valid = true;

	return 0;
}

static const struct rtc_class_ops a1_rtc_ops = {
	.read_time	= a1_rtc_read_time,
	.set_time	= a1_rtc_set_time,
};

static ssize_t offset_seconds_show(struct device *dev,
				   struct device_attribute *attr, char *buf)
{
	struct a1_rtc *priv = dev_get_drvdata(dev);
	ssize_t len;

	rtc_lock(priv->rtc);
	len = priv->valid ? sysfs_emit(buf, "%lld\n", priv->offset) : -ENODATA;
	rtc_unlock(priv->rtc);

	return len;
}

static ssize_t offset_seconds_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t count)
{
	struct a1_rtc *priv = dev_get_drvdata(dev);
	s64 offset;
	int err;

	err = kstrtos64(buf, 0, &offset);
	if (err)
		return err;

	rtc_lock(priv->rtc);
	priv->offset = offset;
	priv->valid = true;
	rtc_unlock(priv->rtc);

	return count;
}
static DEVICE_ATTR_RW(offset_seconds);

static struct attribute *a1_rtc_attrs[] = {
	&dev_attr_offset_seconds.attr,
	NULL
};
ATTRIBUTE_GROUPS(a1_rtc);

static int a1_rtc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct a1_rtc *priv;
	struct clk *clk;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
	platform_set_drvdata(pdev, priv);

	priv->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(priv->base))
		return PTR_ERR(priv->base);

	clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no clock\n");

	if (!readl(priv->base + RTC_ENABLE))
		writel(1, priv->base + RTC_ENABLE);

	priv->rtc = devm_rtc_allocate_device(dev);
	if (IS_ERR(priv->rtc))
		return PTR_ERR(priv->rtc);

	priv->rtc->ops = &a1_rtc_ops;
	priv->rtc->range_max = RTC_TIMESTAMP_END_2099;
	clear_bit(RTC_FEATURE_ALARM, priv->rtc->features);

	return devm_rtc_register_device(priv->rtc);
}

static const struct of_device_id a1_rtc_of_match[] = {
	{ .compatible = "ingenic,a1-rtc" },
	{ }
};
MODULE_DEVICE_TABLE(of, a1_rtc_of_match);

static struct platform_driver a1_rtc_driver = {
	.probe	= a1_rtc_probe,
	.driver	= {
		.name		= "rtc-ingenic-a1",
		.of_match_table	= a1_rtc_of_match,
		.dev_groups	= a1_rtc_groups,
	},
};
module_platform_driver(a1_rtc_driver);

MODULE_DESCRIPTION("Ingenic A1 RTC driver");
MODULE_LICENSE("GPL");
