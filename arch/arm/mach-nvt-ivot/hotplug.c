/**
    To handle NVT cpu hotplug function
    @file       hotplug.c
    @ingroup
    @note
    Copyright   Novatek Microelectronics Corp. 2023.  All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/smp.h>
#include <asm/cp15.h>
#include <asm/smp_plat.h>
#include "plat/hardware.h"
#include "common.h"

#ifdef CONFIG_PM

#if defined(CONFIG_NVT_IVOT_PLAT_NS02501)
static inline void nvt_nonboot_core_suspend(void)
{
    asm volatile (
        "stmfd   sp!, {r0-r6, lr} \n"
        "ldr     r5, =%c0 \n"
		"ldr	 r4, [r5, #0xd0]\n"
		"cmp	 r4, #0\n"
		"beq	 PD3_LABEL\n"
		"ldr     r5, =%c1 \n"
        "add     r5, r5, #8 \n"
        "mov     r4, sp \n"
        "str     r4, [r5] \n"
        "mov     r0, #4 \n"
        "add     r6, r5, #0x6C \n"
        "blx     r6 \n"
        "ldr     r5, =%c1 \n"
        "add     r5, r5, #8 \n"
        "ldr     r4, [r5] \n"
        "mov     sp, r4 \n"
		"PD3_LABEL: \n"
        "ldmia   sp!, {r0-r6, lr} \n"
        :
        : "i"(NVT_CG_BASE_VIRT), "i"(NVT_IPE_SRAM_BASE_VIRT)
		:
    );
}
#endif
#endif

static inline void cpu_enter_lowpower(void)
{
	unsigned int v;

	asm volatile(
	"	mcr	p15, 0, %1, c7, c5, 0\n"
	"	dsb\n"
	/*
	 * Turn off coherency
	 */
	"	mrc	p15, 0, %0, c1, c0, 1\n"
	"	bic	%0, %0, #0x20\n"
	"	mcr	p15, 0, %0, c1, c0, 1\n"
	"	mrc	p15, 0, %0, c1, c0, 0\n"
	"	bic	%0, %0, %2\n"
	"	mcr	p15, 0, %0, c1, c0, 0\n"
	: "=&r" (v)
	: "r" (0), "Ir" (CR_C)
	: "cc", "memory");
}

static inline void cpu_leave_lowpower(void)
{
	unsigned int v;

	asm volatile("mrc	p15, 0, %0, c1, c0, 0\n"
	"	orr	%0, %0, %1\n"
	"	mcr	p15, 0, %0, c1, c0, 0\n"
	"	mrc	p15, 0, %0, c1, c0, 1\n"
	"	orr	%0, %0, #0x20\n"
	"	mcr	p15, 0, %0, c1, c0, 1\n"
	: "=&r" (v)
	: "Ir" (CR_C)
	: "cc");
}

static inline void platform_do_lowpower(unsigned int cpu, int *spurious)
{
	for (;;) {
		wfi();

		if (nvt_pen_release == cpu) {
			/*
			 * OK, proper wakeup, we're done
			 */
			break;
		}

		/*
		 * Getting here, means that we have come out of WFI without
		 * having been woken up - this shouldn't happen
		 *
		 * Just note it happening - when we're woken, we can report
		 * its occurrence.
		 */
		(*spurious)++;
	}
}

/*
 * platform-specific code to shutdown a CPU
 *
 * Called with IRQs disabled
 */
void nvt_cpu_die(unsigned int cpu)
{
	int spurious = 0;

	/*
	 * we're ready for shutdown now, so do it
	 */
	cpu_enter_lowpower();

#ifdef CONFIG_PM
#if defined(CONFIG_NVT_IVOT_PLAT_NS02501)
	/*
	 * record stack ponit and return address for core2 before S3
	 */
	//
	nvt_nonboot_core_suspend();
#endif
#endif
	platform_do_lowpower(cpu, &spurious);

	/*
	 * bring this CPU back into the world of cache
	 * coherency, and then restore interrupts
	 */
	cpu_leave_lowpower();

	if (spurious)
		pr_warn("CPU%u: %u spurious wakeup calls\n", cpu, spurious);
}
