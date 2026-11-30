/*
 * Novatek NA51068 PWM driver.
 *
 * Copyright (C) 2019 Novatek MicroElectronics Corp.
 *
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
#include <plat/top.h>

//============================================================================
// data structure
//============================================================================
struct nvt_pwm {
	struct pwm_chip chip;
	void __iomem *base;
	int irq;
	struct semaphore sem_lock;
	int pwm_pmu_fd;
};

#define to_nvt_chip(chip) container_of(chip, struct nvt_pwm, chip)
#define loc_cpu(x)        down(&x);
#define unl_cpu(x)        up(&x);
//============================================================================
// register definitions
//============================================================================
#define INT_CSTAT       0x00
#define START_CTRL      0x04
#define TMR_REV         0x90
#define INT_PRIO        0x160

#define PWM_CTRL(id)    ((0x10*id)+0x10)
#define PWM_CNTB(id)    ((0x10*id)+0x14)
#define PWM_CMPB(id)    ((0x10*id)+0x18)
#define PWM_CNTO(id)    ((0x10*id)+0x1c)
#define PWM_REP(id)     ((0x04*id)+0xa0)
#define PWM_PAT(id, n)	((0x10*id)+0xc0+(0x04*n))
#define PWM_PATLEN(id)	((0x04*id)+0x140)
#define NUM_PWM 3
#define PCLK_FREQ       12000000
#define PWM_CTRL_UPDATE 1
#define PWM_CTRL_INV    2
#define PWM_CTRL_MODE   3
#define PWM_CTRL_INTEN  5
#define PWM_CTRL_PWMEN  8

static inline void nvt_pwm_write_reg(struct nvt_pwm *pwm_dev, int reg, u32 val)
{
	writel(val, pwm_dev->base + reg);
}

static inline u32 nvt_pwm_read_reg(struct nvt_pwm *pwm_dev, int reg)
{
	return readl(pwm_dev->base + reg);
}

static u32 nvt_get_source_freq(struct nvt_pwm *pwm_dev, int channel)
{
	return PCLK_FREQ;
}

static int nvt_pwm_config(struct pwm_chip *chip, struct pwm_device *pwm,
		int duty_ns, int period_ns)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	u64 src_freq = 0;
	u64 period = 0, duty = 0;
	u32 ctrl_reg = 0x0;

	src_freq = (u64) nvt_get_source_freq(pwm_dev, pwm->hwpwm);
	period = src_freq * period_ns;
	do_div(period, 1000000000);

	duty = src_freq * duty_ns;
	do_div(duty, 1000000000);
	duty = period - duty;

	loc_cpu(pwm_dev->sem_lock);

	nvt_pwm_write_reg(pwm_dev, PWM_CNTB(pwm->hwpwm), (u32) period);

	nvt_pwm_write_reg(pwm_dev, PWM_CMPB(pwm->hwpwm), (u32) duty);

	ctrl_reg = nvt_pwm_read_reg(pwm_dev, PWM_CTRL(pwm->hwpwm));
	ctrl_reg |= (0x1 << PWM_CTRL_UPDATE);
	nvt_pwm_write_reg(pwm_dev, PWM_CTRL(pwm->hwpwm), ctrl_reg);

	unl_cpu(pwm_dev->sem_lock);

	return 0;
}

static int nvt_pwm_enable(struct pwm_chip *chip, struct pwm_device *pwm)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	u32 start_reg = 0x0, ctrl_reg = 0x0;

	loc_cpu(pwm_dev->sem_lock);

	/*Enable Continuous mode*/
	ctrl_reg = nvt_pwm_read_reg(pwm_dev, PWM_CTRL(pwm->hwpwm));
	ctrl_reg &= ~(0x3 << PWM_CTRL_MODE);
	ctrl_reg |= (0x1 << PWM_CTRL_MODE);
	ctrl_reg |= (0x1 << PWM_CTRL_PWMEN);
	nvt_pwm_write_reg(pwm_dev, PWM_CTRL(pwm->hwpwm), ctrl_reg);

	start_reg = nvt_pwm_read_reg(pwm_dev, START_CTRL);
	start_reg |= (0x1 << pwm->hwpwm);
	nvt_pwm_write_reg(pwm_dev, START_CTRL, start_reg);

	unl_cpu(pwm_dev->sem_lock);

	return 0;
}

static void nvt_pwm_disable(struct pwm_chip *chip, struct pwm_device *pwm)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	u32 start_reg = 0x0;

	loc_cpu(pwm_dev->sem_lock);

	start_reg = nvt_pwm_read_reg(pwm_dev, START_CTRL);
	start_reg &= ~(0x1 << pwm->hwpwm);
	nvt_pwm_write_reg(pwm_dev, START_CTRL, start_reg);

	unl_cpu(pwm_dev->sem_lock);
}

static int nvt_pwm_set_polarity(struct pwm_chip *chip,
				   struct pwm_device *pwm,
				   enum pwm_polarity polarity)
{
	struct nvt_pwm *pwm_dev = to_nvt_chip(chip);
	u32 ctrl_reg = 0x0;

	loc_cpu(pwm_dev->sem_lock);

	ctrl_reg = nvt_pwm_read_reg(pwm_dev, PWM_CTRL(pwm->hwpwm));

	if (polarity == PWM_POLARITY_INVERSED)
		ctrl_reg |= (0x1 << PWM_CTRL_INV);
	else
		ctrl_reg &= ~(0x1 << PWM_CTRL_INV);

	nvt_pwm_write_reg(pwm_dev, PWM_CTRL(pwm->hwpwm), ctrl_reg);

	unl_cpu(pwm_dev->sem_lock);

	return 0;
}

static struct pwm_ops nvt_pwm_ops = {
	.enable = nvt_pwm_enable,
	.disable = nvt_pwm_disable,
	.config = nvt_pwm_config,
	.set_polarity = nvt_pwm_set_polarity,
	.owner = THIS_MODULE,
};

static int nvt_pwm_probe(struct platform_device *pdev)
{
	struct nvt_pwm *chip;
	struct resource *r;
	struct clk *clk;
	int ret;

	chip = devm_kzalloc(&pdev->dev, sizeof(*chip), GFP_KERNEL);
	if (chip == NULL) {
		dev_err(&pdev->dev, "failed to allocate memory\n");
		return -ENOMEM;
	}

	r = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	chip->base = devm_ioremap_resource(&pdev->dev, r);
	if (IS_ERR(chip->base)){
		dev_err(&pdev->dev, "failed to get base mem\n");
		return PTR_ERR(chip->base);
	}

	clk = clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (!IS_ERR(clk)) {
		ret = clk_prepare_enable(clk);
		if (ret < 0)
			dev_err(&pdev->dev, "clk_prepare_enable failed\n");
	} else {
		dev_err(&pdev->dev, "%s not found, clk_get failed\n", dev_name(&pdev->dev));
	}

	sema_init(&chip->sem_lock, 1);

	chip->chip.dev = &pdev->dev;
	chip->chip.ops = &nvt_pwm_ops;
	chip->chip.of_xlate = of_pwm_xlate_with_flags;
	chip->chip.of_pwm_n_cells = 3;
	chip->chip.base = -1;
	chip->chip.npwm = NUM_PWM;

	ret = pwmchip_add(&chip->chip);
	if (ret < 0) {
		dev_err(&pdev->dev, "failed to add PWM chip\n");
		return ret;
	}

	platform_set_drvdata(pdev, chip);

	return ret;
}

static int nvt_pwm_remove(struct platform_device *pdev)
{
	struct nvt_pwm *chip;

	chip = platform_get_drvdata(pdev);
	if (chip == NULL)
		return -ENODEV;

	return pwmchip_remove(&chip->chip);
}

#ifdef CONFIG_OF
static const struct of_device_id nvt_pwm_match[] = {
	{ .compatible = "nvt,nvt_pwm" },
	{},
};

MODULE_DEVICE_TABLE(of, nvt_pwm_match);
#endif

static struct platform_driver nvt_pwm_driver = {
	.probe		= nvt_pwm_probe,
	.remove		= nvt_pwm_remove,
	.driver		= {
		.name	= "nvt_pwm",
		.owner	= THIS_MODULE,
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
MODULE_VERSION("1.03.000");
