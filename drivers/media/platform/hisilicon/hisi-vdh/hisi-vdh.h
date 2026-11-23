/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VDH video decoder: V4L2 stateless decoder driver
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 */
#ifndef HISI_VDH_H
#define HISI_VDH_H

#include <linux/clk.h>
#include <linux/io.h>
#include <linux/kref.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/regmap.h>
#include <linux/reset.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>

#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fh.h>
#include <media/v4l2-mem2mem.h>
#include <media/videobuf2-v4l2.h>

#include "hisi-vdh-hw.h"
#include "hisi-vdh-msg.h"
#include "hisi-vdh-regs.h"

#define HISI_VDH_NAME		"hisi-vdh"

#define HISI_VDH_TIMEOUT_MS	1000
#define HISI_VDH_AUTOSUSPEND_MS	50
#define HISI_VDH_RESET_HOLD_US	1000
#define HISI_VDH_IDLE_TIMEOUT_US 30000

/* Pictures: 128 x 128 to 3072 x 3072 (data sheet), line stride a multiple of 64 */
#define HISI_VDH_STRIDE_ALIGN	64
#define HISI_VDH_FRAME_ALIGN	256
#define HISI_VDH_HEVC_ROW_ALIGN	64
#define HISI_VDH_H264_ROW_ALIGN	16
/*
 * The hardware reads the stream in 16 byte units and no document tells how
 * far past the end of the data. UNVERIFIED M7: the stream buffer keeps this
 * much zeroed memory behind the last byte of every slice. It is what the
 * driver gives; a smaller margin was not tried on the board.
 */
#define HISI_VDH_STREAM_TAIL	128
#define HISI_VDH_MAX_SLICES	128

enum hisi_vdh_codec_id {
	HISI_VDH_HEVC,
	HISI_VDH_H264,
};

struct hisi_vdh_ctx;

/* Everything the codec code decides for one hardware start */
struct hisi_vdh_job {
	u32 standard;		/* CFG1_STANDARD_* */
	u32 cfg0;
	u32 cfg1;
	u32 stream_base;
	u32 y_addr, y_stride, uv_offset;
	u32 ff_apt_en;
	u32 ck_gt;
	unsigned int width;	/* luma width, for the EMAR_ID line RAM bit */
	unsigned int nslices;	/* slice messages in the chain */
	/*
	 * H.264 CABAC only: the error flag of VDH_STATE is set for many
	 * pictures that decode exact, so a picture with the flag is still taken
	 * as decoded when the up message of its last slice reaches @last_block
	 * (the last MB). See hisi_vdh_job_done().
	 */
	bool err_flag_benign;
	u32 last_block;
};

struct hisi_vdh_variant {
	const char *name;
	unsigned int codecs;
	unsigned int min_dim, max_dim;
	/* TOP_EMAR_ID without bit 16 and the widest picture that sets it */
	u32 emar_id;
	unsigned int emar_bit16_max_w;
	/* DDR master priorities in the MISC_CTRL block: offsets, field, value */
	u32 qos_wr_reg, qos_rd_reg;
	u32 qos_mask;
	u32 qos_val;
};

/* soft resets of the block: MFD, SCD and everything */
#define HISI_VDH_NUM_RSTS	3

struct hisi_vdh_dev {
	struct device *dev;
	const struct hisi_vdh_variant *var;
	void __iomem *regs;
	void __iomem *top;
	struct clk *clk;
	/* devm allocated: see hisi_vdh_probe() */
	struct reset_control_bulk_data *rsts;
	struct regmap *misc;
	int irq;

	struct v4l2_device v4l2_dev;
	struct video_device vfd;
	struct media_device mdev;
	struct v4l2_m2m_dev *m2m_dev;
	struct mutex lock;	/* ioctls, queues and open/close */
	struct list_head ctxs;	/* the open contexts (@lock) */
	bool vfd_registered;

	/*
	 * Lifetime: one reference for the video device and one for every
	 * media request, see hisi_vdh_req_alloc(). The last one frees this
	 * structure, which embeds the media device the requests point to.
	 */
	struct kref ref;
	struct work_struct free_work;
	bool dead;		/* the last reset of the block failed */

	/* Protects curr, done, irq_state and the start of a job */
	spinlock_t hw_lock;
	struct delayed_work watchdog;
	struct hisi_vdh_ctx *curr;
	bool done;
	u32 irq_int, irq_state;
};

/* Scratch memory of a context: messages, tables and line buffers */
struct hisi_vdh_scratch {
	void *cpu;
	dma_addr_t dma;
	struct hisi_vdh_layout l;
};

struct hisi_vdh_buf {
	struct v4l2_m2m_buffer m2m;
	/* CAPTURE: per picture motion vector buffer the decoder writes */
	void *pmv;
	dma_addr_t pmv_dma;
	size_t pmv_size;
};

static inline struct hisi_vdh_buf *vb_to_buf(struct vb2_buffer *vb)
{
	return container_of(to_vb2_v4l2_buffer(vb), struct hisi_vdh_buf, m2m.vb);
}

struct hisi_vdh_codec {
	enum hisi_vdh_codec_id id;
	u32 fourcc;
	const struct v4l2_ctrl_config *ctrls;
	unsigned int num_ctrls;
	unsigned int row_align;
	/* Widest picture, 0: the variant's limit (H.264: 9 bit stride field) */
	unsigned int max_width;
	/* The OUTPUT queue takes V4L2_BUF_FLAG_M2M_HOLD_CAPTURE_BUF (slice based) */
	bool hold_capture;
	/* Motion vector buffer bytes of one picture of width x height */
	size_t (*pmv_size)(unsigned int width, unsigned int height);
	int (*try_ctrl)(struct hisi_vdh_ctx *ctx, struct v4l2_ctrl *ctrl);
	int (*start)(struct hisi_vdh_ctx *ctx);
	void (*stop)(struct hisi_vdh_ctx *ctx);
	/*
	 * Handle one request: 0 when the messages of the picture are built
	 * and @job describes it (the core starts the hardware once it ended
	 * its CPU access to the OUTPUT buffer; the interrupt or the watchdog
	 * finishes the job), 1 when the OUTPUT buffer was only collected
	 * (H.264 slice, more follow), negative errno on error. The OUTPUT
	 * buffer may only be read in here, never after the return.
	 */
	int (*run)(struct hisi_vdh_ctx *ctx, struct vb2_v4l2_buffer *src,
		   struct vb2_v4l2_buffer *dst, struct hisi_vdh_job *job);
	/*
	 * Optional: the core could not hand a request to run() (power-up,
	 * reset, CPU access or control setup failed) and returns its buffers
	 * in error. A codec that collects the slices of a picture over several
	 * requests must fail the picture, one of its slices is missing.
	 */
	void (*slice_dropped)(struct hisi_vdh_ctx *ctx);
};

struct hisi_vdh_ctx {
	struct v4l2_fh fh;
	struct list_head node;	/* in hisi_vdh_dev.ctxs */
	struct hisi_vdh_dev *dev;
	struct v4l2_ctrl_handler hdl;
	/* The control objects of the context, kept for hisi_vdh_ctrl_p() */
	struct v4l2_ctrl **ctrls;
	unsigned int num_ctrls;
	struct v4l2_format src_fmt;
	struct v4l2_format dst_fmt;
	const struct hisi_vdh_codec *codec;
	struct hisi_vdh_scratch sc;
	/* codec private state, H.264 slice collection */
	void *priv;
	unsigned int coded_w, coded_h;
	u32 seq_out, seq_cap;
	/* The job in flight, kept for the interrupt thread (set under hw_lock) */
	struct {
		bool err_flag_benign;
		u32 last_block;
		unsigned int nslices;
	} run;
};

extern const struct hisi_vdh_codec hisi_vdh_hevc_codec;
extern const struct hisi_vdh_codec hisi_vdh_h264_codec;

static inline struct hisi_vdh_ctx *file_to_ctx(struct file *file)
{
	return container_of(file_to_v4l2_fh(file), struct hisi_vdh_ctx, fh);
}

static inline u32 vdh_read(struct hisi_vdh_dev *vdh, u32 reg)
{
	return readl(vdh->regs + reg);
}

static inline void vdh_write(struct hisi_vdh_dev *vdh, u32 reg, u32 val)
{
	writel(val, vdh->regs + reg);
}

/* Core services for the codec code */
void *hisi_vdh_ctrl_p(struct hisi_vdh_ctx *ctx, u32 id, unsigned int *elems);
int hisi_vdh_alloc_scratch(struct hisi_vdh_ctx *ctx, unsigned int w,
			   unsigned int h, bool h264, bool hevc);
extern const struct v4l2_ctrl_ops hisi_vdh_ctrl_ops;
void hisi_vdh_free_scratch(struct hisi_vdh_ctx *ctx);
void *hisi_vdh_stream_vaddr(struct vb2_buffer *vb);
struct hisi_vdh_buf *hisi_vdh_find_ref(struct hisi_vdh_ctx *ctx, u64 ts);

#endif /* HISI_VDH_H */
