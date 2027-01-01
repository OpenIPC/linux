// SPDX-License-Identifier: GPL-2.0-only
/* /proc/jz, where the camera drivers put their files */

#include <linux/ingenic-camera.h>
#include <linux/export.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>

static struct proc_dir_entry *root;

struct proc_dir_entry *get_jz_proc_root(void)
{
	return root;
}
EXPORT_SYMBOL_GPL(get_jz_proc_root);

struct proc_dir_entry *jz_proc_mkdir(char *name)
{
	return root ? proc_mkdir(name, root) : NULL;
}
EXPORT_SYMBOL_GPL(jz_proc_mkdir);

static int single_show(struct seq_file *m, void *v)
{
	struct jz_single_file_ops *ops = m->private;
	int ret = 0;

	m->private = ops->data;
	if (ops->read)
		ret = ops->read(m, v);
	m->private = ops;
	/* the drivers return the length, as read() does */
	return ret < 0 ? ret : 0;
}

static int single_open_ops(struct inode *inode, struct file *file)
{
	return single_open(file, single_show, pde_data(inode));
}

static ssize_t single_write(struct file *file, const char __user *buf,
			    size_t len, loff_t *off)
{
	struct seq_file *m = file->private_data;
	struct jz_single_file_ops *ops = m->private;
	ssize_t ret;

	if (!ops->write)
		return -EIO;
	m->private = ops->data;
	ret = ops->write(file, buf, len, off);
	m->private = ops;
	return ret;
}

static const struct proc_ops single_proc_ops = {
	.proc_open	= single_open_ops,
	.proc_read	= seq_read,
	.proc_write	= single_write,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

struct proc_dir_entry *jz_proc_create_data(const char *name, umode_t mode,
					   struct proc_dir_entry *parent,
					   struct jz_single_file_ops *ops,
					   void *data)
{
	ops->data = data;
	return proc_create_data(name, mode, parent, &single_proc_ops, ops);
}
EXPORT_SYMBOL_GPL(jz_proc_create_data);

struct proc_dir_entry *jz_proc_create(const char *name, umode_t mode,
				      struct proc_dir_entry *parent,
				      struct jz_single_file_ops *ops)
{
	return jz_proc_create_data(name, mode, parent, ops, NULL);
}
EXPORT_SYMBOL_GPL(jz_proc_create);

static int __init jz_proc_init(void)
{
	root = proc_mkdir("jz", NULL);
	return root ? 0 : -ENOMEM;
}
subsys_initcall(jz_proc_init);
