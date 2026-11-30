#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_device.h>
#include <linux/debugfs.h>
#include <linux/printk.h>
#include <linux/device.h>
#include <linux/list.h>
#include <linux/of_reserved_mem.h>
#include <linux/dma-mapping.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include <linux/nvt_printk.h>
#include <linux/nvt_device.h>

#define NVT_DEVICE_DRV_NAME	"nvt_device"

/* Device API */
DEFINE_SPINLOCK(dev_list_lock);
LIST_HEAD(dev_list_head);

static inline void nvt_list_add(struct device *dev)
{
	spin_lock(&dev_list_lock);
	list_add_tail(&dev->dev_list, &dev_list_head);
	spin_unlock(&dev_list_lock);
}

static inline void nvt_list_del(struct device *dev)
{
	spin_lock(&dev_list_lock);
	list_del(&dev->dev_list);
	spin_unlock(&dev_list_lock);
}

struct device *nvt_get_device(const char *name)
{
	struct device *dev;

	spin_lock(&dev_list_lock);
	list_for_each_entry(dev, &dev_list_head, dev_list) {
		if (!strcmp(name, nvt_device_name(dev))) {
			spin_unlock(&dev_list_lock);
			return dev;
		}
	}
	spin_unlock(&dev_list_lock);

	return NULL;
}
EXPORT_SYMBOL(nvt_get_device);

const char *nvt_device_name(const struct device *dev)
{
	struct nvt_device_data *data;

	if (likely(dev)) {
		data = nvt_get_device_data(dev);

		if (unlikely(data->non_dts_device))
			return dev_driver_string(dev);
		else
			return dev_name(dev);
	}

	return "(no name)";
}
EXPORT_SYMBOL(nvt_device_name);

/* Proc file system */

#define get_rmem_name(dev) (dev->rmem_name ? dev->rmem_name : "(none)")

static int show_nvt_device_stats(struct seq_file *p, void *v)
{
	int line_nr = *(loff_t *) v;

	if (line_nr == 0) {
		seq_printf(p, "%16s", "dev_name");
		seq_printf(p, "%16s", "kmalloc_size");
		seq_printf(p, "%16s", "get_pages_size");
		seq_printf(p, "%18s", "dma_coherent_size");
		seq_printf(p, "%32s", "cma_region_name");
		seq_putc(p, '\n');
	} else if (line_nr == 1) {
		struct device *dev;
		size_t kmalloc_size;
		size_t pages_size;
		size_t dma_size;

		spin_lock(&dev_list_lock);
		list_for_each_entry(dev, &dev_list_head, dev_list) {
			kmalloc_size = devres_get_kmalloc_size(dev, NULL);
			pages_size = devres_get_free_pages_size(dev, NULL);
			dma_size = devres_get_dma_coherent_size(dev, NULL);

			seq_printf(p, "%16s", nvt_device_name(dev));
			seq_printf(p, "%16zu", kmalloc_size);
			seq_printf(p, "%16zu", pages_size);
			seq_printf(p, "%18zu", dma_size);
			seq_printf(p, "%32s", get_rmem_name(dev));
			seq_putc(p, '\n');
		}
		spin_unlock(&dev_list_lock);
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
	.show  = show_nvt_device_stats
};

static int nvt_device_stats_open(struct inode *inode, struct file *filp)
{
	return seq_open(filp, &int_seq_ops);
}

static const struct file_operations proc_nvt_device_stats_ops = {
	.open		= nvt_device_stats_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= seq_release,
};

static int __init nvt_cma_init(void)
{
	proc_create("nvt_device_stats", 0, NULL, &proc_nvt_device_stats_ops);
	return 0;
}
fs_initcall(nvt_cma_init);

/* Debug file system */

static int debugfs_cmd(void *data, u64 value)
{
	struct device *dev = data;
	int cmd = value;

	dev_info(dev, "cmd = %d\n", cmd);

	if (cmd == 1) {
		struct device *_dev = nvt_get_device("hw_ip2");

		if (dev)
			dev_info(dev, "dev_name: %s\n", nvt_device_name(_dev));
	}

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(cmd_fops, NULL, debugfs_cmd, "%llu\n");

static int debugfs_kmalloc_size_read(void *data, u64 *val)
{
	struct device *dev = data;

	*val = (u64)devres_get_kmalloc_size(dev, NULL);
	return 0;
}

static int debugfs_kmalloc_size_write(void *data, u64 val)
{
	struct device *dev = data;
	u8 *buf;

	buf = devm_kmalloc(dev, val, GFP_KERNEL);
	dev_info(dev, "kmalloc addr: %pK, size: %llu\n", buf, val);

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(kmalloc_fops, debugfs_kmalloc_size_read, debugfs_kmalloc_size_write, "%llu\n");

static int debugfs_get_free_pages_size_read(void *data, u64 *val)
{
	struct device *dev = data;

	*val = (u64)devres_get_free_pages_size(dev, NULL);
	return 0;
}

static int debugfs_get_free_pages_size_write(void *data, u64 val)
{
	struct device *dev = data;
	unsigned long page_addr;

	page_addr = devm_get_free_pages(dev, GFP_KERNEL, val);
	dev_info(dev, "page addr: %lu, order: %llu\n", page_addr, val);

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(get_free_pages_fops, debugfs_get_free_pages_size_read, debugfs_get_free_pages_size_write, "%llu\n");

static int debugfs_dma_coherent_size_read(void *data, u64 *val)
{
	struct device *dev = data;

	*val = (u64)devres_get_dma_coherent_size(dev, NULL);
	return 0;
}

static int debugfs_dma_coherent_size_write(void *data, u64 val)
{
	struct device *dev = data;
	u8 *virt;
	dma_addr_t phys;

	virt = dmam_alloc_coherent(dev, val, &phys, GFP_KERNEL);
	dev_info(dev, "coherent phys: %pad, virt: %pK, size: %llu\n", &phys,
		 virt, val);

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(dma_coherent_fops, debugfs_dma_coherent_size_read, debugfs_dma_coherent_size_write, "%llu\n");

static int kmalloc_size_detail(struct seq_file *file, void *data)
{
	struct device *dev = file->private;

	devres_get_kmalloc_size(dev, file);
	return 0;
}

static int get_free_pages_size_detail(struct seq_file *file, void *data)
{
	struct device *dev = file->private;

	devres_get_free_pages_size(dev, file);
	return 0;
}

static int dma_coherent_size_detail(struct seq_file *file, void *data)
{
	struct device *dev = file->private;

	devres_get_dma_coherent_size(dev, file);
	return 0;
}

static int nvt_device_init_debugfs(struct device *dev)
{
	static struct dentry *top_folder = NULL;

	struct nvt_device_data *data = nvt_get_device_data(dev);
	struct dentry *dentry;

	if (!top_folder) {
		top_folder = debugfs_create_dir(NVT_DEVICE_DRV_NAME, 0);
		if (!top_folder)
			return -EINVAL;
	}

	data->folder = debugfs_create_dir(nvt_device_name(dev), top_folder);
	if (!data->folder)
		return -EINVAL;

	dentry = debugfs_create_file("cmd", 0222, data->folder, dev,
				     &cmd_fops);
	if (!dentry)
		return -EINVAL;

	dentry = debugfs_create_file("kmalloc_size", 0222, data->folder, dev,
				     &kmalloc_fops);
	if (!dentry)
		return -EINVAL;

	dentry = debugfs_create_file("get_free_pages_size", 0222, data->folder,
				     dev, &get_free_pages_fops);
	if (!dentry)
		return -EINVAL;

	dentry = debugfs_create_file("dma_coherent_size", 0222, data->folder,
				     dev, &dma_coherent_fops);
	if (!dentry)
		return -EINVAL;

	dentry = debugfs_create_devm_seqfile(dev, "kmalloc_size_detail",
					     data->folder, kmalloc_size_detail);
	if (!dentry)
		return -EINVAL;

	dentry = debugfs_create_devm_seqfile(dev, "get_free_pages_size_detail",
					     data->folder,
					     get_free_pages_size_detail);
	if (!dentry)
		return -EINVAL;

	dentry = debugfs_create_devm_seqfile(dev, "dma_coherent_size_detail",
					     data->folder,
					     dma_coherent_size_detail);
	if (!dentry)
		return -EINVAL;

	return 0;
}

/* Driver */

int nvt_device_register(struct device *dev)
{
	struct nvt_device_data *data;

	if (unlikely(!dev)) {
		dev_err(dev, "register with NULL dev");
		return -EINVAL;
	}

	/* Prevent double init */
	if (unlikely(nvt_get_device_data(dev))) {
		//dev_err(dev, "register with non-NULL device data");
		return -EINVAL;
	}

	data = devm_kzalloc(dev, sizeof(*data), GFP_KERNEL);
	if (!data) {
		dev_err(dev, "no memory\n");
		return -ENOMEM;
	}
	nvt_set_device_data(dev, data);

	nvt_list_add(dev);

	_nvt_printk_register(dev);

	/* init cma */
	of_reserved_mem_device_init(dev);

	/* init debugfs */
	if (nvt_device_init_debugfs(dev)) {
		dev_err(dev, "failed init debugfs\n");
		goto has_errors;
	}

	dev_info(dev, "nvt_device registered\n");
	return 0;
has_errors:
	nvt_device_unregister(dev);
	return -EINVAL;
}
EXPORT_SYMBOL(nvt_device_register);

int nvt_device_unregister(struct device *dev)
{
	struct nvt_device_data *data;

	if (unlikely(!dev)) {
		dev_err(dev, "unregister with NULL dev");
		return -EINVAL;
	}

	/* prevent double free */
	if (unlikely(!nvt_get_device_data(dev))) {
		dev_err(dev, "unregister with NULL drvdata");
		return -EINVAL;
	}

	/* freeing nvt_device_data */
	data = nvt_get_device_data(dev);
	debugfs_remove_recursive(data->folder);
	devm_kfree(dev, data);
	nvt_set_device_data(dev, NULL);

	nvt_list_del(dev);

	dev_info(dev, "nvt_device unregistered\n");
	return 0;
}
EXPORT_SYMBOL(nvt_device_unregister);

static int nvt_device_probe(struct platform_device *pdev)
{
	return nvt_device_register(&pdev->dev);
	/*
	const struct of_device_id *match;
	match = of_match_device(nvt_device_of_match, dev);
	if (!match) {
		dev_err(dev, "no matching device\n");
		return -ENODEV;
	}
	*/
}

static int nvt_device_remove(struct platform_device *pdev)
{
	return nvt_device_unregister(&pdev->dev);
}

static const struct of_device_id nvt_device_of_match[] = {
	{ .compatible = "nvt,nvt-device", },
	{ /* sentinel */ },
};
MODULE_DEVICE_TABLE(of, nvt_device_of_match);

static struct platform_driver nvt_device_driver = {
	.driver = {
		.name = NVT_DEVICE_DRV_NAME,
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(nvt_device_of_match),
	},
	.probe = nvt_device_probe,
	.remove = nvt_device_remove,
};
//module_platform_driver(nvt_device_driver);

static int __init nvt_device_init(void)
{
	return platform_driver_register(&nvt_device_driver);
}
core_initcall(nvt_device_init);

static void __exit nvt_device_exit(void)
{
	platform_driver_unregister(&nvt_device_driver);
}
module_exit(nvt_device_exit);
