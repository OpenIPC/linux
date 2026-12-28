/*
 * mxu-v2-ex.obj turns on MXU2 (COP2) for a task when the fuses allow it, and
 * never checks that the core has the unit. On the T23N cameras measured it is
 * absent: Config1.C2 is clear on both, and on the one where it was tried,
 * Status.CU2 does not hold a 1. The object then runs a COP2 instruction in
 * kernel mode to load the registers, so one MXU2 instruction in any program,
 * root or not, takes the camera down.
 *
 * When CU2 does not stick, take the trap first and send SIGILL. Try it only
 * after the object's own device_initcall: on the T23 that writes a key to
 * 0x12221010, and it is not known whether the key enables the unit on some
 * other grade.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 2 as published
 * by the Free Software Foundation.
 */
#include <linux/init.h>
#include <linux/irqflags.h>
#include <linux/notifier.h>
#include <linux/printk.h>
#include <linux/sched.h>
#include <asm/cop2.h>
#include <asm/hazards.h>
#include <asm/mipsregs.h>

static int mxu2_absent_call(struct notifier_block *nb, unsigned long action,
			    void *data)
{
	if (action != CU2_EXCEPTION)
		return NOTIFY_DONE;

	force_sig(SIGILL, current);
	return NOTIFY_STOP;
}

static int __init mxu2_absent_init(void)
{
	unsigned long flags;
	unsigned int old, new;

	local_irq_save(flags);
	old = read_c0_status();
	write_c0_status(old | ST0_CU2);
	back_to_back_c0_hazard();
	new = read_c0_status();
	write_c0_status(old);
	back_to_back_c0_hazard();
	local_irq_restore(flags);

	if (new & ST0_CU2)
		return 0;

	pr_info("MXU2: no such unit in this core\n");
	/* Above the object's 0, so that it never sees the trap. */
	return cu2_notifier(mxu2_absent_call, 1);
}
late_initcall(mxu2_absent_init);
