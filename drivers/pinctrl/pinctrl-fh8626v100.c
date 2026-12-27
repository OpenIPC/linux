// SPDX-License-Identifier: GPL-2.0-only
/*
 * Pin controller of the Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 *
 * The pad table is the one in the vendor's Linux 4.9 kernel.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/err.h>
#include <linux/mfd/syscon.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pinctrl/pinconf-generic.h>
#include <linux/pinctrl/pinconf.h>
#include <linux/pinctrl/pinctrl.h>
#include <linux/pinctrl/pinmux.h>
#include <linux/regmap.h>
#include <linux/slab.h>

#include "pinctrl-utils.h"

#define FH_PAD_REG(_pad)	(0x80 + (_pad) * 4)
#define FH_PAD_OUTPUT_ENABLE	BIT(28)
#define FH_PAD_MUX		GENMASK(27, 24)
#define FH_PAD_PULL_DOWN	BIT(20)
#define FH_PAD_PULL_UP		BIT(16)
#define FH_PAD_INPUT_ENABLE	BIT(12)
#define FH_PAD_SCHMITT		BIT(8)
#define FH_PAD_DRIVE		GENMASK(6, 4)

#define FH_NR_PADS		77
#define FH_NR_MUXES		7

#define FH_PIN_CONFIG_DRIVE	(PIN_CONFIG_END + 1)

enum fh_function {
	FN_NONE,
	FN_AC_I2S,
	FN_AC_MCLK,
	FN_ARC_JTAG,
	FN_ARM_JTAG,
	FN_CIS,
	FN_CIS_CLK,
	FN_DW_I2S,
	FN_GPIO,
	FN_I2C0,
	FN_I2C1,
	FN_I2C2,
	FN_MIPI,
	FN_PWM0,
	FN_PWM1,
	FN_PWM2,
	FN_PWM3,
	FN_PWM4,
	FN_PWM5,
	FN_PWM6,
	FN_PWM7,
	FN_PWM8,
	FN_PWM9,
	FN_PWM10,
	FN_PWM11,
	FN_RMII,
	FN_RTC_CLK,
	FN_SADC,
	FN_SDC0,
	FN_SDC1,
	FN_SPI0,
	FN_SPI1,
	FN_UART0,
	FN_UART1,
	FN_UART2,
	FN_USB_DEBUG,
	FN_USB_PWREN,
	FH_NR_FUNCTIONS
};

static const char * const fh_function_names[FH_NR_FUNCTIONS] = {
	[FN_AC_I2S] = "ac-i2s",
	[FN_AC_MCLK] = "ac-mclk",
	[FN_ARC_JTAG] = "arc-jtag",
	[FN_ARM_JTAG] = "arm-jtag",
	[FN_CIS] = "cis",
	[FN_CIS_CLK] = "cis-clk",
	[FN_DW_I2S] = "dw-i2s",
	[FN_GPIO] = "gpio",
	[FN_I2C0] = "i2c0",
	[FN_I2C1] = "i2c1",
	[FN_I2C2] = "i2c2",
	[FN_MIPI] = "mipi",
	[FN_PWM0] = "pwm0",
	[FN_PWM1] = "pwm1",
	[FN_PWM2] = "pwm2",
	[FN_PWM3] = "pwm3",
	[FN_PWM4] = "pwm4",
	[FN_PWM5] = "pwm5",
	[FN_PWM6] = "pwm6",
	[FN_PWM7] = "pwm7",
	[FN_PWM8] = "pwm8",
	[FN_PWM9] = "pwm9",
	[FN_PWM10] = "pwm10",
	[FN_PWM11] = "pwm11",
	[FN_RMII] = "rmii",
	[FN_RTC_CLK] = "rtc-clk",
	[FN_SADC] = "sadc",
	[FN_SDC0] = "sdc0",
	[FN_SDC1] = "sdc1",
	[FN_SPI0] = "spi0",
	[FN_SPI1] = "spi1",
	[FN_UART0] = "uart0",
	[FN_UART1] = "uart1",
	[FN_UART2] = "uart2",
	[FN_USB_DEBUG] = "usb-debug",
	[FN_USB_PWREN] = "usb-pwren",
};

#define PAD(_pad, ...)	[_pad] = { __VA_ARGS__ }

static const u8 fh_pad_mux[FH_NR_PADS][FH_NR_MUXES] = {
	PAD(0, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_UART1),
	PAD(1, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_UART1),
	PAD(2, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_PWM4),
	PAD(3, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_I2C2, [3] = FN_SPI1,
	    [4] = FN_PWM0),
	PAD(4, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_I2C2, [3] = FN_SPI1,
	    [4] = FN_PWM1),
	PAD(5, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_UART2, [3] = FN_SPI1,
	    [4] = FN_PWM2),
	PAD(6, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_UART2, [3] = FN_SPI1,
	    [4] = FN_PWM3),
	PAD(7, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_I2C1),
	PAD(8, [0] = FN_CIS, [1] = FN_GPIO, [2] = FN_I2C1),
	PAD(9, [0] = FN_CIS, [1] = FN_MIPI),
	PAD(10, [0] = FN_CIS, [1] = FN_MIPI),
	PAD(11, [0] = FN_CIS, [1] = FN_MIPI),
	PAD(12, [0] = FN_CIS, [1] = FN_MIPI),
	PAD(13, [0] = FN_CIS, [1] = FN_MIPI),
	PAD(14, [0] = FN_CIS, [1] = FN_MIPI),
	PAD(15, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM0),
	PAD(16, [0] = FN_RMII),
	PAD(17, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_AC_MCLK),
	PAD(18, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_PWM7),
	PAD(22, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM1),
	PAD(23, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM2),
	PAD(26, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM3),
	PAD(28, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM4),
	PAD(29, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM5),
	PAD(32, [0] = FN_RMII, [1] = FN_GPIO, [2] = FN_SDC1, [3] = FN_PWM6),
	PAD(35, [0] = FN_ARM_JTAG, [1] = FN_GPIO, [2] = FN_AC_I2S,
	    [3] = FN_DW_I2S, [5] = FN_SPI1, [6] = FN_PWM3),
	PAD(36, [0] = FN_ARM_JTAG, [1] = FN_GPIO, [2] = FN_AC_I2S,
	    [3] = FN_DW_I2S, [5] = FN_SPI1, [6] = FN_PWM4),
	PAD(37, [0] = FN_ARM_JTAG, [1] = FN_GPIO, [2] = FN_AC_I2S,
	    [3] = FN_DW_I2S, [5] = FN_SPI1, [6] = FN_PWM5),
	PAD(38, [0] = FN_ARM_JTAG, [1] = FN_GPIO, [2] = FN_AC_I2S,
	    [3] = FN_DW_I2S, [5] = FN_SPI1, [6] = FN_PWM6),
	PAD(39, [0] = FN_SPI0, [1] = FN_GPIO, [2] = FN_I2C2, [3] = FN_UART2,
	    [4] = FN_PWM10),
	PAD(40, [0] = FN_SPI0, [1] = FN_GPIO, [2] = FN_I2C2, [3] = FN_UART2,
	    [4] = FN_PWM11),
	PAD(41, [0] = FN_PWM9, [1] = FN_GPIO, [2] = FN_USB_PWREN,
	    [3] = FN_RTC_CLK),
	PAD(42, [0] = FN_ARM_JTAG, [1] = FN_GPIO, [2] = FN_I2C2,
	    [3] = FN_UART2, [4] = FN_AC_MCLK, [5] = FN_USB_DEBUG,
	    [6] = FN_PWM7),
	PAD(46, [0] = FN_PWM8, [1] = FN_GPIO, [2] = FN_I2C2, [3] = FN_UART2),
	PAD(47, [0] = FN_GPIO, [1] = FN_CIS_CLK),
	PAD(48, [0] = FN_GPIO),
	PAD(49, [0] = FN_GPIO),
	PAD(50, [0] = FN_UART0, [1] = FN_GPIO),
	PAD(51, [0] = FN_UART0, [1] = FN_GPIO),
	PAD(52, [0] = FN_I2C0, [1] = FN_GPIO),
	PAD(53, [0] = FN_I2C0, [1] = FN_GPIO),
	PAD(56, [0] = FN_SPI0, [1] = FN_GPIO),
	PAD(57, [0] = FN_SPI0, [1] = FN_GPIO),
	PAD(58, [1] = FN_GPIO),
	PAD(60, [0] = FN_SPI0, [1] = FN_GPIO),
	PAD(61, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_ARC_JTAG),
	PAD(63, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_ARC_JTAG, [3] = FN_SPI1),
	PAD(64, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_ARC_JTAG, [3] = FN_SPI1),
	PAD(65, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_ARC_JTAG, [3] = FN_SPI1),
	PAD(66, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_PWM0, [3] = FN_AC_MCLK,
	    [4] = FN_SPI1),
	PAD(67, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_I2C1, [3] = FN_UART1,
	    [4] = FN_ARC_JTAG, [6] = FN_PWM1),
	PAD(68, [0] = FN_SDC0, [1] = FN_GPIO, [2] = FN_I2C1, [3] = FN_UART1,
	    [4] = FN_SPI1, [5] = FN_PWM2),
	PAD(69, [0] = FN_SADC, [1] = FN_GPIO),
	PAD(70, [0] = FN_SADC, [1] = FN_GPIO),
	PAD(71, [0] = FN_SADC, [1] = FN_GPIO),
};

struct fh_pinctrl {
	struct regmap *regmap;
	struct pinctrl_dev *pctldev;
	const char *pad_names[FH_NR_PADS];
	const char **groups[FH_NR_FUNCTIONS];
	unsigned int num_groups[FH_NR_FUNCTIONS];
	unsigned int pins[FH_NR_PADS];
};

static int fh_get_groups_count(struct pinctrl_dev *pctldev)
{
	return FH_NR_PADS;
}

static const char *fh_get_group_name(struct pinctrl_dev *pctldev,
				     unsigned int group)
{
	struct fh_pinctrl *fh = pinctrl_dev_get_drvdata(pctldev);

	return fh->pad_names[group];
}

static int fh_get_group_pins(struct pinctrl_dev *pctldev, unsigned int group,
			     const unsigned int **pins, unsigned int *num_pins)
{
	struct fh_pinctrl *fh = pinctrl_dev_get_drvdata(pctldev);

	*pins = &fh->pins[group];
	*num_pins = 1;

	return 0;
}

static const struct pinctrl_ops fh_pinctrl_ops = {
	.get_groups_count = fh_get_groups_count,
	.get_group_name = fh_get_group_name,
	.get_group_pins = fh_get_group_pins,
	.dt_node_to_map = pinconf_generic_dt_node_to_map_all,
	.dt_free_map = pinctrl_utils_free_map,
};

static int fh_get_functions_count(struct pinctrl_dev *pctldev)
{
	return FH_NR_FUNCTIONS - 1;
}

static const char *fh_get_function_name(struct pinctrl_dev *pctldev,
					unsigned int selector)
{
	return fh_function_names[selector + 1];
}

static int fh_get_function_groups(struct pinctrl_dev *pctldev,
				  unsigned int selector,
				  const char * const **groups,
				  unsigned int *num_groups)
{
	struct fh_pinctrl *fh = pinctrl_dev_get_drvdata(pctldev);

	*groups = fh->groups[selector + 1];
	*num_groups = fh->num_groups[selector + 1];

	return 0;
}

static int fh_pad_set_function(struct fh_pinctrl *fh, unsigned int pad,
			       enum fh_function function)
{
	unsigned int mux;

	for (mux = 0; mux < FH_NR_MUXES; mux++)
		if (fh_pad_mux[pad][mux] == function)
			break;
	if (mux == FH_NR_MUXES)
		return -EINVAL;

	return regmap_update_bits(fh->regmap, FH_PAD_REG(pad),
				  FH_PAD_MUX | FH_PAD_INPUT_ENABLE |
				  FH_PAD_SCHMITT,
				  FIELD_PREP(FH_PAD_MUX, mux) |
				  FH_PAD_INPUT_ENABLE);
}

static int fh_set_mux(struct pinctrl_dev *pctldev, unsigned int selector,
		      unsigned int group)
{
	return fh_pad_set_function(pinctrl_dev_get_drvdata(pctldev), group,
				   selector + 1);
}

static int fh_gpio_request_enable(struct pinctrl_dev *pctldev,
				  struct pinctrl_gpio_range *range,
				  unsigned int pad)
{
	return fh_pad_set_function(pinctrl_dev_get_drvdata(pctldev), pad,
				   FN_GPIO);
}

static const struct pinmux_ops fh_pinmux_ops = {
	.get_functions_count = fh_get_functions_count,
	.get_function_name = fh_get_function_name,
	.get_function_groups = fh_get_function_groups,
	.set_mux = fh_set_mux,
	.gpio_request_enable = fh_gpio_request_enable,
	.strict = true,
};

static int fh_pin_config_get(struct pinctrl_dev *pctldev, unsigned int pad,
			     unsigned long *config)
{
	struct fh_pinctrl *fh = pinctrl_dev_get_drvdata(pctldev);
	unsigned int param = pinconf_to_config_param(*config);
	u32 val, arg = 1;
	int ret;

	ret = regmap_read(fh->regmap, FH_PAD_REG(pad), &val);
	if (ret)
		return ret;

	switch (param) {
	case PIN_CONFIG_BIAS_DISABLE:
		if (val & (FH_PAD_PULL_UP | FH_PAD_PULL_DOWN))
			return -EINVAL;
		break;
	case PIN_CONFIG_BIAS_PULL_UP:
		if (!(val & FH_PAD_PULL_UP))
			return -EINVAL;
		break;
	case PIN_CONFIG_BIAS_PULL_DOWN:
		if (!(val & FH_PAD_PULL_DOWN))
			return -EINVAL;
		break;
	case PIN_CONFIG_OUTPUT_ENABLE:
		if (!(val & FH_PAD_OUTPUT_ENABLE))
			return -EINVAL;
		break;
	case FH_PIN_CONFIG_DRIVE:
		arg = FIELD_GET(FH_PAD_DRIVE, val);
		break;
	default:
		return -ENOTSUPP;
	}

	*config = pinconf_to_config_packed(param, arg);

	return 0;
}

static int fh_pin_config_set(struct pinctrl_dev *pctldev, unsigned int pad,
			     unsigned long *configs, unsigned int num_configs)
{
	struct fh_pinctrl *fh = pinctrl_dev_get_drvdata(pctldev);
	const u32 pull = FH_PAD_PULL_UP | FH_PAD_PULL_DOWN;
	u32 mask = 0, val = 0;
	unsigned int i, arg;

	for (i = 0; i < num_configs; i++) {
		arg = pinconf_to_config_argument(configs[i]);

		switch ((unsigned int)pinconf_to_config_param(configs[i])) {
		case PIN_CONFIG_BIAS_DISABLE:
			mask |= pull;
			val &= ~pull;
			break;
		case PIN_CONFIG_BIAS_PULL_UP:
			mask |= pull;
			val = (val & ~pull) | FH_PAD_PULL_UP;
			break;
		case PIN_CONFIG_BIAS_PULL_DOWN:
			mask |= pull;
			val = (val & ~pull) | FH_PAD_PULL_DOWN;
			break;
		case PIN_CONFIG_OUTPUT_ENABLE:
			mask |= FH_PAD_OUTPUT_ENABLE;
			val &= ~FH_PAD_OUTPUT_ENABLE;
			val |= FIELD_PREP(FH_PAD_OUTPUT_ENABLE, !!arg);
			break;
		case FH_PIN_CONFIG_DRIVE:
			if (!FIELD_FIT(FH_PAD_DRIVE, arg))
				return -EINVAL;
			mask |= FH_PAD_DRIVE;
			val &= ~FH_PAD_DRIVE;
			val |= FIELD_PREP(FH_PAD_DRIVE, arg);
			break;
		default:
			return -ENOTSUPP;
		}
	}

	return regmap_update_bits(fh->regmap, FH_PAD_REG(pad), mask, val);
}

static const struct pinconf_ops fh_pinconf_ops = {
	.is_generic = true,
	.pin_config_get = fh_pin_config_get,
	.pin_config_set = fh_pin_config_set,
	.pin_config_group_get = fh_pin_config_get,
	.pin_config_group_set = fh_pin_config_set,
};

static const struct pinconf_generic_params fh_custom_params[] = {
	{ "fullhan,drive", FH_PIN_CONFIG_DRIVE, 0 },
};

#ifdef CONFIG_DEBUG_FS
static const struct pin_config_item fh_custom_conf_items[] = {
	PCONFDUMP(FH_PIN_CONFIG_DRIVE, "drive code", NULL, true),
};
#endif

static int fh_pinctrl_build_groups(struct device *dev, struct fh_pinctrl *fh)
{
	unsigned int pad, mux, fn;

	for (pad = 0; pad < FH_NR_PADS; pad++)
		for (mux = 0; mux < FH_NR_MUXES; mux++)
			fh->num_groups[fh_pad_mux[pad][mux]]++;

	for (fn = FN_NONE + 1; fn < FH_NR_FUNCTIONS; fn++) {
		fh->groups[fn] = devm_kcalloc(dev, fh->num_groups[fn],
					      sizeof(*fh->groups[fn]),
					      GFP_KERNEL);
		if (!fh->groups[fn])
			return -ENOMEM;
		fh->num_groups[fn] = 0;
	}

	for (pad = 0; pad < FH_NR_PADS; pad++) {
		for (mux = 0; mux < FH_NR_MUXES; mux++) {
			fn = fh_pad_mux[pad][mux];
			if (fn != FN_NONE)
				fh->groups[fn][fh->num_groups[fn]++] =
					fh->pad_names[pad];
		}
	}

	return 0;
}

static int fh_pinctrl_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct pinctrl_pin_desc *pins;
	struct pinctrl_desc *desc;
	struct fh_pinctrl *fh;
	unsigned int pad;
	int ret;

	fh = devm_kzalloc(dev, sizeof(*fh), GFP_KERNEL);
	desc = devm_kzalloc(dev, sizeof(*desc), GFP_KERNEL);
	pins = devm_kcalloc(dev, FH_NR_PADS, sizeof(*pins), GFP_KERNEL);
	if (!fh || !desc || !pins)
		return -ENOMEM;

	fh->regmap = syscon_node_to_regmap(dev->of_node->parent);
	if (IS_ERR(fh->regmap))
		return dev_err_probe(dev, PTR_ERR(fh->regmap),
				     "no PMU registers\n");

	for (pad = 0; pad < FH_NR_PADS; pad++) {
		fh->pad_names[pad] = devm_kasprintf(dev, GFP_KERNEL, "pad%u",
						    pad);
		if (!fh->pad_names[pad])
			return -ENOMEM;
		fh->pins[pad] = pad;
		pins[pad].number = pad;
		pins[pad].name = fh->pad_names[pad];
	}

	ret = fh_pinctrl_build_groups(dev, fh);
	if (ret)
		return ret;

	desc->name = dev_name(dev);
	desc->owner = THIS_MODULE;
	desc->pins = pins;
	desc->npins = FH_NR_PADS;
	desc->pctlops = &fh_pinctrl_ops;
	desc->pmxops = &fh_pinmux_ops;
	desc->confops = &fh_pinconf_ops;
	desc->num_custom_params = ARRAY_SIZE(fh_custom_params);
	desc->custom_params = fh_custom_params;
#ifdef CONFIG_DEBUG_FS
	desc->custom_conf_items = fh_custom_conf_items;
#endif

	ret = devm_pinctrl_register_and_init(dev, desc, fh, &fh->pctldev);
	if (ret)
		return dev_err_probe(dev, ret, "cannot register\n");

	return pinctrl_enable(fh->pctldev);
}

static const struct of_device_id fh_pinctrl_of_match[] = {
	{ .compatible = "fullhan,fh8626v100-pinctrl" },
	{ }
};

static struct platform_driver fh_pinctrl_driver = {
	.probe = fh_pinctrl_probe,
	.driver = {
		.name = "pinctrl-fh8626v100",
		.of_match_table = fh_pinctrl_of_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(fh_pinctrl_driver);
