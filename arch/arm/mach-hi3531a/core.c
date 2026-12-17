#include <linux/init.h>
#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/amba/bus.h>
#include <linux/amba/clcd.h>
#include <linux/clocksource.h>
#include <linux/clockchips.h>
#include <linux/cnt32_to_63.h>
#include <linux/io.h>

#include <linux/clkdev.h>
#include <asm/system.h>
#include <asm/irq.h>
#include <asm/hardware/arm_timer.h>
#include <asm/mach-types.h>

#include <asm/mach/arch.h>
#include <asm/mach/flash.h>
#include <asm/mach/irq.h>
#include <asm/mach/time.h>
#include <asm/mach/map.h>
#include <asm/sched_clock.h>
#include <mach/hardware.h>
#include <mach/early-debug.h>
#include <mach/irqs.h>
#include <linux/irqchip/arm-gic.h>
#include "mach/clock.h"

#include <linux/bootmem.h>
#include <linux/delay.h>
#include <asm/smp_twd.h>
#include <linux/memblock.h>
#include <linux/tags.h>
#include <mach/platform.h>

#include <asm/cacheflush.h>
#include "platsmp.h"
#include <linux/memblock.h>
#include <linux/ioport.h>
#include <linux/platform_device.h>
#include <linux/pstore_ram.h>

void __iomem *hi3531a_gic_cpu_base_addr = IOMEM(CFG_GIC_CPU_BASE);

unsigned long long hi_sched_clock(void)
{
	return sched_clock();
}
EXPORT_SYMBOL(hi_sched_clock);

/*****************************************************************************/

void __init hi3531a_gic_init_irq(void)
{
	edb_trace();

#ifndef CONFIG_LOCAL_TIMERS
	gic_init(0, HISI_GIC_IRQ_START, IOMEM(CFG_GIC_DIST_BASE),
			IOMEM(CFG_GIC_CPU_BASE));
#else
	/*
	 * git initialed include Local timer.
	 * IRQ_LOCALTIMER is settled IRQ number for local timer interrupt.
	 * It is set to 29 by ARM.
	 */
	gic_init(0, HISI_GIC_IRQ_START, IOMEM(CFG_GIC_DIST_BASE),
			IOMEM(CFG_GIC_CPU_BASE));
#endif
}

/*****************************************************************************/

static struct map_desc hi3531a_io_desc[] __initdata = {
	/* hi3531a_IOCH1 */
	{
		.virtual	= HI3531A_IOCH1_VIRT,
		.pfn		= __phys_to_pfn(HI3531A_IOCH1_PHYS),
		.length		= HI3531A_IOCH1_SIZE,
		.type		= MT_DEVICE
	},
	/* hi3531a_IOCH2 */
	{
		.virtual	= HI3531A_IOCH2_VIRT,
		.pfn		= __phys_to_pfn(HI3531A_IOCH2_PHYS),
		.length		= HI3531A_IOCH2_SIZE,
		.type		= MT_DEVICE
	},
	/* hi3531a_IOCH3 */
	{
		.virtual	= HI3531A_IOCH3_VIRT,
		.pfn		= __phys_to_pfn(HI3531A_IOCH3_PHYS),
		.length		= HI3531A_IOCH3_SIZE,
		.type		= MT_DEVICE
	},
	/* hi3531a_IOCH4 */
	{
		.virtual	= HI3531A_IOCH4_VIRT,
		.pfn		= __phys_to_pfn(HI3531A_IOCH4_PHYS),
		.length		= HI3531A_IOCH4_SIZE,
		.type		= MT_DEVICE
	},
};

/*****************************************************************************/

void __init hi3531a_map_io(void)
{
	int i;

	iotable_init(hi3531a_io_desc, ARRAY_SIZE(hi3531a_io_desc));

	edb_trace();
	for (i = 0; i < ARRAY_SIZE(hi3531a_io_desc); i++) {
		edb_putstr(" V: ");	edb_puthex(hi3531a_io_desc[i].virtual);
		edb_putstr(" P: ");	edb_puthex(hi3531a_io_desc[i].pfn);
		edb_putstr(" S: ");	edb_puthex(hi3531a_io_desc[i].length);
		edb_putstr(" T: ");	edb_putul(hi3531a_io_desc[i].type);
		edb_putstr("\n");
	}

	edb_trace();
}
/*****************************************************************************/

#define HIL_AMBADEV_NAME(name) hil_ambadevice_##name

#define HIL_AMBA_DEVICE(name, busid, base, platdata)		\
static struct amba_device HIL_AMBADEV_NAME(name) =		\
{								\
	.dev		= {					\
		.coherent_dma_mask = ~0,			\
		.init_name = busid,				\
		.platform_data = platdata,			\
	},							\
	.res		= {					\
		.start	= base##_REG_BASE,			\
		.end	= base##_REG_BASE + 0x10000 - 1,	\
		.flags	= IORESOURCE_IO,			\
	},							\
	.dma_mask	= ~0,					\
	.irq		= { INTNR_##base, INTNR_##base }	\
}

HIL_AMBA_DEVICE(uart0, "uart:0", UART0, NULL);
HIL_AMBA_DEVICE(uart1, "uart:1", UART1, NULL);
HIL_AMBA_DEVICE(uart2, "uart:2", UART2, NULL);
HIL_AMBA_DEVICE(uart3, "uart:3", UART3, NULL);

static struct amba_device *amba_devs[] __initdata = {
	&HIL_AMBADEV_NAME(uart0),
	&HIL_AMBADEV_NAME(uart1),
	&HIL_AMBADEV_NAME(uart2),
	&HIL_AMBADEV_NAME(uart3),
};

/*****************************************************************************/
/*
 * These are fixed clocks.
 */
static struct clk uart_clk = {
	.rate = 24000000,
};
static struct clk sp804_clk = {
	.rate = 12500000,
};

static struct clk_lookup lookups[] = {
	{ /* UART0 */
		.dev_id		= "uart:0",
		.clk		= &uart_clk,
	},
	{ /* UART1 */
		.dev_id		= "uart:1",
		.clk		= &uart_clk,
	},
	{ /* UART2 */
		.dev_id		= "uart:2",
		.clk		= &uart_clk,
	},
	{ /* UART3 */
		.dev_id		= "uart:3",
		.clk		= &uart_clk,
	},
	{ /* SP804 timers */
		.dev_id		= "sp804",
		.clk		= &sp804_clk,
	},
};
/*****************************************************************************/

/*
 * What the device-tree kernels of OpenIPC put in /reserved-memory, made here
 * since this kernel has no device tree. OpenIPC's U-Boot counts boot attempts
 * in the word at DRAM + 0x1f20000 (CONFIG_SYS_BOOTCOUNT_ADDR) and falls into
 * failsafe past bootlimit; the firmware's openipc-failsafe clears it once a
 * boot is healthy. Kept out of the kernel's allocator, and named "bootcount"
 * in /proc/iomem for bootcount-clear to find.
 *
 * Below it, 128K of pstore/ramoops: the failed boot's log, kept across the
 * warm reset that ends it, for failsafe-rescue and the crash report to read
 * back. Both come out of the kernel's own memory, below the MMZ, which
 * load_hisilicon starts at base+osmem with osmem >= 32M, and below U-Boot's
 * load address (DRAM + 0x2000000): the cameras' layout (gk7205v200,
 * hi3516ev200). This kernel's ramoops has no pmsg zone: a 32K console record
 * and six 16K oops records.
 */
#define OPENIPC_KEEP_OFFSET	0x1f00000
#define OPENIPC_RAMOOPS_SIZE	0x20000
#define OPENIPC_BOOTCOUNT_OFFSET	0x1f20000
#define OPENIPC_KEEP_SIZE	(OPENIPC_BOOTCOUNT_OFFSET + 0x1000 - OPENIPC_KEEP_OFFSET)

static int openipc_keep_ok __initdata;

static void __init openipc_keep_reserve(void)
{
	phys_addr_t base = PHYS_OFFSET + OPENIPC_KEEP_OFFSET;

	/* mem= below it, or something else has it: leave it alone */
	if (!memblock_is_region_memory(base, OPENIPC_KEEP_SIZE) ||
	    memblock_is_region_reserved(base, OPENIPC_KEEP_SIZE))
		return;
	memblock_reserve(base, OPENIPC_KEEP_SIZE);
	openipc_keep_ok = 1;
}

static struct resource openipc_bootcount_res = {
	.name	= "bootcount",
	.flags	= IORESOURCE_MEM,
};

static struct ramoops_platform_data openipc_ramoops_data = {
	.mem_size	= OPENIPC_RAMOOPS_SIZE,
	.record_size	= 0x4000,
	.console_size	= 0x8000,
	.dump_oops	= 1,
};

static struct platform_device openipc_ramoops = {
	.name	= "ramoops",
	.id	= -1,
	.dev	= {
		.platform_data	= &openipc_ramoops_data,
	},
};

static int __init openipc_keep_init(void)
{
	if (!openipc_keep_ok)
		return 0;
	/* set here: PHYS_OFFSET need not be a constant */
	openipc_bootcount_res.start = PHYS_OFFSET + OPENIPC_BOOTCOUNT_OFFSET;
	openipc_bootcount_res.end = openipc_bootcount_res.start + 0x1000 - 1;
	insert_resource(&iomem_resource, &openipc_bootcount_res);
	openipc_ramoops_data.mem_address = PHYS_OFFSET + OPENIPC_KEEP_OFFSET;
	platform_device_register(&openipc_ramoops);
	return 0;
}
arch_initcall(openipc_keep_init);

static void __init hi3531a_reserve(void)
{
	openipc_keep_reserve();
}
/*****************************************************************************/

void __init hi3531a_init(void)
{
	unsigned long i;

	edb_trace();

	for (i = 0; i < ARRAY_SIZE(amba_devs); i++) {
		edb_trace();
		amba_device_register(amba_devs[i], &iomem_resource);
	}
}
/*****************************************************************************/

static void __init hi3531a_init_early(void)
{
	unsigned int regval;

	/* hi3531a ASIC uart use xtal osc clk 24M */
	regval = readl(__io_address(CRG_REG_BASE + REG_UART_CRG));
	regval &= ~UART_CLK_SEL_MASK;
	regval |= UART_CLK_SEL(UART_CLK_24M);
	writel(regval, __io_address(CRG_REG_BASE + REG_UART_CRG));

	sp804_clk.rate = get_bus_clk() / 4;

	clkdev_add_table(lookups, ARRAY_SIZE(lookups));

	/*
	 * 1. enable L1 prefetch                       [2]
	 * 4. enable allocation in one cache way only. [8]
	 */
	asm volatile (
	"	mrc	p15, 0, r0, c1, c0, 1\n"
	"	orr	r0, r0, #0x104\n"
	"	mcr	p15, 0, r0, c1, c0, 1\n"
	  :
	  :
	  : "r0", "cc");

	edb_trace();
}
/*****************************************************************************/

void hi3531a_restart(char mode, const char *cmd)
{
	writel(~0, __io_address(SYS_CTRL_BASE + REG_SC_SYSRES));
}
/*****************************************************************************/
extern void __init hi3531a_timer_init(void);

MACHINE_START(HI3531A, "bigfish")
	.atag_offset  = 0x100,
	.map_io       = hi3531a_map_io,
	.init_early   = hi3531a_init_early,
	.init_irq     = hi3531a_gic_init_irq,
	.init_time    = hi3531a_timer_init,
	.init_machine = hi3531a_init,
	.smp          = smp_ops(hi3531a_smp_ops),
	.reserve      = hi3531a_reserve,
	.restart      = hi3531a_restart,
MACHINE_END
