// SPDX-License-Identifier: GPL-2.0-only
/*
 * Fullhan FH8626V100
 *
 * Copyright (C) 2026 OpenIPC
 */

#include <linux/bits.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/reboot.h>

#include <asm/mach/arch.h>
#include <asm/system_misc.h>

#define PMU_SWRST_APB		0x04c
#define PMU_SWRST_APB_SYSTEM	BIT(31)
#define PMU_WDT_CTRL		0x1fc
#define PMU_WDT_CTRL_PAUSE	BIT(8)

#define GPIO_SWPORTA_DR		0x00
#define GPIO_SWPORTA_DDR	0x04

#define FH_NR_GPIO		2

static void __iomem *fh_pmu;
static void __iomem *fh_gpio[FH_NR_GPIO];
static u32 fh_gpio_dr[FH_NR_GPIO];
static u32 fh_gpio_ddr[FH_NR_GPIO];

static void fh8626v100_idle(void)
{
	/* Fullhan's kernels never execute WFI on this SoC */
}

static void __init fh8626v100_init_early(void)
{
	arm_pm_idle = fh8626v100_idle;
}

/*
 * The boot ROM takes the boot device from pins that are GPIOs later on, and
 * the system reset leaves the GPIO blocks alone.  Remember how the boot
 * loader left them, to put them back before a reset.
 */
static void __init fh8626v100_save_gpio(void)
{
	struct device_node *np;
	int n = 0;

	for_each_compatible_node(np, NULL, "snps,dw-apb-gpio") {
		if (n == FH_NR_GPIO) {
			of_node_put(np);
			break;
		}
		fh_gpio[n] = of_iomap(np, 0);
		if (!fh_gpio[n])
			continue;
		fh_gpio_dr[n] = readl(fh_gpio[n] + GPIO_SWPORTA_DR);
		fh_gpio_ddr[n] = readl(fh_gpio[n] + GPIO_SWPORTA_DDR);
		n++;
	}
}

static void __init fh8626v100_init_machine(void)
{
	struct device_node *np;

	np = of_find_compatible_node(NULL, NULL, "fullhan,fh8626v100-pmu");
	fh_pmu = of_iomap(np, 0);
	of_node_put(np);
	if (WARN_ON(!fh_pmu))
		return;

	/* A boot loader may have frozen the watchdog's counter */
	writel(readl(fh_pmu + PMU_WDT_CTRL) & ~PMU_WDT_CTRL_PAUSE,
	       fh_pmu + PMU_WDT_CTRL);

	fh8626v100_save_gpio();
}

static void fh8626v100_restart(enum reboot_mode mode, const char *cmd)
{
	int n;

	if (!fh_pmu)
		return;

	for (n = 0; n < FH_NR_GPIO && fh_gpio[n]; n++) {
		writel(fh_gpio_dr[n], fh_gpio[n] + GPIO_SWPORTA_DR);
		writel(fh_gpio_ddr[n], fh_gpio[n] + GPIO_SWPORTA_DDR);
	}

	writel(~PMU_SWRST_APB_SYSTEM, fh_pmu + PMU_SWRST_APB);
}

static const char * const fh8626v100_compat[] __initconst = {
	"fullhan,fh8626v100",
	NULL
};

DT_MACHINE_START(FH8626V100, "Fullhan FH8626V100")
	.dt_compat	= fh8626v100_compat,
	.init_early	= fh8626v100_init_early,
	.init_machine	= fh8626v100_init_machine,
	.restart	= fh8626v100_restart,
MACHINE_END
