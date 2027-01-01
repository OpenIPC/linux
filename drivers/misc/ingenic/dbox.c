// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/dbox: the unit of the Ingenic T40 and T41 that draws lines and frames
 * on a picture, for the media libraries.
 *
 * Copyright (C) 2015-2022 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/align.h>
#include <linux/iopoll.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>

#include "blit.h"

/* The user interface, as the vendor kernels have it */
#define DBOX_MAX		24

struct dbox_box {
	__u32 x;
	__u32 y;
	__u32 w;
	__u32 h;
	__u32 line_w;
	__u32 line_l;		/* of the corners */
	__u32 mode;
	__u32 color;
};

struct dbox_param {
	__u32 paddr;
	__u32 w;
	__u32 h;
	__u32 num;
	__u32 is_rgba;
	struct dbox_box box[DBOX_MAX];
};

/* Registers */
#define DBOX_CTRL		0x00
#define CTRL_START		BIT(0)
#define CTRL_RESET		BIT(1)
#define CTRL_IRQ_MASK		BIT(3)
#define CTRL_IRQ		BIT(4)
#define CTRL_BGRA		BIT(6)
#define DBOX_Y_ADDR		0x04
#define DBOX_UV_ADDR		0x08
#define DBOX_STRIDE		0x0c
#define DBOX_SIZE		0x10
#define DBOX_COLOR_Y		0x14
#define DBOX_COLOR_U		0x18
#define DBOX_COLOR_V		0x1c
#define DBOX_RAM		0x20

static int dbox_reset(struct blit *b)
{
	u32 val;

	blit_set(b, DBOX_CTRL, CTRL_RESET);

	return readl_poll_timeout(b->base + DBOX_CTRL, val,
				  !(val & CTRL_RESET), 10, 10000);
}

static void dbox_stop(struct blit *b)
{
	dbox_reset(b);
}

static int dbox_start(struct blit *b, const void *param)
{
	const struct dbox_param *p = param;
	unsigned int i;
	int ret;

	if (p->num > DBOX_MAX || !p->w || !p->h ||
	    p->w > 0xffff || p->h > 0xffff)
		return -EINVAL;

	ret = dbox_reset(b);
	if (ret)
		return ret;

	if (p->is_rgba == 1)
		blit_set(b, DBOX_CTRL, CTRL_BGRA);
	else
		blit_clear(b, DBOX_CTRL, CTRL_BGRA);
	blit_write(b, DBOX_SIZE, p->h << 16 | p->w);
	blit_write(b, DBOX_STRIDE, p->w << 16 | p->w);
	/* yellow, green, black, red */
	blit_write(b, DBOX_COLOR_Y, 0xe195004c);
	blit_write(b, DBOX_COLOR_U, 0x002b8054);
	blit_write(b, DBOX_COLOR_V, 0x941580ff);
	blit_write(b, DBOX_Y_ADDR, p->paddr);
	blit_write(b, DBOX_UV_ADDR, p->paddr + p->w * p->h);

	for (i = 0; i < p->num; i++) {
		const struct dbox_box *box = &p->box[i];
		u32 w = ALIGN_DOWN(box->w, 4);

		blit_write(b, DBOX_RAM, ALIGN_DOWN(box->x, 4) |
			   ALIGN_DOWN(box->y, 4) << 12 | w << 24);
		blit_write(b, DBOX_RAM, w >> 8 | ALIGN_DOWN(box->h, 4) << 4 |
			   box->color << 16 | box->mode << 18 |
			   box->line_w << 20 |
			   ALIGN_DOWN(box->line_l, 4) << 23);
	}

	blit_clear(b, DBOX_CTRL, CTRL_IRQ_MASK);
	blit_set(b, DBOX_CTRL, CTRL_START);

	return 0;
}

static bool dbox_irq(struct blit *b)
{
	u32 ctrl = blit_read(b, DBOX_CTRL);

	blit_write(b, DBOX_CTRL, ctrl & ~CTRL_IRQ);

	return ctrl & CTRL_IRQ;
}

static const struct blit_ops dbox_ops = {
	.name = "dbox",
	.magic = 'X',
	.buf_lock = true,
	.timeout_ms = 5000,
	.start = dbox_start,
	.irq = dbox_irq,
	.stop = dbox_stop,
};

static int dbox_probe(struct platform_device *pdev)
{
	return blit_probe(pdev, &dbox_ops, sizeof(struct dbox_param));
}

static const struct of_device_id dbox_of_match[] = {
	{ .compatible = "ingenic,t40-drawbox" },
	{}
};

static struct platform_driver dbox_driver = {
	.probe = dbox_probe,
	.driver = {
		.name = "ingenic-dbox",
		.of_match_table = dbox_of_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(dbox_driver);
