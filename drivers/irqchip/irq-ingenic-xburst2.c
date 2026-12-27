// SPDX-License-Identifier: GPL-2.0
/*
 * Interrupt controller of Ingenic SoCs with XBurst2 cores
 *
 * The 64 interrupt lines are shared; every core has its own mask and pending
 * registers for them.
 */

#include <linux/bitops.h>
#include <linux/cpumask.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/irqchip.h>
#include <linux/irqchip/chained_irq.h>
#include <linux/irqdomain.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/slab.h>
#include <linux/spinlock.h>

#define INTC_IMR	0x04
#define INTC_IMSR	0x08	/* mask */
#define INTC_IMCR	0x0c	/* unmask */
#define INTC_IPR	0x10
#define INTC_BANK	0x20
#define INTC_CORE	0x100

#define INTC_NR_BANKS	2
#define INTC_NR_IRQS	(INTC_NR_BANKS * 32)

struct xburst2_intc {
	void __iomem *base;
	struct irq_domain *domain;
	raw_spinlock_t lock;
	u8 cpu[INTC_NR_IRQS];
	DECLARE_BITMAP(unmasked, INTC_NR_IRQS);
};

static void __iomem *intc_reg(struct xburst2_intc *intc, unsigned int cpu,
			      irq_hw_number_t hwirq, unsigned int reg)
{
	return intc->base + cpu * INTC_CORE + hwirq / 32 * INTC_BANK + reg;
}

static void xburst2_irq_mask(struct irq_data *d)
{
	struct xburst2_intc *intc = irq_data_get_irq_chip_data(d);
	unsigned long flags;

	raw_spin_lock_irqsave(&intc->lock, flags);
	__clear_bit(d->hwirq, intc->unmasked);
	writel(BIT(d->hwirq % 32),
	       intc_reg(intc, intc->cpu[d->hwirq], d->hwirq, INTC_IMSR));
	raw_spin_unlock_irqrestore(&intc->lock, flags);
}

static void xburst2_irq_unmask(struct irq_data *d)
{
	struct xburst2_intc *intc = irq_data_get_irq_chip_data(d);
	unsigned long flags;

	raw_spin_lock_irqsave(&intc->lock, flags);
	__set_bit(d->hwirq, intc->unmasked);
	writel(BIT(d->hwirq % 32),
	       intc_reg(intc, intc->cpu[d->hwirq], d->hwirq, INTC_IMCR));
	raw_spin_unlock_irqrestore(&intc->lock, flags);
}

static int xburst2_irq_set_affinity(struct irq_data *d,
				    const struct cpumask *dest, bool force)
{
	struct xburst2_intc *intc = irq_data_get_irq_chip_data(d);
	unsigned int cpu = cpumask_any_and(dest, cpu_online_mask);
	unsigned long flags;

	if (cpu >= nr_cpu_ids)
		return -EINVAL;

	raw_spin_lock_irqsave(&intc->lock, flags);
	writel(BIT(d->hwirq % 32),
	       intc_reg(intc, intc->cpu[d->hwirq], d->hwirq, INTC_IMSR));
	intc->cpu[d->hwirq] = cpu;
	if (test_bit(d->hwirq, intc->unmasked))
		writel(BIT(d->hwirq % 32),
		       intc_reg(intc, cpu, d->hwirq, INTC_IMCR));
	raw_spin_unlock_irqrestore(&intc->lock, flags);

	irq_data_update_effective_affinity(d, cpumask_of(cpu));

	return IRQ_SET_MASK_OK;
}

static struct irq_chip xburst2_irq_chip = {
	.name			= "XBurst2 INTC",
	.irq_mask		= xburst2_irq_mask,
	.irq_unmask		= xburst2_irq_unmask,
	.irq_set_affinity	= xburst2_irq_set_affinity,
	.flags			= IRQCHIP_SKIP_SET_WAKE | IRQCHIP_MASK_ON_SUSPEND,
};

static void xburst2_intc_cascade(struct irq_desc *desc)
{
	struct xburst2_intc *intc = irq_desc_get_handler_data(desc);
	struct irq_chip *chip = irq_desc_get_chip(desc);
	unsigned int bank, cpu = smp_processor_id();
	unsigned long pending;
	unsigned int bit;

	chained_irq_enter(chip, desc);

	for (bank = 0; bank < INTC_NR_BANKS; bank++) {
		pending = readl(intc_reg(intc, cpu, bank * 32, INTC_IPR));
		for_each_set_bit(bit, &pending, 32)
			generic_handle_domain_irq(intc->domain, bank * 32 + bit);
	}

	chained_irq_exit(chip, desc);
}

static int xburst2_intc_map(struct irq_domain *domain, unsigned int virq,
			    irq_hw_number_t hwirq)
{
	irq_domain_set_info(domain, virq, hwirq, &xburst2_irq_chip,
			    domain->host_data, handle_level_irq, NULL, NULL);
	irq_set_status_flags(virq, IRQ_LEVEL);
	irqd_set_single_target(irq_get_irq_data(virq));
	irq_set_probe(virq);

	return 0;
}

static const struct irq_domain_ops xburst2_intc_ops = {
	.map	= xburst2_intc_map,
	.xlate	= irq_domain_xlate_onecell,
};

static int __init xburst2_intc_of_init(struct device_node *node,
				       struct device_node *parent)
{
	struct xburst2_intc *intc;
	unsigned int cpu, bank;
	int parent_irq;

	intc = kzalloc_obj(*intc);
	if (!intc)
		return -ENOMEM;

	raw_spin_lock_init(&intc->lock);

	parent_irq = irq_of_parse_and_map(node, 0);
	if (!parent_irq)
		goto err_free;

	intc->base = of_iomap(node, 0);
	if (!intc->base)
		goto err_free;

	for (cpu = 0; cpu < num_possible_cpus(); cpu++)
		for (bank = 0; bank < INTC_NR_BANKS; bank++)
			writel(~0, intc_reg(intc, cpu, bank * 32, INTC_IMSR));

	intc->domain = irq_domain_create_linear(of_fwnode_handle(node),
						INTC_NR_IRQS,
						&xburst2_intc_ops, intc);
	if (!intc->domain)
		goto err_unmap;

	irq_set_chained_handler_and_data(parent_irq, xburst2_intc_cascade, intc);

	return 0;

err_unmap:
	iounmap(intc->base);
err_free:
	kfree(intc);
	return -EINVAL;
}
IRQCHIP_DECLARE(a1_intc, "ingenic,a1-intc", xburst2_intc_of_init);
