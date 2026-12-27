/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Reset entry of the secondary XBurst2 cores
 */

#include <asm/asm.h>
#include <asm/asmmacro.h>
#include <asm/mipsregs.h>
#include <asm/regdef.h>

	.text
	.set	push
	.set	noreorder

/* Copied to a page of its own, so only absolute addresses in here */
LEAF(xburst2_secondary_entry)
	/* As the vendor kernel does: the IFU small buffer off */
	mfc0	t0, CP0_CONFIG, 7
	ori	t0, 7 << 3
	mtc0	t0, CP0_CONFIG, 7

	mfc0	t0, CP0_CONFIG
	li	t1, ~CONF_CM_CMASK
	and	t0, t1
	ori	t0, CONF_CM_CACHABLE_NONCOHERENT
	mtc0	t0, CP0_CONFIG
	ehb

	li	t0, CAUSEF_DC
	mtc0	t0, CP0_CAUSE
	li	t0, ST0_CU0
	mtc0	t0, CP0_STATUS
	ehb

	PTR_LA	t0, xburst2_boot_sp
	lw	sp, 0(t0)
	PTR_LA	t0, xburst2_boot_gp
	lw	gp, 0(t0)
	PTR_LA	t0, smp_bootstrap
	jr	t0
	 nop
EXPORT(xburst2_secondary_entry_end)
	END(xburst2_secondary_entry)

	.set	pop
