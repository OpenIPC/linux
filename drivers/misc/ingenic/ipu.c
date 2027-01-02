// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/ipu: the 2D unit of the Ingenic T10 to T41 for the media libraries.
 *
 * It draws up to four pictures or plain rectangles on a frame, or converts
 * an NV12 frame to another format.
 *
 * Copyright (C) 2015-2022 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>

#include "blit.h"

/* The user interface, as the vendor kernels have it */
#define IPU_LAYERS		4

struct ipu_layer {
	__u32 fmt;
	__u32 para;
	__u32 argb;		/* of a plain rectangle */
	__u32 x;
	__u32 y;
	__u32 w;
	__u32 h;
	__u32 paddr;		/* also where a converted frame goes: layer 0 */
};

struct ipu_param {
	__u32 cmd;
	__u32 w;
	__u32 h;
	__u32 fmt;
	__u32 paddr;
	__u32 out_fmt;
	struct ipu_layer layer[IPU_LAYERS];
};

#define IPU_CMD_LAYERS		GENMASK(3, 0)
#define IPU_CMD_CONVERT		BIT(4)

enum ipu_fmt {
	FMT_RGBA8888		= 0x01,
	FMT_RGBX8888		= 0x02,
	FMT_RGB888		= 0x03,
	FMT_RGB565		= 0x04,
	FMT_BGRA8888		= 0x05,
	FMT_RGBA5551		= 0x06,
	FMT_ABGR8888		= 0x08,
	FMT_ARGB8888		= 0x09,
	FMT_YUV422SP		= 0x10,
	FMT_YUV422P		= 0x12,
	FMT_YUV422I		= 0x14,
	FMT_NV12		= 0x18,
	FMT_NV21		= 0x19,
	FMT_BGRA5551		= 0x1a,
	FMT_HSV			= 0x1b,
	FMT_YUV420B		= 0x24,
	FMT_BGRX8888		= 0x1ff,
	FMT_JZ_YUV420B		= 0x47700002,
};

/* Registers */
#define IPU_STATUS		0x04
#define STATUS_END		BIT(0)
#define IPU_D_FMT		0x08
#define D_FMT_NV12		0x02
#define D_FMT_NV21		0x03
#define D_FMT_HSV		0x04
#define D_FMT_BLOCKS		BIT(4)
#define IPU_Y_ADDR		0x0c
#define IPU_UV_ADDR		0x10
#define IPU_IN_SIZE		0x18
#define IPU_Y_STRIDE		0x1c
#define IPU_UV_STRIDE		0x20
#define IPU_OUT_ADDR		0x24
#define IPU_OUT_STRIDE		0x2c
#define IPU_OUT_V_ADDR		0x30
#define IPU_OUT_V_STRIDE	0x34
#define IPU_REG_CTRL		0x64
#define IPU_TRIGGER		0x74
#define TRIGGER_RUN		BIT(0)
#define TRIGGER_STOP		BIT(1)
#define TRIGGER_RESET		BIT(3)
#define IPU_GLB_CTRL		0x7c
#define GLB_IRQ_EN		BIT(0)
#define IPU_OUT_UV_ADDR		0xb4
#define IPU_OUT_UV_STRIDE	0xb8
#define IPU_LAYER_Y_ADDR(n)	(0xbc + 0x10 * (n))
#define IPU_LAYER_Y_STRIDE(n)	(0xc0 + 0x10 * (n))
#define IPU_LAYER_UV_ADDR(n)	(0xc4 + 0x10 * (n))
#define IPU_LAYER_UV_STRIDE(n)	(0xc8 + 0x10 * (n))
#define IPU_LAYER_SIZE(n)	(0xfc + 4 * (n))
#define IPU_LAYER_POS(n)	(0x10c + 4 * (n))
#define IPU_LAYER_PARA(n)	(0x11c + 4 * (n))
#define LAYER_PARA_DEFAULT	0x1193
#define LAYER_PARA_CONVERT	0x010417fa
#define IPU_BG_PARA		0x12c
#define BG_EN			BIT(0)
#define BG_NV12			(2 << 11)
#define BG_NV21			(3 << 11)
#define BG_ARGB			(0 << 14)
#define BG_ABGR			(5 << 14)
#define BG_RGBA			(8 << 14)
#define BG_BGRA			(13 << 14)
#define BG_PREM			BIT(18)
#define BG_CONVERT		0x141000
#define IPU_LAYER_ARGB(n)	(0x130 + 4 * (n))
#define IPU_BG_ARGB		0x140
#define IPU_LAYER_CSC(n)	(0x148 + 0x18 * (n))

struct ipu_chip {
	bool clip;		/* cut layers at the edge of the frame */
	unsigned int edge;	/* pixels to leave there */
	bool new_fmt;		/* other bits in IPU_D_FMT */
	bool has_stop;
	bool stop_first;
};

/* the coefficients C0 to C4 and the offsets */
static const u32 csc_rgb_to_yuv[] = {
	0x25a00133, 0x09700075, 0x1bf00128, 0x21000276, 0x67, 0x800010,
};

static const u32 csc_layer_yuv[] = {
	0x00000400, 0x40000490, 0x25200190, 0x81f00400, 0, 0x800010,
};

static const u32 csc_frame_yuv[] = {
	0x000004ad, 0x4ad00669, 0x34400193, 0x81a004ad, 0, 0x800010,
};

static void ipu_set_csc(struct blit *b, unsigned int n, const u32 *csc)
{
	unsigned int i;

	for (i = 0; i < 6; i++)
		blit_write(b, IPU_LAYER_CSC(n) + 4 * i, csc[i]);
}

static bool fmt_is_rgb(u32 fmt)
{
	switch (fmt) {
	case FMT_RGBA8888:
	case FMT_RGBX8888:
	case FMT_RGB888:
	case FMT_BGRA8888:
	case FMT_BGRX8888:
	case FMT_ABGR8888:
	case FMT_ARGB8888:
		return true;
	}
	return false;
}

static bool fmt_is_blocks(u32 fmt)
{
	return fmt == FMT_YUV420B || fmt == FMT_JZ_YUV420B;
}

static bool fmt_is_422(u32 fmt)
{
	return fmt == FMT_YUV422SP || fmt == FMT_YUV422P || fmt == FMT_YUV422I;
}

/* The bytes of a pixel in the first plane. Plain rectangles come with any fmt. */
static unsigned int ipu_layer_bytes(u32 fmt)
{
	if (fmt == FMT_RGBA5551 || fmt == FMT_BGRA5551)
		return 2;

	return fmt_is_rgb(fmt) && fmt != FMT_RGB888 ? 4 : 1;
}

static u32 ipu_out_order(u32 fmt)
{
	switch (fmt) {
	case FMT_ARGB8888:
		return 0x00;
	case FMT_ABGR8888:
		return 0x28;
	case FMT_BGRA8888:
		return 0x68;
	default:
		return 0x40;
	}
}

/* T40 and T41: the vendor's bits for a frame that is drawn on */
static u32 ipu_new_format(const struct ipu_param *p)
{
	u32 val;

	if (p->fmt == FMT_NV12)
		return D_FMT_NV12;
	if (p->fmt == FMT_NV21)
		return D_FMT_NV21;

	if (fmt_is_rgb(p->fmt))
		val = 2;
	else if (p->fmt == FMT_RGB565)
		val = 3;
	else if (fmt_is_blocks(p->fmt))
		val = 4;
	else
		val = fmt_is_422(p->fmt);

	switch (p->out_fmt) {
	case FMT_HSV:
		return val | D_FMT_HSV;
	case FMT_RGBA5551:
	case FMT_BGRA5551:
		return val;
	case FMT_RGB565:
		return val | 1 << 19;
	case FMT_YUV422I:
		return val | 3 << 19;
	case FMT_NV12:
		return val | 6 << 19;
	case FMT_NV21:
		return val | 7 << 19;
	case FMT_RGBX8888:
		return val | 2 << 19 | 5 << 22;
	default:
		return val | 2 << 19;
	}
}

static u32 ipu_format(const struct ipu_chip *chip, const struct ipu_param *p)
{
	u32 val;

	if (chip->new_fmt && p->cmd & IPU_CMD_LAYERS)
		val = ipu_new_format(p);
	else if (p->out_fmt == FMT_HSV)
		val = D_FMT_HSV;
	else if (p->out_fmt == FMT_NV21)
		val = D_FMT_NV21;
	else if (p->out_fmt == FMT_NV12 || p->out_fmt == FMT_YUV422I)
		val = 0;
	else if (chip->new_fmt)
		val = p->out_fmt == FMT_RGB565 || p->out_fmt == FMT_RGBA5551 ||
		      p->out_fmt == FMT_BGRA5551 ? 0 : 0x40;
	else
		val = ipu_out_order(p->out_fmt);

	return fmt_is_blocks(p->fmt) ? val | D_FMT_BLOCKS : val;
}

static u32 ipu_frame_para(const struct ipu_param *p)
{
	u32 val = BG_EN | (p->cmd & IPU_CMD_LAYERS ? BG_PREM : 0);

	switch (p->fmt) {
	case FMT_ARGB8888:
		return val | BG_ARGB;
	case FMT_ABGR8888:
		return val | BG_ABGR;
	case FMT_RGBA8888:
		return val | BG_RGBA;
	case FMT_RGB565:
	case FMT_RGBA5551:
	case FMT_BGRA5551:
		return val | BG_NV12;	/* not supported as a frame */
	case FMT_NV21:
		return val | BG_NV21;
	default:
		return val | (fmt_is_rgb(p->fmt) ? BG_BGRA : BG_NV12);
	}
}

static void ipu_set_frame(struct blit *b, const struct ipu_param *p)
{
	u32 w = p->w, pixels = p->w * p->h, stride = w;

	blit_write(b, IPU_IN_SIZE, w << 16 | p->h);
	if (p->cmd & IPU_CMD_LAYERS)
		blit_write(b, IPU_BG_ARGB, 0xffaa7733);
	blit_write(b, IPU_D_FMT, ipu_format(b->chip, p));

	switch (p->out_fmt) {
	case FMT_NV12:
	case FMT_NV21:
		blit_write(b, IPU_OUT_UV_STRIDE, w);
		break;
	case FMT_HSV:
		blit_write(b, IPU_OUT_UV_STRIDE, 2 * w);
		blit_write(b, IPU_OUT_V_STRIDE, w);
		break;
	case FMT_YUV422I:
		break;
	case FMT_RGB565:
	case FMT_RGBA5551:
	case FMT_BGRA5551:
		stride = 2 * w;
		break;
	default:
		stride = 4 * w;
	}
	blit_write(b, IPU_OUT_STRIDE, stride);

	if (fmt_is_blocks(p->fmt)) {
		blit_write(b, IPU_Y_STRIDE, 16 * w);
		blit_write(b, IPU_UV_STRIDE, 8 * w << 16 | 8 * w);
	} else {
		stride = fmt_is_422(p->fmt) ? w / 2 : w;
		blit_write(b, IPU_Y_STRIDE, w);
		blit_write(b, IPU_UV_STRIDE, stride << 16 | stride);
	}
	blit_write(b, IPU_BG_PARA, ipu_frame_para(p));

	blit_write(b, IPU_Y_ADDR, p->paddr);
	blit_write(b, IPU_UV_ADDR, p->paddr + pixels);
	if (!(p->cmd & IPU_CMD_CONVERT)) {
		blit_write(b, IPU_OUT_ADDR, p->paddr);
		blit_write(b, IPU_OUT_UV_ADDR, p->paddr + pixels);
	} else if (p->out_fmt == FMT_HSV) {
		blit_write(b, IPU_OUT_UV_ADDR, p->layer[0].paddr);
		blit_write(b, IPU_OUT_ADDR, p->layer[0].paddr + 2 * pixels);
		blit_write(b, IPU_OUT_V_ADDR, p->layer[0].paddr + 3 * pixels);
	} else {
		/* never leave an old or no address for the chroma */
		blit_write(b, IPU_OUT_ADDR, p->layer[0].paddr);
		blit_write(b, IPU_OUT_UV_ADDR, p->layer[0].paddr + pixels);
	}
}

static u32 ipu_clip(const struct ipu_chip *chip, u32 pos, u32 size, u32 end)
{
	if (!chip->clip)
		return size;
	end -= min(end, chip->edge);

	return pos < end ? min(size, end - pos) : 0;
}

static void ipu_set_layer(struct blit *b, const struct ipu_param *p,
			  unsigned int n)
{
	const struct ipu_layer *l = &p->layer[n];
	unsigned int bytes = ipu_layer_bytes(l->fmt);
	u32 w, h;

	w = ipu_clip(b->chip, l->x, l->w, p->w);
	h = ipu_clip(b->chip, l->y, l->h, p->h);
	if (!w || !h || l->x >= p->w || l->y >= p->h) {
		blit_write(b, IPU_LAYER_PARA(n), 0);	/* nothing to see */
		return;
	}

	blit_write(b, IPU_LAYER_Y_STRIDE(n), l->w * bytes);
	if (bytes == 1)
		blit_write(b, IPU_LAYER_UV_STRIDE(n), l->w);
	blit_write(b, IPU_LAYER_SIZE(n), w * bytes << 16 | h);
	blit_write(b, IPU_LAYER_POS(n), l->x << 16 | l->y);
	ipu_set_csc(b, n, bytes > 1 ? csc_rgb_to_yuv : csc_layer_yuv);
	blit_write(b, IPU_LAYER_ARGB(n), l->argb);
	blit_write(b, IPU_LAYER_PARA(n), l->para ?: LAYER_PARA_DEFAULT);
	blit_write(b, IPU_LAYER_Y_ADDR(n), l->paddr);
	blit_write(b, IPU_LAYER_UV_ADDR(n), l->paddr + l->w * l->h);
}

static void ipu_stop(struct blit *b)
{
	const struct ipu_chip *chip = b->chip;

	blit_clear(b, IPU_GLB_CTRL, GLB_IRQ_EN);
	if (chip->has_stop)
		blit_set(b, IPU_TRIGGER, TRIGGER_STOP);
	blit_set(b, IPU_TRIGGER, TRIGGER_RESET);
}

static int ipu_start(struct blit *b, const void *param)
{
	const struct ipu_param *p = param;
	const struct ipu_chip *chip = b->chip;
	unsigned int n;

	if (!(p->cmd & (IPU_CMD_LAYERS | IPU_CMD_CONVERT)) ||
	    !p->w || !p->h || p->w > 0xffff || p->h > 0xffff)
		return -EINVAL;
	/* three planes, where the frame has two */
	if (!(p->cmd & IPU_CMD_CONVERT) && p->out_fmt == FMT_HSV)
		return -EINVAL;

	if (chip->stop_first)
		blit_set(b, IPU_TRIGGER, TRIGGER_STOP);
	blit_set(b, IPU_TRIGGER, TRIGGER_RESET);

	ipu_set_frame(b, p);
	if (p->cmd & IPU_CMD_CONVERT) {
		blit_write(b, IPU_REG_CTRL, ~0);
		blit_write(b, IPU_LAYER_PARA(0), LAYER_PARA_CONVERT);
		blit_write(b, IPU_BG_PARA, BG_CONVERT);
		ipu_set_csc(b, 0, csc_frame_yuv);
	}
	for (n = 0; n < IPU_LAYERS; n++)
		if (p->cmd & BIT(n))
			ipu_set_layer(b, p, n);

	blit_clear(b, IPU_STATUS, STATUS_END);
	blit_set(b, IPU_GLB_CTRL, GLB_IRQ_EN);
	blit_write(b, IPU_REG_CTRL, ~0);
	blit_set(b, IPU_TRIGGER, TRIGGER_RUN);

	return 0;
}

static bool ipu_irq(struct blit *b)
{
	blit_clear(b, IPU_GLB_CTRL, GLB_IRQ_EN);

	return blit_read(b, IPU_STATUS) & STATUS_END;
}

static const struct blit_ops ipu_ops = {
	.name = "ipu",
	.magic = 'I',
	.buf_lock = true,
	.timeout_ms = 2000,
	.start = ipu_start,
	.irq = ipu_irq,
	.stop = ipu_stop,
};

static int ipu_probe(struct platform_device *pdev)
{
	return blit_probe(pdev, &ipu_ops, sizeof(struct ipu_param));
}

static const struct ipu_chip ipu_t10 = {
	.has_stop = true,
	.stop_first = true,
};

static const struct ipu_chip ipu_t23 = {
	.has_stop = true,
	.stop_first = true,
	.clip = true,
};

static const struct ipu_chip ipu_t40 = {
	.has_stop = true,
	.clip = true,
	.edge = 1,
	.new_fmt = true,
};

static const struct ipu_chip ipu_t41 = {
	.clip = true,
	.edge = 1,
	.new_fmt = true,
};

static const struct of_device_id ipu_of_match[] = {
	{ .compatible = "ingenic,t10-ipu", .data = &ipu_t10 },
	{ .compatible = "ingenic,t23-ipu-osd", .data = &ipu_t23 },
	{ .compatible = "ingenic,t40-ipu", .data = &ipu_t40 },
	{ .compatible = "ingenic,t41-ipu", .data = &ipu_t41 },
	{}
};

static struct platform_driver ipu_driver = {
	.probe = ipu_probe,
	.driver = {
		.name = "ingenic-ipu-osd",
		.of_match_table = ipu_of_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(ipu_driver);
