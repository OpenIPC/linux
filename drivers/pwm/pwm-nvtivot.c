/*
 * Novatek NVT-iVoT PWM driver.
 *
 * Copyright (C) 2025 Novatek MicroElectronics Corp.
 *
 * ----------------------------------------------------------------------------
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 * ----------------------------------------------------------------------------
 *
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/slab.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/pwm.h>
#include <linux/delay.h>
#include <linux/clk.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_address.h>
#include <linux/semaphore.h>
#include <plat/pwm.h>
#include <plat/pwm-int.h>
#include <linux/soc/nvt/nvt-io.h>
#include <linux/soc/nvt/nvt-info.h>

#if IS_ENABLED(CONFIG_NVT_IVOT_PLAT_NS02301)
#include <linux/soc/nvt/nvt-clk-ext.h>
#endif

#ifdef CONFIG_OF
static const struct of_device_id nvt_pwm_match[] = {
	{ .compatible = "nvt,nvt_pwm" },
	{},
};

MODULE_DEVICE_TABLE(of, nvt_pwm_match);
#endif

struct nvt_pwm {
	struct pwm_chip chip;
	struct completion *pwm_complete;
	struct semaphore sem_lock;
	struct clk **clks;
	void __iomem *base;
	int irq;
	int nums;
	u64 src_freq;
	u32 bypass_pm;
	long unsigned int timeout;
};

#define to_nvt_chip(chip)   container_of(chip, struct nvt_pwm, chip)

#define REG_CTRL(pwm)       (((pwm) * 0x8) + 0x00)
#define REG_PERIOD(pwm)     (((pwm) * 0x8) + 0x04)
#define REG_EXT_PERIOD(pwm) (((pwm) * 0x4) + 0x230)
#define REG_INT_ENABLE      0xe0
#define REG_INT_STS         0xf0
#define REG_ENABLE          0x100
#define REG_DISABLE         0x104
#define REG_LOAD            0x108

#if IS_ENABLED(CONFIG_NVT_IVOT_PLAT_NS02302) || IS_ENABLED(CONFIG_NVT_IVOT_PLAT_NS02501)
#define REG_INT2CORE1       0x260
#else
#define REG_INT2CORE1       0x250
#endif

#define CTRL_ENABLE(pwm)    BIT(pwm)
#define CTRL_INVERT         BIT(28)
#define CTRL_RELOAD(pwm)    BIT(pwm)

#define NVT_PWM_EXTEND_CNT  65535
#define NVT_PWM_CNT         255
#define DRV_NAME            "pwm-nvt-ivot"
#define DRV_VERSION         "1.01.002"

static void nvt_pwm_reload(struct pwm_chip *chip, struct pwm_device *pwm);

static inline void nvt_pwm_write_reg(struct nvt_pwm *pwm_dev,
									 int reg, u32 val)
{
	writel(val, pwm_dev->base + reg);
}

static inline u32 nvt_pwm_read_reg(struct nvt_pwm *pwm_dev, int reg)
{
	return readl(pwm_dev->base + reg);
}

static irqreturn_t nvt_pwm_isr(int this_irq, void *dev_id)
{
	struct nvt_pwm *pwm_dev = dev_id;
	u32 sts_reg, i = 0;

	sts_reg = nvt_pwm_read_reg(pwm_dev, REG_INT_STS);
	nvt_pwm_write_reg(pwm_dev, REG_INT_STS, sts_reg);

	while (sts_reg) {
		if (sts_reg & 0x1) {
			if (pwm_dev->pwm_complete && i < pwm_dev->nums) {
				complete(&pwm_dev->pwm_complete[i]);
			}
		}
		i++;
		sts_reg >>= 1;
	}

	return IRQ_HANDLED;
}

static void nvt_pwm_set_interrupt_destination(struct nvt_pwm *pwm_dev)
{
	u32 val;
	int idx;

	for (idx = 0; idx < pwm_dev->nums; idx++) {
		val = nvt_pwm_read_reg(pwm_dev, REG_INT2CORE1);
		val |= BIT(idx);
		nvt_pwm_write_reg(pwm_dev, REG_INT2CORE1, val);
	}
}

static int nvt_pwm_config_register(struct pwm_chip *chip, struct pwm_device *pwm, PPWM_CFG pPWMCfg)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	u32 org_pwm_period_buf;
	u32 reg_pwm_period_buf;
	u32 exp_period_buf = 0;

	/* Check PWM is valid */
	if (pwm->hwpwm > chip->npwm) {
		dev_err(chip->dev, "Invalid PWM ID %d\n", pwm->hwpwm);
		return ERANGE;
	}

	if (pPWMCfg->base_period < 2) {
		dev_warn(chip->dev, "Invalid PWM base period %d. Must be greater than 2\r\n", pPWMCfg->base_period);
		return ERANGE;
	}

	/* TODO: read the register first */
	org_pwm_period_buf = nvt_pwm_read_reg(pwm_dev, REG_PERIOD(pwm->hwpwm));
	reg_pwm_period_buf = ((pPWMCfg->rise & 0xFF) | ((pPWMCfg->fall & 0xFF) << 8) | ((pPWMCfg->base_period & 0xFF) << 16));
	reg_pwm_period_buf |= (org_pwm_period_buf & CTRL_INVERT) ? CTRL_INVERT : 0;
	nvt_pwm_write_reg(pwm_dev, REG_PERIOD(pwm->hwpwm), reg_pwm_period_buf);

	/* TODO: find a better way to handle extend pwm */
#if IS_ENABLED(CONFIG_PWM_NVT_EXTEND_SUPPORT)
	if (pwm->hwpwm <= PWMID_NO_11) {
#else
	if (pwm->hwpwm <= PWMID_NO_7) {
#endif
		exp_period_buf = ((pPWMCfg->rise >> 8 & 0xFF) | ((pPWMCfg->fall >> 8 & 0xFF) << 8) | ((pPWMCfg->base_period >> 8 & 0xFF) << 16));
		nvt_pwm_write_reg(pwm_dev, REG_EXT_PERIOD(pwm->hwpwm), exp_period_buf);
	}

	return 0;
}

static unsigned long nvt_get_clk_freq(struct nvt_pwm *pwm_dev, int clk_idx)
{
	/* TODO: make a tbl automatically */
	static const int clkdiv_tbl[86] = {4, 5, 6, 8, 10, 12, 15, 16, 20, 24, 25, 30, 32, 40, 48, 50, 60, 64, 75, 80, 96, 100, 120, 125, 128, 150, 160, 192, 200, 240, 250, 256, 300, 320, 375, 384, 400, 480, 500, 512, 600, 625, 640, 750, 768, 800, 960, 1000, 1200, 1250, 1280, 1500, 1536, 1600, 1875, 1920, 2000, 2400, 2500, 2560, 3000, 3125, 3200, 3750, 3840, 4000, 4800, 5000, 6000, 6250, 6400, 7500, 7680, 8000, 9375, 9600, 10000, 12000, 12500, 12800, 15000, 15625, 16000, 18750, 19200, 20000};
	u64 src_freq = pwm_dev->src_freq;

	do_div(src_freq, clkdiv_tbl[clk_idx]);

	return src_freq;
}

static int nvt_pwm_config(struct pwm_chip *chip, struct pwm_device *pwm,
						  u64 duty_ns, u64 period_ns)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	PWM_CFG pPWMCfg = {0};
	int clk_idx = 0;
	u32 duty, period;
	u64 cycles;
	u32 pwm_max_cnt;

#if IS_ENABLED(CONFIG_PWM_NVT_EXTEND_SUPPORT)
	pwm_max_cnt = (pwm->hwpwm <= PWMID_NO_11) ? NVT_PWM_EXTEND_CNT : NVT_PWM_CNT;
#else
	pwm_max_cnt = (pwm->hwpwm <= PWMID_NO_7) ? NVT_PWM_EXTEND_CNT : NVT_PWM_CNT;
#endif

	do {
		cycles = nvt_get_clk_freq(pwm_dev, clk_idx);
		cycles *= period_ns;
		do_div(cycles, NSEC_PER_SEC);
		clk_idx++;
	} while (cycles > pwm_max_cnt && clk_idx < 83);

	if (cycles > pwm_max_cnt) {
		return -ERANGE;
	}

	period = cycles;
	cycles *= duty_ns;
	do_div(cycles, period_ns);
	duty = cycles;

	pPWMCfg.base_period = period;
	pPWMCfg.rise = 0;
	pPWMCfg.fall = duty;

	if (pwm_dev->clks && pwm->hwpwm < pwm_dev->nums && !IS_ERR(pwm_dev->clks[pwm->hwpwm])) {
		clk_set_rate(pwm_dev->clks[pwm->hwpwm], nvt_get_clk_freq(pwm_dev, clk_idx - 1));
	}

	return nvt_pwm_config_register(chip, pwm, &pPWMCfg);
}

static int nvt_pwm_enable(struct pwm_chip *chip, struct pwm_device *pwm)
{

	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	int err, ret;
	u32 val;

	if (pwm_dev->clks && pwm->hwpwm < pwm_dev->nums && !IS_ERR(pwm_dev->clks[pwm->hwpwm])) {
		err = clk_enable(pwm_dev->clks[pwm->hwpwm]);
		if (err < 0) {
			dev_err(chip->dev, "failed to prepare pwm%d_clk\n", pwm->hwpwm);
			return err;
		}
	}

	/* pwm intr */
	val = nvt_pwm_read_reg(pwm_dev, REG_INT_ENABLE);
	val |= CTRL_ENABLE(pwm->hwpwm);
	nvt_pwm_write_reg(pwm_dev, REG_INT_ENABLE, val);

	/* pwm enable */
	nvt_pwm_write_reg(pwm_dev, REG_ENABLE, CTRL_ENABLE(pwm->hwpwm));

	/* wait for enable being 1 */
	while ((nvt_pwm_read_reg(pwm_dev, REG_ENABLE) & CTRL_ENABLE(pwm->hwpwm)) != CTRL_ENABLE(pwm->hwpwm));

	/* TODO: check whether cycle mechanism is necessary */
	/* Handle non-free run mode */
	if (pwm->cycle != 0) {
		/* check pwm_complete[[pwm->hwpwm]] */
		if (!pwm_dev->pwm_complete) {
			dev_err(chip->dev, "%s(%d): pwm_complete is NULL\n", __func__, __LINE__);
			return -ENODEV;
		}

		if (pwm->hwpwm >= pwm_dev->nums) {
			dev_err(chip->dev, "%s(%d): hwpwm index out of range: %d\n", __func__, __LINE__, pwm->hwpwm);
			return -ENODEV;
		}

		ret = wait_for_completion_timeout(&pwm_dev->pwm_complete[pwm->hwpwm], pwm_dev->timeout);
		if (!ret) {
			dev_err(chip->dev, "%s(%d) timed out\r\n", __func__, __LINE__);
		}
	}

	return 0;
}

static void nvt_pwm_disable(struct pwm_chip *chip, struct pwm_device *pwm)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	int ret;
	u32 val;

	val = nvt_pwm_read_reg(pwm_dev, REG_ENABLE);
	if (!(val & (1 << pwm->hwpwm))) {
		dev_warn(chip->dev, "PWM%d is not enabled, do nothing\r\n", pwm->hwpwm);
		return;
	}

	/* pwm disable */
	nvt_pwm_write_reg(pwm_dev, REG_DISABLE, CTRL_ENABLE(pwm->hwpwm));

	/* check pwm_complete[[pwm->hwpwm]] */
	if (!pwm_dev->pwm_complete) {
		dev_err(chip->dev, "%s(%d): pwm_complete is NULL\n", __func__, __LINE__);
		return;
	}

	if (pwm->hwpwm >= pwm_dev->nums) {
		dev_err(chip->dev, "%s(%d): hwpwm index out of range: %d\n", __func__, __LINE__, pwm->hwpwm);
		return;
	}

	/* wait done */
	ret = wait_for_completion_timeout(&pwm_dev->pwm_complete[pwm->hwpwm], pwm_dev->timeout);
	if (!ret) {
		dev_err(chip->dev, "%s(%d) timed out\r\n", __func__, __LINE__);
	}

	/* wait for enable be 0 */
	while ((nvt_pwm_read_reg(pwm_dev, REG_ENABLE) & CTRL_ENABLE(pwm->hwpwm)) == CTRL_ENABLE(pwm->hwpwm));

	val = nvt_pwm_read_reg(pwm_dev, REG_INT_ENABLE);
	val &= ~(CTRL_ENABLE(pwm->hwpwm));
	nvt_pwm_write_reg(pwm_dev, REG_INT_ENABLE, val);


	if (pwm_dev->clks && pwm->hwpwm < pwm_dev->nums && !IS_ERR(pwm_dev->clks[pwm->hwpwm])) {
		clk_disable(pwm_dev->clks[pwm->hwpwm]);
	}
}

static int nvt_pwm_set_polarity(struct pwm_chip *chip,
								struct pwm_device *pwm,
								enum pwm_polarity polarity)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	u32 val;

	val = nvt_pwm_read_reg(pwm_dev, REG_PERIOD(pwm->hwpwm));

	if (polarity == PWM_POLARITY_INVERSED) {
		val |= CTRL_INVERT;
	} else {
		val &= ~CTRL_INVERT;
	}

	nvt_pwm_write_reg(pwm_dev, REG_PERIOD(pwm->hwpwm), val);

	return 0;
}

static void nvt_pwm_reload(struct pwm_chip *chip, struct pwm_device *pwm)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);

	nvt_pwm_write_reg(pwm_dev, REG_LOAD, CTRL_RELOAD(pwm->hwpwm));
}

static int nvt_pwm_set_cycle(struct pwm_chip *chip, struct pwm_device *pwm, int cycle)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);

	if (cycle > 65535) {
		dev_err(chip->dev, "Invalid cycle, should be less than 65535\n");
		return -EINVAL;
	}

	nvt_pwm_write_reg(pwm_dev, REG_CTRL(pwm->hwpwm), cycle);

	return 0;
}

static int nvt_pwm_apply(struct pwm_chip *chip, struct pwm_device *pwm,
						 const struct pwm_state *state)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	int err = 0;
	bool enabled;

	if (!chip || !pwm || !state || !pwm_dev) {
		return -ENODEV;
	}

	down(&pwm_dev->sem_lock);

	enabled = pwm->state.enabled;

	if (state->polarity != pwm->state.polarity) {
		if (enabled) {
			nvt_pwm_disable(chip, pwm);
			enabled = false;
		}

		err = nvt_pwm_set_polarity(chip, pwm, state->polarity);
		if (err) {
			goto exit;
		}
	}

	if (!state->enabled) {
		if (enabled) {
			nvt_pwm_disable(chip, pwm);
		}
		goto exit;
	}

	err = nvt_pwm_config(pwm->chip, pwm, state->duty_cycle, state->period);
	if (err) {
		goto exit;
	}

	if (!enabled) {
		err = nvt_pwm_enable(chip, pwm);
	}

exit:
	up(&pwm_dev->sem_lock);

	return err;
}

static u32 nvt_pwm_check_bypass_pm(struct pwm_chip *chip)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);

	return pwm_dev->bypass_pm;
}

static const struct pwm_ops nvt_pwm_ops = {
	.apply = nvt_pwm_apply,
	.set_cycle = nvt_pwm_set_cycle,
	.reload = nvt_pwm_reload,
#if IS_ENABLED(CONFIG_PWM_NVT_AO_SUPPORT)
	.check_bypass_pm = nvt_pwm_check_bypass_pm,
#endif
	.owner = THIS_MODULE,
};

static int nvt_chip_add_clk(struct nvt_pwm *pwm_dev, struct platform_device *pdev)
{
	int idx = 0, ret = 0, size = pwm_dev->nums;

#if IS_ENABLED(CONFIG_NVT_IVOT_PLAT_NA51089)
	pwm_dev->clks[0] = devm_clk_get(&pdev->dev, "pwm_clk.0");
	pwm_dev->clks[1] = devm_clk_get(&pdev->dev, "pwm_clk.1");
	pwm_dev->clks[2] = devm_clk_get(&pdev->dev, "pwm_clk.2");
	pwm_dev->clks[3] = devm_clk_get(&pdev->dev, "pwm_clk.3");
	pwm_dev->clks[4] = devm_clk_get(&pdev->dev, "pwm_clk.4");
	pwm_dev->clks[5] = devm_clk_get(&pdev->dev, "pwm_clk.5");
	pwm_dev->clks[6] = devm_clk_get(&pdev->dev, "pwm_clk.6");
	pwm_dev->clks[7] = devm_clk_get(&pdev->dev, "pwm_clk.7");
	pwm_dev->clks[8] = devm_clk_get(&pdev->dev, "pwm_clk.8");
	pwm_dev->clks[9] = devm_clk_get(&pdev->dev, "pwm_clk.9");
	pwm_dev->clks[10] = devm_clk_get(&pdev->dev, "pwm_clk.10");
	pwm_dev->clks[11] = devm_clk_get(&pdev->dev, "pwm_clk.11");
#else
	const char *name;
	struct property *prop;
	of_property_for_each_string(pdev->dev.of_node, "clock-names", prop, name) {

		if (!pwm_dev->clks) {
			dev_err(&pdev->dev, "%s(%d): clks not initialized\n", __func__, __LINE__);
			return -ENOMEM;
		}

		if (idx >= pwm_dev->nums) {
			dev_err(&pdev->dev, "%s(%d): clk index out of range %u\n", __func__, __LINE__, idx);
			return -EINVAL;
		}

		pwm_dev->clks[idx] = devm_clk_get(&pdev->dev, name);
		if (IS_ERR(pwm_dev->clks[idx])) {
			dev_err(&pdev->dev, "clock source %s not specified\r\n", name);
			ret = -1;
			return ret;
		}

		idx++;
		if (idx >= size) {
			break;
		}
	}
#endif

	for (idx = 0; idx < size; idx++) {
		ret = clk_prepare(pwm_dev->clks[idx]);
		if (ret < 0) {
			dev_err(&pdev->dev, "failed to prepare pwm%d_clk\n", idx);
			return ret;
		}
	}

	return ret;
}

static int nvt_pwm_probe(struct platform_device *pdev)
{
	struct nvt_pwm *pwm_dev;
	struct resource *r;
	const struct of_device_id *match;
	struct device_node *np = pdev->dev.of_node;
	int ret, i, nums;
	u32 src_freq, bypass_pm;

	dev_err(&pdev->dev, "driver version " DRV_VERSION "\r\n");

	match = of_match_device(nvt_pwm_match, &pdev->dev);
	if (!match) {
		dev_err(&pdev->dev, "Platform device not found \n");
		return -EINVAL;
	}

	pwm_dev = devm_kzalloc(&pdev->dev, sizeof(*pwm_dev), GFP_KERNEL);
	if (pwm_dev == NULL) {
		dev_err(&pdev->dev, "failed to allocate memory\n");
		return -ENOMEM;
	}

	r = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	pwm_dev->base = devm_ioremap_resource(&pdev->dev, r);
	if (IS_ERR(pwm_dev->base)) {
		dev_err(&pdev->dev, "failed to get base mem\n");
		return PTR_ERR(pwm_dev->base);
	}

	pwm_dev->irq = platform_get_irq(pdev, 0);
	if (unlikely(pwm_dev->irq < 0)) {
		printk("%s fails: platform_get_irq not OK", __FUNCTION__);
		return -ENODEV;
	}

	ret = devm_request_irq(&pdev->dev, pwm_dev->irq, nvt_pwm_isr, 0, pdev->name, pwm_dev);
	if (ret) {
		dev_err(&pdev->dev, "failure requesting irq %i, ret=%d\n", pwm_dev->irq, ret);
		return -ENODEV;
	}

	if ((ret = of_property_read_u32(np, "nums", &nums)) == 0) {
		pwm_dev->nums = nums;
	} else {
		pwm_dev->nums = PWM_PWMCH_BITS;
	}

	if ((ret = of_property_read_u32(np, "src_freq", &src_freq)) == 0) {
		pwm_dev->src_freq = src_freq;
#if IS_ENABLED(CONFIG_NVT_IVOT_PLAT_NS02301)
		if (src_freq == 48000000 && pll_get_fll_is_6m() == 0) {
			pwm_dev->src_freq = 6000000;
		}
#endif
	} else {
		pwm_dev->src_freq = 120000000;
	}

	if ((ret = of_property_read_u32(np, "bypass_pm", &bypass_pm)) == 0) {
		pwm_dev->bypass_pm = bypass_pm;
	} else {
		pwm_dev->bypass_pm = 0;
	}

	pwm_dev->clks = devm_kzalloc(&pdev->dev, sizeof(struct clk *) * pwm_dev->nums, GFP_KERNEL);
	if (pwm_dev->clks == NULL) {
		dev_err(&pdev->dev, "failed to allocate clk memory\n");
		return -ENOMEM;
	}

	ret = nvt_chip_add_clk(pwm_dev, pdev);
	if (ret < 0) {
		dev_err(&pdev->dev, "failed to init PWM clk");
		return -ENODEV;
	}

	pwm_dev->timeout = msecs_to_jiffies(10000);

	/* Set interrupt to CPU1 */
	nvt_pwm_set_interrupt_destination(pwm_dev);

	pwm_dev->chip.dev = &pdev->dev;
	pwm_dev->chip.ops = &nvt_pwm_ops;
	pwm_dev->chip.of_xlate = of_pwm_xlate_with_flags;
	pwm_dev->chip.of_pwm_n_cells = 3;
	pwm_dev->chip.base = -1;
	pwm_dev->chip.npwm = pwm_dev->nums;

	ret = pwmchip_add(&pwm_dev->chip);
	if (ret < 0) {
		dev_err(&pdev->dev, "failed to add PWM chip\n");
		return ret;
	}

	pwm_dev->pwm_complete = devm_kzalloc(&pdev->dev, sizeof(struct completion) * pwm_dev->nums, GFP_KERNEL);
	if (pwm_dev->pwm_complete == NULL) {
		dev_err(&pdev->dev, "failed to allocate memory\n");
		return -ENOMEM;
	}

	for (i = 0; i < pwm_dev->nums; i++) {
		init_completion(&pwm_dev->pwm_complete[i]);
	}

	sema_init(&pwm_dev->sem_lock, 1);

	platform_set_drvdata(pdev, pwm_dev);

	return ret;
}

static int nvt_pwm_remove(struct platform_device *pdev)
{
	struct nvt_pwm *pwm_dev;

	pwm_dev = platform_get_drvdata(pdev);
	if (!pwm_dev) {
		return -ENODEV;
	}

	return pwmchip_remove(&pwm_dev->chip);
}

#ifdef CONFIG_PM

#define reg_num 0x280
#define reg_sz reg_num >> 2
u32 reg_val[reg_sz] = {0};

static void pwm_store_reg(struct nvt_pwm *pwm_dev)
{
	int i;

	for (i = 0; i < reg_sz; i++) {
		reg_val[i] = nvt_pwm_read_reg(pwm_dev, i << 2);
	}
}

static void pwm_restore_reg(struct nvt_pwm *pwm_dev)
{
	int i;

	/* TODO: provide a better way to restore pwm settings */
	/* reconfig PWM */
	for (i = 0; i < reg_sz; i++) {
		if (i != (0x100 >> 2)) {
			nvt_pwm_write_reg(pwm_dev, i << 2, reg_val[i]);
		}
	}

	/* enable PWM */
	i = (0x100 >> 2);
	nvt_pwm_write_reg(pwm_dev, i << 2, reg_val[i]);
}

static int nvtim_pwm_suspend(struct device *dev)
{
	struct nvt_pwm *pwm_dev = dev_get_drvdata(dev);
	int idx = 0;
	u32 bypass_pm = 0;

	if (!pwm_dev) {
		return -ENODEV;
	}

	bypass_pm = nvt_pwm_check_bypass_pm(&pwm_dev->chip);

	if (nvt_get_suspend_mode()) {
		pwm_store_reg(pwm_dev);
	}

	for (idx = 0; idx < PWM_PWMCH_BITS; idx++) {
		if (bypass_pm & CTRL_ENABLE(idx)) {
			continue;
		}
		if (pwm_is_enabled(&pwm_dev->chip.pwms[idx])) {
			clk_disable(pwm_dev->clks[idx]);
		}

		clk_unprepare(pwm_dev->clks[idx]);
	}

	return 0;
}

static int nvtim_pwm_resume(struct device *dev)
{
	struct nvt_pwm *pwm_dev = dev_get_drvdata(dev);
	int idx = 0, err;
	u32 bypass_pm = 0;

	if (!pwm_dev) {
		return -ENODEV;
	}

	bypass_pm = nvt_pwm_check_bypass_pm(&pwm_dev->chip);

	for (idx = 0; idx < PWM_PWMCH_BITS; idx++) {
		if (bypass_pm & CTRL_ENABLE(idx)) {
			continue;
		}

		err = clk_prepare(pwm_dev->clks[idx]);
		if (err < 0) {
			dev_err(dev, "failed to prepare pwm%d_clk\n", idx);
			return err;
		}

		if (pwm_is_enabled(&pwm_dev->chip.pwms[idx])) {
			err = clk_enable(pwm_dev->clks[idx]);
		}
		if (err < 0) {
			dev_err(dev, "failed to enable pwm%d_clk\n", idx);
			return err;
		}
	}

	if (nvt_get_suspend_mode()) {
		pwm_restore_reg(pwm_dev);
	}

	return 0;
}

static const struct dev_pm_ops nvtim_pwm_pm = {
	.suspend        = nvtim_pwm_suspend,
	.resume         = nvtim_pwm_resume,
};

#define nvtim_pwm_pm_ops (&nvtim_pwm_pm)
#else
#define nvtim_pwm_pm_ops NULL
#endif

static struct platform_driver nvt_pwm_driver = {
	.probe      = nvt_pwm_probe,
	.remove     = nvt_pwm_remove,
	.driver     = {
		.name           = DRV_NAME,
		.owner          = THIS_MODULE,
		.pm             = nvtim_pwm_pm_ops,
#ifdef CONFIG_OF
		.of_match_table = nvt_pwm_match,
#endif
	},
};

static int __init nvt_pwm_init_driver(void)
{
	return platform_driver_register(&nvt_pwm_driver);
}
module_init(nvt_pwm_init_driver);

static void __exit nvt_pwm_exit_driver(void)
{
	platform_driver_unregister(&nvt_pwm_driver);
}
module_exit(nvt_pwm_exit_driver);
MODULE_DESCRIPTION("NVT PWM Driver");
MODULE_AUTHOR("Novatek");
MODULE_LICENSE("GPL v2");
MODULE_VERSION(DRV_VERSION);
