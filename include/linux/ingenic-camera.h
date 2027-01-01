/* SPDX-License-Identifier: GPL-2.0 */
/*
 * What the camera drivers of Ingenic T10 to T41 share: the memory that the
 * boot arguments keep from Linux, cache maintenance for it, and /proc/jz.
 */
#ifndef _LINUX_INGENIC_CAMERA_H
#define _LINUX_INGENIC_CAMERA_H

#include <linux/dma-direction.h>
#include <linux/types.h>

struct proc_dir_entry;
struct seq_file;
struct file;

struct ingenic_mem {
	phys_addr_t base;
	size_t size;
};

/* rmem=size@base: frames and streams, nmem=size@base: the neural network unit */
extern struct ingenic_mem ingenic_rmem, ingenic_nmem;
/* ispmem=size@base, part of the memory above or next to it */
extern unsigned long ispmem_base, ispmem_size;

static inline bool ingenic_mem_contains(const struct ingenic_mem *m,
					phys_addr_t addr, size_t len)
{
	return addr >= m->base && len <= m->size &&
	       addr - m->base <= m->size - len;
}

/* addr: an address of the calling program */
int ingenic_user_cache_sync(unsigned long addr, size_t len,
			    enum dma_data_direction dir);
/* addr: any physical address of RAM, also one that Linux does not manage */
void ingenic_phys_cache_sync(phys_addr_t addr, size_t len,
			     enum dma_data_direction dir);

/* /proc/jz */
struct jz_single_file_ops {
	ssize_t (*read)(struct seq_file *m, void *v);
	ssize_t (*write)(struct file *file, const char __user *buf,
			 size_t len, loff_t *off);
	void *data;
};

struct proc_dir_entry *get_jz_proc_root(void);
struct proc_dir_entry *jz_proc_mkdir(char *name);
struct proc_dir_entry *jz_proc_create(const char *name, umode_t mode,
				      struct proc_dir_entry *parent,
				      struct jz_single_file_ops *ops);
struct proc_dir_entry *jz_proc_create_data(const char *name, umode_t mode,
					   struct proc_dir_entry *parent,
					   struct jz_single_file_ops *ops,
					   void *data);

#endif
