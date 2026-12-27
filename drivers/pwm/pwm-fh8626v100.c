// SPDX-License-Identifier: GPL-2.0-only
/*
 * PWM controller of the Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/spinlock.h>

#define FH_PWM_CHANNELS		14

#define FH_PWM_START		0x00
#define FH_PWM_STOP		0x04
#define FH_PWM_STOP_BITS(_ch)	(0x101 << ((_ch) / 8 * 16 + (_ch) % 8))
#define FH_PWM_ENABLE		0x08

#define FH_PWM_CH(_ch, _reg)	(0x100 + (_ch) * 0x100 + (_reg))
#define FH_PWM_CTRL		0x00
#define FH_PWM_CTRL_CONTINUOUS	BIT(0)
#define FH_PWM_PERIOD		0x04
#define FH_PWM_DUTY		0x08
#define FH_PWM_PHASE		0x0c
#define FH_PWM_PAUSE		0x10
#define FH_PWM_REPEAT		0x14

#define FH_PWM_MAX_TICKS	GENMASK(24, 0)

struct fh_pwm {
	void __iomem *base;
	unsigned long rate;
	spinlock_t lock;
};

static void fh_pwm_rmw(struct fh_pwm *fh, u32 reg, u32 clear, u32 set)
{
	writel((readl(fh->base + reg) & ~clear) | set, fh->base + reg);
}

static int fh_pwm_apply(struct pwm_chip *chip, struct pwm_device *pwm,
			const struct pwm_state *state)
{
	struct fh_pwm *fh = pwmchip_get_drvdata(chip);
	unsigned int ch = pwm->hwpwm;
	u64 period, duty;

	if (state->polarity != PWM_POLARITY_NORMAL)
		return -EINVAL;

	guard(spinlock_irqsave)(&fh->lock);

	if (!state->enabled) {
		fh_pwm_rmw(fh, FH_PWM_ENABLE, BIT(ch), 0);
		fh_pwm_rmw(fh, FH_PWM_START, BIT(ch), 0);
		return 0;
	}

	period = mul_u64_u64_div_u64(state->period, fh->rate, NSEC_PER_SEC);
	if (!period)
		return -EINVAL;
	period = min_t(u64, period, FH_PWM_MAX_TICKS);
	duty = mul_u64_u64_div_u64(state->duty_cycle, fh->rate, NSEC_PER_SEC);
	duty = min(duty, period);

	fh_pwm_rmw(fh, FH_PWM_START, BIT(ch), 0);
	writel(FH_PWM_CTRL_CONTINUOUS, fh->base + FH_PWM_CH(ch, FH_PWM_CTRL));
	writel(period, fh->base + FH_PWM_CH(ch, FH_PWM_PERIOD));
	writel(duty, fh->base + FH_PWM_CH(ch, FH_PWM_DUTY));
	writel(0, fh->base + FH_PWM_CH(ch, FH_PWM_PHASE));
	writel(0, fh->base + FH_PWM_CH(ch, FH_PWM_PAUSE));
	writel(0, fh->base + FH_PWM_CH(ch, FH_PWM_REPEAT));
	fh_pwm_rmw(fh, FH_PWM_STOP, FH_PWM_STOP_BITS(ch), 0);
	fh_pwm_rmw(fh, FH_PWM_START, 0, BIT(ch));
	fh_pwm_rmw(fh, FH_PWM_ENABLE, 0, BIT(ch));

	return 0;
}

static int fh_pwm_get_state(struct pwm_chip *chip, struct pwm_device *pwm,
			    struct pwm_state *state)
{
	struct fh_pwm *fh = pwmchip_get_drvdata(chip);
	unsigned int ch = pwm->hwpwm;
	u32 period, duty;

	period = readl(fh->base + FH_PWM_CH(ch, FH_PWM_PERIOD));
	duty = readl(fh->base + FH_PWM_CH(ch, FH_PWM_DUTY));

	state->enabled = readl(fh->base + FH_PWM_ENABLE) & BIT(ch);
	state->polarity = PWM_POLARITY_NORMAL;
	state->period = DIV64_U64_ROUND_UP((u64)period * NSEC_PER_SEC,
					   fh->rate);
	state->duty_cycle = DIV64_U64_ROUND_UP((u64)duty * NSEC_PER_SEC,
					       fh->rate);

	return 0;
}

static const struct pwm_ops fh_pwm_ops = {
	.apply = fh_pwm_apply,
	.get_state = fh_pwm_get_state,
};

static int fh_pwm_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct pwm_chip *chip;
	struct fh_pwm *fh;
	struct clk *clk;
	int ret;

	chip = devm_pwmchip_alloc(dev, FH_PWM_CHANNELS, sizeof(*fh));
	if (IS_ERR(chip))
		return PTR_ERR(chip);
	fh = pwmchip_get_drvdata(chip);
	spin_lock_init(&fh->lock);

	fh->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(fh->base))
		return PTR_ERR(fh->base);

	clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no clock\n");

	ret = devm_clk_rate_exclusive_get(dev, clk);
	if (ret)
		return ret;
	fh->rate = clk_get_rate(clk);
	if (!fh->rate)
		return -EINVAL;

	chip->ops = &fh_pwm_ops;
	chip->atomic = true;

	return devm_pwmchip_add(dev, chip);
}

static const struct of_device_id fh_pwm_of_match[] = {
	{ .compatible = "fullhan,fh8626v100-pwm" },
	{ }
};
MODULE_DEVICE_TABLE(of, fh_pwm_of_match);

static struct platform_driver fh_pwm_driver = {
	.probe = fh_pwm_probe,
	.driver = {
		.name = "fh8626v100-pwm",
		.of_match_table = fh_pwm_of_match,
	},
};
module_platform_driver(fh_pwm_driver);

MODULE_DESCRIPTION("PWM controller of the Fullhan FH8626V100");
MODULE_LICENSE("GPL");
