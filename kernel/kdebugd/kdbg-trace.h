#ifndef _KDBG_TRACE_H_
#define _KDBG_TRACE_H_

#include <linux/stacktrace.h>
#include <asm/stacktrace.h>
#include <linux/hardirq.h>
#include "kdbg_elf_sym_api.h"
#include "kdebugd.h"

#define KDEBUGD_BT_INVALID_VAL 0xffffffff
#define KDEBUGD_BT_MAX_INSNS_PARSED 	(1500)

/* placeholder for the arch registers */
struct kdbgd_bt_regs {
	unsigned int fp;	/* current frame pointer */
	unsigned int pc;	/* current instruction pointer */
	unsigned int lr;	/* current return address */
	unsigned int sp;	/* current stack pointer */
	unsigned int sp_end;	/* The limit of stack address */
};

struct kbdg_bt_trace {
	unsigned int nr_entries, max_entries;
	unsigned long *entries;
	int skip;       /* input argument: How many entries to skip */
};

unsigned int get_user_value(struct mm_struct *bt_mm,
		unsigned long addr);

void __save_user_trace(struct kbdg_bt_trace *trace, unsigned long val);

int store_user_bt(struct kbdg_bt_trace *trace, unsigned int depth);

unsigned int
user_bt(struct kdbgd_bt_regs *tsk_regs, struct mm_struct *tsk_mm,
		struct kbdg_bt_trace *trace, unsigned int depth);

enum kubt_bt_symbol_type {
	KDEBUGD_BACKTRACE_ONLY_ADDR,
	KDEBUGD_BACKTRACE_ELF,
	KDEBUGD_BACKTRACE_DWARF
};

struct bt_frame {
	unsigned long addr;
	enum kubt_bt_symbol_type type;
#ifdef CONFIG_ELF_MODULE
	char sym_name[KDBG_ELF_SYM_NAME_LENGTH_MAX];
	char lib_name[KDBG_ELF_SYM_MAX_SO_LIB_PATH_LEN];
#ifdef CONFIG_DWARF_MODULE
	char df_file_name[AOP_DF_MAX_FILENAME];
	unsigned int df_line_no;
#endif
#endif
};

struct kdbg_bt_buffer {
	unsigned int nr_entries, max_entries;
	pid_t pid, tid;
	char comm[TASK_COMM_LEN];
#ifdef CONFIG_SMP
	unsigned int cpu_number;
	u64 exec_start;
#endif
	struct bt_frame *symbol;
};

struct task_struct *bt_get_task_struct(pid_t pid);
void show_user_backtrace_task(struct task_struct *tsk, int load_elf,
		struct mm_struct *tsk_mm, struct kdbg_bt_buffer *trace);
void show_user_backtrace_pid(pid_t pid, int use_ptrace, int load_elf,
		struct kdbg_bt_buffer *trace);
#endif /* _KDBG_TRACE_H_ */
