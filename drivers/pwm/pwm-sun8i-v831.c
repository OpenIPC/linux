// SPDX-License-Identifier: GPL-2.0
/*
 * Allwinner V831/V833 PWM controller
 *
 * Limitations:
 * - The input clock and its first divider are shared by two channels, so they
 *   stay at 24 MHz and only the divider of the channel itself is used: the
 *   period is 84 ns to 699 ms.
 * - Disabling a channel stops it at once, without finishing the period, and
 *   leaves the output at its inactive level.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/reset.h>

#define V831_PWM_PCCR(ch)		(0x20 + (ch) / 2 * 4)
#define V831_PWM_PCCR_SRC		GENMASK(8, 7)
#define V831_PWM_PCCR_DIV_M		GENMASK(3, 0)
#define V831_PWM_PCGR			0x40
#define V831_PWM_PCGR_GATE(ch)		BIT(ch)
#define V831_PWM_PCGR_BYPASS(ch)	BIT((ch) + 16)
#define V831_PWM_PER			0x80
#define V831_PWM_PCR(ch)		(0x100 + (ch) * 0x20)
#define V831_PWM_PCR_PRESCAL		GENMASK(7, 0)
#define V831_PWM_PCR_ACT_HIGH		BIT(8)
#define V831_PWM_PCR_PULSE		BIT(9)
#define V831_PWM_PPR(ch)		(0x104 + (ch) * 0x20)
#define V831_PWM_PPR_ENTIRE		GENMASK(31, 16)
#define V831_PWM_PPR_ACTIVE		GENMASK(15, 0)

#define V831_PWM_CHANNELS		10
#define V831_PWM_MAX_PRESCAL		256
#define V831_PWM_MAX_ENTIRE		65536

struct v831_pwm {
	void __iomem *base;
	unsigned long rate;
};

static inline struct v831_pwm *to_v831_pwm(struct pwm_chip *chip)
{
	return pwmchip_get_drvdata(chip);
}

static void v831_pwm_update(struct v831_pwm *priv, u32 reg, u32 mask, u32 val)
{
	u32 tmp = readl(priv->base + reg);

	writel((tmp & ~mask) | val, priv->base + reg);
}

static int v831_pwm_apply(struct pwm_chip *chip, struct pwm_device *pwm,
			  const struct pwm_state *state)
{
	struct v831_pwm *priv = to_v831_pwm(chip);
	unsigned int ch = pwm->hwpwm;
	u64 ticks, entire, active;
	u32 prescal, ctrl;

	if (!state->enabled) {
		v831_pwm_update(priv, V831_PWM_PER, BIT(ch), 0);
		v831_pwm_update(priv, V831_PWM_PCGR, V831_PWM_PCGR_GATE(ch), 0);
		return 0;
	}

	ticks = mul_u64_u64_div_u64(state->period, priv->rate, NSEC_PER_SEC);
	if (ticks < 2)
		return -EINVAL;
	ticks = min_t(u64, ticks, V831_PWM_MAX_ENTIRE * V831_PWM_MAX_PRESCAL);

	prescal = DIV_ROUND_UP_ULL(ticks, V831_PWM_MAX_ENTIRE);
	entire = div_u64(ticks, prescal);
	active = mul_u64_u64_div_u64(state->duty_cycle, priv->rate,
				     (u64)NSEC_PER_SEC * prescal);
	active = min3(active, entire, (u64)V831_PWM_MAX_ENTIRE - 1);

	v831_pwm_update(priv, V831_PWM_PCGR,
			V831_PWM_PCGR_GATE(ch) | V831_PWM_PCGR_BYPASS(ch),
			V831_PWM_PCGR_GATE(ch));

	ctrl = FIELD_PREP(V831_PWM_PCR_PRESCAL, prescal - 1);
	if (state->polarity == PWM_POLARITY_NORMAL)
		ctrl |= V831_PWM_PCR_ACT_HIGH;
	v831_pwm_update(priv, V831_PWM_PCR(ch), V831_PWM_PCR_PRESCAL |
			V831_PWM_PCR_ACT_HIGH | V831_PWM_PCR_PULSE, ctrl);

	writel(FIELD_PREP(V831_PWM_PPR_ENTIRE, entire - 1) |
	       FIELD_PREP(V831_PWM_PPR_ACTIVE, active),
	       priv->base + V831_PWM_PPR(ch));

	v831_pwm_update(priv, V831_PWM_PER, BIT(ch), BIT(ch));

	return 0;
}

static int v831_pwm_get_state(struct pwm_chip *chip, struct pwm_device *pwm,
			      struct pwm_state *state)
{
	struct v831_pwm *priv = to_v831_pwm(chip);
	unsigned int ch = pwm->hwpwm;
	u32 ctrl = readl(priv->base + V831_PWM_PCR(ch));
	u32 period = readl(priv->base + V831_PWM_PPR(ch));
	u64 tick = (u64)NSEC_PER_SEC *
		   (FIELD_GET(V831_PWM_PCR_PRESCAL, ctrl) + 1);

	state->period = DIV64_U64_ROUND_UP(tick *
			(FIELD_GET(V831_PWM_PPR_ENTIRE, period) + 1),
			priv->rate);
	state->duty_cycle = DIV64_U64_ROUND_UP(tick *
			FIELD_GET(V831_PWM_PPR_ACTIVE, period), priv->rate);
	state->enabled = readl(priv->base + V831_PWM_PER) & BIT(ch);
	/* the reset value is active low */
	state->polarity = !state->enabled || ctrl & V831_PWM_PCR_ACT_HIGH ?
			  PWM_POLARITY_NORMAL : PWM_POLARITY_INVERSED;

	return 0;
}

static const struct pwm_ops v831_pwm_ops = {
	.apply = v831_pwm_apply,
	.get_state = v831_pwm_get_state,
};

static int v831_pwm_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct reset_control *rst;
	struct pwm_chip *chip;
	struct v831_pwm *priv;
	struct clk *clk;
	int i;

	chip = devm_pwmchip_alloc(dev, V831_PWM_CHANNELS, sizeof(*priv));
	if (IS_ERR(chip))
		return PTR_ERR(chip);
	priv = to_v831_pwm(chip);

	priv->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(priv->base))
		return PTR_ERR(priv->base);

	rst = devm_reset_control_get_exclusive_deasserted(dev, NULL);
	if (IS_ERR(rst))
		return dev_err_probe(dev, PTR_ERR(rst), "no reset\n");

	clk = devm_clk_get_enabled(dev, "bus");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no bus clock\n");

	clk = devm_clk_get_enabled(dev, "mod");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no module clock\n");

	priv->rate = clk_get_rate(clk);
	if (!priv->rate || priv->rate > NSEC_PER_SEC)
		return dev_err_probe(dev, -EINVAL, "bad module clock rate\n");

	for (i = 0; i < V831_PWM_CHANNELS; i += 2)
		v831_pwm_update(priv, V831_PWM_PCCR(i),
				V831_PWM_PCCR_SRC | V831_PWM_PCCR_DIV_M, 0);

	chip->ops = &v831_pwm_ops;

	return devm_pwmchip_add(dev, chip);
}

static const struct of_device_id v831_pwm_of_match[] = {
	{ .compatible = "allwinner,sun8i-v831-pwm" },
	{ }
};
MODULE_DEVICE_TABLE(of, v831_pwm_of_match);

static struct platform_driver v831_pwm_driver = {
	.driver = {
		.name = "pwm-sun8i-v831",
		.of_match_table = v831_pwm_of_match,
	},
	.probe = v831_pwm_probe,
};
module_platform_driver(v831_pwm_driver);

MODULE_DESCRIPTION("Allwinner V831/V833 PWM driver");
MODULE_LICENSE("GPL");
