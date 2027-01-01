/* SPDX-License-Identifier: GPL-2.0 */
/* The 2D units of Ingenic cameras: what /dev/ipu, /dev/dbox and /dev/i2d share */
#ifndef _INGENIC_BLIT_H
#define _INGENIC_BLIT_H

#include <linux/bits.h>
#include <linux/completion.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>

struct blit;
struct clk_bulk_data;
struct platform_device;

struct blit_ops {
	const char *name;		/* of the device node */
	char magic;			/* of the ioctls */
	bool buf_lock;			/* has BUF_LOCK and BUF_UNLOCK */
	unsigned int timeout_ms;
	/* programs the unit and starts it */
	int (*start)(struct blit *b, const void *param);
	/* true: the unit has finished */
	bool (*irq)(struct blit *b);
	/* stops the unit, whatever it does */
	void (*stop)(struct blit *b);
};

struct blit {
	const struct blit_ops *ops;
	const void *chip;
	size_t param_size;
	struct device *dev;
	void __iomem *base;
	struct clk_bulk_data *clks;
	int num_clks;
	int irq;
	struct miscdevice misc;
	struct mutex lock;		/* the unit and buf */
	struct completion done;
	struct completion buf_free;
	void *buf;
};

int blit_probe(struct platform_device *pdev, const struct blit_ops *ops,
	       size_t param_size);

static inline u32 blit_read(struct blit *b, unsigned int reg)
{
	return readl(b->base + reg);
}

static inline void blit_write(struct blit *b, unsigned int reg, u32 val)
{
	writel(val, b->base + reg);
}

static inline void blit_set(struct blit *b, unsigned int reg, u32 bits)
{
	blit_write(b, reg, blit_read(b, reg) | bits);
}

static inline void blit_clear(struct blit *b, unsigned int reg, u32 bits)
{
	blit_write(b, reg, blit_read(b, reg) & ~bits);
}

#endif
