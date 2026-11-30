#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

#include "ubi/ubi.h"
#include <linux/mtd/mtd_nand_statistic.h>

static DEFINE_MUTEX(nand_ec_mutex);

static unsigned char ec_statistic_enable;

static struct nand_ec_statistic_t {
	unsigned int *peb_ec;
	unsigned int peb_num;
	struct ubi_device *ubi_devices[UBI_MAX_DEVICES];
	unsigned int ubi_device_num;
} g_nand_ec_info;

#ifdef CONFIG_PROC_FS

static int ec_statistic_enable_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%d\n", ec_statistic_enable);
	return 0;
}

static int ec_statistic_enable_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, ec_statistic_enable_show, NULL);
}

static ssize_t ec_statistic_enable_proc_write(struct file *file,
					      const char __user *buffer,
					      size_t count, loff_t *pos)
{
	char enable;
	unsigned int i;

	if (count > 0) {
		if (get_user(enable, buffer)) {
			pr_info("get_user fail\n");
			return -EFAULT;
		}

		if (enable == '0')
			ec_statistic_enable = 0;
		else if (enable == '1')
			ec_statistic_enable = 1;

		if (ec_statistic_enable == 1) {
			pr_info("Enable ec statistic and reset all record.\n");

			mutex_lock(&nand_ec_mutex);
			for (i = 0; i < g_nand_ec_info.peb_num; i++)
				g_nand_ec_info.peb_ec[i] = 0;

			mutex_unlock(&nand_ec_mutex);
		}
	}
	return count;
}

static const struct file_operations ec_statistic_proc_ops = {
	.open		= ec_statistic_enable_proc_open,
	.read		= seq_read,
	.write		= ec_statistic_enable_proc_write,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static int mtd_peb_ec_proc_show(struct seq_file *m, void *v)
{
	unsigned int i;

	if (!ec_statistic_enable) {
		seq_puts(m, "ec statistic is not enabled.\n");
		return 0;
	}

	mutex_lock(&nand_ec_mutex);
	for (i = 0; i < g_nand_ec_info.peb_num; i++) {
		if (!!i && i%8 == 0)
			seq_puts(m, "\n");

		seq_printf(m, "%4d:%4d,\t", i, g_nand_ec_info.peb_ec[i]);
	}
	seq_puts(m, "\n");
	mutex_unlock(&nand_ec_mutex);
	return 0;
}

static int mtd_peb_ec_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, mtd_peb_ec_proc_show, NULL);
}

static const struct file_operations mtd_peb_ec_proc_ops = {
	.open		= mtd_peb_ec_proc_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};


static int ubi_vol_info_proc_show(struct seq_file *m, void *v)
{
	unsigned int i, vol_num = 0, ubi_num = 0;
	struct ubi_device *ubi;
	struct ubi_volume *vol;

	if (!ec_statistic_enable) {
		seq_puts(m, "ec statistic is not enabled.\n");
		return 0;
	}

	if (g_nand_ec_info.ubi_devices == NULL) {
		seq_puts(m, "ubi device is not exist.\n");
		return 0;
	}

	mutex_lock(&nand_ec_mutex);
	for (ubi_num = 0; ubi_num < UBI_MAX_DEVICES; ubi_num++) {
		ubi = g_nand_ec_info.ubi_devices[ubi_num];
		if (!ubi)
			continue;

		for (vol_num = 0; vol_num < ubi->vtbl_slots; vol_num++) {
			vol = ubi->volumes[vol_num];

			if (vol == NULL || vol->name_len <= 0)
				continue;

			seq_puts(m, "===========================\n");
			seq_printf(m, "ubi %d: \"%s\" vol %d: \"%s\"  LEB:PEB\n",
			       ubi->ubi_num, ubi->ubi_name, vol_num, vol->name);
			seq_puts(m, "===========================\n");
			if (vol->eba_tbl == NULL) {
				seq_puts(m, "EBA table does not exist\n");
				continue;
			}

			for (i = 0; i < vol->reserved_pebs; i++) {
				if (!!i && i%8 == 0)
					seq_puts(m, "\n");

				seq_printf(m, "%4d:%4d,\t", i, vol->eba_tbl[i]);
			}
			seq_puts(m, "\n");
		}
	}
	mutex_unlock(&nand_ec_mutex);
	return 0;
}


static int ubi_vol_info_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, ubi_vol_info_proc_show, NULL);
}

static const struct file_operations ubi_vol_info_proc_ops = {
	.open		= ubi_vol_info_proc_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};
#endif /* CONFIG_PROC_FS */

static struct proc_dir_entry *fd;
static u64 block_size;

int mtd_nand_statistic_init(u64 mtd_sz, u64 block_sz)
{
	int ubi_num;
	u64 array_size;

	ec_statistic_enable = 0;
	block_size = block_sz;
	array_size = div_u64(mtd_sz, block_sz) * sizeof(unsigned int);

	g_nand_ec_info.peb_num = div_u64(mtd_sz, block_sz);
	g_nand_ec_info.peb_ec = kmalloc(array_size, GFP_KERNEL);
	memset(g_nand_ec_info.peb_ec, 0, array_size);

	g_nand_ec_info.ubi_device_num = 0;
	for (ubi_num = 0; ubi_num < UBI_MAX_DEVICES; ubi_num++)
		g_nand_ec_info.ubi_devices[ubi_num] = NULL;

	fd = proc_create("nand_ec_statistic", 0, NULL, &ec_statistic_proc_ops);
	fd = proc_create("nand_peb_ec_info", 0, NULL, &mtd_peb_ec_proc_ops);
	fd = proc_create("ubi_vol_info", 0, NULL, &ubi_vol_info_proc_ops);

	return 0;
}


int mtd_nand_ec_add(u64 addr)
{
	mutex_lock(&nand_ec_mutex);
	if (fd)
		g_nand_ec_info.peb_ec[div_u64(addr, block_size)]++;
	mutex_unlock(&nand_ec_mutex);
	return 0;
}

void mtd_nand_set_ubi_devices(void *temp, int ubi_num)
{
	struct ubi_device *ubi_dev = (struct ubi_device *)temp;

	g_nand_ec_info.ubi_devices[ubi_num] = ubi_dev;
	g_nand_ec_info.ubi_device_num++;
	g_nand_ec_info.ubi_device_num &= 0x7FFFFFFF;
}

void mtd_nand_remove_ubi_devices(int ubi_num)
{
	g_nand_ec_info.ubi_devices[ubi_num] = NULL;
	g_nand_ec_info.ubi_device_num--;
}
