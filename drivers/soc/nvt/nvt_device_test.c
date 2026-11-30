#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/kthread.h>
#include <linux/random.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/nvt_device.h>
#include <linux/nvt_printk.h>

#define DEVICE_COUNT	6
#define ALLOC_COUNT	32

struct thread_data
{
	struct device *dev;
	struct task_struct *task;
	u8 *kmalloc[ALLOC_COUNT];
	u8 *pages[ALLOC_COUNT];

	/* DMA */
	u8 *virt[ALLOC_COUNT];
	dma_addr_t phys[ALLOC_COUNT];
	size_t size[ALLOC_COUNT];
};

static struct thread_data data[DEVICE_COUNT];

static void random_kmalloc(struct thread_data *data)
{
	struct device *dev = data->dev;
	int t = get_random_int() % ALLOC_COUNT; /* target */

	if (data->kmalloc[t]) {
		devm_kfree(dev, data->kmalloc[t]);
		data->kmalloc[t] = NULL;
	} else {
		size_t size = get_random_long() % 8192 + 1;

		data->kmalloc[t] = (u8*)devm_kzalloc(dev, size, GFP_KERNEL);
		if (data->kmalloc[t])
			memset(data->kmalloc[t], 0xAB, size);
		else
			nvt_err(dev, "kmalloc failed, size = %zu\n", size);
	}
}

static void random_pages(struct thread_data *data)
{
	struct device *dev = data->dev;
	int t = get_random_int() % ALLOC_COUNT; /* target */

	if (data->pages[t]) {
		devm_free_pages(dev, (unsigned long)data->pages[t]);
		data->pages[t] = NULL;
	} else {
		int order = get_random_int() % 3 + 1;

		data->pages[t] = (u8*)devm_get_free_pages(dev, GFP_KERNEL, order);
		if (data->pages[t])
			memset(data->pages[t], 0xCD, 1 << order);
		else
			nvt_err(dev, "page alloc failed, size = %zu\n", 1 << order);
	}
}

static void random_dma(struct thread_data *data)
{
	struct device *dev = data->dev;
	int t = get_random_int() % ALLOC_COUNT; /* target */

	if (data->virt[t]) {
		memset(data->virt[t], 0, data->size[t]);
		dmam_free_coherent(dev, data->size[t], data->virt[t], data->phys[t]);
		data->virt[t] = NULL;
	} else {
		data->size[t] = (2 << 20) / ALLOC_COUNT; /* fix size to avoid fragmentation */
		data->virt[t] = (u8*)dmam_alloc_coherent(dev, data->size[t], &data->phys[t], GFP_KERNEL);
		if (data->virt[t])
			memset(data->virt[t], 0xEF, data->size[t]);
		else
			nvt_err(dev, "cma alloc failed, size = %zu\n", data->size[t]);
	}
}

static int test_thread(void *arg)
{
	struct thread_data *data = arg;
	//struct device *dev = data->dev;

	while (1) {
		int type = get_random_int() % 3;
		int ms = 100 + get_random_int() % 100;

		if (type == 0)
			random_kmalloc(data);
		else if (type == 1)
			random_pages(data);
		else if (type == 2)
			random_dma(data);

		mdelay(ms);
	}

	return 0;
}

static int __init nvt_device_test_init(void)
{
	int i;

	memset(data, 0, sizeof(data));

	data[0].dev = nvt_get_device("nvt_d0");
	data[1].dev = nvt_get_device("nvt_d1");
	data[2].dev = nvt_get_device("nvt_d2");
	data[3].dev = nvt_get_device("nvt_d3");
	data[4].dev = nvt_get_device("nvt_d4");
	data[5].dev = nvt_get_device("nvt_d5");

	for (i = 0; i < DEVICE_COUNT; i++) {
		nvt_info(data[i].dev, "%s (dev[%d]) inited\n",
			 nvt_device_name(data[i].dev), i);
		data[i].task = kthread_run(test_thread, &data[i],
					   nvt_device_name(data[i].dev));
	}

	return 0;
}
device_initcall(nvt_device_test_init);
