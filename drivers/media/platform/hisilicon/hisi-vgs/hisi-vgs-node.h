/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VGS: node image and scale coefficient builders
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * Plain functions without any kernel service, so that they can be compared
 * on a host against the node images of the vendor builder.
 */
#ifndef HISI_VGS_NODE_H
#define HISI_VGS_NODE_H

#include <linux/types.h>

#include "hisi-vgs-regs.h"

/*
 * Smallest picture side the driver builds a node for. The engine validates
 * nothing (board run 1): a 1 x 1 node, or one whose scale ratio is far
 * beyond what the tables cover, never raises an interrupt, and the job
 * is only ended by the watchdog and a reset. 16 x 16 and 2050 x 2 did run at
 * the register level, so the limit is the vendor's own (VGS_CheckImage), not
 * the hardware's.
 */
#define HISI_VGS_MIN_SIZE	32

/*
 * The strides of a node are 16 bit fields, and so is the size of a picture
 * minus one: nothing wider may reach hisi_vgs_build_node().
 */
#define HISI_VGS_NODE_MAX_STRIDE	0xffff

/**
 * struct hisi_vgs_limits - what one job may ask of the block
 * @max_width: widest picture one node handles (wider ones need the vendor's split)
 * @max_height: tallest picture
 * @max_down: largest zoom out factor
 * @max_up: largest zoom in factor
 */
struct hisi_vgs_limits {
	u32 max_width;
	u32 max_height;
	u32 max_down;
	u32 max_up;
};

/* One picture. All addresses are DMA addresses below 4 GiB. */
struct hisi_vgs_pic {
	u32 width;		/* pixels */
	u32 height;
	u32 stride_y;		/* bytes */
	u32 stride_c;
	u32 addr_y;
	u32 addr_c;
	bool c420;		/* chroma has half the lines (NV12 / NV21), else 4:2:2 */
};

struct hisi_vgs_job {
	struct hisi_vgs_pic in;
	struct hisi_vgs_pic out;	/* for 90 / 270 degrees: the rotated picture */
	u32 crop_x, crop_y;		/* crop of @in, the full picture when w = h = 0 */
	u32 crop_w, crop_h;
	u32 rotation;			/* 0, 90, 180 or 270 degrees */
	u32 coef[VGS_COEF_TABLES];	/* DMA addresses of the scale coefficient tables */
};

/**
 * hisi_vgs_set_pic() - describe a semi-planar picture
 * @pic: the picture
 * @width: pixels
 * @height: lines
 * @stride: bytes per line of both planes (NV12 family: one stride)
 * @addr: DMA address of the luma plane; the chroma plane follows at
 *        @stride * @height
 * @c420: chroma has half the lines
 */
void hisi_vgs_set_pic(struct hisi_vgs_pic *pic, u32 width, u32 height, u32 stride, u32 addr,
		      bool c420);

/**
 * hisi_vgs_rot_ok() - may a picture of this format and size be rotated
 * @rotation: 0, 90, 180 or 270 degrees
 * @c420: the source has half the chroma lines (NV12 / NV21)
 * @width: source width
 * @height: source height
 * @lim: the limits of the block
 *
 * 180 degrees works with every format and conversion (board run 1); 90 and
 * 270 degrees need a 4:2:0 picture (the vendor check; untried on the board
 * with 4:2:2) that still fits when turned.
 *
 * Return: true when the rotation can be done.
 */
bool hisi_vgs_rot_ok(u32 rotation, bool c420, u32 width, u32 height,
		     const struct hisi_vgs_limits *lim);

/**
 * hisi_vgs_job_valid() - may the block be given this job
 * @job: the job
 * @lim: the limits of the block
 *
 * The engine validates nothing, so this is the only protection against a
 * node that stalls it: every side even and within HISI_VGS_MIN_SIZE and the
 * limits, strides that hold a line, a crop inside the picture (and none
 * with a rotation), the scale ratio within the range of the tables, and a
 * rotation that hisi_vgs_rot_ok() allows with the output the size it must
 * have.
 *
 * Return: true when the job is safe to build and start.
 */
bool hisi_vgs_job_valid(const struct hisi_vgs_job *job, const struct hisi_vgs_limits *lim);

/**
 * hisi_vgs_build_nodes() - build the linked node list of one job
 * @job: the job
 * @cpu: CPU address of room for VGS_NODE_MAX nodes of VGS_NODE_SIZE bytes
 * @dma: DMA address of @cpu (16 byte aligned)
 *
 * Return: the number of nodes (1, or 2 for a 90 / 270 degree rotation), the
 * first node is at @dma.
 */
unsigned int hisi_vgs_build_nodes(const struct hisi_vgs_job *job, void *cpu, u32 dma);

/**
 * hisi_vgs_fill_coef() - write one scale coefficient table
 * @cpu: CPU address of a table slot (VGS_COEF_SLOT bytes)
 * @taps: VGS_COEF_TAPS_HLUMA or VGS_COEF_TAPS_OTHER
 * @step: input samples per output sample, Q12 (4096 = no scaling)
 */
void hisi_vgs_fill_coef(void *cpu, unsigned int taps, u32 step);

/**
 * hisi_vgs_coef_steps() - the scale steps of a job, Q12 (4096 = no scaling)
 * @job: the job
 * @hstep: horizontal, luma and chroma (input samples per output sample)
 * @vstep: vertical, luma
 * @vcstep: vertical, chroma: the ratio of the chroma plane lines
 */
void hisi_vgs_coef_steps(const struct hisi_vgs_job *job, u32 *hstep, u32 *vstep, u32 *vcstep);

/**
 * hisi_vgs_fill_coefs() - write the four scale coefficient tables of a job
 * @job: the job (crop and sizes decide the steps)
 * @cpu: CPU address of VGS_COEF_TABLES slots of VGS_COEF_SLOT bytes
 *
 * The horizontal tables use the horizontal luma step (both planes are
 * subsampled by two horizontally in 4:2:0 and 4:2:2). The vertical chroma
 * table uses the chroma line ratio, which is the luma ratio times two when
 * the picture goes from 4:2:2 to 4:2:0 and times one half the other way.
 */
void hisi_vgs_fill_coefs(const struct hisi_vgs_job *job, void *cpu);

/* hstep / vstep of a job as the node words hold them (Q20 and Q12) */
u32 hisi_vgs_hstep(u32 in_w, u32 out_w);
u32 hisi_vgs_vstep(u32 in_h, u32 out_h);

#endif /* HISI_VGS_NODE_H */
