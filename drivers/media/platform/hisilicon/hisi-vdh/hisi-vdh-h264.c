// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VDH video decoder: H.264 slice based decoding
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * The decoder takes the slices of a picture as one chain of messages and is
 * started once per picture, but the stateless H.264 interface hands in one
 * slice per request. The driver therefore collects the slices: every request
 * copies its OUTPUT data into a stream buffer of the context and keeps the
 * slice parameters; the CAPTURE buffer is held (V4L2_BUF_FLAG_M2M_HOLD_CAPTURE_BUF
 * on all but the last slice). The request of the last slice builds the
 * messages and starts the decoder. This is the flow of the vendor software;
 * the board runs decode pictures with one to many slices this way (CABAC and
 * CAVLC, I, P and B pictures) byte exact.
 *
 * A refused slice poisons its picture: the later slices are refused too and
 * the last one reports it. The held CAPTURE buffer gets an empty payload at
 * the first refusal (see hisi_vdh_device_run()), so that it is never taken
 * for a decoded frame, even when user space drops the picture and the m2m core
 * returns it as done: hisi_vdh_buf_finish() reports it as an error.
 *
 * Progressive frames only: fields, MBAFF, FMO, ASO, SP/SI slices, 4:2:2 and
 * high bit depths are refused.
 *
 * The slice parameters carry the offset of the slice data in bits
 * (header_bit_size). It counts from the NAL unit header and in the RBSP: the
 * Annex B start code that begins the OUTPUT data is not counted and neither
 * are the emulation prevention bytes of the header. The stateless H.264
 * documentation says "from the beginning of this slice", and the Cedrus
 * driver (given no start code) skips that many bits from the start of the
 * data. GStreamer's v4l2slh264dec, traced on the visl virtual decoder, sends
 * 42 for an IDR slice with a 3 byte start code in the buffer and 34 header
 * bits behind the NAL header byte, and 121 for a header with an escape byte
 * inside it where the escaped position is 129. The position of the slice data
 * in the copy without the emulation prevention bytes is therefore the start
 * code length plus header_bit_size / 8.
 * Confirmed on the board: decoding with the slice data position taken this
 * way is byte exact.
 */

#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/dma-mapping.h>
#include <linux/slab.h>

#include <media/v4l2-mem2mem.h>
#include <media/videobuf2-dma-contig.h>

#include "hisi-vdh.h"

/*
 * BASIC_CFG1 takes the line stride in 4 byte units in a 9 bit field: the
 * widest picture is the widest 64 byte aligned stride that fits (1984).
 */
#define H264_MAX_STRIDE_UNITS	(CFG1_DDR_STRIDE_H264 >> 4)
#define H264_MAX_WIDTH		ALIGN_DOWN(H264_MAX_STRIDE_UNITS * 4, HISI_VDH_STRIDE_ALIGN)

/*
 * What the reference list entries become when the DPB is remapped
 * (h264_stable_dpb()): every other value is a stable slot (0..15)
 */
#define H264_REF_HOLE		0xff	/* list position without a picture */
#define H264_REF_INVALID	0xfe	/* names a DPB entry that is not valid */
/* Bit of h264_listed() for a list that names an entry that is not valid */
#define H264_LISTED_INVALID	BIT_U32(V4L2_H264_NUM_DPB_ENTRIES)

struct hisi_vdh_h264_rec {
	struct v4l2_ctrl_h264_slice_params sp;
	struct v4l2_ctrl_h264_pred_weights pw;
	bool has_pw;
	u32 bytespos, bit_offset, valid_bits;	/* bus address of the first data byte */
};

struct hisi_vdh_h264_state {
	struct hisi_vdh_h264_frame frame;
	/* The DPB of the picture with stable indices, see h264_stable_dpb() */
	struct v4l2_ctrl_h264_decode_params stable_dec;
	u64 slot_ts[V4L2_H264_NUM_DPB_ENTRIES];
	u16 slot_used;
	struct hisi_vdh_h264_rec *rec;
	unsigned int nrec;
	u32 gathered;		/* bytes in the stream buffer */
	bool broken;		/* a slice of this picture was refused */
};

/*
 * The vendor frame allocator's number (M2). Intra pictures write the buffer,
 * inter pictures read it: proven on silicon for I, P and B pictures.
 */
static size_t h264_pmv_size(unsigned int w, unsigned int h)
{
	return ALIGN(DIV_ROUND_UP(w, 16) * DIV_ROUND_UP(h, 16) * 64, 256);
}

/*
 * The hardware names a reference picture by its index in the DPB of the
 * picture message, and the motion vector data of a picture (used as the
 * colocated data of temporal direct prediction) holds those indices. The
 * V4L2 DPB array is rebuilt for every picture and a picture moves around in
 * it (GStreamer, FFmpeg and the kernel's own helpers order it by frame_num
 * or POC), so its index is no stable name. Here every reference picture
 * keeps one slot (one index) for as long as it is in the DPB: the slots are
 * keyed by the timestamp. Temporal direct pictures decode wrong without
 * this (board run 3: all of them; with a stable DPB array all exact).
 * UNVERIFIED N4: the colocated data is the reason, not proven in registers.
 *
 * map[] takes a V4L2 DPB index to its slot, H264_REF_INVALID for an entry
 * that is not valid: such an entry has no slot (its index may be the slot of
 * another picture) and must not be listed by a slice.
 */
static void h264_stable_dpb(struct hisi_vdh_h264_state *st,
			    const struct v4l2_ctrl_h264_decode_params *dec,
			    u8 map[V4L2_H264_NUM_DPB_ENTRIES])
{
	struct v4l2_ctrl_h264_decode_params *out = &st->stable_dec;
	u16 live = 0;
	unsigned int i, s;

	*out = *dec;
	memset(out->dpb, 0, sizeof(out->dpb));
	/* A slot whose picture left the DPB is free again */
	for (i = 0; i < V4L2_H264_NUM_DPB_ENTRIES; i++) {
		if (!(dec->dpb[i].flags & V4L2_H264_DPB_ENTRY_FLAG_VALID))
			continue;
		for (s = 0; s < V4L2_H264_NUM_DPB_ENTRIES; s++)
			if ((st->slot_used & BIT(s)) &&
			    st->slot_ts[s] == dec->dpb[i].reference_ts)
				live |= BIT(s);
	}
	st->slot_used = live;
	for (i = 0; i < V4L2_H264_NUM_DPB_ENTRIES; i++) {
		map[i] = H264_REF_INVALID;
		if (!(dec->dpb[i].flags & V4L2_H264_DPB_ENTRY_FLAG_VALID))
			continue;
		for (s = 0; s < V4L2_H264_NUM_DPB_ENTRIES; s++)
			if ((st->slot_used & BIT(s)) &&
			    st->slot_ts[s] == dec->dpb[i].reference_ts)
				break;
		if (s == V4L2_H264_NUM_DPB_ENTRIES) {
			s = ffz(st->slot_used);
			st->slot_used |= BIT(s);
			st->slot_ts[s] = dec->dpb[i].reference_ts;
		}
		map[i] = s;
		out->dpb[s] = dec->dpb[i];
	}
}

/*
 * A reference list entry of the control as the slot of its picture. An index
 * past the DPB array is a position without a picture (GStreamer writes 0xff
 * there): it must not select an entry.
 */
static u8 h264_map_ref(const u8 map[V4L2_H264_NUM_DPB_ENTRIES], u8 index)
{
	return index < V4L2_H264_NUM_DPB_ENTRIES ? map[index] : H264_REF_HOLE;
}

/*
 * A list entry (remapped by h264_stable_dpb()) as a bit of h264_listed():
 * a slot, a position without a picture (a hole, nothing to read: it is
 * what GStreamer writes as 0xff when num_ref_idx_active exceeds the
 * references there are) or an entry that is not valid
 */
static u32 h264_ref_bit(u8 ref)
{
	if (ref == H264_REF_HOLE)
		return 0;
	if (ref >= V4L2_H264_NUM_DPB_ENTRIES)
		return H264_LISTED_INVALID;

	return BIT_U32(ref);
}

/*
 * The DPB entries (slots) that the reference lists of the collected slices
 * select, with H264_LISTED_INVALID set when one names an entry that is not
 * valid
 */
static u32 h264_listed(const struct hisi_vdh_h264_rec *rec, unsigned int n)
{
	u32 listed = 0;
	unsigned int i, j;

	for (i = 0; i < n; i++) {
		const struct v4l2_ctrl_h264_slice_params *p = &rec[i].sp;
		bool is_b = p->slice_type == V4L2_H264_SLICE_TYPE_B;
		unsigned int nl0 = 0, nl1 = 0;

		if (is_b || p->slice_type == V4L2_H264_SLICE_TYPE_P)
			nl0 = min_t(unsigned int, p->num_ref_idx_l0_active_minus1 + 1,
				    ARRAY_SIZE(p->ref_pic_list0));
		if (is_b)
			nl1 = min_t(unsigned int, p->num_ref_idx_l1_active_minus1 + 1,
				    ARRAY_SIZE(p->ref_pic_list1));
		for (j = 0; j < nl0; j++)
			listed |= h264_ref_bit(p->ref_pic_list0[j].index);
		/* The colocated picture of a B slice is the first entry of list 1 */
		for (j = 0; j < nl1; j++)
			listed |= h264_ref_bit(p->ref_pic_list1[j].index);
	}

	return listed;
}

static int h264_validate_sps(struct hisi_vdh_ctx *ctx,
			     const struct v4l2_ctrl_h264_sps *sps)
{
	const struct hisi_vdh_variant *var = ctx->dev->var;
	u32 w = (sps->pic_width_in_mbs_minus1 + 1) * 16;
	u32 h = (sps->pic_height_in_map_units_minus1 + 1) * 16;

	/* High profile at most: 4:2:0, 8 bit, progressive only */
	if (sps->profile_idc != 66 && sps->profile_idc != 77 &&
	    sps->profile_idc != 100)
		return -EINVAL;
	if (sps->chroma_format_idc != 1 || sps->bit_depth_luma_minus8 ||
	    sps->bit_depth_chroma_minus8)
		return -EINVAL;
	if (!(sps->flags & V4L2_H264_SPS_FLAG_FRAME_MBS_ONLY) ||
	    (sps->flags & (V4L2_H264_SPS_FLAG_MB_ADAPTIVE_FRAME_FIELD |
			   V4L2_H264_SPS_FLAG_SEPARATE_COLOUR_PLANE |
			   V4L2_H264_SPS_FLAG_QPPRIME_Y_ZERO_TRANSFORM_BYPASS)))
		return -EINVAL;
	if (w < var->min_dim || h < var->min_dim || w > var->max_dim ||
	    h > var->max_dim)
		return -EINVAL;
	if (w > ctx->coded_w || h > ctx->coded_h)
		return -EINVAL;
	/* UNVERIFIED M6: the vendor code truncates a wider stride silently */
	if (w > H264_MAX_WIDTH)
		return -EINVAL;

	return 0;
}

static int h264_try_ctrl(struct hisi_vdh_ctx *ctx, struct v4l2_ctrl *ctrl)
{
	/*
	 * The default value (all zero, no profile yet) must pass, or
	 * TRY_EXT_CTRLS of the current value fails (v4l2-compliance); a real
	 * SPS always has a profile, and a run with the default is refused by
	 * h264_validate_sps() in h264_run().
	 */
	if (ctrl->id == V4L2_CID_STATELESS_H264_SPS &&
	    ctrl->p_new.p_h264_sps->profile_idc)
		return h264_validate_sps(ctx, ctrl->p_new.p_h264_sps);

	return 0;
}

static int h264_start(struct hisi_vdh_ctx *ctx)
{
	struct hisi_vdh_h264_state *st;
	int ret;

	st = kzalloc_obj(*st);
	if (!st)
		return -ENOMEM;
	st->rec = kvzalloc_objs(*st->rec, HISI_VDH_MAX_SLICES);
	if (!st->rec) {
		kfree(st);
		return -ENOMEM;
	}

	ret = hisi_vdh_alloc_scratch(ctx, ctx->coded_w, ctx->coded_h, true, false);
	if (ret) {
		kvfree(st->rec);
		kfree(st);
		return ret;
	}
	memcpy((u8 *)ctx->sc.cpu + ctx->sc.l.off_h264_mn, hisi_vdh_h264_cabac_mn,
	       sizeof(hisi_vdh_h264_cabac_mn));
	ctx->priv = st;

	return 0;
}

static void h264_stop(struct hisi_vdh_ctx *ctx)
{
	struct hisi_vdh_h264_state *st = ctx->priv;

	hisi_vdh_free_scratch(ctx);
	if (st) {
		kvfree(st->rec);
		kfree(st);
	}
	ctx->priv = NULL;
}

static int h264_run(struct hisi_vdh_ctx *ctx, struct vb2_v4l2_buffer *src,
		    struct vb2_v4l2_buffer *dst, struct hisi_vdh_job *job)
{
	struct hisi_vdh_dev *vdh = ctx->dev;
	struct hisi_vdh_h264_state *st = ctx->priv;
	struct hisi_vdh_h264_frame *f = &st->frame;
	const struct v4l2_ctrl_h264_slice_params *sp;
	const struct v4l2_ctrl_h264_pred_weights *pw;
	const struct v4l2_ctrl_h264_sps *sps;
	const struct v4l2_ctrl_h264_pps *pps;
	const struct v4l2_ctrl_h264_decode_params *dec;
	const struct v4l2_ctrl_h264_scaling_matrix *scaling;
	struct hisi_vdh_scratch *sc = &ctx->sc;
	struct hisi_vdh_buf *dbuf = vb_to_buf(&dst->vb2_buf);
	struct hisi_vdh_h264_rec *rec;
	u8 map[V4L2_H264_NUM_DPB_ENTRIES];
	u32 stride = ctx->dst_fmt.fmt.pix_mp.plane_fmt[0].bytesperline;
	u32 rows = ctx->dst_fmt.fmt.pix_mp.height;
	u32 payload = vb2_get_plane_payload(&src->vb2_buf, 0);
	u32 src_size = vb2_plane_size(&src->vb2_buf, 0);
	u32 stream_dma = sc->dma + sc->l.off_stream;
	u32 dst_dma = vb2_dma_contig_plane_dma_addr(&dst->vb2_buf, 0);
	bool last = !(src->flags & V4L2_BUF_FLAG_M2M_HOLD_CAPTURE_BUF);
	bool cabac, new_frame = ctx->fh.m2m_ctx->new_frame;
	u32 w_mb, h_mb, hdr_bits, data, first_bit, at, plen, sc_len, i, n_mb, stream_base;
	u32 missing = 0, listed, spare = 0;
	s32 qp;
	const u8 *buf;
	int ret = 0;

	if (new_frame) {
		st->nrec = 0;
		st->gathered = 0;
		st->broken = false;
	}

	sps = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_H264_SPS, NULL);
	pps = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_H264_PPS, NULL);
	dec = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_H264_DECODE_PARAMS, NULL);
	scaling = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_H264_SCALING_MATRIX, NULL);
	sp = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_H264_SLICE_PARAMS, NULL);
	pw = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_H264_PRED_WEIGHTS, NULL);
	if (!sps || !pps || !dec || !sp) {
		dev_dbg(vdh->dev, "H.264 controls missing\n");
		ret = -EINVAL;
		goto fail;
	}
	/*
	 * A slice that starts at macroblock 0 always starts a picture: do not
	 * depend on the timestamps for that (an application may reuse one) and
	 * drop what an unfinished picture left.
	 */
	if (!sp->first_mb_in_slice) {
		st->nrec = 0;
		st->gathered = 0;
		st->broken = false;
	}
	if (h264_validate_sps(ctx, sps) || pps->num_slice_groups_minus1 ||
	    (dec->flags & V4L2_H264_DECODE_PARAM_FLAG_FIELD_PIC) ||
	    sp->slice_type > V4L2_H264_SLICE_TYPE_I || sp->redundant_pic_cnt ||
	    sp->colour_plane_id) {
		dev_dbg(vdh->dev,
			"unsupported H.264 stream (fields, MBAFF, FMO, SP/SI or redundant slices)\n");
		ret = -EINVAL;
		goto fail;
	}

	w_mb = sps->pic_width_in_mbs_minus1 + 1;
	h_mb = sps->pic_height_in_map_units_minus1 + 1;
	if (stride / 4 > H264_MAX_STRIDE_UNITS) {
		dev_dbg(vdh->dev, "CAPTURE stride %u: the hardware takes at most %lu\n",
			stride, (unsigned long)H264_MAX_STRIDE_UNITS * 4);
		ret = -EINVAL;
		goto fail;
	}
	if (stride < ALIGN(w_mb * 16, HISI_VDH_STRIDE_ALIGN) ||
	    rows < h_mb * 16 ||
	    vb2_plane_size(&dst->vb2_buf, 0) < (size_t)stride * rows * 3 / 2) {
		dev_dbg(vdh->dev, "CAPTURE buffer too small for the picture\n");
		ret = -EINVAL;
		goto fail;
	}

	if (!payload || payload > src_size ||
	    sc->l.stream_size < HISI_VDH_STREAM_TAIL ||
	    ALIGN(payload, 16) > sc->l.stream_size - HISI_VDH_STREAM_TAIL ||
	    st->gathered > sc->l.stream_size - HISI_VDH_STREAM_TAIL - ALIGN(payload, 16) ||
	    st->nrec >= HISI_VDH_MAX_SLICES) {
		dev_dbg(vdh->dev,
			"slice of %u bytes does not fit: %u of %u collected, %u slices\n",
			payload, st->gathered, sc->l.stream_size, st->nrec);
		ret = -EINVAL;
		goto fail;
	}
	buf = hisi_vdh_stream_vaddr(&src->vb2_buf);
	if (!buf) {
		ret = -EIO;
		goto fail;
	}

	rec = &st->rec[st->nrec];
	cabac = pps->flags & V4L2_H264_PPS_FLAG_ENTROPY_CODING_MODE;
	if (!hisi_vdh_hevc_start_code_at(buf, 0, payload, &sc_len)) {
		dev_dbg(vdh->dev, "slice of %u bytes does not begin with a start code\n",
			payload);
		ret = -EINVAL;
		goto fail;
	}
	/*
	 * header_bit_size counts the bits of the NAL unit header and the slice
	 * header in the RBSP: the start code in front of the NAL unit is not part of
	 * it and neither are the emulation prevention bytes. data is the position of
	 * the slice data in the unescaped copy (which keeps the start code).
	 */
	hdr_bits = sp->header_bit_size;
	if (hdr_bits / 8 < 2 || hdr_bits / 8 >= payload || payload <= sc_len + 1) {
		dev_dbg(vdh->dev, "header_bit_size %u out of range for a slice of %u bytes\n",
			hdr_bits, payload);
		ret = -EINVAL;
		goto fail;
	}
	data = sc_len + hdr_bits / 8;
	first_bit = hdr_bits % 8;
	if (cabac && first_bit) {
		/* cabac_alignment_one_bit: the data starts at the next byte */
		data++;
		first_bit = 0;
	}
	if ((buf[sc_len] & 0x1f) != 1 && (buf[sc_len] & 0x1f) != 5) {
		dev_dbg(vdh->dev, "NAL unit type %u is not a coded slice (1 or 5)\n",
			buf[sc_len] & 0x1f);
		ret = -EINVAL;
		goto fail;
	}
	if (st->nrec && sp->first_mb_in_slice <= st->rec[st->nrec - 1].sp.first_mb_in_slice) {
		dev_dbg(vdh->dev, "slices out of order (ASO) or repeated\n");
		ret = -EINVAL;
		goto fail;
	}
	if (!st->nrec && sp->first_mb_in_slice) {
		dev_dbg(vdh->dev, "first slice of the picture starts at MB %u, missing slices are not concealed\n",
			sp->first_mb_in_slice);
		ret = -EINVAL;
		goto fail;
	}
	if (sp->first_mb_in_slice >= w_mb * h_mb) {
		ret = -EINVAL;
		goto fail;
	}
	/* The QP and the CABAC table index go into 6 and 2 bit fields of the slice message */
	qp = pps->pic_init_qp_minus26 + 26 + sp->slice_qp_delta;
	if (qp < 0 || qp > 51 || sp->cabac_init_idc > 2) {
		dev_dbg(vdh->dev, "slice QP %d, cabac_init_idc %u out of range\n",
			qp, sp->cabac_init_idc);
		ret = -EINVAL;
		goto fail;
	}

	/* Collect: the stream buffer holds the slices back to back */
	at = st->gathered;
	/*
	 * The decoder does not remove the emulation prevention bytes, the copy
	 * does (proven on the board); data already is a position in the copy.
	 */
	plen = hisi_vdh_unescape((u8 *)sc->cpu + sc->l.off_stream + at, buf, payload,
				 sc_len, NULL);
	/*
	 * The hardware reads 128 bytes behind the data: zeros behind the
	 * last slice, the start of the next slice's copy behind the others
	 * (it is written over this tail). UNVERIFIED M7: the content of the
	 * tail did not matter (0xff instead of 0 changed nothing), a smaller
	 * margin was not tried.
	 */
	memset((u8 *)sc->cpu + sc->l.off_stream + at + plen, 0,
	       ALIGN(plen, 16) - plen + HISI_VDH_STREAM_TAIL);
	rec->valid_bits = hisi_vdh_h264_valid_bits((u8 *)sc->cpu + sc->l.off_stream + at,
						   data, first_bit, plen, cabac);
	if (!rec->valid_bits) {
		dev_dbg(vdh->dev, "slice has no slice data: header_bit_size %u, %u bytes\n",
			hdr_bits, plen);
		ret = -EINVAL;
		goto fail;
	}
	rec->sp = *sp;
	rec->has_pw = pw;
	if (pw)
		rec->pw = *pw;
	rec->bytespos = stream_dma + at + data;
	rec->bit_offset = first_bit + 8 * (rec->bytespos & 0xf);
	st->gathered = ALIGN(at + plen, 16);
	st->nrec++;

	if (!last)
		return 1;

	if (st->broken) {
		ret = -EINVAL;
		goto fail;
	}

	/* Last slice: build the picture and the chain and start */
	h264_stable_dpb(st, dec, map);
	dec = &st->stable_dec;
	for (i = 0; i < st->nrec; i++) {
		struct v4l2_ctrl_h264_slice_params *p = &st->rec[i].sp;
		unsigned int j;

		for (j = 0; j < ARRAY_SIZE(p->ref_pic_list0); j++) {
			p->ref_pic_list0[j].index = h264_map_ref(map, p->ref_pic_list0[j].index);
			p->ref_pic_list1[j].index = h264_map_ref(map, p->ref_pic_list1[j].index);
		}
	}
	memset(f, 0, sizeof(*f));
	f->sps = sps;
	f->pps = pps;
	f->dec = dec;
	f->scaling = (pps->flags & V4L2_H264_PPS_FLAG_SCALING_MATRIX_PRESENT) ?
		     scaling : NULL;
	f->cur_addr = dst_dma;
	f->cur_pmv = dbuf->pmv_dma;
	/*
	 * Every entry gets the address of a real buffer, never address 0: an
	 * entry that is not valid, has no CAPTURE buffer (or is the picture
	 * being decoded) is noted in @missing and gets the picture itself. The
	 * message needs an address for it, but no slice may read that one: a
	 * picture whose slices list such an entry is refused.
	 */
	for (i = 0; i < V4L2_H264_NUM_DPB_ENTRIES; i++) {
		struct hisi_vdh_buf *rb = NULL;

		if (dec->dpb[i].flags & V4L2_H264_DPB_ENTRY_FLAG_VALID) {
			rb = hisi_vdh_find_ref(ctx, dec->dpb[i].reference_ts);
			if (!rb || rb == dbuf) {
				dev_dbg(vdh->dev, "DPB entry %u: no CAPTURE buffer for timestamp %llu\n",
					i, dec->dpb[i].reference_ts);
				rb = NULL;
			}
		}
		if (!rb) {
			missing |= BIT(i);
			rb = dbuf;
		}
		f->ref_addr[i] = vb2_dma_contig_plane_dma_addr(&rb->m2m.vb.vb2_buf, 0);
		f->ref_pmv[i] = rb->pmv_dma;
	}
	listed = h264_listed(st->rec, st->nrec);
	if ((missing | H264_LISTED_INVALID) & listed) {
		dev_dbg(vdh->dev,
			"a slice lists a reference picture that is not valid or has no CAPTURE buffer (DPB entries %#x)\n",
			(missing | H264_LISTED_INVALID) & listed);
		ret = -EINVAL;
		goto fail;
	}
	/*
	 * The message takes one of the 16 entries for every list position. A
	 * hole, which no slice reads, gets the first entry without a picture
	 * (the message gives it the fallback address, or that of entry 0 past
	 * the last valid entry) and entry 15 when all 16 are valid.
	 */
	while (spare < V4L2_H264_NUM_DPB_ENTRIES - 1 && !(missing & BIT(spare)))
		spare++;
	for (i = 0; i < st->nrec; i++) {
		struct v4l2_ctrl_h264_slice_params *p = &st->rec[i].sp;
		unsigned int j;

		for (j = 0; j < ARRAY_SIZE(p->ref_pic_list0); j++) {
			if (p->ref_pic_list0[j].index >= V4L2_H264_NUM_DPB_ENTRIES)
				p->ref_pic_list0[j].index = spare;
			if (p->ref_pic_list1[j].index >= V4L2_H264_NUM_DPB_ENTRIES)
				p->ref_pic_list1[j].index = spare;
		}
	}
	f->mn_addr = sc->dma + sc->l.off_h264_mn;
	f->sed_top = sc->dma + sc->l.off_sed_top;
	f->pmv_top = sc->dma + sc->l.off_pmv_top;
	f->rcn_top = sc->dma + sc->l.off_rcn_top;
	f->dblk_top = sc->dma + sc->l.off_dblk_top;
	f->first_slice_addr = sc->dma + sc->l.off_slice;

	n_mb = w_mb * h_mb;
	/* As the vendor: the 16 byte chunk of the first slice data byte of the picture (M7) */
	stream_base = st->rec[0].bytespos & ~0xfU;
	hisi_vdh_h264_build_pic((u32 *)((u8 *)sc->cpu + sc->l.off_pic), f);
	for (i = 0; i < st->nrec; i++) {
		struct hisi_vdh_h264_slice s = {};

		rec = &st->rec[i];
		s.sp = &rec->sp;
		s.pw = rec->has_pw ? &rec->pw : NULL;
		s.seg_offset = (rec->bytespos & ~0xfU) - stream_base;
		s.bit_offset = rec->bit_offset;
		s.valid_bits = rec->valid_bits;
		s.last_mb = i + 1 < st->nrec ?
			    st->rec[i + 1].sp.first_mb_in_slice - 1 : n_mb - 1;
		s.next_addr = i + 1 < st->nrec ?
			      sc->dma + sc->l.off_slice + (i + 1) * VDH_MSG_SLOT_BYTES : 0;
		hisi_vdh_h264_build_slice((u32 *)((u8 *)sc->cpu + sc->l.off_slice +
						  i * VDH_MSG_SLOT_BYTES), f, &s);
	}

	job->standard = CFG1_STANDARD_H264;
	job->cfg0 = FIELD_PREP(CFG0_MBAMT_TO_DEC, n_mb - 1) |
		   CFG0_COEF_IDX_DETECT_EN | CFG0_LUMA_SUM_EN | CFG0_LOAD_QMATRIX;
	job->cfg1 = hisi_vdh_cfg1(CFG1_STANDARD_H264, CFG1_MAX_SLCGRP_H264) |
		   FIELD_PREP(CFG1_DDR_STRIDE_H264, (16 * stride) >> 6) |
		   (dec->nal_ref_idc ? CFG1_MV_OUTPUT_EN : 0);
	job->stream_base = stream_base;
	job->y_addr = dst_dma & ~0xffU;
	job->y_stride = 16 * stride;
	job->uv_offset = stride * rows;
	/* M6: 2 for a progressive frame (proven for intra pictures) */
	job->ff_apt_en = 2;
	job->ck_gt = TOP_CK_GT_H264;
	job->width = w_mb * 16;
	job->nslices = st->nrec;
	/* The error flag of CABAC pictures is not reliable, see hisi_vdh_job_done() */
	job->err_flag_benign = cabac;
	job->last_block = n_mb - 1;

	st->nrec = 0;
	st->gathered = 0;

	return 0;

fail:
	/* A picture with a refused slice is not decoded, the last slice reports it */
	st->broken = true;
	if (last) {
		st->nrec = 0;
		st->gathered = 0;
		st->broken = false;
	}
	return ret;
}

/* The core dropped a slice before it reached h264_run(): the picture is incomplete */
static void h264_slice_dropped(struct hisi_vdh_ctx *ctx)
{
	struct hisi_vdh_h264_state *st = ctx->priv;

	st->broken = true;
}

static const struct v4l2_ctrl_config h264_ctrls[] = {
	{
		.id = V4L2_CID_STATELESS_H264_SPS,
		.ops = &hisi_vdh_ctrl_ops,
	}, {
		.id = V4L2_CID_STATELESS_H264_PPS,
	}, {
		.id = V4L2_CID_STATELESS_H264_SCALING_MATRIX,
	}, {
		.id = V4L2_CID_STATELESS_H264_PRED_WEIGHTS,
	}, {
		.id = V4L2_CID_STATELESS_H264_SLICE_PARAMS,
	}, {
		.id = V4L2_CID_STATELESS_H264_DECODE_PARAMS,
	}, {
		.id = V4L2_CID_STATELESS_H264_DECODE_MODE,
		.min = V4L2_STATELESS_H264_DECODE_MODE_SLICE_BASED,
		.max = V4L2_STATELESS_H264_DECODE_MODE_SLICE_BASED,
		.def = V4L2_STATELESS_H264_DECODE_MODE_SLICE_BASED,
	}, {
		.id = V4L2_CID_STATELESS_H264_START_CODE,
		.min = V4L2_STATELESS_H264_START_CODE_ANNEX_B,
		.max = V4L2_STATELESS_H264_START_CODE_ANNEX_B,
		.def = V4L2_STATELESS_H264_START_CODE_ANNEX_B,
	}, {
		.id = V4L2_CID_MPEG_VIDEO_H264_PROFILE,
		.min = V4L2_MPEG_VIDEO_H264_PROFILE_CONSTRAINED_BASELINE,
		.max = V4L2_MPEG_VIDEO_H264_PROFILE_HIGH,
		.menu_skip_mask = BIT(V4L2_MPEG_VIDEO_H264_PROFILE_EXTENDED),
		.def = V4L2_MPEG_VIDEO_H264_PROFILE_MAIN,
	}, {
		.id = V4L2_CID_MPEG_VIDEO_H264_LEVEL,
		.min = V4L2_MPEG_VIDEO_H264_LEVEL_1_0,
		.max = V4L2_MPEG_VIDEO_H264_LEVEL_4_2,
	},
};

const struct hisi_vdh_codec hisi_vdh_h264_codec = {
	.id = HISI_VDH_H264,
	.fourcc = V4L2_PIX_FMT_H264_SLICE,
	.ctrls = h264_ctrls,
	.num_ctrls = ARRAY_SIZE(h264_ctrls),
	.row_align = HISI_VDH_H264_ROW_ALIGN,
	.max_width = H264_MAX_WIDTH,
	.hold_capture = true,
	.pmv_size = h264_pmv_size,
	.try_ctrl = h264_try_ctrl,
	.start = h264_start,
	.stop = h264_stop,
	.run = h264_run,
	.slice_dropped = h264_slice_dropped,
};
