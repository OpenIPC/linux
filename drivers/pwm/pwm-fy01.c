// SPDX-License-Identifier: GPL-2.0-only
/*
 * PWM controller of Molchip's FY01 (MC6630, MC6830)
 *
 * Limitations:
 * - A new period or duty cycle stops the running one at once.
 * - A disabled channel has the stop level, which is high, as in Molchip's
 *   driver.
 * - Only normal polarity.
 */

#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/time64.h>

#define PWM_CHANNELS		4

#define PWM_UPDATE		0x00
#define  PWM_UPDATE_CH(n)	BIT(n)
#define PWM_STOP		0x04
#define  PWM_STOP_NOW(n)	BIT(8 + (n))
#define PWM_OUTPUT		0x08
#define  PWM_OUTPUT_EN(n)	BIT(n)

#define PWM_CTRL(n)		(0x100 * ((n) + 1))
#define  PWM_CTRL_STOP_HIGH	(3 << 0)
#define PWM_PERIOD(n)		(0x100 * ((n) + 1) + 0x4)
#define PWM_DUTY(n)		(0x100 * ((n) + 1) + 0x8)
#define  PWM_COUNT_MAX		GENMASK(28, 0)

struct fy01_pwm {
	void __iomem *base;
	unsigned long rate;
};

static void fy01_pwm_rmw(struct fy01_pwm *fp, unsigned int reg, u32 clear,
			 u32 set)
{
	u32 val = readl(fp->base + reg);

	writel((val & ~clear) | set, fp->base + reg);
}

static int fy01_pwm_apply(struct pwm_chip *chip, struct pwm_device *pwm,
			  const struct pwm_state *state)
{
	struct fy01_pwm *fp = pwmchip_get_drvdata(chip);
	unsigned int n = pwm->hwpwm;
	u64 period, duty;

	if (state->polarity != PWM_POLARITY_NORMAL)
		return -EINVAL;

	if (!state->enabled) {
		fy01_pwm_rmw(fp, PWM_OUTPUT, PWM_OUTPUT_EN(n), 0);
		return 0;
	}

	period = mul_u64_u64_div_u64(state->period, fp->rate, NSEC_PER_SEC);
	if (!period)
		return -ERANGE;
	period = min(period, PWM_COUNT_MAX);

	duty = mul_u64_u64_div_u64(state->duty_cycle, fp->rate, NSEC_PER_SEC);
	duty = min(duty, period);

	fy01_pwm_rmw(fp, PWM_UPDATE, PWM_UPDATE_CH(n), 0);
	fy01_pwm_rmw(fp, PWM_STOP, 0, PWM_STOP_NOW(n));
	writel(PWM_CTRL_STOP_HIGH, fp->base + PWM_CTRL(n));
	writel(period, fp->base + PWM_PERIOD(n));
	writel(duty, fp->base + PWM_DUTY(n));
	fy01_pwm_rmw(fp, PWM_OUTPUT, PWM_OUTPUT_EN(n), 0);
	fy01_pwm_rmw(fp, PWM_UPDATE, 0, PWM_UPDATE_CH(n));
	fy01_pwm_rmw(fp, PWM_OUTPUT, 0, PWM_OUTPUT_EN(n));

	return 0;
}

static int fy01_pwm_get_state(struct pwm_chip *chip, struct pwm_device *pwm,
			      struct pwm_state *state)
{
	struct fy01_pwm *fp = pwmchip_get_drvdata(chip);
	unsigned int n = pwm->hwpwm;
	u64 val;

	val = readl(fp->base + PWM_PERIOD(n)) & PWM_COUNT_MAX;
	state->period = DIV64_U64_ROUND_UP(val * NSEC_PER_SEC, fp->rate);
	val = readl(fp->base + PWM_DUTY(n)) & PWM_COUNT_MAX;
	state->duty_cycle = DIV64_U64_ROUND_UP(val * NSEC_PER_SEC, fp->rate);
	state->polarity = PWM_POLARITY_NORMAL;
	state->enabled = readl(fp->base + PWM_OUTPUT) & PWM_OUTPUT_EN(n);

	return 0;
}

static const struct pwm_ops fy01_pwm_ops = {
	.apply = fy01_pwm_apply,
	.get_state = fy01_pwm_get_state,
};

static int fy01_pwm_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct pwm_chip *chip;
	struct fy01_pwm *fp;
	struct clk *clk;
	int ret;

	chip = devm_pwmchip_alloc(dev, PWM_CHANNELS, sizeof(*fp));
	if (IS_ERR(chip))
		return PTR_ERR(chip);
	fp = pwmchip_get_drvdata(chip);

	fp->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(fp->base))
		return PTR_ERR(fp->base);

	clk = devm_clk_get_enabled(dev, "apb");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no APB clock\n");

	clk = devm_clk_get_enabled(dev, "pwm");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no PWM clock\n");

	ret = devm_clk_rate_exclusive_get(dev, clk);
	if (ret)
		return ret;

	/* Else mul_u64_u64_div_u64() may overflow */
	fp->rate = clk_get_rate(clk);
	if (!fp->rate || fp->rate > NSEC_PER_SEC)
		return dev_err_probe(dev, -EINVAL, "clock rate %lu\n",
				     fp->rate);

	chip->ops = &fy01_pwm_ops;
	chip->atomic = true;

	ret = devm_pwmchip_add(dev, chip);
	if (ret)
		return dev_err_probe(dev, ret, "failed to add the PWM chip\n");

	return 0;
}

static const struct of_device_id fy01_pwm_of_match[] = {
	{ .compatible = "molchip,fy01-pwm" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_pwm_of_match);

static struct platform_driver fy01_pwm_driver = {
	.probe = fy01_pwm_probe,
	.driver = {
		.name = "fy01-pwm",
		.of_match_table = fy01_pwm_of_match,
	},
};
module_platform_driver(fy01_pwm_driver);

MODULE_DESCRIPTION("Molchip FY01 PWM driver");
MODULE_LICENSE("GPL");
