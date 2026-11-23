// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VDH video decoder: HEVC (H.265) frame based decoding
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * One request carries one picture: an OUTPUT buffer with all its slice
 * segments in Annex B form and the SPS, PPS, scaling matrix, decode
 * parameters and slice parameter array of the picture. The driver turns the
 * controls into the picture and slice messages of the decoder and starts it
 * once per picture.
 *
 * The slice parameters carry the size and the slice data offset of every
 * segment. The segments are taken to follow each other in the OUTPUT buffer
 * in the order of the array, each one with its own start code and with both
 * values counted from that start code (see hisi_vdh_hevc_seg_bytes()), so
 * that bit_size covers the whole segment including the start code.
 * The uAPI text does not say whether the start code counts; the cedrus
 * driver counts data_byte_offset from it, which fixes the origin of both
 * values, but no document or driver in the tree defines the frame based case.
 * Confirmed on the board: a test program that counts that way and GStreamer's
 * v4l2slh265dec decode byte exact.
 *
 * Refusals. What the Hi3536D is known to decode wrong is refused, so that a
 * client gets an error instead of a damaged picture, except PCM blocks with
 * the loop filters enabled for them (pcm_loop_filter_disabled_flag clear),
 * which are known to decode wrong and are not refused: an SPS that does not
 * fit the format (see hevc_validate_sps()) fails the control with EINVAL, a
 * picture with an unsupported tile layout (more than 16 x 11 tiles, a tile
 * column narrower than 2 CTBs or than 64 pixels, a tile row lower than 64
 * pixels) or with SAO and the deblocking filter in a P or B slice at CTB
 * size 16 comes back with V4L2_BUF_FLAG_ERROR. Every refusal logs its reason
 * (dev_dbg()).
 *
 * The decoder does not remove the emulation prevention bytes, so the driver
 * copies every segment into a stream buffer of the context without them and
 * points the hardware there; the offsets of the controls, which count in the
 * OUTPUT data, are mapped onto the copy.
 */

#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/bug.h>
#include <linux/dma-mapping.h>
#include <linux/slab.h>

#include <media/v4l2-mem2mem.h>
#include <media/videobuf2-dma-contig.h>

#include "hisi-vdh.h"

struct hisi_vdh_hevc_state {
	struct hisi_vdh_hevc_frame frame;
	/* Per slice segment of the picture being set up (too big for the stack) */
	struct {
		u32 ts;		/* first CTB in tile scan order */
		u32 spos, sc;	/* position and start code length in the OUTPUT data */
		u32 gpos, dlen;	/* position and length in the stream buffer */
		u32 ddata;	/* slice data position within the copy */
	} seg[HISI_VDH_MAX_SLICES];
};

/*
 * The vendor frame allocator's number (M2). Intra pictures write the buffer,
 * inter pictures read it: proven on silicon for I, P and B pictures.
 */
static size_t hevc_pmv_size(unsigned int w, unsigned int h)
{
	return ALIGN(((w + 63) >> 4) * ((h + 63) >> 4) * 16, 256);
}

static int hevc_validate_sps(struct hisi_vdh_ctx *ctx,
			     const struct v4l2_ctrl_hevc_sps *sps)
{
	struct hisi_vdh_dev *vdh = ctx->dev;
	const struct hisi_vdh_variant *var = vdh->var;
	u32 min_cb = sps->log2_min_luma_coding_block_size_minus3 + 3;
	u32 ctb_log2 = min_cb + sps->log2_diff_max_min_luma_coding_block_size;
	u32 min_tb = sps->log2_min_luma_transform_block_size_minus2 + 2;
	u32 max_tb = min_tb + sps->log2_diff_max_min_luma_transform_block_size;

	/* Main profile: 8 bit 4:2:0 */
	if (sps->chroma_format_idc != 1 ||
	    sps->bit_depth_luma_minus8 || sps->bit_depth_chroma_minus8 ||
	    (sps->flags & V4L2_HEVC_SPS_FLAG_SEPARATE_COLOUR_PLANE)) {
		dev_dbg(vdh->dev,
			"unsupported H.265 format: chroma_format_idc %u, bit depth %u/%u (only 8 bit 4:2:0)\n",
			sps->chroma_format_idc, sps->bit_depth_luma_minus8 + 8U,
			sps->bit_depth_chroma_minus8 + 8U);
		return -EINVAL;
	}

	if (ctb_log2 < HISI_VDH_HEVC_MIN_CTB_LOG2 ||
	    ctb_log2 > HISI_VDH_HEVC_MAX_CTB_LOG2 ||
	    min_tb > 5 || max_tb > 5 || max_tb > ctb_log2) {
		dev_dbg(vdh->dev,
			"unsupported H.265 block sizes: CTB %u, transform blocks %u..%u (CTB 16 to 64, transform blocks up to 32)\n",
			1U << ctb_log2, 1U << min_tb, 1U << max_tb);
		return -EINVAL;
	}

	/* 7.4.3.2.1: MinTbLog2SizeY is less than MinCbLog2SizeY */
	if (min_tb >= min_cb) {
		dev_dbg(vdh->dev,
			"smallest transform block %u is not below the smallest coding block %u\n",
			1U << min_tb, 1U << min_cb);
		return -EINVAL;
	}

	/* The depths are 3 bit fields of the picture message, 0..CtbLog2SizeY-MinTbLog2SizeY */
	if (sps->max_transform_hierarchy_depth_inter > ctb_log2 - min_tb ||
	    sps->max_transform_hierarchy_depth_intra > ctb_log2 - min_tb) {
		dev_dbg(vdh->dev,
			"transform hierarchy depth %u/%u deeper than CTB %u with %u pixel transform blocks allows\n",
			sps->max_transform_hierarchy_depth_inter,
			sps->max_transform_hierarchy_depth_intra,
			1U << ctb_log2, 1U << min_tb);
		return -EINVAL;
	}

	if ((sps->flags & V4L2_HEVC_SPS_FLAG_PCM_ENABLED) &&
	    (sps->pcm_sample_bit_depth_luma_minus1 > 7 ||
	     sps->pcm_sample_bit_depth_chroma_minus1 > 7)) {
		dev_dbg(vdh->dev, "PCM bit depth %u/%u above 8\n",
			sps->pcm_sample_bit_depth_luma_minus1 + 1U,
			sps->pcm_sample_bit_depth_chroma_minus1 + 1U);
		return -EINVAL;
	}

	/*
	 * 7.4.3.2.1: the PCM coding block sizes lie between the smaller of
	 * the smallest coding block and 32 and the smaller of the CTB and 32
	 */
	if (sps->flags & V4L2_HEVC_SPS_FLAG_PCM_ENABLED) {
		u32 pcm_min = sps->log2_min_pcm_luma_coding_block_size_minus3 + 3;
		u32 pcm_max = pcm_min + sps->log2_diff_max_min_pcm_luma_coding_block_size;

		if (pcm_min < min(min_cb, 5U) || pcm_max > min(ctb_log2, 5U)) {
			dev_dbg(vdh->dev,
				"PCM blocks %u..%u outside %u..%u (coding block and CTB sizes)\n",
				1U << pcm_min, 1U << pcm_max,
				1U << min(min_cb, 5U), 1U << min(ctb_log2, 5U));
			return -EINVAL;
		}
	}

	if (sps->pic_width_in_luma_samples < var->min_dim ||
	    sps->pic_height_in_luma_samples < var->min_dim ||
	    sps->pic_width_in_luma_samples > var->max_dim ||
	    sps->pic_height_in_luma_samples > var->max_dim) {
		dev_dbg(vdh->dev,
			"picture size %ux%u outside %u..%u pixels in each direction\n",
			sps->pic_width_in_luma_samples, sps->pic_height_in_luma_samples,
			var->min_dim, var->max_dim);
		return -EINVAL;
	}

	/* The picture must fit the coded size the format was set to */
	if (sps->pic_width_in_luma_samples > ctx->coded_w ||
	    sps->pic_height_in_luma_samples > ctx->coded_h) {
		dev_dbg(vdh->dev,
			"picture size %ux%u is larger than the OUTPUT format %ux%u (set the coded size of the SPS)\n",
			sps->pic_width_in_luma_samples, sps->pic_height_in_luma_samples,
			ctx->coded_w, ctx->coded_h);
		return -EINVAL;
	}

	return 0;
}

static int hevc_try_ctrl(struct hisi_vdh_ctx *ctx, struct v4l2_ctrl *ctrl)
{
	/*
	 * The default value (all zero, no picture size yet) must pass, or
	 * TRY_EXT_CTRLS of the current value fails (v4l2-compliance); a real
	 * SPS always has a picture size, and a run with the default is refused
	 * by hevc_validate_sps() in hevc_run().
	 */
	if (ctrl->id == V4L2_CID_STATELESS_HEVC_SPS &&
	    ctrl->p_new.p_hevc_sps->pic_width_in_luma_samples)
		return hevc_validate_sps(ctx, ctrl->p_new.p_hevc_sps);

	return 0;
}

static int hevc_start(struct hisi_vdh_ctx *ctx)
{
	struct hisi_vdh_hevc_state *st;
	int ret;

	st = kzalloc_obj(*st);
	if (!st)
		return -ENOMEM;

	ret = hisi_vdh_alloc_scratch(ctx, ctx->coded_w, ctx->coded_h, false, true);
	if (ret) {
		kfree(st);
		return ret;
	}
	hisi_vdh_hevc_build_cabac((u8 *)ctx->sc.cpu + ctx->sc.l.off_hevc_mn);
	ctx->priv = st;

	return 0;
}

static void hevc_stop(struct hisi_vdh_ctx *ctx)
{
	hisi_vdh_free_scratch(ctx);
	kfree(ctx->priv);
	ctx->priv = NULL;
}

/*
 * The lists of an independent segment index the DPB array of the decode
 * parameters: an index past the active entries would select an entry user
 * space never filled (N4: DPB index i is picture index i).
 */
static int hevc_check_refs(struct hisi_vdh_dev *vdh,
			   const struct v4l2_ctrl_hevc_decode_params *dec,
			   const struct v4l2_ctrl_hevc_slice_params *sp,
			   u32 missing)
{
	bool is_b = sp->slice_type == V4L2_HEVC_SLICE_TYPE_B;
	bool is_p = sp->slice_type == V4L2_HEVC_SLICE_TYPE_P;
	u32 nl0 = (is_p || is_b) ? sp->num_ref_idx_l0_active_minus1 + 1U : 0;
	u32 nl1 = is_b ? sp->num_ref_idx_l1_active_minus1 + 1U : 0;
	u32 i;

	if (nl0 > HISI_VDH_MAX_REFS || nl1 > HISI_VDH_MAX_REFS)
		goto bad;
	for (i = 0; i < nl0; i++)
		if (sp->ref_idx_l0[i] >= dec->num_active_dpb_entries)
			goto bad;
	for (i = 0; i < nl1; i++)
		if (sp->ref_idx_l1[i] >= dec->num_active_dpb_entries)
			goto bad;
	/*
	 * A picture the lists select must be there: the hardware would read a
	 * wrong one and report a decoded picture. The collocated picture is an
	 * entry of the lists.
	 */
	for (i = 0; i < nl0; i++)
		if (missing & BIT(sp->ref_idx_l0[i]))
			goto lost;
	for (i = 0; i < nl1; i++)
		if (missing & BIT(sp->ref_idx_l1[i]))
			goto lost;
	if ((is_p || is_b) &&
	    (sp->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_SLICE_TEMPORAL_MVP_ENABLED)) {
		u32 col_size = nl0;

		if (is_b && !(sp->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_COLLOCATED_FROM_L0))
			col_size = nl1;
		if (sp->collocated_ref_idx >= col_size)
			goto bad;
	}

	return 0;
bad:
	dev_dbg(vdh->dev,
		"slice references outside the %u active DPB entries (lists %u/%u, collocated %u)\n",
		dec->num_active_dpb_entries, nl0, nl1, sp->collocated_ref_idx);
	return -EINVAL;
lost:
	dev_dbg(vdh->dev, "slice lists a picture that has no CAPTURE buffer (DPB entries %#x)\n",
		missing);
	return -EINVAL;
}

static int hevc_run(struct hisi_vdh_ctx *ctx, struct vb2_v4l2_buffer *src,
		    struct vb2_v4l2_buffer *dst, struct hisi_vdh_job *job)
{
	struct hisi_vdh_dev *vdh = ctx->dev;
	struct hisi_vdh_hevc_state *st = ctx->priv;
	struct hisi_vdh_hevc_frame *f = &st->frame;
	const struct v4l2_ctrl_hevc_slice_params *slices, *ind = NULL;
	const struct v4l2_ctrl_hevc_sps *sps;
	const struct v4l2_ctrl_hevc_pps *pps;
	const struct v4l2_ctrl_hevc_decode_params *dec;
	const struct v4l2_ctrl_hevc_scaling_matrix *scaling;
	struct hisi_vdh_scratch *sc = &ctx->sc;
	struct hisi_vdh_buf *dbuf = vb_to_buf(&dst->vb2_buf);
	u32 stride = ctx->dst_fmt.fmt.pix_mp.plane_fmt[0].bytesperline;
	u32 rows = ctx->dst_fmt.fmt.pix_mp.height;
	u32 stream_dma = sc->dma + sc->l.off_stream;
	u8 *sbuf = (u8 *)sc->cpu + sc->l.off_stream;
	u32 gathered = 0;
	u32 dst_dma = vb2_dma_contig_plane_dma_addr(&dst->vb2_buf, 0);
	u32 payload = vb2_get_plane_payload(&src->vb2_buf, 0);
	u32 src_size = vb2_plane_size(&src->vb2_buf, 0);
	unsigned int nslices = 0, i, n_ctb;
	u32 pos = 0, prev_ts = 0;
	u32 indep_addr = 0, stream_base, missing = 0;
	const u8 *buf;
	unsigned int elems = 0;
	int ret;

	sps = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_HEVC_SPS, NULL);
	pps = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_HEVC_PPS, NULL);
	dec = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_HEVC_DECODE_PARAMS, NULL);
	scaling = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_HEVC_SCALING_MATRIX, NULL);
	slices = hisi_vdh_ctrl_p(ctx, V4L2_CID_STATELESS_HEVC_SLICE_PARAMS, &elems);
	if (!sps || !pps || !dec || !slices || !elems) {
		dev_dbg(vdh->dev, "HEVC controls missing\n");
		return -EINVAL;
	}
	nslices = elems;
	if (nslices > sc->l.slices) {
		dev_dbg(vdh->dev, "%u slice segments, at most %u\n",
			nslices, sc->l.slices);
		return -EINVAL;
	}
	if (hevc_validate_sps(ctx, sps))
		return -EINVAL;
	if (dec->num_active_dpb_entries > HISI_VDH_MAX_REFS ||
	    pps->diff_cu_qp_delta_depth > sps->log2_diff_max_min_luma_coding_block_size) {
		dev_dbg(vdh->dev, "%u active DPB entries, cu_qp_delta depth %u\n",
			dec->num_active_dpb_entries, pps->diff_cu_qp_delta_depth);
		return -EINVAL;
	}
	/* 7.4.3.3.1: Log2ParMrgLevel is at most CtbLog2SizeY */
	if (pps->log2_parallel_merge_level_minus2 + 2U >
	    sps->log2_min_luma_coding_block_size_minus3 + 3U +
	    sps->log2_diff_max_min_luma_coding_block_size) {
		dev_dbg(vdh->dev, "parallel merge level %u above the CTB size\n",
			pps->log2_parallel_merge_level_minus2 + 2U);
		return -EINVAL;
	}

	/* The picture has to fit the CAPTURE buffer the way the hardware writes it */
	if (stride < ALIGN(sps->pic_width_in_luma_samples, HISI_VDH_STRIDE_ALIGN) ||
	    rows < ALIGN(sps->pic_height_in_luma_samples, HISI_VDH_HEVC_ROW_ALIGN) ||
	    vb2_plane_size(&dst->vb2_buf, 0) < (size_t)stride * rows * 3 / 2) {
		dev_dbg(vdh->dev, "CAPTURE buffer too small for the picture\n");
		return -EINVAL;
	}

	/* The hardware reads the copy in the stream buffer, not the OUTPUT data */
	if (!payload || payload > src_size) {
		dev_dbg(vdh->dev, "OUTPUT buffer: %u bytes of %u\n", payload, src_size);
		return -EINVAL;
	}
	buf = hisi_vdh_stream_vaddr(&src->vb2_buf);
	if (!buf)
		return -EIO;

	memset(f, 0, sizeof(*f));
	f->sps = sps;
	f->pps = pps;
	f->dec = dec;
	f->scaling = (sps->flags & V4L2_HEVC_SPS_FLAG_SCALING_LIST_ENABLED) ?
		     scaling : NULL;
	ret = hisi_vdh_hevc_tile_geom_init(&f->geom, sps, pps);
	if (ret) {
		dev_dbg(vdh->dev,
			"unsupported tile layout: %u x %u tiles (at most %u x %u, tile columns at least %u CTBs and %u pixels wide, tile rows at least %u pixels high, columns and rows inside the picture)\n",
			pps->num_tile_columns_minus1 + 1U,
			pps->num_tile_rows_minus1 + 1U, TILE_MAX_COLS, TILE_MAX_ROWS,
			HISI_VDH_HEVC_TILE_MIN_COL_CTBS, HISI_VDH_HEVC_TILE_MIN_PIXELS,
			HISI_VDH_HEVC_TILE_MIN_PIXELS);
		return -EINVAL;
	}
	n_ctb = f->geom.w_ctb * f->geom.h_ctb;

	/*
	 * References by timestamp. An entry without a buffer (or one that is
	 * the picture being decoded) is noted in @missing, and a slice that
	 * lists it is refused below (hevc_check_refs()); the message still
	 * needs an address for it, and no slice reads that one.
	 */
	for (i = 0; i < dec->num_active_dpb_entries; i++) {
		struct hisi_vdh_buf *rb = hisi_vdh_find_ref(ctx, dec->dpb[i].timestamp);

		if (!rb || rb == dbuf) {
			dev_dbg(vdh->dev, "DPB entry %u: no CAPTURE buffer for timestamp %llu\n",
				i, dec->dpb[i].timestamp);
			missing |= BIT(i);
			rb = dbuf;
		}
		f->ref_addr[i] = vb2_dma_contig_plane_dma_addr(&rb->m2m.vb.vb2_buf, 0);
		f->ref_pmv[i] = rb->pmv_dma;
	}
	if (!dec->num_active_dpb_entries) {
		f->ref_addr[0] = dst_dma;
		f->ref_pmv[0] = dbuf->pmv_dma;
	}

	f->cur_pmv = dbuf->pmv_dma;
	f->mn_addr = sc->dma + sc->l.off_hevc_mn;
	f->sed_top = sc->dma + sc->l.off_sed_top;
	f->pmv_top = sc->dma + sc->l.off_pmv_top;
	f->rcn_top = sc->dma + sc->l.off_rcn_top;
	f->pmv_left = sc->dma + sc->l.off_pmv_left;
	f->sao_left = sc->dma + sc->l.off_sao_left;
	f->dblk_left = sc->dma + sc->l.off_dblk_left;
	f->sao_top = sc->dma + sc->l.off_sao_top;
	f->dblk_top = sc->dma + sc->l.off_dblk_top;
	f->tile_addr = sc->dma + sc->l.off_tile;
	f->first_slice_addr = sc->dma + sc->l.off_slice;

	/* Segment positions: in array order, back to back in the buffer */
	for (i = 0; i < nslices; i++) {
		const struct v4l2_ctrl_hevc_slice_params *sp = &slices[i];
		u32 nal_bytes = hisi_vdh_hevc_seg_bytes(sp), sc_len;

		/* B, P or I: the reference list code below indexes by it */
		if (sp->slice_type > V4L2_HEVC_SLICE_TYPE_I) {
			dev_dbg(vdh->dev, "slice segment %u: slice type %u\n", i, sp->slice_type);
			return -EINVAL;
		}
		if (!nal_bytes || nal_bytes > payload - pos ||
		    sp->data_byte_offset >= nal_bytes ||
		    !hisi_vdh_hevc_start_code_at(buf, pos, payload, &sc_len) ||
		    sp->data_byte_offset <= sc_len + 2) {
			dev_dbg(vdh->dev,
				"slice segment %u: bit_size %u, data offset %u at %u of %u bytes: no start code or out of bounds (N1: both count from the start code)\n",
				i, sp->bit_size, sp->data_byte_offset,
				pos, payload);
			return -EINVAL;
		}
		/* A segment that does not begin where N1 says would not carry its own NAL type */
		if (((buf[pos + sc_len] >> 1) & 0x3f) != sp->nal_unit_type) {
			dev_dbg(vdh->dev,
				"slice segment %u: NAL type %u at %u, controls say %u (N1)\n",
				i, (buf[pos + sc_len] >> 1) & 0x3f, pos,
				sp->nal_unit_type);
			return -EINVAL;
		}
		/*
		 * CTB 16 with SAO and the deblocking filter in a P or B slice: a few
		 * chroma samples next to the CTB edges differ from the reference
		 * decode (7 of 8 streams of x265 with 1 or 2 references and B
		 * pictures; luma exact, 4 to 19 samples of 115200 in a 640x360
		 * picture, and the error carries into later pictures). I slices,
		 * slices without SAO and slices with the deblocking filter off
		 * decode exact (4 and more streams each).
		 */
		if (sps->log2_min_luma_coding_block_size_minus3 + 3 +
		    sps->log2_diff_max_min_luma_coding_block_size == 4 &&
		    sp->slice_type != V4L2_HEVC_SLICE_TYPE_I &&
		    (sp->flags & (V4L2_HEVC_SLICE_PARAMS_FLAG_SLICE_SAO_LUMA |
				  V4L2_HEVC_SLICE_PARAMS_FLAG_SLICE_SAO_CHROMA)) &&
		    !(sp->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_SLICE_DEBLOCKING_FILTER_DISABLED)) {
			dev_dbg(vdh->dev,
				"slice segment %u: SAO with the deblocking filter in a P or B slice at CTB size 16 is not supported (decodes wrong)\n",
				i);
			return -EINVAL;
		}
		if (sp->slice_segment_addr >= n_ctb) {
			dev_dbg(vdh->dev, "slice segment %u: CTB address %u out of range\n",
				i, sp->slice_segment_addr);
			return -EINVAL;
		}
		st->seg[i].ts = hisi_vdh_hevc_rs_to_ts(&f->geom, sp->slice_segment_addr);
		st->seg[i].spos = pos;
		st->seg[i].sc = sc_len;
		if ((i && st->seg[i].ts <= prev_ts) || (!i && st->seg[i].ts)) {
			dev_dbg(vdh->dev,
				"slice segment %u starts at CTB %u: segments must follow each other in tile scan order, the first one at CTB 0\n",
				i, sp->slice_segment_addr);
			return -EINVAL;
		}
		prev_ts = st->seg[i].ts;
		pos += nal_bytes;
	}

	memset((u8 *)sc->cpu + sc->l.off_tile, 0, HISI_VDH_TILE_SLOT_BYTES);
	hisi_vdh_hevc_build_tiles((u32 *)((u8 *)sc->cpu + sc->l.off_tile), f);
	hisi_vdh_hevc_build_pic((u32 *)((u8 *)sc->cpu + sc->l.off_pic), f);

	/*
	 * Gather the segments in the stream buffer of the context, each one 16
	 * byte aligned and without its emulation prevention bytes: the decoder
	 * does not remove them (proven on the board). The offsets of the
	 * controls count in the OUTPUT data (N1); the position of the slice
	 * data is mapped over the removed bytes. A segment is never longer than
	 * its OUTPUT data, the buffer has room for the padding of every slot
	 * (hisi_vdh_alloc_scratch()); the check is for a context whose OUTPUT
	 * buffers are larger than the format said.
	 */
	for (i = 0; i < nslices; i++) {
		u32 nal_bytes = hisi_vdh_hevc_seg_bytes(&slices[i]);
		u32 ddata = slices[i].data_byte_offset, n;

		if (sc->l.stream_size < HISI_VDH_STREAM_TAIL ||
		    ALIGN(nal_bytes, 16) > sc->l.stream_size - HISI_VDH_STREAM_TAIL - gathered) {
			dev_dbg(vdh->dev,
				"slice segments do not fit the stream buffer (%u of %u bytes used)\n",
				gathered, sc->l.stream_size);
			return -EINVAL;
		}
		n = hisi_vdh_unescape(sbuf + gathered, buf + st->seg[i].spos, nal_bytes,
				      st->seg[i].sc, &ddata);
		/*
		 * The hardware reads 128 bytes behind the data: zeros behind
		 * the last segment, the start of the next segment's copy behind
		 * the others (it is written over this tail). UNVERIFIED M7: the
		 * content of the tail did not matter (0xff instead of 0 changed
		 * nothing), a smaller margin was not tried.
		 */
		memset(sbuf + gathered + n, 0, ALIGN(n, 16) - n + HISI_VDH_STREAM_TAIL);
		st->seg[i].gpos = gathered;
		st->seg[i].dlen = n;
		st->seg[i].ddata = ddata;
		gathered += ALIGN(n, 16);
	}

	/*
	 * The stream base is the 16 byte chunk of the first slice data byte of
	 * the picture, as in the vendor code (proven on the board); every
	 * segment offset counts from it.
	 */
	stream_base = (stream_dma + st->seg[0].gpos + st->seg[0].ddata) & ~0xfU;

	for (i = 0; i < nslices; i++) {
		const struct v4l2_ctrl_hevc_slice_params *sp = &slices[i];
		u32 data_pos = st->seg[i].gpos + st->seg[i].ddata;
		u32 bytespos = stream_dma + data_pos;
		struct hisi_vdh_hevc_slice s = {};
		u32 end_ts = i + 1 < nslices ? st->seg[i + 1].ts - 1 : n_ctb - 1;
		u32 valid;

		if (!(sp->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_DEPENDENT_SLICE_SEGMENT)) {
			ind = sp;
			indep_addr = sp->slice_segment_addr;
		} else if (!ind) {
			dev_dbg(vdh->dev, "first slice segment is dependent\n");
			return -EINVAL;
		}
		if (ind == sp) {
			int ret = hevc_check_refs(vdh, dec, sp, missing);
			s32 qp = 26 + pps->init_qp_minus26 + sp->slice_qp_delta;

			if (ret)
				return ret;
			if (qp < 0 || qp > 51) {
				dev_dbg(vdh->dev, "slice QP %d out of range\n", qp);
				return -EINVAL;
			}
			/* 7.4.7.1: MaxNumMergeCand = 5 - five_minus_max_num_merge_cand is 1 to 5 */
			if (sp->slice_type != V4L2_HEVC_SLICE_TYPE_I &&
			    sp->five_minus_max_num_merge_cand > 4) {
				dev_dbg(vdh->dev, "five_minus_max_num_merge_cand %u above 4\n",
					sp->five_minus_max_num_merge_cand);
				return -EINVAL;
			}
		}

		valid = hisi_vdh_hevc_valid_bits(sbuf, data_pos,
						 st->seg[i].gpos + st->seg[i].dlen);
		dev_dbg(vdh->dev,
			"segment %u: OUTPUT pos %u (data offset %u), copy at %u (%u bytes, data at %u), %u valid bits (N1)\n",
			i, st->seg[i].spos, sp->data_byte_offset, st->seg[i].gpos,
			st->seg[i].dlen, data_pos, valid);
		if (!valid) {
			dev_dbg(vdh->dev, "slice segment %u has no slice data\n", i);
			return -EINVAL;
		}

		s.sp = sp;
		s.ind = ind;
		s.indep_addr = indep_addr;
		s.end_ts = end_ts;
		s.end_rs = hisi_vdh_hevc_ts_to_rs(&f->geom, end_ts);
		/* Offsets count from the 16 byte aligned stream base, bit offset 0 */
		s.seg_offset = (bytespos & ~0xfU) - stream_base;
		s.bit_offset = 8 * (bytespos & 0xf);
		s.valid_bits = valid;
		s.next_addr = i + 1 < nslices ?
			      sc->dma + sc->l.off_slice + (i + 1) * VDH_MSG_SLOT_BYTES : 0;

		hisi_vdh_hevc_build_slice((u32 *)((u8 *)sc->cpu + sc->l.off_slice +
						  i * VDH_MSG_SLOT_BYTES), f, &s);
	}

	job->standard = CFG1_STANDARD_HEVC;
	job->cfg0 = FIELD_PREP(CFG0_MBAMT_TO_DEC, n_ctb - 1) |
		   CFG0_COEF_IDX_DETECT_EN | CFG0_LUMA_SUM_EN |
		   (f->scaling ? CFG0_LOAD_QMATRIX : 0);
	job->cfg1 = hisi_vdh_cfg1(CFG1_STANDARD_HEVC, CFG1_MAX_SLCGRP_HEVC) |
		   CFG1_MV_OUTPUT_EN;
	job->stream_base = stream_base;
	job->y_addr = dst_dma & ~0xffU;
	job->y_stride = 16 * stride;
	job->uv_offset = stride * rows;
	job->ff_apt_en = 0;
	job->ck_gt = TOP_CK_GT_HEVC;
	job->width = sps->pic_width_in_luma_samples;
	job->nslices = nslices;

	return 0;
}

static const struct v4l2_ctrl_config hevc_ctrls[] = {
	{
		.id = V4L2_CID_STATELESS_HEVC_SLICE_PARAMS,
		.flags = V4L2_CTRL_FLAG_DYNAMIC_ARRAY,
		.type = V4L2_CTRL_TYPE_HEVC_SLICE_PARAMS,
		.dims = { HISI_VDH_MAX_SLICES },
	}, {
		.id = V4L2_CID_STATELESS_HEVC_SPS,
		.ops = &hisi_vdh_ctrl_ops,
	}, {
		.id = V4L2_CID_STATELESS_HEVC_PPS,
	}, {
		.id = V4L2_CID_STATELESS_HEVC_SCALING_MATRIX,
	}, {
		.id = V4L2_CID_STATELESS_HEVC_DECODE_PARAMS,
	}, {
		.id = V4L2_CID_STATELESS_HEVC_DECODE_MODE,
		.min = V4L2_STATELESS_HEVC_DECODE_MODE_FRAME_BASED,
		.max = V4L2_STATELESS_HEVC_DECODE_MODE_FRAME_BASED,
		.def = V4L2_STATELESS_HEVC_DECODE_MODE_FRAME_BASED,
	}, {
		.id = V4L2_CID_STATELESS_HEVC_START_CODE,
		.min = V4L2_STATELESS_HEVC_START_CODE_ANNEX_B,
		.max = V4L2_STATELESS_HEVC_START_CODE_ANNEX_B,
		.def = V4L2_STATELESS_HEVC_START_CODE_ANNEX_B,
	}, {
		.id = V4L2_CID_MPEG_VIDEO_HEVC_PROFILE,
		.min = V4L2_MPEG_VIDEO_HEVC_PROFILE_MAIN,
		.max = V4L2_MPEG_VIDEO_HEVC_PROFILE_MAIN,
		.def = V4L2_MPEG_VIDEO_HEVC_PROFILE_MAIN,
	}, {
		.id = V4L2_CID_MPEG_VIDEO_HEVC_LEVEL,
		.min = V4L2_MPEG_VIDEO_HEVC_LEVEL_1,
		.max = V4L2_MPEG_VIDEO_HEVC_LEVEL_4_1,
	},
};

const struct hisi_vdh_codec hisi_vdh_hevc_codec = {
	.id = HISI_VDH_HEVC,
	.fourcc = V4L2_PIX_FMT_HEVC_SLICE,
	.ctrls = hevc_ctrls,
	.num_ctrls = ARRAY_SIZE(hevc_ctrls),
	.row_align = HISI_VDH_HEVC_ROW_ALIGN,
	.pmv_size = hevc_pmv_size,
	.try_ctrl = hevc_try_ctrl,
	.start = hevc_start,
	.stop = hevc_stop,
	.run = hevc_run,
};
