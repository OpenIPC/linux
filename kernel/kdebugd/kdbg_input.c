#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/sched.h>
#include <linux/interrupt.h>
#include <linux/mm.h>
#include <linux/fs.h>
#include <linux/mount.h>
#include <linux/sysrq.h>
#include <linux/proc_fs.h>
#include <linux/perf_event.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/suspend.h>
#include <linux/spinlock.h>
#include <linux/vt_kern.h>
#include <linux/workqueue.h>
#include <linux/hrtimer.h>
#include <linux/input.h>
#include <linux/uaccess.h>
#include <linux/moduleparam.h>
#include <linux/jiffies.h>
#include <linux/of.h>
#include <linux/console_struct.h>

#include <asm/ptrace.h>
#include <asm/irq_regs.h>
#include <kdebugd/kdebugd.h>

/* kdebugd handling code */
#define MAX_STRING_SIZE 10

char kdbg_buf[DEBUG_MAX_RAW_CHARS] = "";
EXPORT_SYMBOL(kdbg_buf);
char input_buf[2]; /* Not required, can actually be done with char c */
static char sched_serial[MAX_STRING_SIZE] = "";
size_t sched_serial_idx;

int check_debug_mode(struct tty_struct *tty, unsigned char c)
{
	debugd_event_t event;
	int ret = 0;
	static unsigned char prev_ch;
	static unsigned int history_idx;
	char *ptr = NULL;

#ifdef CONFIG_KDEBUGD_LIFE_TEST
	int event_val;
#endif

	if (tty != INPUT_tty)
		return ret;

#ifdef CONFIG_KDEBUGD_BG
	if (!kdebugd_running || kdbg_mode) {
#else
	if (!kdebugd_running) {
#endif
		if (c == sched_serial[sched_serial_idx]) {

			sched_serial_idx++;
			/* pr_cont(KERN_EMERG "[SP Kernel Debugger] "); */
			/* pr_cont("%d-th ENABLE Magic serial input match!\n" */
			/*         ,sched_serial_idx); */
			if (sched_serial_idx == strlen(sched_serial)) {
#ifdef CONFIG_KDEBUGD_BG
				if (!kdbg_mode) {
#endif
					pr_cont("[Kernel Debugger] ");
					pr_cont("Enable Debug Mode!\n");
					kdebugd_start();
					kdebugd_running = 1;
#ifdef CONFIG_KDEBUGD_BG
				} else {
					pr_cont("Kdebugd already running in Background !!!\n");
					ret = 1;
				}
#endif
			}

		} else
			sched_serial_idx = 0;

		return ret;
	}

	/* Now, kdebugd is running */

	ret = 1;
#ifdef CONFIG_KDEBUGD_BG
	if (kdbg_mode == 1)
		return 0;
#endif

	switch (c) {
	case 0xd: /* \n */
		/* Check on kdebugd TAB feature */
		kdbg_enter_action();

		/* remove leading and trailing whitespaces */
		ptr = strstrip(kdbg_buf);

		/* IMP: Special case for those tasks whose name
		 * ends with a space, e.g. "[BT]Compositor ".
		 * Re-insert space at the end of task name */
		kdbg_enter_special_action();

		/* KdebugD life Test */
#ifdef CONFIG_KDEBUGD_LIFE_TEST
		/* event_val = simple_strtoul(ptr, NULL, 0); */
		kstrtoul(ptr, 0, &event_val);

		if (unlikely(g_player.capture &&
				event_val == KDBG_MENU_KEY_TEST_PLAYER)) {
			PRINT_KD("\n");
			PRINT_KD("###Capturing Key Test ");
			PRINT_KD("Player Log File Stopped temporarily###\n");
			g_player.capture = 0;
		}
#endif

		/* copy kdbg_buf to event */
		strncpy(event.input_string, ptr,
				sizeof(event.input_string) - 1);
		event.input_string[sizeof(event.input_string) - 1] = '\0';

#ifdef CONFIG_KDEBUGD_LIFE_TEST
		if (unlikely(g_player.capture))
			kdbg_capture_history(event.input_string,
						sizeof(event.input_string));
#endif

		queue_add_event(&kdebugd_queue, &event);

		/* Fix Me:
		 * Actually, history_idx need to be set at everyevent_tail
		 * modifying code.
		 * Now, We just set history_idx as event_tail plus 2..
		 */
		history_idx = kdebugd_queue.event_tail + 2;

		kdbg_buf[0] = '\0';

		break;

		/* When arrow key is pressed,
		 * the serial driver sends below character sequently. */
		/* e.g.
		   0x1b  => 0x5b => 0x41(up arrow)
		   0x1b  => 0x5b => 0x42(down arrow)
		 */
	case 0x1b: /* Special Key */
		prev_ch = c;
		break;
	case 0x5b: /* Special Key */
		if (prev_ch == 0x1b)
			prev_ch = c; /* Handle Up arrow and Down arrow keys */
		else {  /* Handle '[' key */
			prev_ch = 0;
			input_buf[0] = c;
			if (strlen(kdbg_buf) + 1 < DEBUG_MAX_RAW_CHARS)
				strncat(kdbg_buf, input_buf, 1);
			else {
				pr_cont("\n[ALERT]Can't enter more input than");
				pr_cont(" %d size..", DEBUG_MAX_RAW_CHARS - 1);
			}

			pr_cont("%c", c);
		}
		break;

	case 0x41: /* Up arrow */
		if (prev_ch == 0x5b && history_idx > 0) { /* Special Key */
			history_idx--;
			pr_cont("\n%s #%d> %s", sched_serial, history_idx,
				kdebugd_queue.events[history_idx].input_string);
			snprintf(kdbg_buf, DEBUG_MAX_RAW_CHARS, "%s",
				kdebugd_queue.events[history_idx].input_string);
			prev_ch = c;
		} else { /* Handle 'A' */
			input_buf[0] = c;
			if (strlen(kdbg_buf) + 1 < DEBUG_MAX_RAW_CHARS)
				strncat(kdbg_buf, input_buf, 1);
			else {
				pr_cont("\n[ALERT]Can't enter more input than");
				pr_cont(" %d size..", DEBUG_MAX_RAW_CHARS - 1);
			}
			pr_cont("%c", c);
		}
		break;

	case 0x42: /* Down arrow */
		if (prev_ch == 0x5b && history_idx <=
				kdebugd_queue.event_tail) {
			/* Special Key */
			pr_cont("\n%s #%d> %s", sched_serial, history_idx,
				kdebugd_queue.events[history_idx].input_string);
			snprintf(kdbg_buf, DEBUG_MAX_RAW_CHARS, "%s",
				kdebugd_queue.events[history_idx].input_string);
			history_idx++;
			prev_ch = c;
		} else { /* Handle 'B' */
			input_buf[0] = c;
			if (strlen(kdbg_buf) + 1 < DEBUG_MAX_RAW_CHARS)
				strncat(kdbg_buf, input_buf, 1);
			else {
				pr_cont("\n[ALERT]Can't enter more input than");
				pr_cont(" %d size..", DEBUG_MAX_RAW_CHARS - 1);
			}
			pr_cont("%c", c);
		}
		break;

	case 0x8: /* Backspace */
	case 0x7F: /* Backspace */
		if (strlen(kdbg_buf) > 0) {
			kdbg_buf[strlen(kdbg_buf) - 1] = '\0';
			/* print backspace, space,
			 * backspace to remove current character
			 */
			pr_cont("%c %c", c, c);
		}
		break;

	case 0x9: /* Tabsbspace to event */
		/* Handle kdebugd tab action */
		kdbg_tab_action();
		break;

	default:
		input_buf[0] = c;
		if (strlen(kdbg_buf) + 1 < DEBUG_MAX_RAW_CHARS)
			strncat(kdbg_buf, input_buf, 1);
		else {
			pr_cont("\n[ALERT]Can't enter more input than");
			pr_cont(" %d size..", DEBUG_MAX_RAW_CHARS - 1);
		}
		tty_put_char(tty, c);
		break;

	}
	return ret;
}
EXPORT_SYMBOL(check_debug_mode);

static int __init kdbg_input_init(void)
{
#ifdef KDEBUGD_STRING
	snprintf(sched_serial, MAX_STRING_SIZE, "%s", KDEBUGD_STRING);
	pr_cont("[KDEBUGD] enter : %s\n\n", KDEBUGD_STRING);
#endif
	return 0;
}
module_init(kdbg_input_init);
