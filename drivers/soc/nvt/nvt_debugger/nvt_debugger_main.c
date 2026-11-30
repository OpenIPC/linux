/*
 *  drivers/soc/nvt/nvt_debugger/nvt_debugger_main.c
 *
 *  Copyright (C) Novatek Microelectronics Corp 
 *
 */
#include <linux/init.h> 
#include <linux/module.h> 
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <uapi/linux/stat.h>

#define nvtdbg_attr(_name) \
static struct kobj_attribute _name##_attr = {	\
	.attr	= {				\
		.name = __stringify(_name),	\
		.mode = 0644,			\
	},					\
	.show	= show_##_name,			\
	.store	= store_##_name,		\
}

#define nvtdbg_attr_ro(_name) \
static struct kobj_attribute _name##_attr = {	\
	.attr	= {				\
		.name = __stringify(_name),	\
		.mode = S_IRUGO,		\
	},					\
	.show	= show_##_name,			\
}

#define nvtdbg_attr_wo(_name) \
static struct kobj_attribute _name##_attr = {	\
	.attr	= {				\
		.name = __stringify(_name),	\
		.mode = S_IWUGO,		\
	},					\
	.store	= store_##_name,			\
}
static struct kobject *nvtdbg_dir;

#ifdef CONFIG_NVTDBG_HW_BREAKPOINT_SET
#include <linux/kallsyms.h>
#include <linux/perf_event.h>
#include <linux/hw_breakpoint.h>
#include <linux/dma-mapping.h>

#define PRINT_WP(fmt , args ...)  	 pr_emerg(fmt, ##args)
struct perf_event * __percpu *kdbg_wpp;
struct perf_event * __percpu *kdbg_wpp_x;
struct perf_event_attr attr_f;

static atomic_t g_wp_status = ATOMIC_INIT(0);
static unsigned executed_wp;
static int nvt_wp_early_enable;
static unsigned long wp_test_addr;
static unsigned long wp_addr;
module_param(wp_addr, ulong, S_IRUGO);
static unsigned int wp_repeat = 1;
module_param(wp_repeat, uint, S_IRUGO);
static unsigned long wp_val;
module_param(wp_val, ulong, S_IRUGO);

/* return 1 : print dump_stack()      *
 * return 0 : not print dump_stack()  */
static int is_dump_stack(void)
{
	int d = 0;
	/* print mem for checking */
	PRINT_WP("Now it is writing value: 0x%lx\n", *(unsigned long *)wp_addr);
	PRINT_WP("Watch value: 0x%lx\n", wp_val);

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

	/* oops_in_progress ++ is used for avoid WARN_ON in smp_call_function_single */
	oops_in_progress++;
#if CONFIG_SMP
	unregister_hw_breakpoint(per_cpu(*kdbg_wpp_x, this_cpu));
#else
	unregister_wide_hw_breakpoint(kdbg_wpp_x);
#endif

	if (is_dump_stack()) {

		/* dump stack / backtrace when write value to wp_addr */
		dump_stack();
#ifdef CONFIG_ARM64
		PRINT_WP("x trap addr:0x%llX\n", regs->pc);
#else
		PRINT_WP("x trap addr:0x%lX\n", regs->ARM_pc);
#endif
		PRINT_WP("hit ! [0x%08lX] 0x%08X\n", wp_addr,
						*(unsigned int *)wp_addr);
	}

	executed_wp++;
	/* !wp_repeat (wp_repeat=0), means always enable */
	if (executed_wp < wp_repeat || !wp_repeat) {
#if CONFIG_SMP
		per_cpu(*kdbg_wpp, this_cpu) =
		perf_event_create_kernel_counter(&attr_f, this_cpu,
					NULL, kdbg_wp_handler, NULL);
#else
		kdbg_wpp =
		register_wide_hw_breakpoint(&attr_f, kdbg_wp_handler, NULL);
#endif
	} else {
		atomic_set(&g_wp_status, 0);
		PRINT_WP("Turn off watchpoint\n");
	}
	/* After unregister/register hw break point, make oops_in_progress -- */
	oops_in_progress--;
	put_cpu();
}

static void kdbg_wp_handler(struct perf_event *bp,
			       struct perf_sample_data *data,
			       struct pt_regs *regs)
{
	struct perf_event_attr attr_x;
	int this_cpu = get_cpu();
	struct perf_event *tbp;
	int err;

	PRINT_WP("Value will be changed by cpu %d\n", this_cpu);
	PRINT_WP("Current data_addr:0x%08lX data_val:0x%08X\n",
			wp_addr, *(unsigned int *)wp_addr);

	/* oops_in_progress ++ is used for avoid WARN_ON in smp_call_function_single */
	oops_in_progress++;
	/* We just unregister this CPU */
#if CONFIG_SMP
	unregister_hw_breakpoint(per_cpu(*kdbg_wpp, this_cpu));
#else
	unregister_wide_hw_breakpoint(kdbg_wpp);
#endif

	hw_breakpoint_init(&attr_x);
#ifdef CONFIG_ARM64
	attr_x.bp_addr = regs->pc + AARCH64_INSN_SIZE;
#else
	attr_x.bp_addr = regs->ARM_pc + 4;
#endif
	attr_x.bp_len = HW_BREAKPOINT_LEN_4;
	attr_x.bp_type = HW_BREAKPOINT_X;

	PRINT_WP("next inst_addr:0x%llX\n", attr_x.bp_addr);
#if CONFIG_SMP
	tbp = perf_event_create_kernel_counter(&attr_x, this_cpu,
				NULL, kdbg_wp_handler_x, NULL);
	if (IS_ERR(tbp)) {
		err = PTR_ERR(tbp);
		PRINT_WP("cpu:%d register attr_x failed, err:%d\n", this_cpu, err);
	}
	per_cpu(*kdbg_wpp_x, this_cpu) = tbp;
#else
	kdbg_wpp_x = register_wide_hw_breakpoint(&attr_x,
					kdbg_wp_handler_x, NULL);
	if (IS_ERR((void __force *)kdbg_wpp_x)) {
		int ret;

		ret = PTR_ERR((void __force *)kdbg_wpp_x);
		PRINT_WP("Fail register %d\n", ret);
	}
#endif
	/* After unregister/register hw break point, make oops_in_progress -- */
	oops_in_progress--;

	put_cpu();

}

static int disable_wp(void)
{
	int ret = 0;

	unregister_wide_hw_breakpoint(kdbg_wpp);
	executed_wp = 0;
	atomic_set(&g_wp_status, 0);

	return ret;
}

static int enable_wp(void)
{
	int ret = 0;

	if (wp_addr == 0) {
		PRINT_WP("\033[1;31mSet address of watchpoint first.\033[0m\n");
		ret = 1;
		goto fail;
	}

	kdbg_wpp_x = alloc_percpu(typeof(*kdbg_wpp_x));

	hw_breakpoint_init(&attr_f);

	attr_f.bp_addr = wp_addr;
	attr_f.bp_len = HW_BREAKPOINT_LEN_8;
	attr_f.bp_type = HW_BREAKPOINT_W;

	kdbg_wpp = register_wide_hw_breakpoint(&attr_f, kdbg_wp_handler, NULL);
	if (IS_ERR((void __force *)kdbg_wpp)) {
		ret = PTR_ERR((void __force *)kdbg_wpp);
		goto fail;
	}

	executed_wp = 0;
	atomic_set(&g_wp_status, !atomic_read(&g_wp_status));
	PRINT_WP("Set HW Breakpoint\n");
	PRINT_WP("Installed at [0x%08lX] to watch writing\n", wp_addr);
	PRINT_WP("Now the value is 0x%08X\n", *(unsigned int *)wp_addr);
	PRINT_WP("Watch value 0x%lx %lu repeat %d\n", wp_val, wp_val, wp_repeat);
	return ret;

fail:
	PRINT_WP("Watchpoint registration failed, g_wp_status:%d ret:%d\n",
		atomic_read(&g_wp_status), ret);
	return ret;
}

static ssize_t store_nvt_wp(struct kobject *kobj,
				    struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	int ret;
	unsigned long address;
	unsigned long value;
	int repeat;

	if (atomic_read(&g_wp_status)) {
		PRINT_WP("\033[1;31mPlease turn off watchpoint first\033[0m\n");
		return count;
	}
	ret = sscanf(buf, "%lx %lx %d", &address, &value, &repeat);

	wp_addr = address;
	if (wp_addr == 0) {
		PRINT_WP("\033[1;31mAddress of watchpoint is invalid\033[0m\n");
		return -EINVAL;
	}

	wp_val = value;

	wp_repeat = repeat;

	return count;
}

static ssize_t show_nvt_wp(struct kobject *kobj, struct kobj_attribute *attr,
					char *buf)
{
	return sprintf(buf, "0x%lx 0x%lx %d\n", wp_addr, wp_val, wp_repeat);
}

nvtdbg_attr(nvt_wp);

static ssize_t store_nvt_wp_onoff(struct kobject *kobj,
				    struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	int ret;
	unsigned long val;

	ret = kstrtoul(buf, 10, &val);
	if (ret)
		return -EINVAL;

	if (val == 1) {
		if (wp_addr == 0) {
			PRINT_WP("\033[1;31mSet address first\033[0m\n");
			return -EINVAL;
		}
		if (enable_wp())
			return -EINVAL;
	} else {
		disable_wp();
	}

	return count;
}

static ssize_t show_nvt_wp_onoff(struct kobject *kobj, struct kobj_attribute *attr,
					char *buf)
{
	return sprintf(buf, "%d\n", atomic_read(&g_wp_status));
}

nvtdbg_attr(nvt_wp_onoff);

static ssize_t store_nvt_wp_test(struct kobject *kobj,
				    struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	int ret;
	unsigned long val;

	ret = kstrtoul(buf, 16, &val);
	if (ret)
		return -EINVAL;

	if (wp_addr == 0) {
		PRINT_WP("\033[1;31mSet address first\033[0m\n");
		return -EINVAL;
	}

	PRINT_WP("Now write addr:0x%lX, 0x%lx\n", wp_addr, val);
	(*(phys_addr_t *)wp_addr) = val;

	return count;
}

static ssize_t show_nvt_wp_test(struct kobject *kobj, struct kobj_attribute *attr,
					char *buf)
{
	return sprintf(buf, "target test address:0x%p\n", &wp_test_addr);
}

nvtdbg_attr(nvt_wp_test);
#endif

static ssize_t store_tskpid(struct kobject *kobj, struct kobj_attribute *attr,
			 const char *buf, size_t count)
{
	struct task_struct *task;
	pid_t pid = simple_strtoul(buf, NULL, 10);

	rcu_read_lock();
	task = find_task_by_vpid(pid);
	if (task)
		sched_show_task(task);
	else
		pr_info("Invalid pid %d\n", pid);
	rcu_read_unlock();

	return count;
}

nvtdbg_attr_wo(tskpid);

static int __init nvt_debugger_init (void) 
{ 
	int ret = 0;

	nvtdbg_dir = kobject_create_and_add("nvt_debugger", kernel_kobj);
	if (nvtdbg_dir == NULL) {
		pr_err("create nvt_debugger directory fail !\n");
		ret = -ENOMEM;
		goto out;
	}

	ret = sysfs_create_file(nvtdbg_dir, &tskpid_attr.attr);
	if (ret) {
		pr_err("create tskpid node fail !\n");
		goto remove_dir;
	}

#ifdef CONFIG_NVTDBG_HW_BREAKPOINT_SET
	ret = sysfs_create_file(nvtdbg_dir, &nvt_wp_attr.attr);
	if (ret) {
		pr_err("create nvt wp node fail !\n");
		goto remove_dir;
	}

	ret = sysfs_create_file(nvtdbg_dir, &nvt_wp_onoff_attr.attr);
	if (ret) {
		pr_err("create nvt wp onoff node fail !\n");
		goto remove_dir;
	}

	ret = sysfs_create_file(nvtdbg_dir, &nvt_wp_test_attr.attr);
	if (ret) {
		pr_err("create nvt wp node fail !\n");
		goto remove_dir;
	}

	if (nvt_wp_early_enable == 1) {
		if (enable_wp()) {
			pr_err("Enable watchpoint fail !\n");
		}
	}
#endif
	return ret;

remove_dir:
	kobject_put(nvtdbg_dir);
out:
	return ret; 
} 

static void __exit nvt_debugger_exit (void) 
{ 
	kobject_put(nvtdbg_dir);
} 

#ifdef CONFIG_NVTDBG_HW_BREAKPOINT_SET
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
#endif

module_init(nvt_debugger_init); 
module_exit(nvt_debugger_exit); 
MODULE_LICENSE("GPL"); 
MODULE_AUTHOR("Novatek");
