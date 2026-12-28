// SPDX-License-Identifier: GPL-2.0-only
/*
 * Pin controller of the Molchip FY01 (MC6630, MC6830)
 *
 * The function of every pin is in one block, its pad's settings in one of
 * four, next to the subsystem that uses the pad.
 */

#include <linux/bitfield.h>
#include <linux/cleanup.h>
#include <linux/io.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>

#include <linux/pinctrl/pinconf-generic.h>
#include <linux/pinctrl/pinconf.h>
#include <linux/pinctrl/pinctrl.h>
#include <linux/pinctrl/pinmux.h>

#include "../core.h"
#include "../pinconf.h"
#include "../pinctrl-utils.h"
#include "../pinmux.h"

#define FY01_MUX_MASK		GENMASK(2, 0)

/*
 * Molchip's kernel names the pulls by the resistors R1 and R0. Only the pull-up
 * of the I2C pins is known from its use. The pull-down is taken from the
 * encoding of its names.
 */
#define FY01_PAD_PULL		GENMASK(2, 0)
#define FY01_PAD_PULL_DOWN	BIT(0)
#define FY01_PAD_PULL_UP	BIT(1)
#define FY01_PAD_SCHMITT	BIT(3)
#define FY01_PAD_DRIVE		GENMASK(18, 16)	/* (n + 1) * 2 mA */

/* First pin of each block of pads */
static const struct {
	unsigned int pin;
	unsigned int offset;
} fy01_pads[] = {
	{ 0, 0x140 },	/* in the function block */
	{ 24, 0x4 },
	{ 47, 0x0 },
	{ 61, 0x0 },
};

struct fy01_pinctrl {
	void __iomem *base[ARRAY_SIZE(fy01_pads)];
	raw_spinlock_t lock;	/* read-modify-write of a pin's register */
};

#define PIN(n) PINCTRL_PIN(n, "pin" #n)

static const struct pinctrl_pin_desc fy01_pins[] = {
	PIN(0), PIN(1), PIN(2), PIN(3), PIN(4), PIN(5), PIN(6), PIN(7),
	PIN(8), PIN(9), PIN(10), PIN(11), PIN(12), PIN(13), PIN(14), PIN(15),
	PIN(16), PIN(17), PIN(18), PIN(19), PIN(20), PIN(21), PIN(22), PIN(23),
	PIN(24), PIN(25), PIN(26), PIN(27), PIN(28), PIN(29), PIN(30), PIN(31),
	PIN(32), PIN(33), PIN(34), PIN(35), PIN(36), PIN(37), PIN(38), PIN(39),
	PIN(40), PIN(41), PIN(42), PIN(43), PIN(44), PIN(45), PIN(46), PIN(47),
	PIN(48), PIN(49), PIN(50), PIN(51), PIN(52), PIN(53), PIN(54), PIN(55),
	PIN(56), PIN(57), PIN(58), PIN(59), PIN(60), PIN(61), PIN(62), PIN(63),
	PIN(64), PIN(65), PIN(66), PIN(67), PIN(68), PIN(69), PIN(70), PIN(71),
	PIN(72), PIN(73), PIN(74), PIN(75), PIN(76), PIN(77), PIN(78), PIN(79),
	PIN(80), PIN(81), PIN(82), PIN(83), PIN(84), PIN(85), PIN(86), PIN(87),
	PIN(88), PIN(89),
};

/* NULL for a pin with one function only */
static void __iomem *fy01_mux_reg(struct fy01_pinctrl *pc, unsigned int pin)
{
	switch (pin) {
	case 0 ... 39:
		return pc->base[0] + 4 * (pin + 1);
	case 47 ... 58:
		return pc->base[0] + 0xa4 + 4 * (pin - 47);
	case 61 ... 83:
		return pc->base[0] + 0xd4 + 4 * (pin - 61);
	default:
		return NULL;
	}
}

static void __iomem *fy01_pad_reg(struct fy01_pinctrl *pc, unsigned int pin)
{
	unsigned int i = ARRAY_SIZE(fy01_pads) - 1;

	while (pin < fy01_pads[i].pin)
		i--;

	return pc->base[i] + fy01_pads[i].offset + 4 * (pin - fy01_pads[i].pin);
}

static void fy01_update(struct fy01_pinctrl *pc, void __iomem *reg, u32 mask,
			u32 val)
{
	guard(raw_spinlock_irqsave)(&pc->lock);

	writel((readl(reg) & ~mask) | val, reg);
}

static int fy01_set_pin_mux(struct fy01_pinctrl *pc, unsigned int pin, u32 mux)
{
	void __iomem *reg = fy01_mux_reg(pc, pin);

	if (!reg)
		return mux ? -EINVAL : 0;

	fy01_update(pc, reg, FY01_MUX_MASK, FIELD_PREP(FY01_MUX_MASK, mux));

	return 0;
}

static int fy01_set_mux(struct pinctrl_dev *pctldev, unsigned int fsel,
			unsigned int gsel)
{
	struct fy01_pinctrl *pc = pinctrl_dev_get_drvdata(pctldev);
	const struct group_desc *group;
	const unsigned int *mux;
	unsigned int i;
	int ret;

	group = pinctrl_generic_get_group(pctldev, gsel);
	if (!group)
		return -EINVAL;

	mux = group->data;
	for (i = 0; i < group->grp.npins; i++) {
		ret = fy01_set_pin_mux(pc, group->grp.pins[i], mux[i]);
		if (ret)
			return ret;
	}

	return 0;
}

static int fy01_gpio_request_enable(struct pinctrl_dev *pctldev,
				    struct pinctrl_gpio_range *range,
				    unsigned int pin)
{
	struct fy01_pinctrl *pc = pinctrl_dev_get_drvdata(pctldev);

	switch (pin) {
	case 0 ... 4:
	case 7 ... 19:
	case 53 ... 55:
		return fy01_set_pin_mux(pc, pin, 0);
	default:
		return fy01_set_pin_mux(pc, pin, 1);
	}
}

static const struct pinmux_ops fy01_pinmux_ops = {
	.get_functions_count = pinmux_generic_get_function_count,
	.get_function_name = pinmux_generic_get_function_name,
	.get_function_groups = pinmux_generic_get_function_groups,
	.set_mux = fy01_set_mux,
	.gpio_request_enable = fy01_gpio_request_enable,
	.strict = true,
};

static int fy01_pinconf_get(struct pinctrl_dev *pctldev, unsigned int pin,
			    unsigned long *config)
{
	struct fy01_pinctrl *pc = pinctrl_dev_get_drvdata(pctldev);
	enum pin_config_param param = pinconf_to_config_param(*config);
	u32 val = readl(fy01_pad_reg(pc, pin));
	u32 arg = 1;

	switch (param) {
	case PIN_CONFIG_BIAS_DISABLE:
		if (val & FY01_PAD_PULL)
			return -EINVAL;
		break;
	case PIN_CONFIG_BIAS_PULL_UP:
		if ((val & FY01_PAD_PULL) != FY01_PAD_PULL_UP)
			return -EINVAL;
		break;
	case PIN_CONFIG_BIAS_PULL_DOWN:
		if ((val & FY01_PAD_PULL) != FY01_PAD_PULL_DOWN)
			return -EINVAL;
		break;
	case PIN_CONFIG_DRIVE_STRENGTH:
		arg = (FIELD_GET(FY01_PAD_DRIVE, val) + 1) * 2;
		break;
	case PIN_CONFIG_INPUT_SCHMITT_ENABLE:
		if (!(val & FY01_PAD_SCHMITT))
			return -EINVAL;
		break;
	default:
		return -ENOTSUPP;
	}

	*config = pinconf_to_config_packed(param, arg);

	return 0;
}

static int fy01_pinconf_set(struct pinctrl_dev *pctldev, unsigned int pin,
			    unsigned long *configs, unsigned int num_configs)
{
	struct fy01_pinctrl *pc = pinctrl_dev_get_drvdata(pctldev);
	u32 mask = 0, val = 0;
	unsigned int i;

	for (i = 0; i < num_configs; i++) {
		u32 arg = pinconf_to_config_argument(configs[i]);

		switch (pinconf_to_config_param(configs[i])) {
		case PIN_CONFIG_BIAS_DISABLE:
			mask |= FY01_PAD_PULL;
			val &= ~FY01_PAD_PULL;
			break;
		case PIN_CONFIG_BIAS_PULL_UP:
			mask |= FY01_PAD_PULL;
			val = (val & ~FY01_PAD_PULL) | FY01_PAD_PULL_UP;
			break;
		case PIN_CONFIG_BIAS_PULL_DOWN:
			mask |= FY01_PAD_PULL;
			val = (val & ~FY01_PAD_PULL) | FY01_PAD_PULL_DOWN;
			break;
		case PIN_CONFIG_DRIVE_STRENGTH:
			if (arg < 2 || arg > 16 || arg % 2)
				return -EINVAL;
			mask |= FY01_PAD_DRIVE;
			val &= ~FY01_PAD_DRIVE;
			val |= FIELD_PREP(FY01_PAD_DRIVE, arg / 2 - 1);
			break;
		case PIN_CONFIG_INPUT_SCHMITT_ENABLE:
			mask |= FY01_PAD_SCHMITT;
			val &= ~FY01_PAD_SCHMITT;
			val |= FIELD_PREP(FY01_PAD_SCHMITT, !!arg);
			break;
		default:
			return -ENOTSUPP;
		}
	}

	fy01_update(pc, fy01_pad_reg(pc, pin), mask, val);

	return 0;
}

static int fy01_pinconf_group_set(struct pinctrl_dev *pctldev,
				  unsigned int gsel, unsigned long *configs,
				  unsigned int num_configs)
{
	const struct group_desc *group;
	unsigned int i;
	int ret;

	group = pinctrl_generic_get_group(pctldev, gsel);
	if (!group)
		return -EINVAL;

	for (i = 0; i < group->grp.npins; i++) {
		ret = fy01_pinconf_set(pctldev, group->grp.pins[i], configs,
				       num_configs);
		if (ret)
			return ret;
	}

	return 0;
}

static const struct pinconf_ops fy01_pinconf_ops = {
	.is_generic = true,
	.pin_config_get = fy01_pinconf_get,
	.pin_config_set = fy01_pinconf_set,
	.pin_config_group_set = fy01_pinconf_group_set,
};

static void fy01_pin_dbg_show(struct pinctrl_dev *pctldev, struct seq_file *s,
			      unsigned int pin)
{
	struct fy01_pinctrl *pc = pinctrl_dev_get_drvdata(pctldev);
	void __iomem *mux = fy01_mux_reg(pc, pin);

	if (mux)
		seq_printf(s, "mux %lu ", readl(mux) & FY01_MUX_MASK);
	seq_printf(s, "pad 0x%05x", readl(fy01_pad_reg(pc, pin)));
}

static const struct pinctrl_ops fy01_pinctrl_ops = {
	.get_groups_count = pinctrl_generic_get_group_count,
	.get_group_name = pinctrl_generic_get_group_name,
	.get_group_pins = pinctrl_generic_get_group_pins,
	.pin_dbg_show = fy01_pin_dbg_show,
	.dt_node_to_map = pinctrl_generic_pinmux_dt_node_to_map,
	.dt_free_map = pinctrl_utils_free_map,
};

static const struct pinctrl_desc fy01_pinctrl_desc = {
	.name = "pinctrl-fy01",
	.pins = fy01_pins,
	.npins = ARRAY_SIZE(fy01_pins),
	.pctlops = &fy01_pinctrl_ops,
	.pmxops = &fy01_pinmux_ops,
	.confops = &fy01_pinconf_ops,
	.owner = THIS_MODULE,
};

static int fy01_pinctrl_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct pinctrl_dev *pctldev;
	struct fy01_pinctrl *pc;
	unsigned int i;
	int ret;

	pc = devm_kzalloc(dev, sizeof(*pc), GFP_KERNEL);
	if (!pc)
		return -ENOMEM;

	raw_spin_lock_init(&pc->lock);

	for (i = 0; i < ARRAY_SIZE(pc->base); i++) {
		pc->base[i] = devm_platform_ioremap_resource(pdev, i);
		if (IS_ERR(pc->base[i]))
			return PTR_ERR(pc->base[i]);
	}

	ret = devm_pinctrl_register_and_init(dev, &fy01_pinctrl_desc, pc,
					     &pctldev);
	if (ret)
		return dev_err_probe(dev, ret, "failed to register\n");

	return pinctrl_enable(pctldev);
}

static const struct of_device_id fy01_pinctrl_of_match[] = {
	{ .compatible = "molchip,fy01-pinctrl" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_pinctrl_of_match);

static struct platform_driver fy01_pinctrl_driver = {
	.probe = fy01_pinctrl_probe,
	.driver = {
		.name = "pinctrl-fy01",
		.of_match_table = fy01_pinctrl_of_match,
		.suppress_bind_attrs = true,
	},
};

static int __init fy01_pinctrl_init(void)
{
	return platform_driver_register(&fy01_pinctrl_driver);
}
arch_initcall(fy01_pinctrl_init);
