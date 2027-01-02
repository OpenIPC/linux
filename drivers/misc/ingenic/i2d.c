// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/i2d: the unit of the Ingenic T40 and T41 that turns and mirrors
 * pictures, for the media libraries.
 *
 * Copyright (C) 2015-2022 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/math.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/overflow.h>
#include <linux/platform_device.h>
#include <linux/property.h>

#include "blit.h"

/* The user interface, as the vendor kernels have it */
struct i2d_param {
	__u32 w;
	__u32 h;
	__u32 fmt;
	__u32 rotate;
	__u32 angle;
	__u32 flip;
	__u32 mirror;
	__u32 src;
	__u32 src_uv;		/* the addresses of the chroma are not used */
	__u32 dst;
	__u32 dst_uv;
	__u32 src_stride;
	__u32 src_uv_stride;
	__u32 dst_stride;
	__u32 dst_uv_stride;
	__u32 h_align;		/* T41 only, T40 has none of it */
};

#define FMT_RGB565		0x04
#define FMT_ARGB8888		0x09
#define FMT_RAW8		0x1b	/* all others: NV12 */

/* Registers */
#define I2D_SHADOW		0x08
#define I2D_CTRL		0x10
#define CTRL_START		BIT(0)
#define CTRL_SAFE_RESET		BIT(4)
#define I2D_SIZE		0x14
#define I2D_MODE		0x18
#define MODE_FLIP		BIT(0)
#define MODE_MIRROR		BIT(1)
#define MODE_ANGLE(n)		((n) << 2)	/* quarter turns */
#define MODE_NV12		0
#define MODE_RAW8		BIT(4)
#define MODE_RGB565		(2 << 4)
#define MODE_ARGB8888		(3 << 4)
#define I2D_SRC_Y		0x20
#define I2D_SRC_UV		0x24
#define I2D_SRC_Y_STRIDE	0x28
#define I2D_SRC_UV_STRIDE	0x2c
#define I2D_DST_Y		0x30
#define I2D_DST_UV		0x34
#define I2D_DST_Y_STRIDE	0x38
#define I2D_DST_UV_STRIDE	0x3c
#define I2D_IRQ_STATE		0x80
#define IRQ_DONE		BIT(0)
#define I2D_IRQ_CLEAR		0x84
#define I2D_IRQ_MASK		0x88

static void i2d_stop(struct blit *b)
{
	blit_set(b, I2D_CTRL, CTRL_SAFE_RESET);
}

/* Where a plane ends, and the next one starts */
static bool i2d_plane_end(u32 addr, u32 stride, u32 rows, u32 *end)
{
	u32 size;

	return !check_mul_overflow(stride, rows, &size) &&
	       !check_add_overflow(addr, size, end);
}

static int i2d_start(struct blit *b, const void *param)
{
	const struct i2d_param *p = param;
	bool has_strides = b->param_size == sizeof(*p);
	u32 h_align = has_strides ? p->h_align : 16;
	u32 src_stride = p->w, dst_stride, src_uv_stride, dst_uv_stride;
	u32 src_uv, dst_uv;
	u32 mode, rows, turns = p->rotate == 1 ? p->angle / 90 : 0;
	unsigned int bytes = 1;
	bool yuv = false;

	if ((h_align != 8 && h_align != 16) || !p->w || !p->h ||
	    p->w > 0xffff || p->h > 0xffff ||
	    (p->rotate == 1 && (p->angle % 90 || turns > 3)))
		return -EINVAL;

	switch (p->fmt) {
	case FMT_RAW8:
		mode = MODE_RAW8;
		break;
	case FMT_RGB565:
		mode = MODE_RGB565;
		bytes = 2;
		break;
	case FMT_ARGB8888:
		mode = MODE_ARGB8888;
		bytes = 4;
		break;
	default:
		mode = MODE_NV12;
		yuv = true;
	}

	src_uv_stride = src_stride;
	dst_uv_stride = turns & 1 ? p->h : p->w;
	dst_stride = dst_uv_stride * bytes;
	src_stride *= bytes;
	if (yuv && has_strides) {
		src_stride = p->src_stride ?: src_stride;
		src_uv_stride = p->src_uv_stride ?: src_uv_stride;
		dst_stride = p->dst_stride ?: dst_stride;
		dst_uv_stride = p->dst_uv_stride ?: dst_uv_stride;
	}
	rows = turns & 1 ? p->w : roundup(p->h, h_align);
	if (!i2d_plane_end(p->src, src_stride, roundup(p->h, h_align), &src_uv) ||
	    !i2d_plane_end(p->dst, dst_stride, rows, &dst_uv))
		return -EINVAL;

	blit_set(b, I2D_CTRL, CTRL_SAFE_RESET);
	blit_write(b, I2D_SIZE, p->w << 16 | p->h);
	blit_write(b, I2D_MODE, mode | MODE_ANGLE(turns) |
		   (p->mirror == 1 ? MODE_MIRROR : 0) |
		   (p->flip == 1 ? MODE_FLIP : 0));
	blit_write(b, I2D_SRC_Y, p->src);
	blit_write(b, I2D_SRC_UV, src_uv);
	blit_write(b, I2D_DST_Y, p->dst);
	blit_write(b, I2D_DST_UV, dst_uv);
	blit_write(b, I2D_SRC_Y_STRIDE, src_stride);
	blit_write(b, I2D_SRC_UV_STRIDE, src_uv_stride);
	blit_write(b, I2D_DST_Y_STRIDE, dst_stride);
	blit_write(b, I2D_DST_UV_STRIDE, dst_uv_stride);

	blit_write(b, I2D_IRQ_MASK, 0);
	blit_write(b, I2D_SHADOW, ~0);
	blit_set(b, I2D_CTRL, CTRL_START);

	return 0;
}

static bool i2d_irq(struct blit *b)
{
	u32 state = blit_read(b, I2D_IRQ_STATE);

	blit_write(b, I2D_IRQ_CLEAR, state);

	return state & IRQ_DONE;
}

static const struct blit_ops i2d_ops = {
	.name = "i2d",
	.magic = 'D',
	.timeout_ms = 2000,
	.start = i2d_start,
	.irq = i2d_irq,
	.stop = i2d_stop,
};

static int i2d_probe(struct platform_device *pdev)
{
	return blit_probe(pdev, &i2d_ops,
			  (uintptr_t)device_get_match_data(&pdev->dev));
}

static const struct of_device_id i2d_of_match[] = {
	{ .compatible = "ingenic,t40-i2d",
	  .data = (void *)offsetof(struct i2d_param, h_align) },
	{ .compatible = "ingenic,t41-i2d",
	  .data = (void *)sizeof(struct i2d_param) },
	{}
};

static struct platform_driver i2d_driver = {
	.probe = i2d_probe,
	.driver = {
		.name = "ingenic-i2d",
		.of_match_table = i2d_of_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(i2d_driver);
