/*
 * Novatek CA9 Motherboard Support
 */
#include <asm/mach/arch.h>
#include <asm/mach/map.h>
#include <linux/pm.h>
#include "core.h"

static const char * const ca9_dt_match[] __initconst = {
	"nvt,ca9",
	"novatek,ca9",
	NULL,
};

static const char * const ca53_dt_match[] __initconst = {
	"nvt,ca53",
	NULL,
};

static const char * const ca73_dt_match[] __initconst = {
	"nvt,ca73",
	NULL,
};

static void __init v2m_dt_map_io(void)
{
#ifdef CONFIG_DEBUG_LL
	debug_ll_io_init();
#endif
	pm_power_off = nvt_machine_power_off;
}

DT_MACHINE_START(NVT72668_DT, "Novatek Cortex-A9")
	.dt_compat	= ca9_dt_match,
	.l2c_aux_val	= 0x00400000,
	.l2c_aux_mask	= 0xfe0fffff,
	.smp		= smp_ops(nvt_ca9_smp_ops),
MACHINE_END

DT_MACHINE_START(NVT72673_DT, "Novatek Cortex-A53")
	.dt_compat	= ca53_dt_match,
	.smp		= smp_ops(nvt_ca53_smp_ops),
	.map_io		= v2m_dt_map_io,
	.restart    = nvt_machine_restart,
MACHINE_END

DT_MACHINE_START(NVT72675_DT, "Novatek Cortex-A73")
	.dt_compat	= ca73_dt_match,
	.smp		= smp_ops(nvt_ca53_smp_ops),
	.map_io		= v2m_dt_map_io,
	.restart    = nvt_machine_restart,
MACHINE_END
