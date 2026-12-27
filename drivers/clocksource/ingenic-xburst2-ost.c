// SPDX-License-Identifier: GPL-2.0
/*
 * Operating system timers of Ingenic SoCs with XBurst2 cores: a 64-bit
 * counter that the cores share, and an event timer in each of them
 */

#include <linux/clk.h>
#include <linux/clockchips.h>
#include <linux/clocksource.h>
#include <linux/cpu.h>
#include <linux/cpuhotplug.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/percpu.h>
#include <linux/sched_clock.h>

/* Shared counter */
#define OST_G_CCR	0x00
#define OST_G_ER	0x04
#define OST_G_CR	0x08
#define OST_G_CNTH	0x0c
#define OST_G_CNTL	0x10

/* Event timer, one per core */
#define OST_CORE	0x100
#define OST_CCR		0x00
#define OST_ER		0x04
#define OST_CR		0x08
#define OST_FR		0x0c
#define OST_MR		0x10
#define OST_DFR		0x14

static void __iomem *ost_global, *ost_core;
static unsigned long ost_rate;
static int ost_irq;
static DEFINE_PER_CPU(struct clock_event_device, ost_event);

static void __iomem *ost_this_core(void)
{
	return ost_core + smp_processor_id() * OST_CORE;
}

static u64 notrace ost_read(void)
{
	u32 hi, lo, again = readl_relaxed(ost_global + OST_G_CNTH);

	do {
		hi = again;
		lo = readl_relaxed(ost_global + OST_G_CNTL);
		again = readl_relaxed(ost_global + OST_G_CNTH);
	} while (hi != again);

	return (u64)hi << 32 | lo;
}

static u64 ost_clocksource_read(struct clocksource *cs)
{
	return ost_read();
}

static struct clocksource ost_clocksource = {
	.name	= "ingenic-ost",
	.rating	= 400,
	.read	= ost_clocksource_read,
	.mask	= CLOCKSOURCE_MASK(64),
	.flags	= CLOCK_SOURCE_IS_CONTINUOUS,
};

static int ost_shutdown(struct clock_event_device *evt)
{
	writel(0, ost_this_core() + OST_ER);
	writel(0, ost_this_core() + OST_FR);

	return 0;
}

static int ost_set_next_event(unsigned long delta,
			      struct clock_event_device *evt)
{
	void __iomem *base = ost_this_core();

	writel(0, base + OST_ER);
	writel(0, base + OST_FR);
	writel(delta, base + OST_DFR);
	writel(1, base + OST_CR);
	writel(1, base + OST_ER);

	return 0;
}

static irqreturn_t ost_interrupt(int irq, void *dev_id)
{
	struct clock_event_device *evt = this_cpu_ptr(&ost_event);

	if (!readl(ost_this_core() + OST_FR))
		return IRQ_HANDLED;

	ost_shutdown(evt);
	evt->event_handler(evt);

	return IRQ_HANDLED;
}

static int ost_starting_cpu(unsigned int cpu)
{
	struct clock_event_device *evt = per_cpu_ptr(&ost_event, cpu);
	void __iomem *base = ost_this_core();

	writel(0, base + OST_ER);
	writel(0, base + OST_CCR);
	writel(1, base + OST_CR);
	writel(0, base + OST_FR);
	writel(0, base + OST_MR);

	evt->name = "ingenic-ost";
	evt->features = CLOCK_EVT_FEAT_ONESHOT;
	evt->rating = 400;
	evt->irq = ost_irq;
	evt->cpumask = cpumask_of(cpu);
	evt->set_next_event = ost_set_next_event;
	evt->set_state_shutdown = ost_shutdown;
	evt->set_state_oneshot_stopped = ost_shutdown;
	clockevents_config_and_register(evt, ost_rate, 0xf, 0xffffffff);

	return 0;
}

static int __init ost_init(struct device_node *np)
{
	struct clk *clk;
	int err;

	clk = of_clk_get(np, 0);
	if (IS_ERR(clk))
		return PTR_ERR(clk);

	err = clk_prepare_enable(clk);
	if (err)
		goto err_put;
	ost_rate = clk_get_rate(clk);

	err = -ENXIO;
	ost_global = of_iomap(np, 0);
	ost_core = of_iomap(np, 1);
	ost_irq = irq_of_parse_and_map(np, 0);
	if (!ost_global || !ost_core || !ost_irq)
		goto err_disable;

	err = request_irq(ost_irq, ost_interrupt,
			  IRQF_PERCPU | IRQF_TIMER, "ingenic-ost", NULL);
	if (err)
		goto err_disable;

	writel(0, ost_global + OST_G_ER);
	writel(0, ost_global + OST_G_CCR);
	writel(1, ost_global + OST_G_CR);
	writel(1, ost_global + OST_G_ER);

	err = clocksource_register_hz(&ost_clocksource, ost_rate);
	if (err)
		goto err_irq;
	sched_clock_register(ost_read, 64, ost_rate);

	return cpuhp_setup_state(CPUHP_AP_INGENIC_OST_STARTING,
				 "clockevents/ingenic/ost:starting",
				 ost_starting_cpu, NULL);

err_irq:
	free_irq(ost_irq, NULL);
err_disable:
	clk_disable_unprepare(clk);
err_put:
	clk_put(clk);
	return err;
}
TIMER_OF_DECLARE(a1_ost, "ingenic,a1-ost", ost_init);
