// SPDX-License-Identifier: GPL-2.0-only
/*
 * /proc/jz/clock/NAME/{enable,rate}, where user space sets the clock of the
 * image sensor on Ingenic T10 to T31.
 */

#include <linux/cleanup.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/err.h>
#include <linux/ingenic-camera.h>
#include <linux/init.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

static char *clock_names[] = {
	"cgu_cim", "cgu_isp", "cgu_vpu", "cgu_ssi", "cgu_sfc", "cgu_lpc",
	"cgu_msc0", "cgu_msc1", "cgu_macphy", "cgu_rsa", "cgu_i2s",
	"cgu_i2s_spk", "cgu_i2s_mic", "cgu_ddr",
};

struct proc_clock {
	struct clk *clk;
	bool on;		/* switched on through this file */
};

static struct proc_clock clocks[ARRAY_SIZE(clock_names)];
static DEFINE_MUTEX(clock_lock);

static int enable_show(struct seq_file *m, void *v)
{
	struct proc_clock *c = m->private;

	seq_printf(m, "%s\n", __clk_is_enabled(c->clk) ? "enabled" : "disabled");
	return 0;
}

static ssize_t enable_write(struct file *file, const char __user *buf,
			    size_t len, loff_t *off)
{
	struct proc_clock *c = pde_data(file_inode(file));
	char on;
	int ret;

	if (!len)
		return 0;
	if (get_user(on, buf))
		return -EFAULT;

	guard(mutex)(&clock_lock);

	if (on == '1' && !c->on) {
		ret = clk_prepare_enable(c->clk);
		if (ret)
			return ret;
		c->on = true;
	} else if (on == '0' && c->on) {
		clk_disable_unprepare(c->clk);
		c->on = false;
	}

	return len;
}

static int rate_show(struct seq_file *m, void *v)
{
	struct proc_clock *c = m->private;

	seq_printf(m, "rate: %lu\n", clk_get_rate(c->clk));
	return 0;
}

static ssize_t rate_write(struct file *file, const char __user *buf,
			  size_t len, loff_t *off)
{
	struct proc_clock *c = pde_data(file_inode(file));
	unsigned long rate;
	int ret;

	ret = kstrtoul_from_user(buf, len, 0, &rate);
	if (!ret)
		ret = clk_set_rate(c->clk, rate);

	return ret ?: len;
}

static int enable_open(struct inode *inode, struct file *file)
{
	return single_open(file, enable_show, pde_data(inode));
}

static int rate_open(struct inode *inode, struct file *file)
{
	return single_open(file, rate_show, pde_data(inode));
}

static const struct proc_ops enable_ops = {
	.proc_open = enable_open,
	.proc_read = seq_read,
	.proc_write = enable_write,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static const struct proc_ops rate_ops = {
	.proc_open = rate_open,
	.proc_read = seq_read,
	.proc_write = rate_write,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static int __init clock_proc_init(void)
{
	struct proc_dir_entry *root, *dir;
	unsigned int i;

	root = jz_proc_mkdir("clock");
	if (!root)
		return -ENOMEM;

	for (i = 0; i < ARRAY_SIZE(clock_names); i++) {
		struct proc_clock *c = &clocks[i];

		/* not every chip has all of them */
		c->clk = clk_get_sys(NULL, clock_names[i]);
		if (IS_ERR(c->clk))
			continue;

		dir = proc_mkdir(clock_names[i], root);
		if (!dir)
			return -ENOMEM;
		proc_create_data("enable", 0600, dir, &enable_ops, c);
		proc_create_data("rate", 0600, dir, &rate_ops, c);
	}

	return 0;
}
device_initcall(clock_proc_init);
