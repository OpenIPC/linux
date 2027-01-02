// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Support for Ingenic SoCs
 *
 * Copyright (C) 2009-2010, Lars-Peter Clausen <lars@metafoo.de>
 * Copyright (C) 2011, Maarten ter Huurne <maarten@treewalker.org>
 * Copyright (C) 2020 Paul Cercueil <paul@crapouillou.net>
 * Copyright (C) 2026 Difan Zhang
 */

#include <linux/bitops.h>
#include <linux/cache.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/export.h>
#include <linux/ingenic-camera.h>
#include <linux/libfdt.h>
#include <linux/memblock.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_fdt.h>
#include <linux/pm.h>
#include <linux/reboot.h>
#include <linux/sizes.h>
#include <linux/string.h>
#include <linux/suspend.h>
#include <linux/types.h>

#include <asm/addrspace.h>
#include <asm/bootinfo.h>
#include <asm/cpu-features.h>
#include <asm/cpu-info.h>
#include <asm/io.h>
#include <asm/machine.h>
#include <asm/reboot.h>

static __init char *ingenic_get_system_type(unsigned long machtype)
{
	switch (machtype) {
	case MACH_INGENIC_A1:
		return "A1";
	case MACH_INGENIC_T40:
		return "T40";
	case MACH_INGENIC_T41:
		return "T41";
	case MACH_INGENIC_X2100:
		return "X2100";
	case MACH_INGENIC_X2000H:
		return "X2000H";
	case MACH_INGENIC_X2000E:
		return "X2000E";
	case MACH_INGENIC_X2000:
		return "X2000";
	case MACH_INGENIC_T31:
		return "T31";
	case MACH_INGENIC_T30:
		return "T30";
	case MACH_INGENIC_T23:
		return "T23";
	case MACH_INGENIC_T21:
		return "T21";
	case MACH_INGENIC_T20:
		return "T20";
	case MACH_INGENIC_T10:
		return "T10";
	case MACH_INGENIC_X1830:
		return "X1830";
	case MACH_INGENIC_X1000E:
		return "X1000E";
	case MACH_INGENIC_X1000:
		return "X1000";
	case MACH_INGENIC_JZ4780:
		return "JZ4780";
	case MACH_INGENIC_JZ4775:
		return "JZ4775";
	case MACH_INGENIC_JZ4770:
		return "JZ4770";
	case MACH_INGENIC_JZ4760B:
		return "JZ4760B";
	case MACH_INGENIC_JZ4760:
		return "JZ4760";
	case MACH_INGENIC_JZ4755:
		return "JZ4755";
	case MACH_INGENIC_JZ4750:
		return "JZ4750";
	case MACH_INGENIC_JZ4725B:
		return "JZ4725B";
	case MACH_INGENIC_JZ4730:
		return "JZ4730";
	default:
		return "JZ4740";
	}
}

#define INGENIC_CGU_BASE	0x10000000
#define JZ4750_CGU_CPCCR_ECS	BIT(30)
#define JZ4760_CGU_CPCCR_ECS	BIT(31)

static __init void ingenic_force_12M_ext(const void *fdt, unsigned int mask)
{
	const __be32 *prop;
	unsigned int cpccr;
	void __iomem *cgu;
	bool use_div;
	int offset;

	offset = fdt_path_offset(fdt, "/ext");
	if (offset < 0)
		return;

	prop = fdt_getprop(fdt, offset, "clock-frequency", NULL);
	if (!prop)
		return;

	/*
	 * If the external oscillator is 24 MHz, enable the /2 divider to
	 * drive it down to 12 MHz, since this is what the hardware can work
	 * with.
	 * The 16 MHz cutoff value is arbitrary; setting it to 12 MHz would not
	 * work as the crystal frequency (as reported in the Device Tree) might
	 * be slightly above this value.
	 */
	use_div = be32_to_cpup(prop) >= 16000000;

	cgu = ioremap(INGENIC_CGU_BASE, 0x4);
	if (!cgu)
		return;

	cpccr = ioread32(cgu);
	if (use_div)
		cpccr |= mask;
	else
		cpccr &= ~mask;
	iowrite32(cpccr, cgu);

	iounmap(cgu);
}

/*
 * The boards come with a SPI NOR or a SPI NAND on the same chip select. The
 * boot loader names the one it started from in its partition table.
 */
static bool ingenic_a1_nand __initdata;

static __init void ingenic_a1_drop_flash(void *fdt)
{
	int nor = fdt_path_offset(fdt, "nor");
	int nand = fdt_path_offset(fdt, "nand");

	if (nor < 0 || nand < 0)
		return;

	fdt_nop_node(fdt, ingenic_a1_nand ? nor : nand);
}

static __init void ingenic_a1_pick_flash(void *fdt)
{
	const char **argv = (const char **)fw_arg1;
	unsigned int i;

	if (fw_arg0 < CKSEG0 && fw_arg1 >= CKSEG0) {
		for (i = 1; i < (fw_arg0 & 0xffff); i++) {
			if (strstr(argv[i], "mtdparts=sfc_nand:"))
				ingenic_a1_nand = true;
		}
	}

	ingenic_a1_drop_flash(fdt);
}

/*
 * The fuses tell if the Ethernet PHY of a T40 or T41 takes 25 or 50 MHz: on
 * the first three versions of the chip bit 15 of a word of its own, on all
 * others it is 25 MHz.
 */
#define T41_EFUSE_PHY_25M	0x1354022c
#define T41_EFUSE_VERSION	0x13540250

static __init void ingenic_t41_set_phy_clock(void *fdt)
{
	u32 version = readl((void __iomem *)CKSEG1ADDR(T41_EFUSE_VERSION)) >> 16;
	u32 fuse = readl((void __iomem *)CKSEG1ADDR(T41_EFUSE_PHY_25M));
	u32 rate = 25000000;
	int mac = fdt_path_offset(fdt, "ethernet0");

	if ((version == 0x0000 || version == 0x1111 || version == 0x3333) &&
	    !(fuse & BIT(15)))
		rate = 50000000;

	if (mac >= 0)
		fdt_setprop_inplace_u32(fdt, mac, "assigned-clock-rates", rate);
}

#ifdef CONFIG_OF_DTOVERLAY
void __init of_dtoverlay_fixup_board(void *fdt)
{
	if (mips_machtype == MACH_INGENIC_A1)
		ingenic_a1_drop_flash(fdt);
}
#endif

#ifdef CONFIG_INGENIC_CAMERA
/*
 * The media libraries manage part of the memory themselves. They read the
 * same arguments in /proc/cmdline.
 */
struct ingenic_mem ingenic_rmem, ingenic_nmem;
EXPORT_SYMBOL_GPL(ingenic_rmem);
EXPORT_SYMBOL_GPL(ingenic_nmem);

unsigned long ispmem_base, ispmem_size;
EXPORT_SYMBOL_GPL(ispmem_base);
EXPORT_SYMBOL_GPL(ispmem_size);

static int __init ingenic_parse_mem(const char *name, char *p,
				    struct ingenic_mem *m)
{
	unsigned long size;

	if (!p)
		return -EINVAL;
	size = memparse(p, &p);
	if (*p != '@') {
		pr_err("%s=: no address, ignored\n", name);
		return -EINVAL;
	}
	m->base = memparse(p + 1, NULL);
	m->size = size;
	return 0;
}

static int __init ingenic_parse_rmem(char *p)
{
	return ingenic_parse_mem("rmem", p, &ingenic_rmem);
}
early_param("rmem", ingenic_parse_rmem);

static int __init ingenic_parse_nmem(char *p)
{
	return ingenic_parse_mem("nmem", p, &ingenic_nmem);
}
early_param("nmem", ingenic_parse_nmem);

static int __init ingenic_parse_ispmem(char *p)
{
	struct ingenic_mem m;
	int ret = ingenic_parse_mem("ispmem", p, &m);

	if (!ret) {
		ispmem_base = m.base;
		ispmem_size = m.size;
	}
	return ret;
}
early_param("ispmem", ingenic_parse_ispmem);

static void __init ingenic_reserve(const char *name, struct ingenic_mem *m)
{
	phys_addr_t end = m->base + m->size;

	if (!m->size)
		return;
	if (!PAGE_ALIGNED(m->base) || end < m->base ||
	    (m->base < __pa_symbol(&_end) && end > __pa_symbol(&_text))) {
		pr_err("%s=: %pa is not aligned or holds the kernel, ignored\n",
		       name, &m->base);
		*m = (struct ingenic_mem){};
		return;
	}
	/* most boot loaders leave it out of mem= already */
	memblock_remove(m->base, m->size);
	pr_info("%s: %zu KiB at %pa\n", name, m->size / SZ_1K, &m->base);
}

void __init plat_reserve_mem(void)
{
	struct ingenic_mem isp = { ispmem_base, ispmem_size };
	void *fdt = initial_boot_params;
	int parent, node;

	ingenic_reserve("rmem", &ingenic_rmem);
	ingenic_reserve("nmem", &ingenic_nmem);
	ingenic_reserve("ispmem", &isp);
	ispmem_base = isp.base;
	ispmem_size = isp.size;

	if (!ingenic_rmem.size || !fdt)
		return;
	/* the frames are in rmem then, not in the pool of the device tree */
	parent = fdt_path_offset(fdt, "/reserved-memory");
	if (parent < 0)
		return;
	fdt_for_each_subnode(node, fdt, parent) {
		if (fdt_getprop(fdt, node, "linux,cma-default", NULL)) {
			fdt_nop_node(fdt, node);
			/* for /sys/firmware/fdt: a new checksum */
			early_init_dt_verify(fdt, __pa(fdt));
			break;
		}
	}
}
#endif

static __init const void *ingenic_fixup_fdt(const void *fdt, const void *match_data)
{
	/*
	 * Old devicetree files for the qi,lb60 board did not have a /memory
	 * node. Hardcode the memory info here.
	 */
	if (!fdt_node_check_compatible(fdt, 0, "qi,lb60") &&
	    fdt_path_offset(fdt, "/memory") < 0)
		early_init_dt_add_memory_arch(0, SZ_32M);

	mips_machtype = (unsigned long)match_data;
	system_type = ingenic_get_system_type(mips_machtype);

	switch (mips_machtype) {
	case MACH_INGENIC_JZ4750:
	case MACH_INGENIC_JZ4755:
		ingenic_force_12M_ext(fdt, JZ4750_CGU_CPCCR_ECS);
		break;
	case MACH_INGENIC_JZ4760:
		ingenic_force_12M_ext(fdt, JZ4760_CGU_CPCCR_ECS);
		break;
	case MACH_INGENIC_A1:
		ingenic_a1_pick_flash((void *)fdt);
		break;
	case MACH_INGENIC_T40:
	case MACH_INGENIC_T41:
		ingenic_t41_set_phy_clock((void *)fdt);
		break;
	default:
		break;
	}

	return fdt;
}

static const struct of_device_id ingenic_of_match[] __initconst = {
	{ .compatible = "ingenic,jz4730", .data = (void *)MACH_INGENIC_JZ4730 },
	{ .compatible = "ingenic,jz4740", .data = (void *)MACH_INGENIC_JZ4740 },
	{ .compatible = "ingenic,jz4725b", .data = (void *)MACH_INGENIC_JZ4725B },
	{ .compatible = "ingenic,jz4750", .data = (void *)MACH_INGENIC_JZ4750 },
	{ .compatible = "ingenic,jz4755", .data = (void *)MACH_INGENIC_JZ4755 },
	{ .compatible = "ingenic,jz4760", .data = (void *)MACH_INGENIC_JZ4760 },
	{ .compatible = "ingenic,jz4760b", .data = (void *)MACH_INGENIC_JZ4760B },
	{ .compatible = "ingenic,jz4770", .data = (void *)MACH_INGENIC_JZ4770 },
	{ .compatible = "ingenic,jz4775", .data = (void *)MACH_INGENIC_JZ4775 },
	{ .compatible = "ingenic,jz4780", .data = (void *)MACH_INGENIC_JZ4780 },
	{ .compatible = "ingenic,x1000", .data = (void *)MACH_INGENIC_X1000 },
	{ .compatible = "ingenic,x1000e", .data = (void *)MACH_INGENIC_X1000E },
	{ .compatible = "ingenic,x1830", .data = (void *)MACH_INGENIC_X1830 },
	{ .compatible = "ingenic,t10", .data = (void *)MACH_INGENIC_T10 },
	{ .compatible = "ingenic,t20", .data = (void *)MACH_INGENIC_T20 },
	{ .compatible = "ingenic,t21", .data = (void *)MACH_INGENIC_T21 },
	{ .compatible = "ingenic,t23", .data = (void *)MACH_INGENIC_T23 },
	{ .compatible = "ingenic,t30", .data = (void *)MACH_INGENIC_T30 },
	{ .compatible = "ingenic,t31", .data = (void *)MACH_INGENIC_T31 },
	{ .compatible = "ingenic,t40", .data = (void *)MACH_INGENIC_T40 },
	{ .compatible = "ingenic,t41", .data = (void *)MACH_INGENIC_T41 },
	{ .compatible = "ingenic,x2000", .data = (void *)MACH_INGENIC_X2000 },
	{ .compatible = "ingenic,x2000e", .data = (void *)MACH_INGENIC_X2000E },
	{ .compatible = "ingenic,x2000h", .data = (void *)MACH_INGENIC_X2000H },
	{ .compatible = "ingenic,a1", .data = (void *)MACH_INGENIC_A1 },
	{ .compatible = "ingenic,x2100", .data = (void *)MACH_INGENIC_X2100 },
	{}
};

MIPS_MACHINE(ingenic) = {
	.matches = ingenic_of_match,
	.fixup_fdt = ingenic_fixup_fdt,
};

#define T23_TCU_BASE_PHYS	0x10002000
#define T23_CPM_CPPSR		0x34
#define T23_CPM_CPSPPR		0x38
#define T23_TCU_TSCR		0x3c
#define T23_WDT_TDR		0x00
#define T23_WDT_TCER		0x04
#define T23_WDT_TCNT		0x08
#define T23_WDT_TCSR		0x0c
#define T23_RECOVERY_SIG	0x001a1a
#define T23_REBOOT_SIG		0x003535

static void ingenic_t23_write_cppsr(const char *cmd)
{
	void __iomem *cpm = (void __iomem *)CKSEG1ADDR(INGENIC_CGU_BASE);
	u32 sig = (cmd && !strcmp(cmd, "recovery")) ?
		  T23_RECOVERY_SIG : T23_REBOOT_SIG;
	int retries = 1000;

	do {
		writel(0x5a5a, cpm + T23_CPM_CPSPPR);
		writel(sig, cpm + T23_CPM_CPPSR);
		writel(0x0, cpm + T23_CPM_CPSPPR);
		if (readl(cpm + T23_CPM_CPPSR) == sig)
			break;
		udelay(100);
	} while (--retries);
}

static int ingenic_t23_reboot_notify(struct notifier_block *nb,
				     unsigned long action, void *data)
{
	if (action == SYS_RESTART)
		ingenic_t23_write_cppsr(data);
	return NOTIFY_DONE;
}

static struct notifier_block ingenic_t23_reboot_nb = {
	.notifier_call = ingenic_t23_reboot_notify,
};

static void ingenic_t23_restart(char *command)
{
	void __iomem *tcu = (void __iomem *)CKSEG1ADDR(T23_TCU_BASE_PHYS);

	local_irq_disable();
	ingenic_t23_write_cppsr(command);

	writel(BIT(16), tcu + T23_TCU_TSCR);
	writel(0, tcu + T23_WDT_TCNT);
	writel(4, tcu + T23_WDT_TDR);
	writel((3 << 3) | BIT(1), tcu + T23_WDT_TCSR);
	writel(0, tcu + T23_WDT_TCER);
	writel(1, tcu + T23_WDT_TCER);
	mdelay(200);
	for (;;)
		__asm__(".set push;\n.set mips3;\nwait;\n.set pop;\n");
}

static void ingenic_wait_instr(void)
{
	__asm__(".set push;\n"
		".set mips3;\n"
		"wait;\n"
		".set pop;\n"
	);
}

static void ingenic_halt(void)
{
	for (;;)
		ingenic_wait_instr();
}

static int ingenic_pm_enter(suspend_state_t state)
{
	ingenic_wait_instr();

	return 0;
}

static const struct platform_suspend_ops ingenic_pm_ops = {
	.valid = suspend_valid_only_mem,
	.enter = ingenic_pm_enter,
};

static int __init ingenic_pm_init(void)
{
	if (boot_cpu_type() == CPU_XBURST) {
		if (IS_ENABLED(CONFIG_PM_SLEEP))
			suspend_set_ops(&ingenic_pm_ops);
		_machine_halt = ingenic_halt;
		if (ingenic_is_t_series()) {
			register_reboot_notifier(&ingenic_t23_reboot_nb);
			_machine_restart = ingenic_t23_restart;
		}
	}

	return 0;

}
late_initcall(ingenic_pm_init);

/*
 * Two kmalloc() objects in one cache line are two that DMA corrupts. The chips
 * differ in their secondary cache, so check what this one reports.
 */
static int __init ingenic_check_dma_align(void)
{
	unsigned int l1 = cpu_dcache_line_size();
	unsigned int l2 = cpu_scache_line_size();

	pr_info("DMA alignment %u bytes, cache lines: L1 %u, L2 %u%s\n",
		ARCH_DMA_MINALIGN, l1, l2, l2 ? "" : " (not detected)");
	WARN(max(l1, l2) > ARCH_DMA_MINALIGN,
	     "cache lines are longer than the DMA alignment, memory will be corrupted: raise CONFIG_INGENIC_DMA_ALIGN_SHIFT\n");

	return 0;
}
arch_initcall(ingenic_check_dma_align);
