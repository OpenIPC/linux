/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VGS video graphics system: driver data
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 */
#ifndef HISI_VGS_H
#define HISI_VGS_H

#include <linux/clk.h>
#include <linux/mutex.h>
#include <linux/regmap.h>
#include <linux/reset.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fh.h>
#include <media/v4l2-mem2mem.h>

#include "hisi-vgs-node.h"

#define HISI_VGS_NAME		"hisi-vgs"

#define HISI_VGS_STRIDE_ALIGN	16	/* the vendor takes multiples of 4; 16 is our choice */
#define HISI_VGS_MAX_STRIDE	16384
#define HISI_VGS_TIMEOUT_MS	1000	/* a 2048 x 4096 job takes 28 ms (board run 1) */
#define HISI_VGS_AUTOSUSPEND_MS	200

/* Reset pulse and settle time in us: at every power-up, and to recover a stalled engine */
#define HISI_VGS_RESET_US_RESUME	10
#define HISI_VGS_RESET_US_RECOVER	1000

/**
 * struct hisi_vgs_variant - what differs between the VGS of the SoCs
 * @name: card name
 * @lim: size and scale limits of one job
 * @outstanding: value for the bus configuration register after reset
 * @misc_reg: MISC_CTRL register that holds the boot RAM mode bit of the block
 * @misc_bootram: that bit (set = the block's RAM is the boot RAM)
 */
struct hisi_vgs_variant {
	const char *name;
	struct hisi_vgs_limits lim;
	u32 outstanding;
	u32 misc_reg;
	u32 misc_bootram;
};

struct hisi_vgs_fmt {
	u32 fourcc;
	bool c420;	/* chroma has half the lines */
	bool vu;	/* chroma pairs are V then U */
};

struct hisi_vgs_ctx;

struct hisi_vgs_dev {
	struct device *dev;
	const struct hisi_vgs_variant *var;
	void __iomem *base;
	struct clk *clk;
	struct reset_control *rst;
	struct regmap *misc;
	int irq;

	struct v4l2_device v4l2_dev;
	struct video_device vfd;
	struct v4l2_m2m_dev *m2m_dev;
	struct mutex lock;		/* V4L2 ioctls and file operations */

	/*
	 * A running job is completed by exactly one of the interrupt and the
	 * watchdog: whoever clears @curr under @hw_lock owns it. The interrupt
	 * hands its job to the thread through @done together with the cause, so
	 * the thread never looks at a later job. (There is no job_abort: a
	 * stream off waits for the job to end, at most the watchdog time-out;
	 * a job_abort would be a third owner.)
	 */
	spinlock_t hw_lock;		/* curr, done, done_* and job start */
	struct hisi_vgs_ctx *curr;	/* the job in the block, not yet claimed */
	struct hisi_vgs_ctx *done;	/* claimed by the interrupt, finished by the thread */
	u32 done_status;
	u32 done_node;
	unsigned int last_node;		/* id of the last node of the running job */
	bool dead;			/* a reset failed: no job starts until one works */
	struct delayed_work watchdog;

	void *node_cpu;			/* VGS_NODE_MAX nodes */
	dma_addr_t node_dma;
	void *coef_cpu;			/* VGS_COEF_TABLES tables */
	dma_addr_t coef_dma;
};

struct hisi_vgs_ctx {
	struct v4l2_fh fh;
	struct hisi_vgs_dev *dev;
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_pix_format_mplane src_fmt;
	struct v4l2_pix_format_mplane dst_fmt;
	spinlock_t lock;		/* crop and rotation: ioctls against device_run() */
	struct v4l2_rect crop;		/* of the source picture */
	u32 rotation;
	u32 sequence_out;		/* frame numbers of the two queues */
	u32 sequence_cap;
};

struct hisi_vgs_buf {
	struct v4l2_m2m_buffer m2m_buf;
};

#endif /* HISI_VGS_H */
