#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/suspend.h>

#include <linux/nvt_printk.h>
#include <linux/nvt_device.h>

struct nvt_printk_params {
	bool btrace;
	bool panic;
	bool profile;
	bool quiet;
};

DEFINE_STATIC_KEY_FALSE(nvt_dbg_profile_key);
EXPORT_SYMBOL(nvt_dbg_profile_key);

static DEFINE_STATIC_KEY_FALSE(quiet_key);

static struct nvt_printk_params params = {
	.btrace = false,
	.panic = false,
	.profile = false,
	.quiet = false,
};

static int __init early_param_nprtk_dump_stack(char *p)
{
	if (!strncmp(p, "on", 2))
		params.btrace = true;
	else
		params.btrace = false;
	return 0;
}
early_param("nprtk_btrace", early_param_nprtk_dump_stack);

static int __init early_param_nprtk_panic(char *p)
{
	if (!strncmp(p, "on", 2))
		params.panic = true;
	else
		params.panic = false;
	return 0;
}
early_param("nprtk_panic", early_param_nprtk_panic);

static int __init early_param_nprtk_profile(char *p)
{
	if (!strncmp(p, "on", 2))
		params.profile = true;
	else
		params.profile = false;
	return 0;
}
early_param("nprtk_profile", early_param_nprtk_profile);

static int __init early_param_nprtk_quiet(char *p)
{
	if (!strncmp(p, "on", 2))
		params.quiet = true;
	else
		params.quiet = false;
	return 0;
}
early_param("nprtk_quiet", early_param_nprtk_quiet);

static void __always_inline _report_error(const struct device *dev,
					  const char *err_msg, const bool stats)
{
	if (unlikely(dev && stats))
		atomic_inc(&nvt_get_device_data(dev)->illegal_cnt);

	pr_err("%s%serror: %ps: %s\n",
	       //(dev) ? dev_driver_string(dev) : "",
	       nvt_device_name(dev),
	       (dev) ? ": " : "",
	       (void*)_RET_IP_,
	       err_msg);
	if (params.btrace)
		dump_stack();
}

#define report_error(dev, err_msg) _report_error((dev), (err_msg), true)
#define report_error_nostats(dev, err_msg) \
				_report_error((dev), (err_msg), false)

static inline void make_panic(void)
{
	if (params.panic)
		BUG();
}

static int __always_inline check_device(const struct device *dev)
{
	if (unlikely(!dev)) {
		report_error(dev, "NULL dev");
		return -EINVAL;
	}

	return 0;
}

struct platform_device *nvt_platform_bundle_simple(struct platform_driver *drv)
{
	struct platform_device *pdev;

	pdev = platform_create_bundle(drv, NULL, NULL, 0, NULL, 0);
	return pdev;
}
EXPORT_SYMBOL(nvt_platform_bundle_simple);

int _nvt_printk_register(struct device *dev)
{
	struct nvt_device_data *data;

	if (unlikely(!dev)) {
		report_error(dev, "register with NULL dev");
		return -EINVAL;
	}

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "register with NULL nvt_device_data");
		return -EINVAL;
	}

	ratelimit_state_init(&data->rs_notice, NVT_NOTICE_RATELIMIT_INTERVAL,
			     NVT_NOTICE_RATELIMIT_BURST);
	ratelimit_set_flags(&data->rs_notice, RATELIMIT_MSG_ON_RELEASE);

	ratelimit_state_init(&data->rs_info, NVT_INFO_RATELIMIT_INTERVAL,
			     NVT_INFO_RATELIMIT_BURST);
	ratelimit_set_flags(&data->rs_info, RATELIMIT_MSG_ON_RELEASE);

	return 0;
}

int nvt_printk_register(struct device *dev)
{
	/* For NTK driver compatibility: NVT Printk is now part of NVT Device */
	int ret;

	ret = nvt_device_register(dev);
	if (!ret)
		nvt_get_device_data(dev)->non_dts_device = true;

	return ret;
}
EXPORT_SYMBOL(nvt_printk_register);

void nvt_printk_unregister(struct device *dev)
{
	/* For NTK driver compatibility: NVT Printk is now part of NVT Device */
	nvt_device_unregister(dev);
}
EXPORT_SYMBOL(nvt_printk_unregister);

static int nvt_printk_emit(int level, const struct device *dev,
			   const char *fmt, ...)
{
	va_list args;
	char textbuf[NVT_PRINTK_LENGTH_LIMIT + 2];
	char *text = textbuf;
	size_t text_len;

	va_start(args, fmt);
	text_len = vscnprintf(text, sizeof(textbuf), fmt, args);
	va_end(args);

	if (unlikely(text_len > NVT_PRINTK_LENGTH_LIMIT)) {
		text[NVT_PRINTK_LENGTH_LIMIT] = '\0';
		report_error(dev, "message too long");
		dev_printk_emit(level, dev, text);
		make_panic();

		/* let caller knows printk failed */
		return 0;
	}

	if (likely(dev))
		atomic_inc(&nvt_get_device_data(dev)->printed_cnt);

	return dev_printk_emit(level, dev, text);
}

static __always_inline int __nvt_printk(const char *level,
					const struct device *dev,
					struct va_format *vaf)
{
	if (static_branch_unlikely(&quiet_key))
		return 0;

	return nvt_printk_emit(level[1] - '0', dev, "%s: %pV",
			       nvt_device_name(dev), vaf);
}

void nvt_emerg(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_EMERG, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->error_cnt);
	report_error_nostats(dev, "please fix nvt_emerg error");
	make_panic();
}
EXPORT_SYMBOL(nvt_emerg);

void nvt_alert(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_ALERT, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->error_cnt);
	report_error_nostats(dev, "please fix nvt_alert error");
	make_panic();
}
EXPORT_SYMBOL(nvt_alert);

void nvt_crit(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_CRIT, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->error_cnt);
	report_error_nostats(dev, "please fix nvt_crit error");
	make_panic();
}
EXPORT_SYMBOL(nvt_crit);

void nvt_err(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_ERR, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->error_cnt);
	report_error_nostats(dev, "please fix nvt_err error");
	make_panic();
}
EXPORT_SYMBOL(nvt_err);

void nvt_warn(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_WARNING, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->warn_cnt);
}
EXPORT_SYMBOL(nvt_warn);

void nvt_notice(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_NOTICE, dev, &vaf);
	va_end(args);

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(!__ratelimit(&data->rs_notice))) {
		report_error(dev, "over threshold");
		return;
	}

	if (unlikely(!len))
		return;

	atomic_inc(&data->notice_cnt);
}
EXPORT_SYMBOL(nvt_notice);

void nvt_notice_probe(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(atomic_read(&data->notice_probe_cnt) ==
		     NVT_NOTICE_PROBE_LIMIT)) {
		report_error(dev, "over limit");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_NOTICE, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->notice_probe_cnt);
}
EXPORT_SYMBOL(nvt_notice_probe);

void nvt_notice_free(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(atomic_read(&data->notice_free_cnt) ==
		     NVT_NOTICE_FREE_LIMIT)) {
		report_error(dev, "over limit");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_NOTICE, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->notice_free_cnt);
}
EXPORT_SYMBOL(nvt_notice_free);

void nvt_info(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_NOTICE, dev, &vaf);
	va_end(args);

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(!__ratelimit(&data->rs_info))) {
		report_error(dev, "over threshold");
		return;
	}

	if (unlikely(!len))
		return;

	atomic_inc(&data->info_cnt);
}
EXPORT_SYMBOL(nvt_info);

void nvt_info_probe(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(atomic_read(&data->info_probe_cnt) ==
		     NVT_INFO_PROBE_LIMIT)) {
		report_error(dev, "over limit");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_NOTICE, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->info_probe_cnt);
}
EXPORT_SYMBOL(nvt_info_probe);

void nvt_info_free(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(atomic_read(&data->info_free_cnt) ==
		     NVT_INFO_FREE_LIMIT)) {
		report_error(dev, "over limit");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_NOTICE, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->info_free_cnt);
}
EXPORT_SYMBOL(nvt_info_free);

static int nvt_dbg_profile_reset(void)
{
	struct device *dev;

	list_for_each_entry(dev, &dev_list_head, dev_list) {
		struct nvt_device_data *data = nvt_get_device_data(dev);

		if (likely(data))
			atomic_set(&data->dbg_profile_cnt, 0);
	}

	return 0;
}

void _nvt_dbg_profile(const struct device *dev, const char *fmt, ...)
{
	struct va_format vaf;
	va_list args;
	int len;
	struct nvt_device_data *data;

	if (unlikely(check_device(dev)))
		return;

	data = nvt_get_device_data(dev);
	if (unlikely(!data)) {
		report_error(dev, "non-registered");
		return;
	}

	if (unlikely(atomic_read(&data->dbg_profile_cnt) ==
		     NVT_DBG_PROFILE_LIMIT)) {
		report_error(dev, "over limit");
		return;
	}

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	len = __nvt_printk(KERN_DEBUG, dev, &vaf);
	va_end(args);

	if (unlikely(!len))
		return;

	atomic_inc(&data->dbg_profile_cnt);
}
EXPORT_SYMBOL(_nvt_dbg_profile);

static int nvt_printk_suspend_notify(struct notifier_block *nb,
				     unsigned long mode, void *_unused)
{
	if (likely(mode == PM_SUSPEND_PREPARE))
		nvt_dbg_profile_reset();

	return 0;
}

static struct notifier_block nvt_dbg_profile_event = {
	.notifier_call = nvt_printk_suspend_notify,
};

/*
 * /proc/nvt_printk_stats
 */
static int show_nvt_printk_stats(struct seq_file *p, void *v)
{
	int line_nr = *(loff_t *) v;

	if (line_nr == 0) {
		seq_printf(p, "%8s", "dev_name");
		seq_printf(p, "%8s", "printed");
		seq_printf(p, "%8s*", "illegal");
		seq_printf(p, "%6s", "err");
		seq_printf(p, "%6s", "warn");
		seq_printf(p, "%8s", "notice");
		seq_printf(p, "%6s", "-probe");
		seq_printf(p, "%5s", "-free");
		seq_printf(p, "%6s", "info");
		seq_printf(p, "%6s", "-probe");
		seq_printf(p, "%5s", "-free");
		seq_printf(p, "%8s", "profile");
		seq_putc(p, '\n');
	} else if (line_nr == 1) {
		struct device *dev;
		struct nvt_device_data *data;

		list_for_each_entry(dev, &dev_list_head, dev_list) {
			data = nvt_get_device_data(dev);
			seq_printf(p, "%8s", nvt_device_name(dev));
			seq_printf(p, "%8d", atomic_read(&data->printed_cnt));
			seq_printf(p, "%8d*", atomic_read(&data->illegal_cnt));
			seq_printf(p, "%6d", atomic_read(&data->error_cnt));
			seq_printf(p, "%6d", atomic_read(&data->warn_cnt));
			seq_printf(p, "%8d", atomic_read(&data->notice_cnt));
			seq_printf(p, "%6d", atomic_read(&data->notice_probe_cnt));
			seq_printf(p, "%5d", atomic_read(&data->notice_free_cnt));
			seq_printf(p, "%6d", atomic_read(&data->info_cnt));
			seq_printf(p, "%6d", atomic_read(&data->info_probe_cnt));
			seq_printf(p, "%5d", atomic_read(&data->info_free_cnt));
			seq_printf(p, "%8d", atomic_read(&data->dbg_profile_cnt));
			seq_putc(p, '\n');
		}
	}

	return 0;
}

static void *int_seq_start(struct seq_file *f, loff_t *pos)
{
	return (*pos <= 1) ? pos : NULL;
}

static void *int_seq_next(struct seq_file *f, void *v, loff_t *pos)
{
	(*pos)++;
	if (*pos > 1)
		return NULL;
	return pos;
}

static void int_seq_stop(struct seq_file *f, void *v)
{
	/* Nothing to do */
}

static const struct seq_operations int_seq_ops = {
	.start = int_seq_start,
	.next  = int_seq_next,
	.stop  = int_seq_stop,
	.show  = show_nvt_printk_stats
};

static int nvt_printk_stats_open(struct inode *inode, struct file *filp)
{
	return seq_open(filp, &int_seq_ops);
}

static const struct file_operations proc_nvt_printk_stats_ops = {
	.open		= nvt_printk_stats_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= seq_release,
};

static int __init nvt_printk_init(void)
{
	int ret;

	ret = register_pm_notifier(&nvt_dbg_profile_event);
	if (ret)
		report_error(NULL, "register pm notifier failed");

	if (unlikely(params.profile))
		static_branch_enable(&nvt_dbg_profile_key);

	if (unlikely(params.quiet))
		static_branch_enable(&quiet_key);

	proc_create("nvt_printk_stats", 0, NULL, &proc_nvt_printk_stats_ops);
	return 0;
}
fs_initcall(nvt_printk_init);
