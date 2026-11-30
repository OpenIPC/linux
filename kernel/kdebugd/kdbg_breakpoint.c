#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/kallsyms.h>

#include <linux/printk.h>
#include <linux/perf_event.h>
#include <linux/hw_breakpoint.h>
#include <linux/kprobes.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <kdebugd/kdebugd.h>
#include <linux/module.h>
#include <linux/dma-mapping.h>
#include <linux/string.h>
#include <linux/kernel.h>

#define ENABLE_CACHE_FLUSH_WORKAROUND	1 /* enable for 172 (ca53 arm_v8)*/

#ifdef ENABLE_CACHE_FLUSH_WORKAROUND
/* ee070f36 mcr p15, 0, r0, cr7, cr6, {1} */
#define ARM_v8_INSTRUCTION_DCIMVAC_r0	0xee070f36
/* ee070f3e mcr p15, 0, r0, cr7, cr14, {1} */
#define ARM_v8_INSTRUCTION_DCCIMVAC_r0	0xee070f3e
#endif

#define KDBG_WP_DIR "kdbgd/nvt_wp_test"
struct perf_event * __percpu *kdbg_wpp;
struct perf_event * __percpu *kdbg_wpp_x;
struct perf_event_attr attr;

static atomic_t g_wp_status = ATOMIC_INIT(0);
static struct proc_dir_entry *nvt_kdbg_wp_test;
static unsigned exec_wp;
static unsigned long test_addr;
static unsigned long wp_addr;
static int nvt_wp_early_enable;
module_param(wp_addr, ulong, S_IRUGO);
static unsigned int wp_repeat = 1;
module_param(wp_repeat, uint, S_IRUGO);
static unsigned long wp_val;
module_param(wp_val, ulong, S_IRUGO);
static char ksym_name[KSYM_NAME_LEN] = "nvt_monitor_addr";
module_param_string(ksym, ksym_name, KSYM_NAME_LEN, S_IRUGO);
MODULE_PARM_DESC(ksym, "Kernel symbol to monitor");

/* return 1 : print dump_stack()      *
 * return 0 : not print dump_stack()  */
static int is_dump_stack(void)
{
	int d;
	/* print mem for checking */
	pr_cont("Now Writing value: 0x%08X\n", (*(phys_addr_t *)wp_addr));

	if (wp_val) {
		/* condition holds: return 1 to print */
		if ((*(phys_addr_t *)wp_addr) == wp_val)
			d = 1;
		else
			d = 0;
	} else {
		/* Always dump stack if wp_val is not set. */
		d = 1;
	}

	return d;
}

static void kdbg_wp_handler(struct perf_event *bp,
				struct perf_sample_data *data,
				struct pt_regs *regs);

static void kdbg_wp_handler_x(struct perf_event *bp,
				struct perf_sample_data *data,
				struct pt_regs *regs)
{
	int this_cpu = get_cpu();

#if CONFIG_SMP
	unregister_hw_breakpoint(per_cpu(*kdbg_wpp_x, this_cpu));
#else
	unregister_wide_hw_breakpoint(kdbg_wpp_x);
#endif

	if (is_dump_stack()) {

		/* dump stack / backtrace when write value to wp_addr */
		dump_stack();
		PRINT_KD("x trap addr:0x%lX\n", regs->ARM_pc);
		PRINT_KD("hit ! [0x%08lX] 0x%08X\n", wp_addr,
						*(unsigned int *)wp_addr);
	}

	exec_wp++;
	/* !wp_repeat (wp_repeat=0), means always enable */
	if (exec_wp < wp_repeat || !wp_repeat) {
#if CONFIG_SMP
		per_cpu(*kdbg_wpp, this_cpu) =
		perf_event_create_kernel_counter(&attr, this_cpu,
					NULL, kdbg_wp_handler, NULL);
#else
		kdbg_wpp =
		register_wide_hw_breakpoint(&attr, kdbg_wp_handler, NULL);
#endif
	} else {
		atomic_set(&g_wp_status, !atomic_read(&g_wp_status));
	}
	put_cpu();
}

static void kdbg_wp_handler(struct perf_event *bp,
			       struct perf_sample_data *data,
			       struct pt_regs *regs)
{
	struct perf_event_attr attr_x;
	int this_cpu = get_cpu();

	PRINT_KD("%s value will be changed by cpu %d: ", ksym_name, this_cpu);
	PRINT_KD("Current data_addr:0x%08lX data_val:0x%08X inst_addr:0x%lX\n",
			wp_addr, *(unsigned int *)wp_addr, regs->ARM_pc);

#if CONFIG_SMP
	unregister_hw_breakpoint(per_cpu(*kdbg_wpp, this_cpu));
#else
	unregister_wide_hw_breakpoint(kdbg_wpp);
#endif

	hw_breakpoint_init(&attr_x);
	attr_x.bp_addr = regs->ARM_pc + 4;
	attr_x.bp_len = HW_BREAKPOINT_LEN_4;
	attr_x.bp_type = HW_BREAKPOINT_X;

#if CONFIG_SMP
	per_cpu(*kdbg_wpp_x, this_cpu) =
		perf_event_create_kernel_counter(&attr_x, this_cpu,
					NULL, kdbg_wp_handler_x, NULL);
#else
	kdbg_wpp_x = register_wide_hw_breakpoint(&attr_x,
					kdbg_wp_handler_x, NULL);
	if (IS_ERR((void __force *)kdbg_wpp_x)) {
		int ret;

		ret = PTR_ERR((void __force *)kdbg_wpp_x);
		PRINT_KD("Fail register %d\n", ret);
	}
#endif

	put_cpu();

}

static int disable_wp(void)
{
	int ret = 0;

	unregister_wide_hw_breakpoint(kdbg_wpp);
	exec_wp = 0;
	atomic_set(&g_wp_status, !atomic_read(&g_wp_status));

	return ret;
}

static int enable_wp(void)
{
	int ret = 0;
#if ENABLE_CACHE_FLUSH_WORKAROUND
	dma_addr_t daddr;
	unsigned long addr;
	int i;
#endif

	if (wp_addr == 0) {
		PRINT_KD("\n");
		PRINT_KD("\033[1;31mSet address of watchpoint first.\033[0m\n");
		PRINT_KD("\n");
		ret = 1;
		goto fail;
	}

#if ENABLE_CACHE_FLUSH_WORKAROUND
	/* patch DCIMVAC -> DCCIMVAC in v7_dma_inv_range() */
	addr = kallsyms_lookup_name("v7_dma_inv_range");
	pr_err("v7_dma_inv_range: 0x%08lx\n", addr);
	for (i = 0; i < 0x40; i += 4) {
		if (*(unsigned int *)(addr + i) ==
				ARM_v8_INSTRUCTION_DCIMVAC_r0) {
			pr_err("found DCIMVAC\n");
			pr_err("[0x%08lx] = 0x%08x\n",
				(addr + i), *(unsigned int *)(addr + i));
			*(unsigned int *)(addr + i) =
				ARM_v8_INSTRUCTION_DCCIMVAC_r0;
			daddr = virt_to_phys((void *)(addr + i));
			dma_sync_single_for_cpu(NULL, daddr, 4,
							DMA_FROM_DEVICE);
			pr_err("[0x%08lx] = 0x%08x\n",
				(addr + i), *(unsigned int *)(addr + i));
			break;
		}
	}
#endif
	kdbg_wpp_x = alloc_percpu(typeof(*kdbg_wpp_x));

	hw_breakpoint_init(&attr);

	attr.bp_addr = wp_addr;
	attr.bp_len = HW_BREAKPOINT_LEN_8;
	attr.bp_type = HW_BREAKPOINT_W;


	kdbg_wpp = register_wide_hw_breakpoint(&attr, kdbg_wp_handler, NULL);
	if (IS_ERR((void __force *)kdbg_wpp)) {
		ret = PTR_ERR((void __force *)kdbg_wpp);
		goto fail;
	}
	PRINT_KD("HW Breakpoint for %s\n", ksym_name);
	PRINT_KD("Installed at [0x%08lX]\n", wp_addr);
	PRINT_KD("0x%08X\n", *(unsigned int *)wp_addr);

	exec_wp = 0;
	atomic_set(&g_wp_status, !atomic_read(&g_wp_status));
	return ret;

fail:
	pr_cont("Watchpoint registration failed, g_wp_status:%d ret:%d\n",
		atomic_read(&g_wp_status), ret);
	return ret;
}

static void configure_wp_value(void)
{
	long event;

	PRINT_KD("\n");
	PRINT_KD("Enter watch point value...(ex: 0x100)\n");
	PRINT_KD("Value: 0x0 means \"don't care\"\n");
	PRINT_KD("===>  ");

	/* wp_val must be hex, we need input "0xXXXXX". Then,
	 * debugd_get_event_as_numeric can transfer to hex automatically
	 */
	event = debugd_get_event_as_numeric(NULL, NULL);

	wp_val = (unsigned long)event;
	PRINT_KD("\nWatch value:0x%lX\n", wp_val);
}

static void configure_wp_repeat_count(void)
{
	long event;

	PRINT_KD("\n");
	PRINT_KD("Enter watch point repeat count...\n");
	PRINT_KD("0 means forever.\n");
	PRINT_KD("===>  ");

	/* wp_addr must be hex, we need input "0xXXXXX". Then,
	 * debugd_get_event_as_numeric can transfer to hex automatically
	 */
	event = debugd_get_event_as_numeric(NULL, NULL);

	wp_repeat = (unsigned int)event;
	PRINT_KD("\nWatch repeat: %u\n", wp_repeat);
}

static void configure_wp_address(void)
{
	long event;

	PRINT_KD("\n");
	PRINT_KD("Enter watch point address...(ex: 0x12345678)\n");
	PRINT_KD("===>  ");

	/* wp_addr must be hex, we need input "0xXXXXX". Then,
	 * debugd_get_event_as_numeric can transfer to hex automatically
	 */
	event = debugd_get_event_as_numeric(NULL, NULL);

	wp_addr = (unsigned int)event;
	PRINT_KD("\nWatch address:0x%lX\n", wp_addr);
}

int kdbg_wp_set_handler(void)
{

	int operation = 0;

	while (1) {
		PRINT_KD("-----------------------------------\n");
		PRINT_KD("Current Watch Point Status: %s\n",
				atomic_read(&g_wp_status) ?
				"ENABLE" : "DISABLE");
		PRINT_KD("Watch Point Address: 0x%lX\n", wp_addr);
		PRINT_KD("Watch Point Value: 0x%lX\n", wp_val);
		PRINT_KD("Repeat times of trigger: %d\n", wp_repeat);
		PRINT_KD("-------------------------------------\n");
		PRINT_KD("1.  Configure watch address\n");
		PRINT_KD("2.  Configure watch value\n");
		PRINT_KD("3.  Configure repeat count\n");
		PRINT_KD("4.  Switch On/Off watch point\n");
		PRINT_KD("99. For Exit\n");
		PRINT_KD("--------------------------------------\n");
		PRINT_KD("Select Option==> ");
		operation = debugd_get_event_as_numeric(NULL, NULL);

		switch (operation) {
		case 1:
			if (atomic_read(&g_wp_status)) {
				/* If wp has been enabled,
				 * we want to configure watch address */
				disable_wp();
				configure_wp_address();
				enable_wp();
			} else {
				configure_wp_address();
			}
		break;
		case 2:
			configure_wp_value();
		break;
		case 3:
			configure_wp_repeat_count();
		break;
		case 4:
			if (atomic_read(&g_wp_status))
				disable_wp();
			else
				enable_wp();
		break;
		case 99:
			goto out;
		break;
		default:
			PRINT_KD("Invalid Option..\n");
		}
	}
out:

	return 1;
}

/**
 * This function is called with the /proc file is written
 *
 */
static int nvt_kdbg_wp_write(struct file *file,
		const char __user *buffer, size_t count, loff_t *data)
{
	int ret;
	unsigned long test_val;
	char tmp[64];

	if (buffer && !copy_from_user(tmp, buffer, sizeof(tmp))) {
		/* ret = sscanf(tmp, "%x", &test_val); */
		ret = kstrtoul(&tmp[0], 16, &test_val);
		if (ret != 0) {
			pr_err("Invalid arg\n");
			return -EINVAL;
		}
	}

	if (wp_addr == 0) {
		PRINT_KD("\033[1;31mSet address of watchpoint first.\033[0m\n");
		return -EINVAL;
	}

	PRINT_KD("Write addr:0x%lX, 0x%x\n", wp_addr, test_val);
	(*(phys_addr_t *)wp_addr) = test_val;

	return count;
}

/**
 * This function is called with the /proc file is read
 *
 */
static ssize_t nvt_kdbg_wp_read(struct file *flip, char __user *ubuf,
					size_t cnt, loff_t *ppos)
{
	pr_cont("\&test_addr=0x%lx\n", &test_addr);
	return 0;
}

static const struct file_operations nvt_kdbg_wp_ops = {
	.read		= nvt_kdbg_wp_read,
	.write		= nvt_kdbg_wp_write,
};

static int __init hw_break_module_init(void)
{
	int ret;

	if (!nvt_kdbg_wp_test) {
		nvt_kdbg_wp_test =
			proc_create(KDBG_WP_DIR, 0, NULL, &nvt_kdbg_wp_ops);
		if (nvt_kdbg_wp_test == NULL) {
			PRINT_KD("/proc/kdbgd/nvt_wp_test creating failed\n");
			ret = -ENOMEM;
			goto fail;
		}
	}
	if (nvt_wp_early_enable == 1) {
		if (enable_wp())
			goto fail;
	}

	return 0;
fail:
	PRINT_KD("NVT Breakpoint registration failed\n");

	return ret;
}

static void __exit hw_break_module_exit(void)
{
	unregister_wide_hw_breakpoint(kdbg_wpp);
	PRINT_KD("HW Breakpoint for %s write uninstalled\n", ksym_name);
}

/*
 * Format: nvt_watchpoint=addr,value,repeat
 * Example:
 *	nvt_watchpoint=0xc08b18e0,0x100,3
 *	Watch addr is 0xc08b18e0
 *	Watch value is 0x100
 *	Repeat count is 3
 */
static int __init early_nvt_wp_config(char *str)
{
	int ret;
	char *ptr;

	if (!str) {
		ret = -EINVAL;
		goto out;
	}

	ptr = strsep(&str, ",");
	if (ptr) {
		ret = kstrtoul(ptr, 16, &wp_addr);
		/* wp_addr = simple_strtoul(ptr, &ptr, 16); */
	} else {
		ret = -EINVAL;
		goto out;
	}
	ptr = strsep(&str, ",");
	if (ptr) {
		ret = kstrtoul(ptr, 16, &wp_val);
	} else {
		ret = -EINVAL;
		goto out;
	}

	ptr = strsep(&str, ",");
	if (ptr) {
		ret = kstrtoint(ptr, 10, &wp_repeat);
	} else {
		ret = -EINVAL;
		goto out;
	}

	nvt_wp_early_enable = 1;
out:
	return ret;
}

early_param("nvt_watchpoint", early_nvt_wp_config);

module_init(hw_break_module_init);
module_exit(hw_break_module_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("NOVATEK SP-KSW");
MODULE_DESCRIPTION("Set watchpoint for debugging");
