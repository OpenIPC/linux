/*
 * MXU2, the 128-bit vector unit of the XBurst1 core (coprocessor 2).
 *
 * A task gets the unit at its first MXU2 instruction. Its registers are saved
 * and restored with the task from then on, see switch_to().
 *
 * This file takes the place of Ingenic's mxu-v2-ex.obj. That object gave the
 * unit to a task on some chips only after four fixed instructions (lib $vr0,12;
 * lib $vr1,3; lib $vr2,0; lib $vr3,9). They are not asked for here; programs
 * that have them run as before.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 2 as published
 * by the Free Software Foundation.
 */
#include <linux/types.h>
#include <linux/cryptohash.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/irqflags.h>
#include <linux/kernel.h>
#include <linux/notifier.h>
#include <linux/printk.h>
#include <linux/sched.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <asm/addrspace.h>
#include <asm/cop2.h>
#include <asm/hazards.h>
#include <asm/mipsregs.h>
#include <asm/processor.h>
#include <asm/ptrace.h>

#define EFUSE(offset)	((void __iomem *)CKSEG1ADDR(0x13540200 + (offset)))
#define CPM_CPPSR	((void __iomem *)CKSEG1ADDR(0x10000034))
#define CPM_CPSPPR	((void __iomem *)CKSEG1ADDR(0x10000038))

/* The assembler does not know MXU2. $1 is the base, n the register, 0 to 31. */
#define MXU2_ALL(op)							\
	".irp	n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,"	\
	"	16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31\n" \
	"	.word	" op " + \\n * 0x8040\n"			\
	".endr\n"
#define SA1Q_ALL	MXU2_ALL("0x7020001c")	/* sa1q $vr<n>, n * 16($1) */
#define LA1Q_ALL	MXU2_ALL("0x70200014")	/* la1q $vr<n>, n * 16($1) */
#define CFCMXU_CSR	".word	0x4bc10ffd\n"	/* cfcmxu $1, $31 */
#define CTCMXU_CSR	".word	0x4bc10ffc\n"	/* ctcmxu $1, $31 */

/*
 * The exception causes in the control register, in the place FCSR has them.
 * Writing one back with its enable bit set raises the exception again, in the
 * kernel this time, so they are not restored.
 */
#define MXU2_CSR_CAUSE	0x0003f000

/* Both are called with Status.CU2 set. */
void xburst_cop2_save(struct xburst_cop2_state *cp2)
{
	u32 csr;

	asm volatile(
	"	.set	push\n"
	"	.set	noat\n"
	CFCMXU_CSR
	"	move	%0, $1\n"
	"	move	$1, %1\n"
	SA1Q_ALL
	"	.set	pop\n"
	: "=&r" (csr) : "r" (cp2->vr) : "memory");
	cp2->mxu_csr = csr & 0x7fffffff;
}

void xburst_cop2_restore(struct xburst_cop2_state *cp2)
{
	asm volatile(
	"	.set	push\n"
	"	.set	noat\n"
	"	move	$1, %0\n"
	CTCMXU_CSR
	"	move	$1, %1\n"
	LA1Q_ALL
	"	.set	pop\n"
	: : "r" (cp2->mxu_csr & ~MXU2_CSR_CAUSE), "r" (cp2->vr) : "memory");
}

/*
 * A task has CU2 in its saved Status from its first MXU2 instruction on. Until
 * then its thread.cp2 is zeros.
 */
static bool mxu2_used(struct pt_regs *regs)
{
	return regs->cp0_status & ST0_CU2;
}

/* The registers of the current task are in the unit, not in thread.cp2. */
static void mxu2_read(struct xburst_cop2_state *cp2)
{
	unsigned long flags;
	unsigned int old;

	local_irq_save(flags);
	old = read_c0_status();
	write_c0_status(old | ST0_CU2);
	back_to_back_c0_hazard();
	xburst_cop2_save(cp2);
	write_c0_status(old);
	back_to_back_c0_hazard();
	local_irq_restore(flags);
}

/* Give the unit to the current task. False if the core has none. */
static bool mxu2_load(struct pt_regs *regs)
{
	unsigned long flags;
	unsigned int old;
	bool present;

	local_irq_save(flags);
	old = read_c0_status();
	write_c0_status(old | ST0_CU2);
	back_to_back_c0_hazard();
	/* The bit does not hold a 1 in a core without the unit (T23N). */
	present = read_c0_status() & ST0_CU2;
	if (present) {
		xburst_cop2_restore(&current->thread.cp2);
		regs->cp0_status |= ST0_CU2;
	}
	write_c0_status(old);
	back_to_back_c0_hazard();
	local_irq_restore(flags);

	return present;
}

void xburst_cop2_fork(struct task_struct *child)
{
	if (mxu2_used(current_pt_regs()))
		mxu2_read(&child->thread.cp2);
}

void xburst_cop2_flush(void)
{
	memset(&current->thread.cp2, 0, sizeof(current->thread.cp2));
}

/* A program that does not use MXU2 gets the signal frame it always had. */
size_t xburst_cop2_sigframe_size(struct pt_regs *regs)
{
	return mxu2_used(regs) ? sizeof(struct xburst_cop2_state) : 0;
}

int xburst_cop2_save_sigframe(struct pt_regs *regs, void __user *buf)
{
	struct xburst_cop2_state *cp2 = &current->thread.cp2;

	mxu2_read(cp2);
	return __copy_to_user(buf, cp2, sizeof(*cp2)) ? -EFAULT : 0;
}

/* buf is NULL if the interrupted code had not used MXU2. */
int xburst_cop2_restore_sigframe(struct pt_regs *regs, const void __user *buf)
{
	struct xburst_cop2_state *cp2 = &current->thread.cp2;

	/* First, or a switch would save the handler's registers over these. */
	regs->cp0_status &= ~ST0_CU2;
	barrier();

	if (!buf) {
		xburst_cop2_flush();
		return 0;
	}
	if (copy_from_user(cp2, buf, sizeof(*cp2))) {
		xburst_cop2_flush();
		return -EFAULT;
	}
	return mxu2_load(regs) ? 0 : -EINVAL;
}

int soc_support_mxuv2(void)
{
	return 1;
}

static int mxu2_call(struct notifier_block *nb, unsigned long action,
		     void *data)
{
	if (action != CU2_EXCEPTION)
		return NOTIFY_DONE;

	if (mxu2_load(data))
		return NOTIFY_STOP;

	/* The default notifier sends SIGILL. */
	pr_info_once("MXU2: no such unit in this core\n");
	return NOTIFY_DONE;
}

static int __init mxu2_init(void)
{
	return cu2_notifier(mxu2_call, 0);
}
early_initcall(mxu2_init);

/* The fuses of the JZ4775 and JZ4780 are elsewhere. */
#if !defined(CONFIG_SOC_4775) && !defined(CONFIG_SOC_4780)
static u32 __init efuse_checksum(void)
{
	/* MD5 but for these */
	u32 hash[4] = { 0xa5e95a16, 0xb4f84b07, 0xc3073cf8, 0xd2162de9 };
	u32 block[16] = { 0 };
	u32 sub = __raw_readl(EFUSE(16)) & 0xffff;
	int i;

	/* 64 bytes of chip ID, 448 of zeros, then the usual end of 512 bytes */
	for (i = 0; i < 16; i += 4) {
		block[i] = __raw_readl(EFUSE(0));
		block[i + 1] = __raw_readl(EFUSE(4));
		block[i + 2] = __raw_readl(EFUSE(8));
		block[i + 3] = ~sub << 16 | sub;
	}
	md5_transform(hash, block);
	memset(block, 0, sizeof(block));
	for (i = 0; i < 7; i++)
		md5_transform(hash, block);
	block[0] = 0x80;
	block[14] = 512 * 8;
	md5_transform(hash, block);

	return hash[0] ^ hash[1] ^ hash[2] ^ hash[3];
}

/* The smaller chip of a family (T31L next to T31N), by its fuses */
static bool __init efuse_lite(void)
{
	u32 sum = __raw_readl(EFUSE(60));
	u32 package = __raw_readl(EFUSE(48)) >> 24;
	u32 type = __raw_readl(EFUSE(56)) >> 16;

	if (!sum || sum == efuse_checksum())
		return false;
	if (package)
		return package != 1 && package != 7 && package != 31 &&
		       package != 127;
#ifdef CONFIG_SOC_T23
	if (type == 0xdddd || type == 0xeeee)
		return true;
#endif
	return type == 0x3333;
}

/* libimp reads the grade of the chip here: 0x01 full, 0x10 lite. */
static int __init xburst_grade_init(void)
{
#ifdef CONFIG_SOC_T23
	/* Ingenic's object writes this key. What it does is not known. */
	__raw_writel(0x8b7a4873, (void __iomem *)CKSEG1ADDR(0x12221010));
#endif
	__raw_writel(0x5a5a, CPM_CPSPPR);
	__raw_writel(efuse_lite() ? 0x110 : 0x101, CPM_CPPSR);
	__raw_writel(0xa5a5, CPM_CPSPPR);
	return 0;
}
device_initcall(xburst_grade_init);
#endif
