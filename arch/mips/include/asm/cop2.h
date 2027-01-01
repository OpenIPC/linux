/*
 * This file is subject to the terms and conditions of the GNU General Public
 * License.  See the file "COPYING" in the main directory of this archive
 * for more details.
 *
 * Copyright (C) 2009 Wind River Systems,
 *   written by Ralf Baechle <ralf@linux-mips.org>
 */
#ifndef __ASM_COP2_H
#define __ASM_COP2_H

#include <linux/notifier.h>

struct pt_regs;
struct task_struct;

#if defined(CONFIG_MACH_XBURST)

extern void xburst_cop2_save(struct xburst_cop2_state *);
extern void xburst_cop2_restore(struct xburst_cop2_state *);
#define cop2_save(r)		xburst_cop2_save(r)
#define cop2_restore(r)		xburst_cop2_restore(r)

extern void xburst_cop2_fork(struct task_struct *child);
extern void xburst_cop2_flush(void);
extern size_t xburst_cop2_sigframe_size(struct pt_regs *regs);
extern int xburst_cop2_save_sigframe(struct pt_regs *regs, void __user *buf);
extern int xburst_cop2_restore_sigframe(struct pt_regs *regs,
					const void __user *buf);
#define cop2_fork(p)			xburst_cop2_fork(p)
#define cop2_flush()			xburst_cop2_flush()
#define cop2_sigframe_size(regs)	xburst_cop2_sigframe_size(regs)
#define cop2_save_sigframe(regs, buf)	xburst_cop2_save_sigframe(regs, buf)
#define cop2_restore_sigframe(regs, buf) xburst_cop2_restore_sigframe(regs, buf)

#define cop2_present		1
#define cop2_lazy_restore	0

#else

#define cop2_present		0
#define cop2_lazy_restore	0
#define cop2_save(r)
#define cop2_restore(r)
#define cop2_fork(p)			do { } while (0)
#define cop2_flush()			do { } while (0)
#define cop2_sigframe_size(regs)	0
#define cop2_save_sigframe(regs, buf)	0
#define cop2_restore_sigframe(regs, buf) 0
#endif

enum cu2_ops {
	CU2_EXCEPTION,
	CU2_LWC2_OP,
	CU2_LDC2_OP,
	CU2_SWC2_OP,
	CU2_SDC2_OP,
};

extern int register_cu2_notifier(struct notifier_block *nb);
extern int cu2_notifier_call_chain(unsigned long val, void *v);

#define cu2_notifier(fn, pri)						\
({									\
	static struct notifier_block fn##_nb = {			\
		.notifier_call = fn,					\
		.priority = pri						\
	};								\
									\
	register_cu2_notifier(&fn##_nb);				\
})

#endif /* __ASM_COP2_H */
