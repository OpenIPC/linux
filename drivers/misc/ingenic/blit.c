// SPDX-License-Identifier: GPL-2.0-only
/*
 * The 2D units of Ingenic cameras: what /dev/ipu, /dev/dbox and /dev/i2d
 * share. A program hands over the physical addresses of its pictures, mostly
 * in the memory of rmem=, and waits until the unit is done.
 *
 * Copyright (C) 2015-2022 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/capability.h>
#include <linux/clk.h>
#include <linux/fs.h>
#include <linux/ingenic-camera.h>
#include <linux/interrupt.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/sizes.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#include "blit.h"

/* The user interface, as the vendor kernels have it */
#define BLIT_START		106
#define BLIT_FREE_BUF		114
#define BLIT_GET_BUF		115
#define BLIT_BUF_LOCK		116
#define BLIT_BUF_UNLOCK		117
#define BLIT_FLUSH_CACHE	118

struct blit_buf_info {
	__u32 vaddr;		/* the kernel's: of no use to a program */
	__u32 paddr;
	__u32 paddr_align;
	__u32 size;
};

struct blit_flush {
	__u32 addr;
	__u32 size;
};

#define BLIT_BUF_SIZE		SZ_2M
#define BLIT_PARAM_MAX		1024

static irqreturn_t blit_interrupt(int irq, void *data)
{
	struct blit *b = data;

	if (b->ops->irq(b))
		complete(&b->done);

	return IRQ_HANDLED;
}

static int blit_run(struct blit *b, const void *param)
{
	int ret;

	guard(mutex)(&b->lock);

	ret = clk_bulk_prepare_enable(b->num_clks, b->clks);
	if (ret)
		return ret;
	reinit_completion(&b->done);
	enable_irq(b->irq);

	ret = b->ops->start(b, param);
	if (!ret && !wait_for_completion_timeout(&b->done,
				msecs_to_jiffies(b->ops->timeout_ms))) {
		dev_warn(b->dev, "timeout\n");
		ret = -ETIMEDOUT;
	}
	if (ret)
		b->ops->stop(b);

	disable_irq(b->irq);
	clk_bulk_disable_unprepare(b->num_clks, b->clks);

	return ret;
}

static int blit_get_buf(struct blit *b, void __user *user)
{
	struct blit_buf_info info = { .size = BLIT_BUF_SIZE };

	guard(mutex)(&b->lock);

	if (!b->buf) {
		b->buf = (void *)__get_free_pages(GFP_KERNEL | __GFP_ZERO,
						  get_order(BLIT_BUF_SIZE));
		if (!b->buf)
			return -ENOMEM;
		ingenic_phys_cache_sync(virt_to_phys(b->buf), BLIT_BUF_SIZE,
					DMA_BIDIRECTIONAL);
	}
	info.paddr = virt_to_phys(b->buf);
	info.paddr_align = info.paddr;
	info.vaddr = info.paddr;

	return copy_to_user(user, &info, sizeof(info)) ? -EFAULT : 0;
}

static void blit_free_buf(struct blit *b)
{
	guard(mutex)(&b->lock);

	free_pages((unsigned long)b->buf, get_order(BLIT_BUF_SIZE));
	b->buf = NULL;
}

static long blit_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct blit *b = container_of(file->private_data, struct blit, misc);
	void __user *user = (void __user *)arg;
	u32 param[BLIT_PARAM_MAX / 4];
	struct blit_flush flush;
	long left;

	if (_IOC_TYPE(cmd) != b->ops->magic || _IOC_DIR(cmd) != _IOC_NONE)
		return -ENOTTY;

	switch (_IOC_NR(cmd)) {
	case BLIT_START:
		if (copy_from_user(param, user, b->param_size))
			return -EFAULT;
		return blit_run(b, param);

	case BLIT_GET_BUF:
		return blit_get_buf(b, user);

	case BLIT_FREE_BUF:
		blit_free_buf(b);
		return 0;

	case BLIT_BUF_LOCK:
		if (!b->ops->buf_lock)
			return 0;
		left = wait_for_completion_killable_timeout(&b->buf_free,
							    2 * HZ);
		return left > 0 ? 0 : left ? left : -ETIMEDOUT;

	case BLIT_BUF_UNLOCK:
		if (!b->ops->buf_lock)
			return -ENOTTY;
		complete(&b->buf_free);
		return 0;

	case BLIT_FLUSH_CACHE:
		if (copy_from_user(&flush, user, sizeof(flush)))
			return -EFAULT;
		/*
		 * The libraries ask for more than they have, to get all of
		 * the cache flushed: no error for what is not there.
		 */
		ingenic_user_cache_sync(flush.addr, flush.size,
					DMA_BIDIRECTIONAL);
		return 0;
	}

	return -ENOTTY;
}

/* Like /dev/mem: the units read and write any address a program gives them. */
static int blit_open(struct inode *inode, struct file *file)
{
	if (!capable(CAP_SYS_RAWIO))
		return -EPERM;

	return nonseekable_open(inode, file);
}

static const struct file_operations blit_fops = {
	.owner = THIS_MODULE,
	.open = blit_open,
	.unlocked_ioctl = blit_ioctl,
};

int blit_probe(struct platform_device *pdev, const struct blit_ops *ops,
	       size_t param_size)
{
	struct device *dev = &pdev->dev;
	struct blit *b;
	int ret;

	if (WARN_ON(param_size > BLIT_PARAM_MAX))
		return -EINVAL;

	b = devm_kzalloc(dev, sizeof(*b), GFP_KERNEL);
	if (!b)
		return -ENOMEM;

	b->ops = ops;
	b->param_size = param_size;
	b->chip = device_get_match_data(dev);
	b->dev = dev;
	mutex_init(&b->lock);
	init_completion(&b->done);
	init_completion(&b->buf_free);
	complete(&b->buf_free);

	b->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(b->base))
		return PTR_ERR(b->base);

	b->num_clks = devm_clk_bulk_get_all(dev, &b->clks);
	if (b->num_clks <= 0)
		return dev_err_probe(dev, b->num_clks ?: -ENOENT, "clocks\n");

	b->irq = platform_get_irq(pdev, 0);
	if (b->irq < 0)
		return b->irq;
	ret = devm_request_irq(dev, b->irq, blit_interrupt, IRQF_NO_AUTOEN,
			       ops->name, b);
	if (ret)
		return ret;

	b->misc.minor = MISC_DYNAMIC_MINOR;
	b->misc.name = ops->name;
	b->misc.fops = &blit_fops;
	b->misc.parent = dev;

	return misc_register(&b->misc);
}
