// SPDX-License-Identifier: GPL-2.0
/*
 * SMP support for Ingenic SoCs with two XBurst2 cores
 */

#include <linux/atomic.h>
#include <linux/gfp.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/of_address.h>
#include <linux/percpu.h>
#include <linux/sched/task_stack.h>
#include <linux/smp.h>

#include <asm/cacheflush.h>
#include <asm/io.h>
#include <asm/mipsregs.h>
#include <asm/processor.h>
#include <asm/smp-ops.h>

/* Core control unit */
#define CCU_CSRR	0x040	/* a set bit holds the core in reset */
#define CCU_PIMR	0x120	/* peripheral interrupts, one bit per core */
#define CCU_MIMR	0x160	/* mailbox interrupts */
#define CCU_OIMR	0x1a0	/* timer interrupts */
#define CCU_RER		0xf00	/* reset entry */
#define CCU_MBR(cpu)	(0x1000 + (cpu) * 4)

#define XBURST2_CORES	2
#define XBURST2_IPI_IRQ	(MIPS_CPU_IRQ_BASE + 3)

extern const char xburst2_secondary_entry[], xburst2_secondary_entry_end[];

unsigned long xburst2_boot_sp, xburst2_boot_gp;

static void __iomem *ccu;
static DEFINE_PER_CPU(atomic_t, ipi_actions);

static void ccu_set_bits(unsigned int reg, u32 bits)
{
	writel(readl(ccu + reg) | bits, ccu + reg);
}

static irqreturn_t xburst2_ipi_interrupt(int irq, void *dev_id)
{
	unsigned int action;

	writel(0, ccu + CCU_MBR(smp_processor_id()));
	/* The mailbox has to be empty before the actions are taken */
	readl(ccu + CCU_MBR(smp_processor_id()));
	action = atomic_xchg(this_cpu_ptr(&ipi_actions), 0);

	if (action & SMP_RESCHEDULE_YOURSELF)
		scheduler_ipi();
	if (action & SMP_CALL_FUNCTION)
		generic_smp_call_function_interrupt();

	return IRQ_HANDLED;
}

static void xburst2_send_ipi_single(int cpu, unsigned int action)
{
	atomic_or(action, per_cpu_ptr(&ipi_actions, cpu));
	/* writel() orders the action before the mailbox */
	writel(1, ccu + CCU_MBR(cpu));
}

static void xburst2_send_ipi_mask(const struct cpumask *mask,
				  unsigned int action)
{
	unsigned int cpu;

	for_each_cpu(cpu, mask)
		xburst2_send_ipi_single(cpu, action);
}

static void xburst2_init_secondary(void)
{
	u32 self = BIT(smp_processor_id());

	writel(0, ccu + CCU_MBR(smp_processor_id()));
	ccu_set_bits(CCU_MIMR, self);
	ccu_set_bits(CCU_PIMR, self);
	ccu_set_bits(CCU_OIMR, self);

	change_c0_status(ST0_IM, STATUSF_IP2 | STATUSF_IP3 | STATUSF_IP4);
}

static void xburst2_smp_finish(void)
{
	local_irq_enable();
}

static int xburst2_boot_secondary(int cpu, struct task_struct *idle)
{
	u32 reset = readl(ccu + CCU_CSRR);

	xburst2_boot_sp = __KSTK_TOS(idle);
	xburst2_boot_gp = (unsigned long)task_thread_info(idle);
	/* The core reads both before its caches are coherent */
	dma_cache_wback((unsigned long)&xburst2_boot_sp, sizeof(xburst2_boot_sp));
	dma_cache_wback((unsigned long)&xburst2_boot_gp, sizeof(xburst2_boot_gp));

	writel(reset | BIT(cpu), ccu + CCU_CSRR);
	readl(ccu + CCU_CSRR);
	writel(reset & ~BIT(cpu), ccu + CCU_CSRR);

	return 0;
}

static void __init xburst2_smp_setup(void)
{
	unsigned int cpu;

	/* No mailbox interrupts yet, and all cores but this one in reset */
	writel(0, ccu + CCU_MIMR);
	writel(GENMASK(15, 1), ccu + CCU_CSRR);

	for (cpu = 0; cpu < min(XBURST2_CORES, NR_CPUS); cpu++) {
		set_cpu_possible(cpu, true);
		set_cpu_present(cpu, true);
		__cpu_number_map[cpu] = cpu;
		__cpu_logical_map[cpu] = cpu;
		cpu_set_core(&cpu_data[cpu], cpu);
	}
}

static void __init xburst2_prepare_cpus(unsigned int max_cpus)
{
	size_t size = xburst2_secondary_entry_end - xburst2_secondary_entry;
	unsigned long entry;

	if (max_cpus <= 1)
		return;

	entry = __get_free_page(GFP_KERNEL);
	if (!entry)
		panic("No memory for the secondary core's entry");
	memcpy((void *)entry, xburst2_secondary_entry, size);
	dma_cache_wback_inv(entry, PAGE_SIZE);
	writel(entry, ccu + CCU_RER);

	if (request_irq(XBURST2_IPI_IRQ, xburst2_ipi_interrupt,
			IRQF_PERCPU | IRQF_NO_SUSPEND | IRQF_NO_THREAD,
			"ipi", NULL))
		panic("Can't request the IPI interrupt");

	writel(0, ccu + CCU_MBR(0));
	ccu_set_bits(CCU_MIMR, BIT(0));
}

static const struct plat_smp_ops xburst2_smp_ops = {
	.send_ipi_single	= xburst2_send_ipi_single,
	.send_ipi_mask		= xburst2_send_ipi_mask,
	.init_secondary		= xburst2_init_secondary,
	.smp_finish		= xburst2_smp_finish,
	.boot_secondary		= xburst2_boot_secondary,
	.smp_setup		= xburst2_smp_setup,
	.prepare_cpus		= xburst2_prepare_cpus,
};

int __init register_xburst2_smp_ops(void)
{
	struct device_node *np;
	struct resource res;
	int err;

	np = of_find_compatible_node(NULL, NULL, "ingenic,xburst2-ccu");
	if (!np)
		return -ENODEV;

	err = of_address_to_resource(np, 0, &res);
	of_node_put(np);
	if (err)
		return err;

	/* Too early for ioremap() beyond the fixed uncached segment */
	ccu = (void __iomem *)CKSEG1ADDR(res.start);
	register_smp_ops(&xburst2_smp_ops);

	return 0;
}
