// SPDX-License-Identifier: GPL-2.0-only
/*
 * The second core of the Molchip FY01 (MC6630, MC6830)
 *
 * There is no PSCI firmware. The core comes out of reset at the address in a
 * register of the CPU subsystem.
 */

#include <linux/delay.h>
#include <linux/mfd/syscon.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/smp.h>

#include <asm/cacheflush.h>
#include <asm/cp15.h>
#include <asm/smp_plat.h>

#define FY01_CPU_RESET		0x3c
#define  FY01_CPU_RESET_CORE(n)	BIT(n)
#define FY01_CPU_CTRL		0x40
#define  FY01_CPU_CTRL_ADDR	BIT(4)	/* start at FY01_CPU1_ADDR */
#define FY01_CPU1_ADDR		0x5c

static struct regmap *fy01_ap_ahb;

static void __init fy01_smp_prepare_cpus(unsigned int max_cpus)
{
	fy01_ap_ahb = syscon_regmap_lookup_by_compatible("molchip,fy01-ap-ahb");
	if (IS_ERR(fy01_ap_ahb))
		pr_err("smp: no CPU control registers: %pe\n", fy01_ap_ahb);
}

static int fy01_boot_secondary(unsigned int cpu, struct task_struct *idle)
{
	unsigned int core = MPIDR_AFFINITY_LEVEL(cpu_logical_map(cpu), 0);
	int ret;

	if (IS_ERR(fy01_ap_ahb))
		return PTR_ERR(fy01_ap_ahb);
	if (core != 1)
		return -EINVAL;

	/* The boot loader may have left the core running or in reset */
	ret = regmap_set_bits(fy01_ap_ahb, FY01_CPU_RESET,
			      FY01_CPU_RESET_CORE(core));
	if (ret)
		return ret;

	ret = regmap_write(fy01_ap_ahb, FY01_CPU1_ADDR,
			   __pa_symbol(secondary_startup_arm));
	if (ret)
		return ret;
	ret = regmap_set_bits(fy01_ap_ahb, FY01_CPU_CTRL, FY01_CPU_CTRL_ADDR);
	if (ret)
		return ret;
	udelay(1);

	return regmap_clear_bits(fy01_ap_ahb, FY01_CPU_RESET,
				 FY01_CPU_RESET_CORE(core));
}

#ifdef CONFIG_HOTPLUG_CPU
static void fy01_cpu_die(unsigned int cpu)
{
	v7_exit_coherency_flush(louis);

	while (1)
		wfi();
}

static int fy01_cpu_kill(unsigned int cpu)
{
	unsigned int core = MPIDR_AFFINITY_LEVEL(cpu_logical_map(cpu), 0);

	/*
	 * Nothing tells when the core has left coherency. All that is left
	 * for it to do by now is to clean its 32 KiB of L1 cache.
	 */
	mdelay(1);

	return !regmap_set_bits(fy01_ap_ahb, FY01_CPU_RESET,
				FY01_CPU_RESET_CORE(core));
}

static bool fy01_cpu_can_disable(unsigned int cpu)
{
	return cpu != 0;
}
#endif

static const struct smp_operations fy01_smp_ops __initconst = {
	.smp_prepare_cpus	= fy01_smp_prepare_cpus,
	.smp_boot_secondary	= fy01_boot_secondary,
#ifdef CONFIG_HOTPLUG_CPU
	.cpu_die		= fy01_cpu_die,
	.cpu_kill		= fy01_cpu_kill,
	.cpu_can_disable	= fy01_cpu_can_disable,
#endif
};
CPU_METHOD_OF_DECLARE(fy01_smp, "molchip,fy01-smp", &fy01_smp_ops);
