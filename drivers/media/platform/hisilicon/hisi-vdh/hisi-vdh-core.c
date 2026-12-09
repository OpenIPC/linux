// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VDH video decoder: V4L2 stateless decoder driver
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * The VDH decodes H.265 (Main) and H.264 (up to High) pictures of up to
 * 3072 x 3072 pixels. It has no firmware: the slice data and below is done
 * in hardware, everything above (parameter sets, slice headers, reference
 * management) is done by software, which is what a stateless V4L2 decoder
 * leaves to user space. The driver turns the controls of a request into the
 * descriptor messages the hardware reads from memory and starts it once per
 * picture.
 *
 * The decoded picture is written as linear NV12 (proven on the board, M1: the
 * select bit and the chroma order). The start code detector (SCD) that
 * shares the register window is not used. The registers are described in
 * hisi-vdh-regs.h; no data sheet documents them, what the board runs proved
 * is noted there and every item that is still unconfirmed is tagged.
 */

#include <linux/bitfield.h>
#include <linux/delay.h>
#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/iopoll.h>
#include <linux/lockdep.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/slab.h>

#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/videobuf2-dma-contig.h>

#include "hisi-vdh.h"
#include "hisi-vdh-hw.h"

/*
 * AXI master word the vendor writes before every picture. Only bits [16:0]
 * exist on the Hi3536D (the rest reads back as zero). Bit 16 selects the
 * on-chip line RAM and is set for pictures up to 2048 pixels wide (proven: a
 * 2304 pixel wide picture is wrong with it set and exact without); the other
 * fields are unknown (UNVERIFIED M5).
 */
#define HISI_VDH_EMAR_ID_3536D		0x0480a1f7
#define HISI_VDH_EMAR_MAX_W_3536D	2048

/*
 * UNVERIFIED M8: the vendor device tree gives the VDH DDR priority 2 for
 * reads and for writes (MISC_CTRL33 and MISC_CTRL30, bits 15:12); the reset
 * value of all priority fields is 0.
 */
#define HISI_VDH_MISC_CTRL30		0x078
#define HISI_VDH_MISC_CTRL33		0x084
#define HISI_VDH_QOS_MASK		GENMASK(15, 12)
#define HISI_VDH_QOS_VALUE		2	/* in bits 15:12 */

static const struct hisi_vdh_variant hisi_vdh_hi3536dv100 = {
	.name = "Hi3536D V100 VDH",
	.codecs = BIT(HISI_VDH_HEVC) | BIT(HISI_VDH_H264),
	.min_dim = 128,		/* data sheet: 128 x 128 to 3072 x 3072 */
	.max_dim = 3072,
	.emar_id = HISI_VDH_EMAR_ID_3536D,
	.emar_bit16_max_w = HISI_VDH_EMAR_MAX_W_3536D,
	.qos_wr_reg = HISI_VDH_MISC_CTRL30,
	.qos_rd_reg = HISI_VDH_MISC_CTRL33,
	.qos_mask = HISI_VDH_QOS_MASK,
	.qos_val = HISI_VDH_QOS_VALUE << 12,
};

static const struct hisi_vdh_codec * const hisi_vdh_codecs[] = {
	&hisi_vdh_hevc_codec,
	&hisi_vdh_h264_codec,
};

static const struct hisi_vdh_codec *
hisi_vdh_find_codec(struct hisi_vdh_dev *vdh, u32 fourcc)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(hisi_vdh_codecs); i++)
		if ((vdh->var->codecs & BIT(hisi_vdh_codecs[i]->id)) &&
		    hisi_vdh_codecs[i]->fourcc == fourcc)
			return hisi_vdh_codecs[i];

	return NULL;
}

static const struct hisi_vdh_codec *
hisi_vdh_enum_codec(struct hisi_vdh_dev *vdh, unsigned int index)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(hisi_vdh_codecs); i++) {
		if (!(vdh->var->codecs & BIT(hisi_vdh_codecs[i]->id)))
			continue;
		if (!index--)
			return hisi_vdh_codecs[i];
	}

	return NULL;
}

/* ------------------------------------------------------------- helpers */

/*
 * The current value of a control: only for the codec run, which holds the
 * handler lock (see hisi_vdh_device_run()). v4l2_ctrl_find() takes that lock
 * itself, so the controls are looked up in the pointers kept when they were
 * created.
 */
void *hisi_vdh_ctrl_p(struct hisi_vdh_ctx *ctx, u32 id, unsigned int *elems)
{
	struct v4l2_ctrl *ctrl = NULL;
	unsigned int i;

	lockdep_assert_held(ctx->hdl.lock);
	for (i = 0; i < ctx->num_ctrls; i++) {
		if (ctx->ctrls[i]->id == id) {
			ctrl = ctx->ctrls[i];
			break;
		}
	}

	if (elems)
		*elems = ctrl ? ctrl->elems : 0;

	return ctrl ? ctrl->p_cur.p : NULL;
}

void *hisi_vdh_stream_vaddr(struct vb2_buffer *vb)
{
	return vb2_plane_vaddr(vb, 0);
}

/*
 * The slice and picture code reads the bitstream through the kernel mapping of
 * the OUTPUT buffer. A buffer that was imported from an exporter with a cached
 * mapping (a dma-buf heap) is only coherent with user space between the CPU
 * access calls of the dma-buf: vb2 does no cache maintenance for imported
 * buffers, the exporter does it in dma_buf_begin_cpu_access() and
 * dma_buf_end_cpu_access(). The CPU only reads here, in the direction the
 * OUTPUT queue is mapped in (queue_init: bidirectional). Buffers vb2
 * allocated itself have no dma-buf here and need nothing: their mapping is the
 * coherent one of the DMA API.
 */
static int hisi_vdh_cpu_begin(struct vb2_buffer *vb)
{
	if (vb->memory != VB2_MEMORY_DMABUF || !vb->planes[0].dbuf)
		return 0;

	return dma_buf_begin_cpu_access(vb->planes[0].dbuf, DMA_BIDIRECTIONAL);
}

static void hisi_vdh_cpu_end(struct vb2_buffer *vb)
{
	if (vb->memory != VB2_MEMORY_DMABUF || !vb->planes[0].dbuf)
		return;

	/* Nothing to report to: the data was only read, the exporter has nothing to take back */
	dma_buf_end_cpu_access(vb->planes[0].dbuf, DMA_BIDIRECTIONAL);
}

struct hisi_vdh_buf *hisi_vdh_find_ref(struct hisi_vdh_ctx *ctx, u64 ts)
{
	struct vb2_queue *vq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx,
					       V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	struct vb2_buffer *vb = vb2_find_buffer(vq, ts);

	return vb ? vb_to_buf(vb) : NULL;
}

/* Scratch memory of a context, see hisi_vdh_layout_calc() for what is in it */
int hisi_vdh_alloc_scratch(struct hisi_vdh_ctx *ctx, unsigned int w,
			   unsigned int h, bool h264, bool hevc)
{
	struct hisi_vdh_scratch *sc = &ctx->sc;

	if (sc->cpu)
		return 0;

	/*
	 * The stream buffer holds the NAL units of one picture without their
	 * emulation prevention bytes, so never more than the OUTPUT data, but
	 * every slice starts on a 16 byte boundary: room for the padding of
	 * the most slices the driver takes.
	 */
	hisi_vdh_layout_calc(&sc->l, w, h, HISI_VDH_MAX_SLICES, h264, hevc,
			     ctx->src_fmt.fmt.pix_mp.plane_fmt[0].sizeimage +
			     HISI_VDH_MAX_SLICES * 16);

	sc->cpu = dma_alloc_coherent(ctx->dev->dev, sc->l.size, &sc->dma, GFP_KERNEL);
	if (!sc->cpu)
		return -ENOMEM;
	if (upper_32_bits(sc->dma) || upper_32_bits(sc->dma + sc->l.size)) {
		dma_free_coherent(ctx->dev->dev, sc->l.size, sc->cpu, sc->dma);
		sc->cpu = NULL;
		return -ENOMEM;
	}

	return 0;
}

void hisi_vdh_free_scratch(struct hisi_vdh_ctx *ctx)
{
	struct hisi_vdh_scratch *sc = &ctx->sc;

	if (!sc->cpu)
		return;
	dma_free_coherent(ctx->dev->dev, sc->l.size, sc->cpu, sc->dma);
	memset(sc, 0, sizeof(*sc));
}

/* ------------------------------------------------------------ hardware */

static void hisi_vdh_program_qos(struct hisi_vdh_dev *vdh)
{
	const struct hisi_vdh_variant *var = vdh->var;
	u32 wr = 0, rd = 0;
	int ret;

	if (!vdh->misc) {
		dev_warn_once(vdh->dev, "no hisilicon,misc-ctrl: DDR priority of the decoder left as found\n");
		return;
	}

	regmap_update_bits(vdh->misc, var->qos_wr_reg, var->qos_mask, var->qos_val);
	regmap_update_bits(vdh->misc, var->qos_rd_reg, var->qos_mask, var->qos_val);
	ret = regmap_read(vdh->misc, var->qos_wr_reg, &wr);
	if (!ret)
		ret = regmap_read(vdh->misc, var->qos_rd_reg, &rd);
	if (ret)
		dev_warn_once(vdh->dev, "cannot read back the DDR priority: %d (M8)\n", ret);
	else if ((wr & var->qos_mask) != var->qos_val || (rd & var->qos_mask) != var->qos_val)
		dev_warn_once(vdh->dev, "DDR priority did not stick: write port %#x, read port %#x, expected %#x (M8)\n",
			      wr & var->qos_mask, rd & var->qos_mask, var->qos_val);
}

/*
 * The block must be reset and idle before anything else is done: nothing is
 * taken from the boot loader. The CRG reports when a reset request is done
 * (PERI_CRG_PLL61 bits 0 to 2) but the clock driver does not export that;
 * the reset is held for a fixed time and the effect is checked at the block
 * (VCTRL_STATE reads 1 when idle). Board run 1: the acknowledge bits are
 * already set at the first read after the request (0.0 ms) and VCTRL_STATE
 * reads 1 after every reset, so the hold time is adequate (M10).
 */
static int hisi_vdh_hw_reset(struct hisi_vdh_dev *vdh)
{
	ktime_t t0 = ktime_get();
	u32 val;
	int ret;

	ret = reset_control_bulk_assert(HISI_VDH_NUM_RSTS, vdh->rsts);
	if (ret)
		return ret;
	usleep_range(HISI_VDH_RESET_HOLD_US, 2 * HISI_VDH_RESET_HOLD_US);

	ret = reset_control_bulk_deassert(HISI_VDH_NUM_RSTS, vdh->rsts);
	if (ret) {
		reset_control_bulk_assert(HISI_VDH_NUM_RSTS, vdh->rsts);
		return ret;
	}
	usleep_range(HISI_VDH_RESET_HOLD_US, 2 * HISI_VDH_RESET_HOLD_US);

	ret = readl_poll_timeout(vdh->regs + VDH_VCTRL_STATE, val,
				 val == VCTRL_IDLE, 100, HISI_VDH_IDLE_TIMEOUT_US);
	if (ret) {
		dev_err_ratelimited(vdh->dev,
				    "decoder not idle after reset: VCTRL_STATE %#x, expected %#x (M3, M4, M10)\n",
				    val, VCTRL_IDLE);
		/* A block that may still be running must not own memory that user space can free */
		reset_control_bulk_assert(HISI_VDH_NUM_RSTS, vdh->rsts);
		return -EIO;
	}
	WRITE_ONCE(vdh->dead, false);
	dev_dbg(vdh->dev, "idle %lld us after the reset was released\n",
		ktime_to_us(ktime_sub(ktime_get(), t0)));

	return 0;
}

/* Everything the decoder relies on, written after every reset */
static void hisi_vdh_hw_init(struct hisi_vdh_dev *vdh)
{
	unsigned int i;

	vdh_write(vdh, VDH_INT_STATE, INT_ALL);
	vdh_write(vdh, VDH_INT_MASK, INT_MASK_ALL);
	for (i = 0; i < VDH_NUM_TIMEOUTS; i++)
		vdh_write(vdh, VDH_TIMEOUT(i), VDH_TIMEOUT_VAL);

	writel(0, vdh->top + TOP_AVS_FLAG);
	writel(1, vdh->top + TOP_SELRST);
	/* The SCD is not used: keep its interrupt masked (UNVERIFIED N2) */
	writel(1, vdh->top + TOP_SCD_INT_MASK);

	hisi_vdh_program_qos(vdh);
}

/*
 * Start the hardware with the messages the codec built. The OUTPUT buffer is
 * not touched any more by now: once this runs the interrupt can finish the job
 * and user space can dequeue the buffer.
 */
static void hisi_vdh_start_job(struct hisi_vdh_ctx *ctx, const struct hisi_vdh_job *job)
{
	struct hisi_vdh_dev *vdh = ctx->dev;
	struct hisi_vdh_scratch *sc = &ctx->sc;
	u32 emar = vdh->var->emar_id;
	struct hisi_vdh_seq seq;
	unsigned long flags;

	if (job->width <= vdh->var->emar_bit16_max_w)
		emar |= TOP_EMAR_BIT16;

	/* The report starts clean: stale records must not be taken for new ones */
	memset(sc->cpu, 0, min_t(size_t, (job->nslices + 1) * VDH_UPMSG_REC_WORDS * 4,
				 VDH_UPMSG_BYTES));

	spin_lock_irqsave(&vdh->hw_lock, flags);
	vdh->curr = ctx;
	vdh->done = false;
	ctx->run.err_flag_benign = job->err_flag_benign;
	ctx->run.last_block = job->last_block;
	ctx->run.nslices = job->nslices;

	seq.cfg0 = job->cfg0;
	seq.cfg1 = job->cfg1;
	seq.avm_addr = sc->dma + sc->l.off_pic;
	seq.vam_addr = sc->dma;
	seq.stream_base = job->stream_base;
	seq.y_addr = job->y_addr;
	seq.y_stride = job->y_stride;
	seq.uv_offset = job->uv_offset;
	seq.ff_apt_en = job->ff_apt_en;
	seq.ck_gt = job->ck_gt;
	seq.emar_id = emar;
	seq.h264 = job->standard == CFG1_STANDARD_H264;
	hisi_vdh_program(vdh->regs, vdh->top, &seq);
	/*
	 * Armed after the job is published and still under the lock: the
	 * interrupt cannot finish the job before the watchdog is there to be
	 * cancelled by it, and the watchdog never sees a job that is not
	 * there yet.
	 */
	schedule_delayed_work(&vdh->watchdog, msecs_to_jiffies(HISI_VDH_TIMEOUT_MS));
	spin_unlock_irqrestore(&vdh->hw_lock, flags);
}

static void hisi_vdh_buf_seq(struct hisi_vdh_ctx *ctx, struct vb2_v4l2_buffer *src,
			     struct vb2_v4l2_buffer *dst)
{
	src->sequence = ctx->seq_out++;
	/* A held CAPTURE buffer is not done yet */
	if (!(src->flags & V4L2_BUF_FLAG_M2M_HOLD_CAPTURE_BUF))
		dst->sequence = ctx->seq_cap++;
}

static void hisi_vdh_job_done(struct hisi_vdh_ctx *ctx, u32 state, bool timeout)
{
	struct hisi_vdh_dev *vdh = ctx->dev;
	struct vb2_v4l2_buffer *src, *dst;
	enum vb2_buffer_state result = VB2_BUF_STATE_DONE;
	const u32 *up = ctx->sc.cpu;
	unsigned int nrec = min_t(u32, state & STATE_SLICE_NUM, ctx->run.nslices);

	src = v4l2_m2m_next_src_buf(ctx->fh.m2m_ctx);
	dst = v4l2_m2m_next_dst_buf(ctx->fh.m2m_ctx);

	/*
	 * UNVERIFIED M4: the vendor code accepts [18:17] == 01 only. Board run
	 * 1: a clean picture reads 01, a damaged one reads 11 and its last up
	 * message record stops short of the last block. But 11 is also read
	 * for most H.264 CABAC pictures, which decode byte exact (HEVC and
	 * CAVLC pictures never showed it once the valid bit count was right),
	 * so for CABAC the flag alone cannot be taken as a failure. A picture
	 * that reads 11 is accepted only when the codec says so (@err_flag_benign)
	 * and the last record of the up message (cleared before the start)
	 * reaches the last block; a picture that stops short, or has no record,
	 * fails as before. The flag also reads 11 for a stream that desyncs
	 * but still runs to the last block (a slice with its emulation prevention
	 * bytes left in, in the run): such a picture is not told apart here.
	 */
	if (!timeout && (state & (STATE_DEC_OVER | STATE_DEC_ERR)) ==
	    (STATE_DEC_OVER | STATE_DEC_ERR) && ctx->run.err_flag_benign && nrec &&
	    (up[(nrec - 1) * VDH_UPMSG_REC_WORDS + 2] & 0xffff) == ctx->run.last_block) {
		dev_dbg_ratelimited(vdh->dev,
				    "VDH_STATE %#x: error flag with all blocks decoded, accepted\n",
				    state);
	} else if (timeout || (state & (STATE_DEC_OVER | STATE_DEC_ERR)) != STATE_DEC_OVER ||
		   !(state & STATE_SLICE_NUM)) {
		/* A picture reported over with no decoded slice is not a decoded picture */
		result = VB2_BUF_STATE_ERROR;
		dev_dbg(vdh->dev,
			"picture failed: %s, VDH_STATE %#x (%u slices), first report %#x %#x %#x %#x\n",
			timeout ? "timeout" : (state & STATE_SLICE_NUM) ?
			"decode error" : "no slice decoded", state,
			(u32)(state & STATE_SLICE_NUM), up[0], up[1], up[2], up[3]);
	}

	/*
	 * The payload was emptied while the slices of the picture were collected
	 * (see hisi_vdh_device_run()): a decoded picture has all of it
	 */
	vb2_set_plane_payload(&dst->vb2_buf, 0, result == VB2_BUF_STATE_ERROR ? 0 :
			      ctx->dst_fmt.fmt.pix_mp.plane_fmt[0].sizeimage);
	if (src->vb2_buf.req_obj.req)
		v4l2_ctrl_request_complete(src->vb2_buf.req_obj.req, &ctx->hdl);

	pm_runtime_put_autosuspend(vdh->dev);
	hisi_vdh_buf_seq(ctx, src, dst);
	v4l2_m2m_buf_done_and_job_finish(vdh->m2m_dev, ctx->fh.m2m_ctx, result);
}

static irqreturn_t hisi_vdh_irq(int irq, void *data)
{
	struct hisi_vdh_dev *vdh = data;
	u32 status, state;

	spin_lock(&vdh->hw_lock);
	status = vdh_read(vdh, VDH_INT_STATE);
	if (!(status & INT_DEC_OVER)) {
		spin_unlock(&vdh->hw_lock);
		return IRQ_NONE;
	}
	/*
	 * The result is read before the acknowledge, in the order of the
	 * vendor handler (UNVERIFIED M4: whether clearing INT_STATE also
	 * clears the status bits is not known).
	 */
	state = vdh_read(vdh, VDH_STATE);
	/* Acknowledge and mask; the thread reports the result */
	vdh_write(vdh, VDH_INT_STATE, INT_ALL);
	vdh_write(vdh, VDH_INT_MASK, INT_MASK_ALL);
	if (!vdh->curr || vdh->done) {
		/* Late interrupt of a job the watchdog already took */
		spin_unlock(&vdh->hw_lock);
		return IRQ_HANDLED;
	}
	vdh->irq_int = status;
	vdh->irq_state = state;
	vdh->done = true;
	spin_unlock(&vdh->hw_lock);

	return IRQ_WAKE_THREAD;
}

static irqreturn_t hisi_vdh_irq_thread(int irq, void *data)
{
	struct hisi_vdh_dev *vdh = data;
	struct hisi_vdh_ctx *ctx;
	unsigned long flags;
	u32 state, status;

	spin_lock_irqsave(&vdh->hw_lock, flags);
	ctx = vdh->curr;
	if (!ctx || !vdh->done) {
		spin_unlock_irqrestore(&vdh->hw_lock, flags);
		return IRQ_HANDLED;
	}
	state = vdh->irq_state;
	status = vdh->irq_int;
	vdh->curr = NULL;
	vdh->done = false;
	spin_unlock_irqrestore(&vdh->hw_lock, flags);

	/* A watchdog that already started finds nothing to do */
	cancel_delayed_work_sync(&vdh->watchdog);
	if (status & INT_DEC_ERR)
		dev_dbg(vdh->dev, "INT_STATE %#x: error bit set (M4)\n", status);
	hisi_vdh_job_done(ctx, state, false);

	return IRQ_HANDLED;
}

static void hisi_vdh_watchdog(struct work_struct *work)
{
	struct hisi_vdh_dev *vdh =
		container_of(work, struct hisi_vdh_dev, watchdog.work);
	struct hisi_vdh_ctx *ctx;
	unsigned long flags;
	u32 state;

	spin_lock_irqsave(&vdh->hw_lock, flags);
	/* An interrupt is being handled: let the thread finish */
	if (!vdh->curr || vdh->done) {
		spin_unlock_irqrestore(&vdh->hw_lock, flags);
		return;
	}
	ctx = vdh->curr;
	vdh->curr = NULL;
	state = vdh_read(vdh, VDH_STATE);
	spin_unlock_irqrestore(&vdh->hw_lock, flags);

	dev_err_ratelimited(vdh->dev,
			    "picture timed out (VDH_STATE %#x VCTRL_STATE %#x INT_STATE %#x), resetting\n",
			    state, vdh_read(vdh, VDH_VCTRL_STATE), vdh_read(vdh, VDH_INT_STATE));
	if (hisi_vdh_hw_reset(vdh)) {
		/* No picture starts until a reset worked: hisi_vdh_device_run() retries */
		WRITE_ONCE(vdh->dead, true);
		dev_err_ratelimited(vdh->dev,
				    "the reset failed, the block may still be running; no picture starts until it is reset\n");
	} else {
		hisi_vdh_hw_init(vdh);
	}
	hisi_vdh_job_done(ctx, state, true);
}

/* ---------------------------------------------------------- controls */

static int hisi_vdh_try_ctrl(struct v4l2_ctrl *ctrl)
{
	struct hisi_vdh_ctx *ctx = container_of(ctrl->handler, struct hisi_vdh_ctx, hdl);
	unsigned int i;
	int ret;

	for (i = 0; i < ARRAY_SIZE(hisi_vdh_codecs); i++) {
		if (!hisi_vdh_codecs[i]->try_ctrl)
			continue;
		ret = hisi_vdh_codecs[i]->try_ctrl(ctx, ctrl);
		if (ret)
			return ret;
	}

	return 0;
}

const struct v4l2_ctrl_ops hisi_vdh_ctrl_ops = {
	.try_ctrl = hisi_vdh_try_ctrl,
};

static int hisi_vdh_init_ctrls(struct hisi_vdh_ctx *ctx)
{
	struct hisi_vdh_dev *vdh = ctx->dev;
	unsigned int i, j, n = 0;
	int ret;

	for (i = 0; i < ARRAY_SIZE(hisi_vdh_codecs); i++)
		if (vdh->var->codecs & BIT(hisi_vdh_codecs[i]->id))
			n += hisi_vdh_codecs[i]->num_ctrls;

	ctx->ctrls = kcalloc(n, sizeof(*ctx->ctrls), GFP_KERNEL);
	if (!ctx->ctrls)
		return -ENOMEM;

	v4l2_ctrl_handler_init(&ctx->hdl, n);
	for (i = 0; i < ARRAY_SIZE(hisi_vdh_codecs); i++) {
		const struct hisi_vdh_codec *c = hisi_vdh_codecs[i];

		if (!(vdh->var->codecs & BIT(c->id)))
			continue;
		for (j = 0; j < c->num_ctrls; j++) {
			struct v4l2_ctrl *ctrl;

			ctrl = v4l2_ctrl_new_custom(&ctx->hdl, &c->ctrls[j], ctx);
			if (ctx->hdl.error) {
				ret = ctx->hdl.error;
				goto err;
			}
			ctx->ctrls[ctx->num_ctrls++] = ctrl;
		}
	}

	ret = v4l2_ctrl_handler_setup(&ctx->hdl);
	if (ret)
		goto err;
	ctx->fh.ctrl_handler = &ctx->hdl;

	return 0;
err:
	v4l2_ctrl_handler_free(&ctx->hdl);
	kfree(ctx->ctrls);
	ctx->ctrls = NULL;
	ctx->num_ctrls = 0;
	return ret;
}

/* ----------------------------------------------------------- formats */

static void hisi_vdh_frmsize(const struct hisi_vdh_dev *vdh,
			     const struct hisi_vdh_codec *codec,
			     struct v4l2_frmsize_stepwise *fs)
{
	fs->min_width = vdh->var->min_dim;
	fs->min_height = vdh->var->min_dim;
	fs->max_width = codec->max_width ? codec->max_width : vdh->var->max_dim;
	fs->max_height = vdh->var->max_dim;
	/* A coding block of 8 (HEVC) or a macroblock of 16 (H.264) */
	fs->step_width = codec->id == HISI_VDH_HEVC ? 8 : 16;
	fs->step_height = fs->step_width;
}

static void hisi_vdh_fill_out(struct hisi_vdh_ctx *ctx,
			      struct v4l2_pix_format_mplane *pix,
			      const struct hisi_vdh_codec *codec)
{
	struct v4l2_frmsize_stepwise fs;

	hisi_vdh_frmsize(ctx->dev, codec, &fs);
	pix->pixelformat = codec->fourcc;
	v4l2_apply_frmsize_constraints(&pix->width, &pix->height, &fs);
	pix->field = V4L2_FIELD_NONE;
	pix->flags = 0;
	pix->num_planes = 1;
	if (!pix->colorspace)
		pix->colorspace = V4L2_COLORSPACE_REC709;
	/* A compressed picture is smaller than the raw one; a bigger buffer is welcome */
	pix->plane_fmt[0].sizeimage =
		clamp_t(u32, pix->plane_fmt[0].sizeimage,
			max_t(u32, SZ_256K, ALIGN(pix->width * pix->height * 3 / 2, PAGE_SIZE)),
			SZ_64M);
	pix->plane_fmt[0].bytesperline = 0;
}

static void hisi_vdh_fill_cap(struct hisi_vdh_ctx *ctx,
			      struct v4l2_pix_format_mplane *pix)
{
	const struct hisi_vdh_codec *codec = ctx->codec;
	u32 stride, rows;

	const struct v4l2_pix_format_mplane *out = &ctx->src_fmt.fmt.pix_mp;

	pix->pixelformat = V4L2_PIX_FMT_NV12;
	pix->field = V4L2_FIELD_NONE;
	pix->flags = 0;
	pix->num_planes = 1;
	/* The colorimetry is the coded side's, whatever the caller asks for */
	pix->colorspace = out->colorspace;
	pix->xfer_func = out->xfer_func;
	pix->ycbcr_enc = out->ycbcr_enc;
	pix->quantization = out->quantization;
	/* The decoded size is never smaller than the coded size (M1: layout) */
	pix->width = max(pix->width, ctx->coded_w);
	pix->height = max(pix->height, ctx->coded_h);
	pix->width = min(pix->width, codec->max_width ? codec->max_width : ctx->dev->var->max_dim);
	pix->height = min(pix->height, ctx->dev->var->max_dim);
	stride = ALIGN(pix->width, HISI_VDH_STRIDE_ALIGN);
	rows = ALIGN(pix->height, codec->row_align);
	pix->height = rows;
	pix->plane_fmt[0].bytesperline = stride;
	pix->plane_fmt[0].sizeimage = ALIGN(stride * rows * 3 / 2, HISI_VDH_FRAME_ALIGN);
}

static void hisi_vdh_default_fmts(struct hisi_vdh_ctx *ctx)
{
	struct v4l2_pix_format_mplane *pix;

	ctx->codec = hisi_vdh_enum_codec(ctx->dev, 0);

	ctx->src_fmt.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	pix = &ctx->src_fmt.fmt.pix_mp;
	pix->width = ctx->dev->var->min_dim;
	pix->height = ctx->dev->var->min_dim;
	pix->colorspace = V4L2_COLORSPACE_REC709;
	hisi_vdh_fill_out(ctx, pix, ctx->codec);
	ctx->coded_w = pix->width;
	ctx->coded_h = pix->height;

	ctx->dst_fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	pix = &ctx->dst_fmt.fmt.pix_mp;
	pix->width = ctx->coded_w;
	pix->height = ctx->coded_h;
	hisi_vdh_fill_cap(ctx, pix);
}

static int hisi_vdh_querycap(struct file *file, void *priv,
			     struct v4l2_capability *cap)
{
	struct hisi_vdh_dev *vdh = video_drvdata(file);

	strscpy(cap->driver, HISI_VDH_NAME, sizeof(cap->driver));
	strscpy(cap->card, vdh->var->name, sizeof(cap->card));
	snprintf(cap->bus_info, sizeof(cap->bus_info), "platform:%s", HISI_VDH_NAME);

	return 0;
}

static int hisi_vdh_enum_fmt_out(struct file *file, void *priv,
				 struct v4l2_fmtdesc *f)
{
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);
	const struct hisi_vdh_codec *codec = hisi_vdh_enum_codec(ctx->dev, f->index);

	if (!codec)
		return -EINVAL;
	f->pixelformat = codec->fourcc;
	f->flags = V4L2_FMT_FLAG_COMPRESSED;

	return 0;
}

static int hisi_vdh_enum_fmt_cap(struct file *file, void *priv,
				 struct v4l2_fmtdesc *f)
{
	if (f->index)
		return -EINVAL;
	f->pixelformat = V4L2_PIX_FMT_NV12;

	return 0;
}

static int hisi_vdh_enum_framesizes(struct file *file, void *priv,
				    struct v4l2_frmsizeenum *fsize)
{
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);
	const struct hisi_vdh_codec *codec;

	if (fsize->index)
		return -EINVAL;
	codec = hisi_vdh_find_codec(ctx->dev, fsize->pixel_format);
	if (!codec)
		return -EINVAL;

	fsize->type = V4L2_FRMSIZE_TYPE_STEPWISE;
	hisi_vdh_frmsize(ctx->dev, codec, &fsize->stepwise);

	return 0;
}

static int hisi_vdh_g_fmt_out(struct file *file, void *priv, struct v4l2_format *f)
{
	*f = file_to_ctx(file)->src_fmt;

	return 0;
}

static int hisi_vdh_g_fmt_cap(struct file *file, void *priv, struct v4l2_format *f)
{
	*f = file_to_ctx(file)->dst_fmt;

	return 0;
}

static int hisi_vdh_try_fmt_out(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);
	struct v4l2_pix_format_mplane *pix = &f->fmt.pix_mp;
	const struct hisi_vdh_codec *codec;

	codec = hisi_vdh_find_codec(ctx->dev, pix->pixelformat);
	if (!codec)
		codec = hisi_vdh_enum_codec(ctx->dev, 0);
	hisi_vdh_fill_out(ctx, pix, codec);

	return 0;
}

static int hisi_vdh_try_fmt_cap(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);

	hisi_vdh_fill_cap(ctx, &f->fmt.pix_mp);

	return 0;
}

/* Only a slice based format holds the CAPTURE buffer between requests */
static void hisi_vdh_set_hold(struct vb2_queue *out_vq, const struct hisi_vdh_codec *codec)
{
	if (codec->hold_capture)
		out_vq->subsystem_flags |= VB2_V4L2_FL_SUPPORTS_M2M_HOLD_CAPTURE_BUF;
	else
		out_vq->subsystem_flags &= ~VB2_V4L2_FL_SUPPORTS_M2M_HOLD_CAPTURE_BUF;
}

static int hisi_vdh_s_fmt_out(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);
	struct v4l2_pix_format_mplane *pix = &f->fmt.pix_mp;
	struct vb2_queue *out_vq, *cap_vq;
	const struct hisi_vdh_codec *codec;

	out_vq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
	cap_vq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	/* The CAPTURE buffers are sized for the coded size: no change under them */
	if (vb2_is_busy(out_vq) || vb2_is_busy(cap_vq))
		return -EBUSY;

	codec = hisi_vdh_find_codec(ctx->dev, pix->pixelformat);
	if (!codec)
		codec = hisi_vdh_enum_codec(ctx->dev, 0);
	hisi_vdh_fill_out(ctx, pix, codec);

	ctx->codec = codec;
	ctx->src_fmt = *f;
	ctx->coded_w = pix->width;
	ctx->coded_h = pix->height;

	/* The CAPTURE format follows */
	ctx->dst_fmt.fmt.pix_mp.width = ctx->coded_w;
	ctx->dst_fmt.fmt.pix_mp.height = ctx->coded_h;
	hisi_vdh_fill_cap(ctx, &ctx->dst_fmt.fmt.pix_mp);
	hisi_vdh_set_hold(out_vq, codec);

	return 0;
}

static int hisi_vdh_s_fmt_cap(struct file *file, void *priv, struct v4l2_format *f)
{
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);
	struct vb2_queue *cap_vq;

	cap_vq = v4l2_m2m_get_vq(ctx->fh.m2m_ctx, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	if (vb2_is_busy(cap_vq))
		return -EBUSY;

	hisi_vdh_fill_cap(ctx, &f->fmt.pix_mp);
	ctx->dst_fmt = *f;

	return 0;
}

static const struct v4l2_ioctl_ops hisi_vdh_ioctl_ops = {
	.vidioc_querycap = hisi_vdh_querycap,
	.vidioc_enum_framesizes = hisi_vdh_enum_framesizes,

	.vidioc_enum_fmt_vid_out = hisi_vdh_enum_fmt_out,
	.vidioc_enum_fmt_vid_cap = hisi_vdh_enum_fmt_cap,
	.vidioc_g_fmt_vid_out_mplane = hisi_vdh_g_fmt_out,
	.vidioc_g_fmt_vid_cap_mplane = hisi_vdh_g_fmt_cap,
	.vidioc_try_fmt_vid_out_mplane = hisi_vdh_try_fmt_out,
	.vidioc_try_fmt_vid_cap_mplane = hisi_vdh_try_fmt_cap,
	.vidioc_s_fmt_vid_out_mplane = hisi_vdh_s_fmt_out,
	.vidioc_s_fmt_vid_cap_mplane = hisi_vdh_s_fmt_cap,

	.vidioc_reqbufs = v4l2_m2m_ioctl_reqbufs,
	.vidioc_querybuf = v4l2_m2m_ioctl_querybuf,
	.vidioc_qbuf = v4l2_m2m_ioctl_qbuf,
	.vidioc_dqbuf = v4l2_m2m_ioctl_dqbuf,
	.vidioc_prepare_buf = v4l2_m2m_ioctl_prepare_buf,
	.vidioc_create_bufs = v4l2_m2m_ioctl_create_bufs,
	.vidioc_expbuf = v4l2_m2m_ioctl_expbuf,

	.vidioc_subscribe_event = v4l2_ctrl_subscribe_event,
	.vidioc_unsubscribe_event = v4l2_event_unsubscribe,

	.vidioc_streamon = v4l2_m2m_ioctl_streamon,
	.vidioc_streamoff = v4l2_m2m_ioctl_streamoff,

	.vidioc_decoder_cmd = v4l2_m2m_ioctl_stateless_decoder_cmd,
	.vidioc_try_decoder_cmd = v4l2_m2m_ioctl_stateless_try_decoder_cmd,
};

/* ------------------------------------------------------- vb2 queues */

static int hisi_vdh_queue_setup(struct vb2_queue *vq, unsigned int *nbuffers,
				unsigned int *nplanes, unsigned int sizes[],
				struct device *alloc_devs[])
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vq);
	const struct v4l2_pix_format_mplane *pix = V4L2_TYPE_IS_OUTPUT(vq->type) ?
		&ctx->src_fmt.fmt.pix_mp : &ctx->dst_fmt.fmt.pix_mp;

	if (*nplanes) {
		if (*nplanes != 1 || sizes[0] < pix->plane_fmt[0].sizeimage)
			return -EINVAL;
		return 0;
	}
	*nplanes = 1;
	sizes[0] = pix->plane_fmt[0].sizeimage;

	return 0;
}

static int hisi_vdh_buf_prepare(struct vb2_buffer *vb)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	const struct v4l2_pix_format_mplane *pix = V4L2_TYPE_IS_OUTPUT(vb->vb2_queue->type) ?
		&ctx->src_fmt.fmt.pix_mp : &ctx->dst_fmt.fmt.pix_mp;
	dma_addr_t addr;

	if (vb2_plane_size(vb, 0) < pix->plane_fmt[0].sizeimage)
		return -EINVAL;
	addr = vb2_dma_contig_plane_dma_addr(vb, 0);
	if (V4L2_TYPE_IS_CAPTURE(vb->vb2_queue->type)) {
		/*
		 * The block writes and reads pictures at a 256 byte aligned luma
		 * address (the register drops the low bits, M1): an imported
		 * buffer at an odd address would be hit up to 255 bytes before
		 * its start.
		 */
		if (addr & (HISI_VDH_FRAME_ALIGN - 1)) {
			dev_dbg(ctx->dev->dev,
				"CAPTURE buffer at %pad is not %u byte aligned\n",
				&addr, HISI_VDH_FRAME_ALIGN);
			return -EINVAL;
		}
		/* The payload of a CAPTURE buffer is the decoder's to set */
		vb2_set_plane_payload(vb, 0, pix->plane_fmt[0].sizeimage);
	}

	return 0;
}

static void hisi_vdh_buf_queue(struct vb2_buffer *vb)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);

	v4l2_m2m_buf_queue(ctx->fh.m2m_ctx, to_vb2_v4l2_buffer(vb));
}

/*
 * vb2 reports V4L2_BUF_FLAG_ERROR in DQBUF from the buffer state, never from
 * vbuf->flags, and the m2m core returns a CAPTURE buffer that was held for more
 * slices as done when user space abandons its picture (a new timestamp, a
 * flush, or a last slice that never comes). The driver never sees that return,
 * but hisi_vdh_device_run() emptied the payload, and a decoded picture always
 * has the full one (hisi_vdh_job_done()): a done CAPTURE buffer without payload
 * was not decoded and is reported as an error. buf_finish runs in DQBUF before
 * the flags are filled in for user space, which is the only place to change
 * what user space is told about a buffer that is already done.
 */
static void hisi_vdh_buf_finish(struct vb2_buffer *vb)
{
	if (vb->type == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE &&
	    vb->state == VB2_BUF_STATE_DONE && !vb2_get_plane_payload(vb, 0))
		vb->state = VB2_BUF_STATE_ERROR;
}

static int hisi_vdh_buf_out_validate(struct vb2_buffer *vb)
{
	to_vb2_v4l2_buffer(vb)->field = V4L2_FIELD_NONE;

	return 0;
}

static void hisi_vdh_buf_request_complete(struct vb2_buffer *vb)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);

	v4l2_ctrl_request_complete(vb->req_obj.req, &ctx->hdl);
}

/* Every CAPTURE buffer owns the motion vector buffer of its picture */
static int hisi_vdh_buf_init(struct vb2_buffer *vb)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct hisi_vdh_buf *buf = vb_to_buf(vb);

	if (!V4L2_TYPE_IS_CAPTURE(vb->vb2_queue->type))
		return 0;

	buf->pmv_size = ctx->codec->pmv_size(ctx->coded_w, ctx->coded_h);
	buf->pmv = dma_alloc_coherent(ctx->dev->dev, buf->pmv_size,
				      &buf->pmv_dma, GFP_KERNEL);
	if (!buf->pmv)
		return -ENOMEM;
	if (upper_32_bits(buf->pmv_dma + buf->pmv_size)) {
		dma_free_coherent(ctx->dev->dev, buf->pmv_size, buf->pmv, buf->pmv_dma);
		buf->pmv = NULL;
		return -ENOMEM;
	}

	return 0;
}

static void hisi_vdh_buf_cleanup(struct vb2_buffer *vb)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct hisi_vdh_buf *buf;

	/* OUTPUT buffers are plain m2m buffers without a PMV buffer */
	if (!V4L2_TYPE_IS_CAPTURE(vb->vb2_queue->type))
		return;
	buf = vb_to_buf(vb);
	if (!buf->pmv)
		return;
	dma_free_coherent(ctx->dev->dev, buf->pmv_size, buf->pmv, buf->pmv_dma);
	buf->pmv = NULL;
}

static void hisi_vdh_queue_cleanup(struct vb2_queue *vq, enum vb2_buffer_state state)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vq);
	struct vb2_v4l2_buffer *vbuf;

	for (;;) {
		if (V4L2_TYPE_IS_OUTPUT(vq->type))
			vbuf = v4l2_m2m_src_buf_remove(ctx->fh.m2m_ctx);
		else
			vbuf = v4l2_m2m_dst_buf_remove(ctx->fh.m2m_ctx);
		if (!vbuf)
			break;
		/*
		 * A buffer given back as QUEUED stays in its request, which vb2
		 * completes through buf_request_complete() when it cancels the
		 * queue: completing it here as well would complete it twice.
		 */
		if (state != VB2_BUF_STATE_QUEUED)
			v4l2_ctrl_request_complete(vbuf->vb2_buf.req_obj.req, &ctx->hdl);
		v4l2_m2m_buf_done(vbuf, state);
	}
}

static int hisi_vdh_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vq);
	int ret;

	if (V4L2_TYPE_IS_CAPTURE(vq->type)) {
		ctx->seq_cap = 0;
		return 0;
	}
	ctx->seq_out = 0;

	ret = ctx->codec->start(ctx);
	/* A failed start gives the buffers back as they were queued */
	if (ret)
		hisi_vdh_queue_cleanup(vq, VB2_BUF_STATE_QUEUED);

	return ret;
}

static void hisi_vdh_stop_streaming(struct vb2_queue *vq)
{
	struct hisi_vdh_ctx *ctx = vb2_get_drv_priv(vq);

	if (V4L2_TYPE_IS_OUTPUT(vq->type) && ctx->priv)
		ctx->codec->stop(ctx);
	hisi_vdh_queue_cleanup(vq, VB2_BUF_STATE_ERROR);
}

static const struct vb2_ops hisi_vdh_queue_ops = {
	.queue_setup = hisi_vdh_queue_setup,
	.buf_init = hisi_vdh_buf_init,
	.buf_cleanup = hisi_vdh_buf_cleanup,
	.buf_prepare = hisi_vdh_buf_prepare,
	.buf_queue = hisi_vdh_buf_queue,
	.buf_finish = hisi_vdh_buf_finish,
	.buf_out_validate = hisi_vdh_buf_out_validate,
	.buf_request_complete = hisi_vdh_buf_request_complete,
	.start_streaming = hisi_vdh_start_streaming,
	.stop_streaming = hisi_vdh_stop_streaming,
};

static int hisi_vdh_queue_init(void *priv, struct vb2_queue *src_vq,
			       struct vb2_queue *dst_vq)
{
	struct hisi_vdh_ctx *ctx = priv;
	struct hisi_vdh_dev *vdh = ctx->dev;
	int ret;

	src_vq->type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	src_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	src_vq->drv_priv = ctx;
	src_vq->ops = &hisi_vdh_queue_ops;
	src_vq->mem_ops = &vb2_dma_contig_memops;
	/* The driver copies the data of both codecs into its stream buffer: map it */
	src_vq->buf_struct_size = sizeof(struct v4l2_m2m_buffer);
	src_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	hisi_vdh_set_hold(src_vq, ctx->codec);
	src_vq->lock = &vdh->lock;
	src_vq->dev = vdh->dev;
	/*
	 * The CPU reads the bitstream buffer (hisi_vdh_cpu_begin()):
	 * mapped in both directions, an imported buffer is synced by the
	 * exporter in the direction that the dma-buf CPU access calls use (DMA
	 * API debugging checks that the two agree).
	 */
	src_vq->bidirectional = true;
	src_vq->supports_requests = true;
	src_vq->requires_requests = true;

	ret = vb2_queue_init(src_vq);
	if (ret)
		return ret;

	dst_vq->bidirectional = true;
	dst_vq->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	dst_vq->io_modes = VB2_MMAP | VB2_DMABUF;
	dst_vq->drv_priv = ctx;
	dst_vq->ops = &hisi_vdh_queue_ops;
	dst_vq->mem_ops = &vb2_dma_contig_memops;
	dst_vq->buf_struct_size = sizeof(struct hisi_vdh_buf);
	dst_vq->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	dst_vq->lock = &vdh->lock;
	dst_vq->dev = vdh->dev;

	return vb2_queue_init(dst_vq);
}

static int hisi_vdh_request_validate(struct media_request *req)
{
	struct hisi_vdh_dev *vdh = container_of(req->mdev, struct hisi_vdh_dev, mdev);
	unsigned int count = vb2_request_buffer_cnt(req);

	/*
	 * A request file outlives the unbind and can still be queued: no job
	 * would ever run it (see hisi_vdh_cancel_all()). The queueing ioctl
	 * holds the media device's request queue mutex, which the cancel takes
	 * after the video device is unregistered.
	 */
	if (!video_is_registered(&vdh->vfd))
		return -ENODEV;
	if (!count)
		return -ENOENT;
	if (count > 1)
		return -EINVAL;

	return vb2_request_validate(req);
}

/* ---------------------------------------------------------- lifetime */

/*
 * The media device is embedded in the driver structure, and a request keeps
 * pointing at it for as long as its file descriptor is open: it can be
 * closed long after the driver was unbound and the video device released,
 * and the media core neither pins the device nor the module for it. The
 * driver structure therefore lives until the last of two kinds of users is
 * gone: the video device (one reference, dropped by its release callback)
 * and every request (one reference each, taken when the request is
 * allocated and dropped when it is freed).
 */
static void hisi_vdh_destroy(struct hisi_vdh_dev *vdh)
{
	/*
	 * media_request_release() still counts the request down in the media
	 * device after it called hisi_vdh_req_free(): wait for that to be done.
	 */
	while (atomic_read(&vdh->mdev.num_requests))
		usleep_range(100, 1000);
	media_device_cleanup(&vdh->mdev);
	v4l2_m2m_release(vdh->m2m_dev);
	v4l2_device_unregister(&vdh->v4l2_dev);
	mutex_destroy(&vdh->lock);
	kfree(vdh);
}

static void hisi_vdh_release_sync(struct kref *ref)
{
	hisi_vdh_destroy(container_of(ref, struct hisi_vdh_dev, ref));
}

static void hisi_vdh_free_work(struct work_struct *work)
{
	struct hisi_vdh_dev *vdh = container_of(work, struct hisi_vdh_dev, free_work);

	hisi_vdh_destroy(vdh);
}

static void hisi_vdh_release_deferred(struct kref *ref)
{
	struct hisi_vdh_dev *vdh = container_of(ref, struct hisi_vdh_dev, ref);

	schedule_work(&vdh->free_work);
}

static struct media_request *hisi_vdh_req_alloc(struct media_device *mdev)
{
	struct hisi_vdh_dev *vdh = container_of(mdev, struct hisi_vdh_dev, mdev);
	struct media_request *req;

	if (!kref_get_unless_zero(&vdh->ref))
		return NULL;
	req = kzalloc_obj(*req);
	if (!req)
		kref_put(&vdh->ref, hisi_vdh_release_deferred);

	return req;
}

static void hisi_vdh_req_free(struct media_request *req)
{
	struct hisi_vdh_dev *vdh = container_of(req->mdev, struct hisi_vdh_dev, mdev);

	kfree(req);
	/* The media core touches the media device once more: free it from a work item */
	kref_put(&vdh->ref, hisi_vdh_release_deferred);
}

static const struct media_device_ops hisi_vdh_media_ops = {
	.req_validate = hisi_vdh_request_validate,
	.req_queue = v4l2_m2m_request_queue,
	.req_alloc = hisi_vdh_req_alloc,
	.req_free = hisi_vdh_req_free,
};

/* --------------------------------------------------------------- jobs */

/* Reset and set up the block again after a failed reset; it is not idle until this worked */
static int hisi_vdh_recover(struct hisi_vdh_dev *vdh)
{
	int ret = hisi_vdh_hw_reset(vdh);

	if (ret) {
		dev_err_ratelimited(vdh->dev, "the block is still not back from a failed reset: %d\n",
				    ret);
		return ret;
	}
	hisi_vdh_hw_init(vdh);

	return 0;
}

static void hisi_vdh_device_run(void *priv)
{
	struct hisi_vdh_ctx *ctx = priv;
	struct hisi_vdh_dev *vdh = ctx->dev;
	struct vb2_v4l2_buffer *src, *dst;
	enum vb2_buffer_state result = VB2_BUF_STATE_DONE;
	struct hisi_vdh_job job = {};
	bool powered = false;
	bool ran = false;
	int ret;

	src = v4l2_m2m_next_src_buf(ctx->fh.m2m_ctx);
	dst = v4l2_m2m_next_dst_buf(ctx->fh.m2m_ctx);

	ret = pm_runtime_resume_and_get(vdh->dev);
	if (ret < 0)
		goto done;
	powered = true;

	if (READ_ONCE(vdh->dead)) {
		ret = hisi_vdh_recover(vdh);
		if (ret)
			goto done;
	}

	/* Apply the controls of the request: a request that cannot be applied does not run */
	if (src->vb2_buf.req_obj.req) {
		ret = v4l2_ctrl_request_setup(src->vb2_buf.req_obj.req, &ctx->hdl);
		if (ret) {
			dev_dbg(vdh->dev, "cannot apply the controls of the request: %d\n", ret);
			goto done;
		}
	}
	v4l2_m2m_buf_copy_metadata(src, dst);

	/* The codec reads the bitstream of the OUTPUT buffer while it prepares the job */
	ret = hisi_vdh_cpu_begin(&src->vb2_buf);
	if (ret) {
		dev_err_ratelimited(vdh->dev,
				    "cannot get CPU access to the OUTPUT buffer: %d\n", ret);
		goto done;
	}
	/*
	 * The codec reads the controls of the request through p_cur for the
	 * whole run: no other thread may change them, or reallocate the slice
	 * array, until the messages are built (VIDIOC_S_EXT_CTRLS and
	 * VIDIOC_TRY_EXT_CTRLS take this lock). The run only builds messages
	 * and copies the bitstream.
	 */
	mutex_lock(ctx->hdl.lock);
	ret = ctx->codec->run(ctx, src, dst, &job);
	ran = true;
	mutex_unlock(ctx->hdl.lock);
	/*
	 * The hardware reads the copy of the stream in the context, not the
	 * OUTPUT buffer: the CPU access ends before the job starts, whatever
	 * run() returned. After the start the interrupt can complete the job
	 * and user space can free the buffer or queue another dma-buf in its
	 * place, so the buffer must not be touched then.
	 */
	hisi_vdh_cpu_end(&src->vb2_buf);
	if (!ret) {
		hisi_vdh_start_job(ctx, &job);
		return;		/* started: interrupt or watchdog finishes */
	}

done:
	/* The request never reached the codec: a picture it collects lost a slice */
	if (!ran && ctx->codec->slice_dropped)
		ctx->codec->slice_dropped(ctx);
	if (src->vb2_buf.req_obj.req)
		v4l2_ctrl_request_complete(src->vb2_buf.req_obj.req, &ctx->hdl);
	if (powered)
		pm_runtime_put_autosuspend(vdh->dev);
	if (ret < 0)
		result = VB2_BUF_STATE_ERROR;
	if (ret) {
		/*
		 * A slice of a picture that is not complete (collected, ret > 0,
		 * or refused, ret < 0) leaves the CAPTURE buffer held for the
		 * slices that follow. It is marked as not decoded now, by an
		 * empty payload: the m2m core returns a held buffer as done (not
		 * as an error) when user space starts the next picture, or
		 * flushes, without sending the last slice, and hisi_vdh_buf_finish()
		 * reports an empty done buffer as an error, so the stale pixels
		 * do not pass for a decoded frame. hisi_vdh_job_done() sets the
		 * payload when the picture is decoded.
		 */
		vb2_set_plane_payload(&dst->vb2_buf, 0, 0);
	}
	hisi_vdh_buf_seq(ctx, src, dst);
	v4l2_m2m_buf_done_and_job_finish(vdh->m2m_dev, ctx->fh.m2m_ctx, result);
}

static const struct v4l2_m2m_ops hisi_vdh_m2m_ops = {
	.device_run = hisi_vdh_device_run,
};

/* -------------------------------------------------------- file access */

static int hisi_vdh_open(struct file *file)
{
	struct hisi_vdh_dev *vdh = video_drvdata(file);
	struct hisi_vdh_ctx *ctx;
	int ret;

	ctx = kzalloc_obj(*ctx);
	if (!ctx)
		return -ENOMEM;

	if (mutex_lock_interruptible(&vdh->lock)) {
		ret = -ERESTARTSYS;
		goto err_free;
	}

	ctx->dev = vdh;
	v4l2_fh_init(&ctx->fh, video_devdata(file));
	hisi_vdh_default_fmts(ctx);

	ctx->fh.m2m_ctx = v4l2_m2m_ctx_init(vdh->m2m_dev, ctx, hisi_vdh_queue_init);
	if (IS_ERR(ctx->fh.m2m_ctx)) {
		ret = PTR_ERR(ctx->fh.m2m_ctx);
		goto err_fh;
	}

	ret = hisi_vdh_init_ctrls(ctx);
	if (ret)
		goto err_m2m;

	v4l2_fh_add(&ctx->fh, file);
	list_add_tail(&ctx->node, &vdh->ctxs);
	mutex_unlock(&vdh->lock);

	return 0;

err_m2m:
	v4l2_m2m_ctx_release(ctx->fh.m2m_ctx);
err_fh:
	v4l2_fh_exit(&ctx->fh);
	mutex_unlock(&vdh->lock);
err_free:
	kfree(ctx);

	return ret;
}

static int hisi_vdh_release(struct file *file)
{
	struct hisi_vdh_dev *vdh = video_drvdata(file);
	struct hisi_vdh_ctx *ctx = file_to_ctx(file);

	mutex_lock(&vdh->lock);
	list_del(&ctx->node);
	v4l2_fh_del(&ctx->fh, file);
	v4l2_m2m_ctx_release(ctx->fh.m2m_ctx);
	v4l2_ctrl_handler_free(&ctx->hdl);
	kfree(ctx->ctrls);
	v4l2_fh_exit(&ctx->fh);
	hisi_vdh_free_scratch(ctx);
	mutex_unlock(&vdh->lock);
	kfree(ctx);

	return 0;
}

static const struct v4l2_file_operations hisi_vdh_fops = {
	.owner = THIS_MODULE,
	.open = hisi_vdh_open,
	.release = hisi_vdh_release,
	.poll = v4l2_m2m_fop_poll,
	.unlocked_ioctl = video_ioctl2,
	.mmap = v4l2_m2m_fop_mmap,
};

/*
 * Called when the last user of the video device is gone: with an open file
 * the device outlives the unbind of the driver, and the file release still
 * needs the mutex, the mem2mem device and the V4L2 device. It drops the
 * video device's reference; the structure is freed here only when no request
 * is left either (see above).
 */
static void hisi_vdh_vfd_release(struct video_device *vfd)
{
	struct hisi_vdh_dev *vdh = container_of(vfd, struct hisi_vdh_dev, vfd);

	kref_put(&vdh->ref, hisi_vdh_release_sync);
}

/* ----------------------------------------------------- power management */

/*
 * Clock on, reset pulsed, block idle and set up before any other access: the
 * reset lines come out of the CRG asserted (PERI_CRG41 reads 0x73 after
 * power-on) and a read of a gated block can stall the bus.
 */
static int hisi_vdh_runtime_resume(struct device *dev)
{
	struct hisi_vdh_dev *vdh = dev_get_drvdata(dev);
	int ret;

	/*
	 * Neither failure is returned as it is: -EAGAIN is the one error the
	 * runtime PM core does not keep. Any other error would be kept in the
	 * state of the device and every later resume would fail with -EINVAL
	 * without calling this function, so one transient failure would end
	 * all decoding until the driver is rebound. The next picture resumes
	 * again (probe maps the -EAGAIN of its first resume to -EIO).
	 */
	ret = clk_prepare_enable(vdh->clk);
	if (ret) {
		dev_err_ratelimited(dev, "cannot enable the clock: %d\n", ret);
		return -EAGAIN;
	}

	ret = hisi_vdh_hw_reset(vdh);
	if (ret) {
		/* hisi_vdh_hw_reset() left the block in reset */
		clk_disable_unprepare(vdh->clk);
		return -EAGAIN;
	}
	hisi_vdh_hw_init(vdh);
	enable_irq(vdh->irq);

	return 0;
}

static int hisi_vdh_runtime_suspend(struct device *dev)
{
	struct hisi_vdh_dev *vdh = dev_get_drvdata(dev);

	disable_irq(vdh->irq);
	reset_control_bulk_assert(HISI_VDH_NUM_RSTS, vdh->rsts);
	clk_disable_unprepare(vdh->clk);

	return 0;
}

/*
 * Keep further jobs from starting and wait for the running one. The wait is
 * on the mem2mem context of that job, which the release of its file frees:
 * the lock the release holds for that keeps the context alive until the wait
 * is over. The interrupt and the watchdog finish a job without it.
 */
static void hisi_vdh_quiesce(struct hisi_vdh_dev *vdh)
{
	mutex_lock(&vdh->lock);
	v4l2_m2m_suspend(vdh->m2m_dev);
	mutex_unlock(&vdh->lock);
}

static int hisi_vdh_suspend(struct device *dev)
{
	struct hisi_vdh_dev *vdh = dev_get_drvdata(dev);

	hisi_vdh_quiesce(vdh);

	return pm_runtime_force_suspend(dev);
}

static int hisi_vdh_resume(struct device *dev)
{
	struct hisi_vdh_dev *vdh = dev_get_drvdata(dev);
	int ret;

	ret = pm_runtime_force_resume(dev);
	/*
	 * The queue runs again even when the block did not come back: its
	 * jobs then fail in hisi_vdh_device_run() instead of waiting for a
	 * device_run() that would never be called.
	 */
	v4l2_m2m_resume(vdh->m2m_dev);

	return ret;
}

static const struct dev_pm_ops hisi_vdh_pm_ops = {
	SYSTEM_SLEEP_PM_OPS(hisi_vdh_suspend, hisi_vdh_resume)
	RUNTIME_PM_OPS(hisi_vdh_runtime_suspend, hisi_vdh_runtime_resume, NULL)
};

/* -------------------------------------------------------------- probe */

static int hisi_vdh_register(struct hisi_vdh_dev *vdh)
{
	int ret;

	ret = v4l2_device_register(vdh->dev, &vdh->v4l2_dev);
	if (ret)
		return ret;

	vdh->m2m_dev = v4l2_m2m_init(&hisi_vdh_m2m_ops);
	if (IS_ERR(vdh->m2m_dev)) {
		ret = PTR_ERR(vdh->m2m_dev);
		goto err_v4l2;
	}

	vdh->mdev.dev = vdh->dev;
	strscpy(vdh->mdev.model, HISI_VDH_NAME, sizeof(vdh->mdev.model));
	snprintf(vdh->mdev.bus_info, sizeof(vdh->mdev.bus_info), "platform:%s",
		 HISI_VDH_NAME);
	media_device_init(&vdh->mdev);
	vdh->mdev.ops = &hisi_vdh_media_ops;
	vdh->v4l2_dev.mdev = &vdh->mdev;

	strscpy(vdh->vfd.name, HISI_VDH_NAME, sizeof(vdh->vfd.name));
	vdh->vfd.lock = &vdh->lock;
	vdh->vfd.v4l2_dev = &vdh->v4l2_dev;
	vdh->vfd.fops = &hisi_vdh_fops;
	vdh->vfd.ioctl_ops = &hisi_vdh_ioctl_ops;
	/* hisi_vdh_vfd_release() is set once the device is registered, see below */
	vdh->vfd.release = video_device_release_empty;
	vdh->vfd.vfl_dir = VFL_DIR_M2M;
	vdh->vfd.device_caps = V4L2_CAP_STREAMING | V4L2_CAP_VIDEO_M2M_MPLANE;
	video_set_drvdata(&vdh->vfd, vdh);

	ret = video_register_device(&vdh->vfd, VFL_TYPE_VIDEO, -1);
	if (ret) {
		dev_err(vdh->dev, "cannot register video device: %d\n", ret);
		goto err_media;
	}
	/*
	 * A failed registration puts the device, which calls the release
	 * callback: the empty one above, so the error path below does the
	 * freeing. From here on the last user of the device drops its reference.
	 */
	vdh->vfd.release = hisi_vdh_vfd_release;

	ret = v4l2_m2m_register_media_controller(vdh->m2m_dev, &vdh->vfd,
						 MEDIA_ENT_F_PROC_VIDEO_DECODER);
	if (ret) {
		dev_err(vdh->dev, "cannot register the media controller: %d\n", ret);
		goto err_vfd;
	}

	ret = media_device_register(&vdh->mdev);
	if (ret) {
		dev_err(vdh->dev, "cannot register the media device: %d\n", ret);
		goto err_mc;
	}

	return 0;

err_mc:
	v4l2_m2m_unregister_media_controller(vdh->m2m_dev);
err_vfd:
	/*
	 * The video device exists: the caller powers down and unregisters it,
	 * its release callback frees everything.
	 */
	vdh->vfd_registered = true;
	return ret;
err_media:
	media_device_cleanup(&vdh->mdev);
	v4l2_m2m_release(vdh->m2m_dev);
err_v4l2:
	v4l2_device_unregister(&vdh->v4l2_dev);
	return ret;
}

static void hisi_vdh_check_hw(struct hisi_vdh_dev *vdh)
{
	u32 state = vdh_read(vdh, VDH_STATE);
	u32 vctrl = vdh_read(vdh, VDH_VCTRL_STATE);

	/* M3: no version register is documented; report what the block says */
	dev_info(vdh->dev, "%s: VCTRL_STATE %#x, VDH_STATE %#x (id field %#lx, informational)\n",
		 vdh->var->name, vctrl, state, FIELD_GET(STATE_VERSION, state));
	/*
	 * Only INT_STATE is cleared by a reset: VDH_STATE keeps the result of
	 * the last picture (and a meaningless slice count after power-on), so
	 * it is not checked here (board run 1).
	 */
	if (vdh_read(vdh, VDH_INT_STATE) & INT_ALL)
		dev_warn(vdh->dev, "interrupt state is not clear after the reset: INT_STATE %#x\n",
			 vdh_read(vdh, VDH_INT_STATE));
}

static int hisi_vdh_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct hisi_vdh_dev *vdh;
	int ret;

	/* Not devm: freed with the video device and the last request, see hisi_vdh_req_alloc() */
	vdh = kzalloc_obj(*vdh);
	if (!vdh)
		return -ENOMEM;

	vdh->dev = dev;
	mutex_init(&vdh->lock);
	INIT_LIST_HEAD(&vdh->ctxs);
	vdh->var = of_device_get_match_data(dev);
	if (!vdh->var) {
		ret = -ENODEV;
		goto err_free;
	}

	spin_lock_init(&vdh->hw_lock);
	INIT_DELAYED_WORK(&vdh->watchdog, hisi_vdh_watchdog);
	kref_init(&vdh->ref);
	INIT_WORK(&vdh->free_work, hisi_vdh_free_work);
	platform_set_drvdata(pdev, vdh);

	vdh->regs = devm_platform_ioremap_resource_byname(pdev, "vdh");
	if (IS_ERR(vdh->regs)) {
		ret = PTR_ERR(vdh->regs);
		goto err_free;
	}
	vdh->top = devm_platform_ioremap_resource_byname(pdev, "top");
	if (IS_ERR(vdh->top)) {
		ret = PTR_ERR(vdh->top);
		goto err_free;
	}

	vdh->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(vdh->clk)) {
		ret = dev_err_probe(dev, PTR_ERR(vdh->clk), "no clock\n");
		goto err_free;
	}

	/*
	 * Not an array in the structure: a devm bulk reset keeps the pointer to the
	 * array and puts the resets after remove() returned, when the release of the
	 * video device may have freed the structure already. The devm array is
	 * released after the resets (reverse order of the allocations).
	 */
	vdh->rsts = devm_kcalloc(dev, HISI_VDH_NUM_RSTS, sizeof(*vdh->rsts), GFP_KERNEL);
	if (!vdh->rsts) {
		ret = -ENOMEM;
		goto err_free;
	}
	vdh->rsts[0].id = "mfd";
	vdh->rsts[1].id = "scd";
	vdh->rsts[2].id = "all";
	ret = devm_reset_control_bulk_get_exclusive(dev, HISI_VDH_NUM_RSTS, vdh->rsts);
	if (ret) {
		ret = dev_err_probe(dev, ret, "no resets\n");
		goto err_free;
	}

	vdh->misc = syscon_regmap_lookup_by_phandle_optional(dev->of_node, "hisilicon,misc-ctrl");
	if (IS_ERR(vdh->misc)) {
		ret = dev_err_probe(dev, PTR_ERR(vdh->misc), "bad hisilicon,misc-ctrl\n");
		goto err_free;
	}

	vdh->irq = platform_get_irq_byname(pdev, "vdh");
	if (vdh->irq < 0) {
		ret = vdh->irq;
		goto err_free;
	}

	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret) {
		ret = dev_err_probe(dev, ret, "no 32-bit DMA\n");
		goto err_free;
	}
	dma_set_max_seg_size(dev, DMA_BIT_MASK(32));

	/* Stays disabled until the clock runs and the reset is released */
	ret = devm_request_threaded_irq(dev, vdh->irq, hisi_vdh_irq,
					hisi_vdh_irq_thread, IRQF_NO_AUTOEN,
					dev_name(dev), vdh);
	if (ret) {
		ret = dev_err_probe(dev, ret, "cannot request irq\n");
		goto err_free;
	}

	pm_runtime_set_autosuspend_delay(dev, HISI_VDH_AUTOSUSPEND_MS);
	pm_runtime_use_autosuspend(dev);
	pm_runtime_enable(dev);

	ret = pm_runtime_resume_and_get(dev);
	if (ret) {
		/* -EAGAIN: the clock or the reset failed, see hisi_vdh_runtime_resume() */
		ret = dev_err_probe(dev, ret == -EAGAIN ? -EIO : ret, "cannot power up\n");
		goto err_pm;
	}
	hisi_vdh_check_hw(vdh);
	pm_runtime_put_autosuspend(dev);

	ret = hisi_vdh_register(vdh);
	if (ret)
		goto err_pm;

	v4l2_info(&vdh->v4l2_dev, "registered as /dev/video%d\n", vdh->vfd.num);

	return 0;

err_pm:
	pm_runtime_dont_use_autosuspend(dev);
	pm_runtime_disable(dev);
	if (!pm_runtime_status_suspended(dev))
		hisi_vdh_runtime_suspend(dev);
	pm_runtime_set_suspended(dev);
	/* A registered video device frees @vdh in its release callback */
	if (vdh->vfd_registered) {
		video_unregister_device(&vdh->vfd);
		return ret;
	}
err_free:
	mutex_destroy(&vdh->lock);
	kfree(vdh);

	return ret;
}

/*
 * Give every queued buffer and media request of the open files back. After the
 * unbind no job runs again, so a request that was queued but not started stays
 * incomplete for as long as its owner keeps the files open: a client that
 * polls the request file, or waits for a buffer, would wait forever. The
 * queues are stopped like VIDIOC_STREAMOFF does it, which completes the requests
 * with their buffers in the error state (the same path as closing the file);
 * the request queue mutex is held as for that ioctl, so that no request is
 * queued while this runs. Both mutexes are taken in the order the ioctls take
 * them, and no job is running: the m2m queue is suspended and idle.
 */
static void hisi_vdh_cancel_all(struct hisi_vdh_dev *vdh)
{
	struct hisi_vdh_ctx *ctx;

	mutex_lock(&vdh->mdev.req_queue_mutex);
	mutex_lock(&vdh->lock);
	list_for_each_entry(ctx, &vdh->ctxs, node) {
		/* The file argument is not used by the core */
		v4l2_m2m_streamoff(NULL, ctx->fh.m2m_ctx, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
		v4l2_m2m_streamoff(NULL, ctx->fh.m2m_ctx, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
	}
	mutex_unlock(&vdh->lock);
	mutex_unlock(&vdh->mdev.req_queue_mutex);
}

static void hisi_vdh_remove(struct platform_device *pdev)
{
	struct hisi_vdh_dev *vdh = platform_get_drvdata(pdev);

	/*
	 * No new jobs; a running one ends by its interrupt or, at the latest,
	 * by the watchdog. Then the block is powered down. The video device
	 * goes last: files that are still open keep @vdh, the mem2mem device
	 * and the V4L2 device alive until they are closed, and so do the media
	 * requests that are still open (hisi_vdh_req_alloc()); when there is
	 * none of either, the structure is freed inside
	 * video_unregister_device(). The jobs that were queued but never started
	 * are cancelled after the video device is gone, so that no ioctl queues a
	 * new one; a reference keeps @vdh for that.
	 */
	hisi_vdh_quiesce(vdh);
	cancel_delayed_work_sync(&vdh->watchdog);

	pm_runtime_dont_use_autosuspend(&pdev->dev);
	pm_runtime_disable(&pdev->dev);
	if (!pm_runtime_status_suspended(&pdev->dev))
		hisi_vdh_runtime_suspend(&pdev->dev);
	pm_runtime_set_suspended(&pdev->dev);

	devm_free_irq(&pdev->dev, vdh->irq, vdh);
	media_device_unregister(&vdh->mdev);
	v4l2_m2m_unregister_media_controller(vdh->m2m_dev);
	kref_get(&vdh->ref);
	video_unregister_device(&vdh->vfd);
	hisi_vdh_cancel_all(vdh);
	kref_put(&vdh->ref, hisi_vdh_release_sync);
}

static const struct of_device_id hisi_vdh_of_match[] = {
	{ .compatible = "hisilicon,hi3536dv100-vdh", .data = &hisi_vdh_hi3536dv100 },
	{ }
};
MODULE_DEVICE_TABLE(of, hisi_vdh_of_match);

static struct platform_driver hisi_vdh_driver = {
	.probe = hisi_vdh_probe,
	.remove = hisi_vdh_remove,
	.driver = {
		.name = HISI_VDH_NAME,
		.pm = pm_ptr(&hisi_vdh_pm_ops),
		.of_match_table = hisi_vdh_of_match,
	},
};
module_platform_driver(hisi_vdh_driver);

MODULE_DESCRIPTION("HiSilicon VDH video decoder (V4L2 stateless HEVC and H.264)");
MODULE_AUTHOR("Dylan Corrales <deathcamel58@gmail.com>");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS("DMA_BUF");
