#ifndef _NVT_DEVICE_H_
#define _NVT_DEVICE_H_

#include <linux/device.h>
#include <linux/atomic.h>
#include <linux/ratelimit.h>

struct nvt_device_data
{
	struct dentry *folder;

	/* For NVT Printk */
	bool non_dts_device;
	atomic_t printed_cnt;
	atomic_t illegal_cnt;

	atomic_t error_cnt;
	atomic_t warn_cnt;
	atomic_t notice_cnt;
	atomic_t info_cnt;

	atomic_t notice_probe_cnt;
	atomic_t info_probe_cnt;

	atomic_t notice_free_cnt;
	atomic_t info_free_cnt;

	atomic_t dbg_profile_cnt;

	struct ratelimit_state rs_notice;
	struct ratelimit_state rs_info;
};

struct device *nvt_get_device(const char *name);
const char *nvt_device_name(const struct device *dev);

static inline struct nvt_device_data *nvt_get_device_data(const struct device *dev)
{
	if (dev)
		return (struct nvt_device_data *)dev->dev_data;

	return NULL;
}

static inline void nvt_set_device_data(struct device *dev,
				       struct nvt_device_data *data)
{
	if (dev)
		dev->dev_data = data;
}

extern struct list_head dev_list_head;

int nvt_device_register(struct device *dev);
int nvt_device_unregister(struct device *dev);

size_t devres_get_kmalloc_size(struct device *dev, struct seq_file *file);
size_t devres_get_free_pages_size(struct device *dev, struct seq_file *file);
size_t devres_get_dma_coherent_size(struct device *dev, struct seq_file *file);

#endif
