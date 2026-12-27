// SPDX-License-Identifier: GPL-2.0
/*
 * PWM controller of the Ingenic A1
 *
 * Limitations:
 * - The high and the low part are 16 bits each, the prescaler is a power of 2.
 * - A disabled channel drives its inactive level.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/time64.h>

#define PWM_CCFG(ch)		(0x00 + (ch) / 8 * 4)
#define PWM_CCFG_SHIFT(ch)	((ch) % 8 * 4)
#define PWM_CCFG_MASK		GENMASK(3, 0)
#define PWM_ENS			0x10
#define PWM_ENC			0x14
#define PWM_EN			0x18
#define PWM_UP			0x20
#define PWM_BUSY		0x24
#define PWM_INITR		0x30
#define PWM_INITR_INIT(ch)	BIT(ch)
#define PWM_INITR_FINISH(ch)	BIT((ch) + 16)
#define PWM_WCFG(ch)		(0xb0 + (ch) * 4)
#define PWM_WCFG_HIGH		GENMASK(31, 16)
#define PWM_WCFG_LOW		GENMASK(15, 0)
#define PWM_DCR0		0x110
#define PWM_OEN			0x300

#define PWM_CHANNELS		16
#define PWM_MAX_PRESCALE	7
#define PWM_MAX_CYCLES		0xffff
#define PWM_UPDATE_TIMEOUT_US	(500 * USEC_PER_MSEC)

struct ingenic_pwm {
	void __iomem *base;
	unsigned long rate;
};

static struct ingenic_pwm *to_ingenic_pwm(struct pwm_chip *chip)
{
	return pwmchip_get_drvdata(chip);
}

static void ingenic_pwm_rmw(struct ingenic_pwm *priv, unsigned int reg,
			    u32 mask, u32 val)
{
	writel((readl(priv->base + reg) & ~mask) | val, priv->base + reg);
}

static int ingenic_pwm_apply(struct pwm_chip *chip, struct pwm_device *pwm,
			     const struct pwm_state *state)
{
	struct ingenic_pwm *priv = to_ingenic_pwm(chip);
	bool inversed = state->polarity == PWM_POLARITY_INVERSED;
	unsigned int ch = pwm->hwpwm, prescale;
	u32 level = PWM_INITR_INIT(ch) | PWM_INITR_FINISH(ch);
	u64 period, duty, high, val;

	if (!state->enabled) {
		writel(BIT(ch), priv->base + PWM_ENC);
		return 0;
	}

	for (prescale = 0; ; prescale++) {
		period = mul_u64_u64_div_u64(state->period, priv->rate,
					     (u64)NSEC_PER_SEC << prescale);
		if (period <= PWM_MAX_CYCLES || prescale == PWM_MAX_PRESCALE)
			break;
	}

	if (!period)
		return -EINVAL;

	period = min(period, PWM_MAX_CYCLES);
	duty = min(period, mul_u64_u64_div_u64(state->duty_cycle, priv->rate,
					       (u64)NSEC_PER_SEC << prescale));
	high = inversed ? period - duty : duty;

	/* a running channel can't change its polarity */
	val = readl(priv->base + PWM_INITR);
	if (!!(val & PWM_INITR_INIT(ch)) != inversed)
		writel(BIT(ch), priv->base + PWM_ENC);

	ingenic_pwm_rmw(priv, PWM_CCFG(ch),
			PWM_CCFG_MASK << PWM_CCFG_SHIFT(ch),
			prescale << PWM_CCFG_SHIFT(ch));
	ingenic_pwm_rmw(priv, PWM_INITR, level, inversed ? level : 0);
	ingenic_pwm_rmw(priv, PWM_DCR0, BIT(ch), 0);
	writel(FIELD_PREP(PWM_WCFG_HIGH, high) |
	       FIELD_PREP(PWM_WCFG_LOW, period - high),
	       priv->base + PWM_WCFG(ch));
	ingenic_pwm_rmw(priv, PWM_OEN, 0, BIT(ch));

	if (!(readl(priv->base + PWM_EN) & BIT(ch))) {
		writel(BIT(ch), priv->base + PWM_ENS);
		return 0;
	}

	writel(BIT(ch), priv->base + PWM_UP);

	return readl_poll_timeout(priv->base + PWM_BUSY, val, !(val & BIT(ch)),
				  10, PWM_UPDATE_TIMEOUT_US);
}

static int ingenic_pwm_get_state(struct pwm_chip *chip, struct pwm_device *pwm,
				 struct pwm_state *state)
{
	struct ingenic_pwm *priv = to_ingenic_pwm(chip);
	unsigned int ch = pwm->hwpwm, prescale;
	u32 wcfg = readl(priv->base + PWM_WCFG(ch));
	u64 high = FIELD_GET(PWM_WCFG_HIGH, wcfg);
	u64 low = FIELD_GET(PWM_WCFG_LOW, wcfg);
	u64 duty;

	prescale = (readl(priv->base + PWM_CCFG(ch)) >> PWM_CCFG_SHIFT(ch)) &
		   PWM_CCFG_MASK;

	if (readl(priv->base + PWM_INITR) & PWM_INITR_INIT(ch)) {
		state->polarity = PWM_POLARITY_INVERSED;
		duty = low;
	} else {
		state->polarity = PWM_POLARITY_NORMAL;
		duty = high;
	}

	state->enabled = readl(priv->base + PWM_EN) & BIT(ch);
	state->period = DIV64_U64_ROUND_UP(((high + low) * NSEC_PER_SEC) << prescale,
					   priv->rate);
	state->duty_cycle = DIV64_U64_ROUND_UP((duty * NSEC_PER_SEC) << prescale,
					       priv->rate);

	return 0;
}

static const struct pwm_ops ingenic_pwm_ops = {
	.apply = ingenic_pwm_apply,
	.get_state = ingenic_pwm_get_state,
};

static int ingenic_pwm_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct ingenic_pwm *priv;
	struct pwm_chip *chip;
	struct clk *clk;
	int ret;

	chip = devm_pwmchip_alloc(dev, PWM_CHANNELS, sizeof(*priv));
	if (IS_ERR(chip))
		return PTR_ERR(chip);
	priv = to_ingenic_pwm(chip);

	priv->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(priv->base))
		return PTR_ERR(priv->base);

	clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "failed to get the clock\n");

	ret = devm_clk_rate_exclusive_get(dev, clk);
	if (ret)
		return dev_err_probe(dev, ret, "failed to lock the clock rate\n");

	priv->rate = clk_get_rate(clk);
	if (!priv->rate || priv->rate > NSEC_PER_SEC)
		return dev_err_probe(dev, -EINVAL, "bad clock rate %lu\n", priv->rate);

	chip->ops = &ingenic_pwm_ops;

	ret = devm_pwmchip_add(dev, chip);
	if (ret)
		return dev_err_probe(dev, ret, "failed to add the PWM chip\n");

	return 0;
}

static const struct of_device_id ingenic_pwm_of_match[] = {
	{ .compatible = "ingenic,a1-pwm" },
	{ }
};
MODULE_DEVICE_TABLE(of, ingenic_pwm_of_match);

static struct platform_driver ingenic_pwm_driver = {
	.probe = ingenic_pwm_probe,
	.driver = {
		.name = "ingenic-pwm",
		.of_match_table = ingenic_pwm_of_match,
	},
};
module_platform_driver(ingenic_pwm_driver);

MODULE_DESCRIPTION("Ingenic A1 PWM driver");
MODULE_LICENSE("GPL");
