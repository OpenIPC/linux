// SPDX-License-Identifier: GPL-2.0-only
/*
 * MXU2 and MXU3, the vector units of Ingenic XBurst cores (coprocessor 2)
 *
 * MXU2 (XBurst1, T10 to T31) has 32 registers of 128 bits, MXU3 (XBurst2, T40
 * and T41) 32 of 512 bits and four sums. A task gets the unit at its first
 * instruction for it; from then on switch_to() saves and restores the
 * registers with the task.
 */
#include <linux/cpumask.h>
#include <linux/init.h>
#include <linux/irqflags.h>
#include <linux/of.h>
#include <linux/sched.h>
#include <linux/sched/task_stack.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#include <asm/branch.h>
#include <asm/cop2.h>
#include <asm/cpu.h>
#include <asm/cpu-info.h>
#include <asm/hazards.h>
#include <asm/mipsregs.h>
#include <asm/processor.h>
#include <asm/ptrace.h>

struct xburst_cop2_state {
	union {
		u8 mxu2[32][16];
		struct {
			u8 reg[32][64];
			u8 sum[4][64];
		} mxu3;
	};
	u32 csr;
} __aligned(64);

bool xburst_cop2_present __read_mostly;
static bool is_mxu3 __read_mostly;
/* One core of the T40 is without MXU3 */
static struct cpumask xburst_cop2_cpus __read_mostly;

/* The assembler does not know the instructions. $8 is the base everywhere. */
#define REPEAT_32(insn)							\
	".irp	n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,"	\
	"	16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31\n" \
	insn								\
	".endr\n"

/* sa1q, la1q $vr<n>, n * 16($8) */
#define MXU2_SAVE	REPEAT_32("	.word	0x7100001c + \\n * 0x8040\n")
#define MXU2_LOAD	REPEAT_32("	.word	0x71000014 + \\n * 0x8040\n")
#define MXU2_CFC	"	.word	0x4bc10ffd\n"	/* cfcmxu $1, $31 */
#define MXU2_CTC	"	.word	0x4bc10ffc\n"	/* ctcmxu $1, $31 */

/* sao, lao: the lower and the upper half of $vr<n>, then the next address */
#define MXU3_SAO(n)							\
	"	.word	0x710000d5 | " n " << 11\n"			\
	"	.word	0x710102d5 | " n " << 11\n"			\
	"	addiu	$8, $8, 64\n"
#define MXU3_LAO(n)							\
	"	.word	0x71001811 | " n " << 6\n"			\
	"	.word	0x71015811 | " n " << 6\n"			\
	"	addiu	$8, $8, 64\n"
/* mfsum $vr0, $vs<n>; mtsum $vs<n>, $vr0 */
#define MXU3_SUM_SAVE(n) "	.word	0x4a60000f | " n " << 11\n" MXU3_SAO("0")
#define MXU3_SUM_LOAD(n) MXU3_LAO("0") "	.word	0x4a60001d | " n " << 6\n"
#define MXU3_CFC	"	.word	0x7010f843\n"	/* cfcmxu $1, $31 */
#define MXU3_CTC	"	.word	0x7031f803\n"	/* ctcmxu $31, $1 */

/* Status.CU2 is set for both. */
void xburst_cop2_save(struct task_struct *tsk)
{
	struct xburst_cop2_state *s = tsk->thread.cp2;
	register void *base asm("$8") = s;
	u32 csr;

	if (is_mxu3) {
		asm volatile(
		"	.set	push\n"
		"	.set	noat\n"
		MXU3_CFC
		"	move	%0, $1\n"
		REPEAT_32(MXU3_SAO("\\n"))
		MXU3_SUM_SAVE("0")
		MXU3_SUM_SAVE("1")
		MXU3_SUM_SAVE("2")
		MXU3_SUM_SAVE("3")
		"	.set	pop\n"
		: "=&r" (csr), "+r" (base) : : "memory", "$1");
		s->csr = csr;
	} else {
		asm volatile(
		"	.set	push\n"
		"	.set	noat\n"
		MXU2_CFC
		"	move	%0, $1\n"
		MXU2_SAVE
		"	.set	pop\n"
		: "=&r" (csr) : "r" (base) : "memory", "$1");
		s->csr = csr & 0x7fffffff;
	}
}

void xburst_cop2_restore(struct task_struct *tsk)
{
	struct xburst_cop2_state *s = tsk->thread.cp2;
	register void *base asm("$8") = s;

	if (is_mxu3) {
		base = s->mxu3.sum;
		asm volatile(
		"	.set	push\n"
		"	.set	noat\n"
		"	move	$1, %1\n"
		MXU3_CTC
		MXU3_SUM_LOAD("0")
		MXU3_SUM_LOAD("1")
		MXU3_SUM_LOAD("2")
		MXU3_SUM_LOAD("3")
		"	move	$8, %2\n"
		REPEAT_32(MXU3_LAO("\\n"))
		"	.set	pop\n"
		: "+r" (base) : "r" (s->csr), "r" (s) : "memory", "$1");
	} else {
		asm volatile(
		"	.set	push\n"
		"	.set	noat\n"
		"	move	$1, %1\n"
		MXU2_CTC
		MXU2_LOAD
		"	.set	pop\n"
		: : "r" (base), "r" (s->csr) : "memory", "$1");
	}
}

static bool xburst_cop2_move(void)
{
	cpumask_t cpus;

	/* keep it where it may run anyway, if that is enough */
	if (!cpumask_and(&cpus, &current->cpus_mask, &xburst_cop2_cpus))
		return false;

	return !set_cpus_allowed_ptr(current, &cpus);
}

static int xburst_cop2_call(struct notifier_block *nb, unsigned long action,
			    void *data)
{
	struct pt_regs *regs = data;
	struct task_struct *tsk = current;
	unsigned long flags;

	if (action != CU2_EXCEPTION || !user_mode(regs))
		return NOTIFY_DONE;

	if (!tsk->thread.cp2)
		tsk->thread.cp2 = kmalloc_obj(*tsk->thread.cp2);
	if (!tsk->thread.cp2)
		return NOTIFY_DONE;
	memset(tsk->thread.cp2, 0, sizeof(*tsk->thread.cp2));

	/* one that goes to the other core later would fail there */
	if (!cpumask_equal(&xburst_cop2_cpus, cpu_possible_mask) &&
	    !xburst_cop2_move())
		return NOTIFY_DONE;

	local_irq_save(flags);
	set_c0_status(ST0_CU2);
	back_to_back_c0_hazard();
	xburst_cop2_restore(tsk);
	KSTK_STATUS(tsk) |= ST0_CU2;
	clear_c0_status(ST0_CU2);
	back_to_back_c0_hazard();
	local_irq_restore(flags);

	return NOTIFY_STOP;
}

/*
 * A core without the unit takes its instructions for reserved ones. Returns
 * true if the task goes on, on another core.
 */
bool xburst_cop2_other_cpu(struct pt_regs *regs)
{
	u32 insn;

	if (!xburst_cop2_present || !user_mode(regs) ||
	    cpumask_test_cpu(raw_smp_processor_id(), &xburst_cop2_cpus))
		return false;
	if (get_user(insn, (u32 __user *)exception_epc(regs)))
		return false;
	/* SPECIAL2 and COP2 */
	if (insn >> 26 != 0x1c && insn >> 26 != 0x12)
		return false;

	return xburst_cop2_move();
}

static int __init xburst_cop2_init(void)
{
	bool present;

	if (boot_cpu_type() != CPU_XBURST)
		return 0;

	switch (boot_cpu_data.processor_id & PRID_IMP_MASK) {
	case PRID_IMP_XBURST_REV2:
		break;
	case PRID_IMP_XBURST2_REV1:
		is_mxu3 = true;
		break;
	default:
		return 0;
	}

	/* The bit does not hold a 1 in a core without the unit (T23N). */
	set_c0_status(ST0_CU2);
	back_to_back_c0_hazard();
	present = read_c0_status() & ST0_CU2;
	clear_c0_status(ST0_CU2);
	back_to_back_c0_hazard();
	if (!present)
		return 0;

	if (of_machine_is_compatible("ingenic,t40"))
		cpumask_set_cpu(0, &xburst_cop2_cpus);
	else
		cpumask_copy(&xburst_cop2_cpus, cpu_possible_mask);
	xburst_cop2_present = true;
	pr_info("MXU%d for user programs\n", is_mxu3 ? 3 : 2);

	return cu2_notifier(xburst_cop2_call, 0);
}
early_initcall(xburst_cop2_init);
