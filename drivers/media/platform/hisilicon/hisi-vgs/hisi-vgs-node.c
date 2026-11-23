// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VGS: node image and scale coefficient builders
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 */

#include <linux/kernel.h>
#include <linux/math.h>
#include <linux/minmax.h>
#include <linux/string.h>
#include <linux/types.h>
#include <asm/byteorder.h>

#include "hisi-vgs-node.h"

static void node_put(__le32 *w, unsigned int off, u32 val)
{
	w[off / 4] = cpu_to_le32(val);
}

/*
 * The horizontal ratio halves both widths first (the vendor does, the result
 * is the same for even widths, which the driver enforces); the vertical one
 * does not.
 */
u32 hisi_vgs_hstep(u32 in_w, u32 out_w)
{
	return ((in_w >> 1) << 20) / (out_w >> 1);
}

u32 hisi_vgs_vstep(u32 in_h, u32 out_h)
{
	return (in_h << 12) / out_h;
}

/*
 * Words that never change in the nodes the vendor builder makes. The engine
 * runs the nodes with these values (board run 1); what they mean is not known
 */
static const struct {
	u16 off;
	u32 val;
} hisi_vgs_const[] = {
	{ 0x360, 0x000000ff }, { 0x364, 0xfffef8ed }, { 0x368, 0x00206419 },
	{ 0x36c, 0x0014000a }, { 0x370, 0x00808080 }, { 0x374, 0x02008000 },
	{ 0x378, 0x00f5ebeb }, { 0x380, 0x00090000 }, { 0x384, 0x1fff1fff },
	{ 0x400, 0x08000000 }, { 0x404, 0x00010080 }, { 0x408, 0x02590132 },
	{ 0x40c, 0x7f500074 }, { 0x410, 0x020b7ea5 }, { 0x414, 0x7e4a020b },
	{ 0x418, 0x00007fac }, { 0x560, 0x00000688 }, { 0x568, 0x1fff1fff },
	{ 0x574, 0x1fff1fff }, { 0x580, 0x1fff1fff }, { 0x58c, 0x1fff1fff },
	{ 0x5a0, 0x000000c0 }, { 0x5a4, 0x00000001 }, { 0x5b4, 0x00800080 },
	{ 0x5b8, 0xc0405050 }, { 0x5bc, 0x0000c000 }, { 0x5c0, 0x00000001 },
	{ 0x5d0, 0x00ff00ff }, { 0x5d4, 0xc0405050 }, { 0x5d8, 0x01806060 },
	{ 0x5dc, 0x00010040 }, { 0x620, 0x00000007 }, { 0x624, 0x00000040 },
	{ 0x630, 0x00011890 }, { 0x634, 0x00000421 }, { 0x63c, 0x00121212 },
	{ 0x644, 0x00ffffff }, { 0x64c, 0x00000002 }, { 0x650, 0x00000051 },
};

void hisi_vgs_set_pic(struct hisi_vgs_pic *pic, u32 width, u32 height, u32 stride, u32 addr,
		      bool c420)
{
	pic->width = width;
	pic->height = height;
	pic->stride_y = stride;
	pic->stride_c = stride;
	pic->addr_y = addr;
	/* 32-bit DMA addresses of a 32-bit engine: a picture never crosses 4 GiB */
	pic->addr_c = addr + stride * height;
	pic->c420 = c420;
}

bool hisi_vgs_rot_ok(u32 rotation, bool c420, u32 width, u32 height,
		     const struct hisi_vgs_limits *lim)
{
	switch (rotation) {
	case 0:
	case 180:
		return true;
	case 90:
	case 270:
		return c420 && height <= lim->max_width && width <= lim->max_height;
	default:
		return false;
	}
}

static bool hisi_vgs_pic_ok(const struct hisi_vgs_pic *pic, const struct hisi_vgs_limits *lim)
{
	return pic->width >= HISI_VGS_MIN_SIZE && pic->width <= lim->max_width &&
	       pic->height >= HISI_VGS_MIN_SIZE && pic->height <= lim->max_height &&
	       !(pic->width & 1) && !(pic->height & 1) &&
	       pic->stride_y >= pic->width && pic->stride_c >= pic->width &&
	       pic->stride_y <= HISI_VGS_NODE_MAX_STRIDE &&
	       pic->stride_c <= HISI_VGS_NODE_MAX_STRIDE &&
	       !((pic->stride_y | pic->stride_c) & 3);
}

bool hisi_vgs_job_valid(const struct hisi_vgs_job *job, const struct hisi_vgs_limits *lim)
{
	const struct hisi_vgs_pic *in = &job->in, *out = &job->out;
	u32 cw = in->width, ch = in->height;

	if (!hisi_vgs_pic_ok(in, lim) || !hisi_vgs_pic_ok(out, lim))
		return false;

	if (job->crop_w || job->crop_h) {
		if (job->rotation)
			return false;
		if ((job->crop_x | job->crop_y | job->crop_w | job->crop_h) & 1)
			return false;
		if (job->crop_w < HISI_VGS_MIN_SIZE || job->crop_h < HISI_VGS_MIN_SIZE ||
		    job->crop_x > in->width || job->crop_w > in->width - job->crop_x ||
		    job->crop_y > in->height || job->crop_h > in->height - job->crop_y)
			return false;
		cw = job->crop_w;
		ch = job->crop_h;
	}

	if (!hisi_vgs_rot_ok(job->rotation, in->c420, in->width, in->height, lim))
		return false;
	if (job->rotation == 90 || job->rotation == 270)
		return in->c420 && out->c420 && out->width == in->height &&
		       out->height == in->width;
	if (job->rotation == 180)
		return out->width == in->width && out->height == in->height;

	return cw <= out->width * lim->max_down && ch <= out->height * lim->max_down &&
	       out->width <= cw * lim->max_up && out->height <= ch * lim->max_up;
}

static void hisi_vgs_build_node(const struct hisi_vgs_job *job, __le32 *w, u32 dma,
				unsigned int pass)
{
	const struct hisi_vgs_pic *in = &job->in, *out = &job->out;
	bool rot90 = job->rotation == 90 || job->rotation == 270;
	u32 cx = job->crop_w ? job->crop_x : 0;
	u32 cy = job->crop_w ? job->crop_y : 0;
	u32 cw = job->crop_w ? job->crop_w : in->width;
	u32 ch = job->crop_w ? job->crop_h : in->height;
	u32 mode = VGS_N_MODE_BASE;
	u32 scl = VGS_N_SCL_BASE;
	/*
	 * The horizontal step is a 24 bit field (Q20) that a picture 16 or more times
	 * wider than the output wraps (a rotation of 2048 x 32 gives 64.0, field 0).
	 * Bits 26:24 of the word are constant, so the wrapped bits only set what the
	 * base holds: the word is the one the vendor builder writes. A rotation node
	 * ignores the field (the board turned 640 x 32 and 2048 x 32 byte exact), and
	 * a scaling is at most 15 times down, which fits.
	 */
	u32 hstep = hisi_vgs_hstep(cw, out->width);
	u32 hstep_word = VGS_N_HSTEP_BASE | (hstep & 0xffffff);
	unsigned int i;

	memset(w, 0, VGS_NODE_SIZE);

	for (i = 0; i < ARRAY_SIZE(hisi_vgs_const); i++)
		node_put(w, hisi_vgs_const[i].off, hisi_vgs_const[i].val);

	if (rot90) {
		mode |= VGS_N_MODE_ROT | (job->rotation == 270 ? VGS_N_MODE_ROT_270 : 0) |
			(pass ? VGS_N_MODE_ROT_CHROMA : VGS_N_MODE_ROT_LUMA);
	} else {
		node_put(w, VGS_N_SCALER, 8);
	}
	node_put(w, VGS_N_MODE, mode);
	if (job->rotation == 180)
		node_put(w, VGS_N_FLIP, VGS_N_FLIP_180);

	node_put(w, VGS_N_FMT, (in->c420 ? 0 : VGS_N_FMT_IN_422) |
			       (out->c420 ? 0 : VGS_N_FMT_OUT_422));
	node_put(w, VGS_N_IN_SIZE, (cw - 1) | ((ch - 1) << 16));
	node_put(w, VGS_N_IN_MODE, VGS_N_IN_MODE_BASE);
	node_put(w, VGS_N_IN_Y, in->addr_y + cy * in->stride_y + cx);
	node_put(w, VGS_N_IN_C, in->addr_c + (in->c420 ? cy / 2 : cy) * in->stride_c + cx);
	node_put(w, VGS_N_IN_STRIDE, in->stride_y | (in->stride_c << 16));
	node_put(w, VGS_N_OUT_SIZE, (out->width - 1) | ((out->height - 1) << 16));
	node_put(w, VGS_N_OUT_Y, out->addr_y);
	node_put(w, VGS_N_OUT_C, out->addr_c);
	node_put(w, VGS_N_OUT_STRIDE, out->stride_y | (out->stride_c << 16));
	node_put(w, VGS_N_ENABLE, 0x80000000);

	node_put(w, VGS_N_BLK0, dma + 0x340);
	node_put(w, VGS_N_BLK1, dma + 0x5a0);
	node_put(w, VGS_N_BLK2, dma + 0x380);
	node_put(w, VGS_N_BLK3, dma + 0x620);
	node_put(w, VGS_N_BLK4, dma + 0x420);
	node_put(w, VGS_N_BLK5, dma + 0x520);

	if (cw != out->width)
		hstep_word |= VGS_N_HSTEP_FILT;
	node_put(w, VGS_N_HSTEP, hstep_word);
	if (in->c420)
		scl |= VGS_N_SCL_IN_420;
	if (out->c420)
		scl |= VGS_N_SCL_OUT_420;
	/* a rotation node has the vertical filter on even for a square picture */
	if (ch != out->height || rot90)
		scl |= VGS_N_SCL_VFILT;
	node_put(w, VGS_N_SCL_FLAGS, scl);

	if (!rot90) {
		for (i = 0; i < VGS_COEF_TABLES; i++)
			node_put(w, VGS_N_COEF + 4 * i, job->coef[i]);
		node_put(w, VGS_N_VSTEP, hisi_vgs_vstep(ch, out->height) & 0xffff);
		node_put(w, VGS_N_SCL_OUT_SIZE, (out->width - 1) | ((out->height - 1) << 16));
		node_put(w, VGS_N_SCL_IN_SIZE, (cw - 1) | ((ch - 1) << 16));
	}

	node_put(w, VGS_N_IN_W3A, cw << 16);
	node_put(w, VGS_N_IN_H3A, ch << 16);
	node_put(w, VGS_N_IN_W3B, cw << 16);
	node_put(w, VGS_N_IN_H3B, ch << 16);
}

unsigned int hisi_vgs_build_nodes(const struct hisi_vgs_job *job, void *cpu, u32 dma)
{
	unsigned int n = (job->rotation == 90 || job->rotation == 270) ? 2 : 1;
	unsigned int i;

	for (i = 0; i < n; i++) {
		__le32 *w = (__le32 *)((u8 *)cpu + i * VGS_NODE_SIZE);
		u32 node_dma = dma + i * VGS_NODE_SIZE;

		hisi_vgs_build_node(job, w, node_dma, i);
		node_put(w, VGS_N_ID, i);
		node_put(w, VGS_N_MASK, i == n - 1 ? VGS_N_MASK_LAST : 0);
		node_put(w, VGS_N_NEXT, i == n - 1 ? 0 : node_dma + VGS_NODE_SIZE);
	}

	return n;
}

/*
 * Scale coefficient tables (V1: the format comes from the vendor tables and
 * the board confirmed it, with the phase order, direction and tap order; the
 * filter shape is ours; how the engine rounds the position to a phase is not
 * known). The engine samples corner aligned (board run 1): output sample o
 * reads the input at o times the step, so the first output sample sits on
 * the first input sample and a 2:1 scaling shifts the picture by half an
 * input sample against a center aligned scaler. The node words that might
 * hold a start phase (0x344, 0x348, 0x354) are zero, as in every vendor job
 * of an unsplit picture (V14).
 *
 * A table has 17 phases: phase p is the output sample p / 32 sample distances
 * after the sample the center tap sits on. Taps are 10 bit two's complement
 * numbers in 16 bit lanes, lane 0 in the low half of word 0, and every phase
 * adds up to 512 (511 when one tap alone carries it). The center tap is lane
 * 2 of 6 or lane 1 of 4. The shape is a triangle whose half width is the
 * scale step (at least one sample), cut at the taps there are: it averages
 * the input pixels under an output pixel for integer ratios and is plain
 * linear interpolation when scaling up.
 */
void hisi_vgs_fill_coef(void *cpu, unsigned int taps, u32 step)
{
	unsigned int center = taps == VGS_COEF_TAPS_HLUMA ? 2 : 1;
	/* half width and distances in 1/4096 sample units: nothing is rounded to 1/32 */
	u32 max_half = (taps == VGS_COEF_TAPS_HLUMA ? 3 : 2) * 4096;
	u32 half = clamp(step, 4096U, max_half);
	__le32 *out = cpu;
	unsigned int p, k, best;

	memset(cpu, 0, VGS_COEF_SLOT);

	for (p = 0; p < VGS_COEF_PHASES; p++) {
		int c[VGS_COEF_TAPS_HLUMA] = { 0 };
		u32 raw[VGS_COEF_TAPS_HLUMA] = { 0 };
		u32 sum = 0;
		int total = 0;

		for (k = 0; k < taps; k++) {
			u32 dist = abs(((int)k - (int)center) * 4096 - (int)p * 128);

			if (dist < half)
				raw[k] = ((half - dist) << 16) / half;
			sum += raw[k];
		}
		best = center;
		for (k = 0; k < taps; k++) {
			c[k] = (raw[k] * VGS_COEF_ONE + sum / 2) / sum;
			total += c[k];
			if (raw[k] > raw[best])
				best = k;
		}
		c[best] += VGS_COEF_ONE - total;

		/*
		 * 10 bit two's complement tops out at 511: the vendor's unity
		 * phase is 511 as well, not 512 (a 0.2 percent gain error)
		 */
		for (k = 0; k < taps; k++)
			c[k] = clamp(c[k], -512, 511);

		for (k = 0; k < taps; k += 2) {
			u32 lo = c[k] & 0x3ff;
			u32 hi = k + 1 < taps ? (c[k + 1] & 0x3ff) : 0;

			out[(p * taps + k) / 2] = cpu_to_le32(lo | (hi << 16));
		}
	}
}

void hisi_vgs_coef_steps(const struct hisi_vgs_job *job, u32 *hstep, u32 *vstep, u32 *vcstep)
{
	const struct hisi_vgs_pic *in = &job->in, *out = &job->out;
	u32 cw = job->crop_w ? job->crop_w : in->width;
	u32 ch = job->crop_w ? job->crop_h : in->height;
	u32 in_div = in->c420 ? 2 : 1, out_div = out->c420 ? 2 : 1;

	*hstep = (cw << 12) / out->width;	/* Q12: input samples per output sample */
	*vstep = (ch << 12) / out->height;
	/* the chroma planes have ch / in_div and out->height / out_div lines */
	*vcstep = ((ch * out_div) << 12) / (out->height * in_div);
}

void hisi_vgs_fill_coefs(const struct hisi_vgs_job *job, void *cpu)
{
	u32 hstep, vstep, vcstep;
	u8 *t = cpu;

	hisi_vgs_coef_steps(job, &hstep, &vstep, &vcstep);
	hisi_vgs_fill_coef(t + 0 * VGS_COEF_SLOT, VGS_COEF_TAPS_HLUMA, hstep);
	hisi_vgs_fill_coef(t + 1 * VGS_COEF_SLOT, VGS_COEF_TAPS_OTHER, vstep);
	hisi_vgs_fill_coef(t + 2 * VGS_COEF_SLOT, VGS_COEF_TAPS_OTHER, hstep);
	hisi_vgs_fill_coef(t + 3 * VGS_COEF_SLOT, VGS_COEF_TAPS_OTHER, vcstep);
}
