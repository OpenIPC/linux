// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VDH video decoder: H.264 message builders
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * Builds the picture message and the slice messages of the decoder from the
 * V4L2 stateless H.264 controls. Only progressive frames are handled (no
 * fields, no MBAFF). Word positions and shifts follow the vendor module of
 * the Hi3536D V100 and the open source of the later generation of the same
 * IP; the code is a fresh implementation. Board runs decode I, P and B
 * pictures (CABAC and CAVLC, scaling matrices, weighted prediction) byte
 * exact; what is still inferred is tagged UNVERIFIED, see hisi-vdh-regs.h
 * for the item numbers.
 */

#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/bits.h>
#include <linux/minmax.h>
#include <linux/string.h>
#include <linux/types.h>

#include "hisi-vdh-msg.h"

#define H264_SLICE_TYPE_P_HW	1	/* slice type as the hardware counts it */
#define H264_SLICE_TYPE_B_HW	2

static unsigned int num_refs(const struct v4l2_ctrl_h264_decode_params *dec)
{
	unsigned int i, n = 0;

	for (i = 0; i < V4L2_H264_NUM_DPB_ENTRIES; i++)
		if (dec->dpb[i].flags & V4L2_H264_DPB_ENTRY_FLAG_VALID)
			n = i + 1;

	return n;
}

/*
 * Scaling matrix words (burst 1): 24 words of the six 4x4 lists, 32 words of
 * the two 8x8 luma lists. The lists arrive in raster order; the hardware
 * wants bytes 1 and 2 of every 4x4 word swapped and the 8x8 words
 * interleaved. UNVERIFIED M6: the vendor module that was read has both this
 * form and a plain copy, the interleaved one is taken.
 */
static u32 le_word(const u8 *l, unsigned int w)
{
	return l[4 * w] | l[4 * w + 1] << 8 | l[4 * w + 2] << 16 | l[4 * w + 3] << 24;
}

static u32 byte_of(u32 v, unsigned int b)
{
	return (v >> (8 * b)) & 0xff;
}

static void pack_scaling(u32 *dst, const struct v4l2_ctrl_h264_scaling_matrix *m)
{
	unsigned int i;

	for (i = 0; i < H264P_SCALING_4X4_WORDS; i++) {
		u32 s = le_word(m->scaling_list_4x4[i / 4], i % 4);

		dst[i] = byte_of(s, 3) << 24 | byte_of(s, 1) << 16 |
			 byte_of(s, 2) << 8 | byte_of(s, 0);
	}
	for (i = 0; i < 16; i++) {
		const u8 *l = m->scaling_list_8x8[i / 8];
		u32 a = le_word(l, (2 * i) % 16);
		u32 b = le_word(l, (2 * i + 1) % 16);

		dst[H264P_SCALING_4X4_WORDS + 2 * i] =
			byte_of(b, 2) << 24 | byte_of(b, 0) << 16 |
			byte_of(a, 2) << 8 | byte_of(a, 0);
		dst[H264P_SCALING_4X4_WORDS + 2 * i + 1] =
			byte_of(b, 3) << 24 | byte_of(b, 1) << 16 |
			byte_of(a, 3) << 8 | byte_of(a, 1);
	}
}

void hisi_vdh_h264_build_pic(u32 *msg, const struct hisi_vdh_h264_frame *f)
{
	const struct v4l2_ctrl_h264_sps *sps = f->sps;
	const struct v4l2_ctrl_h264_pps *pps = f->pps;
	const struct v4l2_ctrl_h264_decode_params *dec = f->dec;
	unsigned int w_mb = sps->pic_width_in_mbs_minus1 + 1;
	unsigned int h_mb = sps->pic_height_in_map_units_minus1 + 1;
	unsigned int n = num_refs(dec), i;
	u32 poc = min(dec->top_field_order_cnt, dec->bottom_field_order_cnt);

	memset(msg, 0, VDH_PICMSG_WORDS * sizeof(*msg));

	/* UNVERIFIED M6: the vendor module adds two conditions to bit 31 (D0) */
	msg[0] = FIELD_PREP(H264P_D0_REF_IDC, dec->nal_ref_idc != 0) |
		 FIELD_PREP(H264P_D0_T8X8,
			    !!(pps->flags & V4L2_H264_PPS_FLAG_TRANSFORM_8X8_MODE)) |
		 FIELD_PREP(H264P_D0_CABAC,
			    !!(pps->flags & V4L2_H264_PPS_FLAG_ENTROPY_CODING_MODE)) |
		 FIELD_PREP(H264P_D0_CONSTRAINED_INTRA,
			    !!(pps->flags & V4L2_H264_PPS_FLAG_CONSTRAINED_INTRA_PRED)) |
		 FIELD_PREP(H264P_D0_CHROMA_420, sps->chroma_format_idc == 1) |
		 FIELD_PREP(H264P_D0_H_MB_M1, h_mb - 1) |
		 FIELD_PREP(H264P_D0_STRUCT, H264P_STRUCT_FRAME) |
		 FIELD_PREP(H264P_D0_W_MB_M1, w_mb - 1);
	msg[H264P_D1_CUR_ADDR] = f->cur_addr & ~0xfU;
	msg[H264P_D2_POC] = poc;
	/* D3, D4 (top and bottom POC) are written for MBAFF only */
	msg[H264P_D5_SED_TOP] = f->sed_top & ~0xfU;
	msg[H264P_D6_PMV_TOP] = f->pmv_top & ~0xfU;
	msg[H264P_D7_PMV_CUR] = f->cur_pmv & ~0xfU;
	msg[H264P_D8_RCN_TOP] = f->rcn_top & ~0xfU;
	msg[H264P_D9_FIRST_SLICE] = f->first_slice_addr & ~0xfU;

	for (i = 0; i < HISI_VDH_MAX_REFS; i++)
		msg[H264P_D10_REF_ADDR(i)] = f->ref_addr[i < n ? i : 0] & ~0xfU;
	msg[H264P_D26_MN_TABLE] = f->mn_addr & ~0xfU;
	for (i = 0; i < n; i++) {
		msg[H264P_D27_REF_POC(i, 0)] = dec->dpb[i].top_field_order_cnt;
		msg[H264P_D27_REF_POC(i, 1)] = dec->dpb[i].bottom_field_order_cnt;
	}
	msg[H264P_D59_DBLK_TOP] = f->dblk_top & ~0xfU;

	if (f->scaling) {
		pack_scaling(msg + VDH_MSG_BURST_WORDS, f->scaling);
	} else {
		/* No scaling matrix: flat 16 */
		for (i = 0; i < H264P_SCALING_WORDS; i++)
			msg[VDH_MSG_BURST_WORDS + i] = 0x10101010;
	}
}

/* The DPB index of the control array is the picture index of the hardware (proven on the board) */
static void put_list(u32 *msg, const struct v4l2_h264_reference *list,
		     unsigned int n, const struct hisi_vdh_h264_frame *f,
		     unsigned int attr_word, unsigned int apc_word)
{
	unsigned int i;

	for (i = 0; i < n; i++) {
		unsigned int idx = list[i].index & 0xf;
		bool lt = f->dec->dpb[idx].flags & V4L2_H264_DPB_ENTRY_FLAG_LONG_TERM;

		/* Frame reference: structure bits 0, long term in bit 3 */
		msg[attr_word + i / 8] |= (u32)lt << 3 << (4 * (i % 8));
		msg[apc_word + i / 4] |= ((idx << 1) & 0x1f) << (5 * (i % 4));
	}
}

static void put_weights(u32 *msg, const struct v4l2_ctrl_h264_pred_weights *pw,
			unsigned int list, unsigned int n)
{
	const struct v4l2_h264_weight_factors *w = &pw->weight_factors[list];
	u32 ld = pw->luma_log2_weight_denom & 7;
	u32 cd = pw->chroma_log2_weight_denom & 7;
	u32 base = list ? H264S_WP_L1_OFFSET : 0;
	unsigned int i;

	for (i = 0; i < n; i++) {
		msg[H264S_WP_BURST_Y + base + i] =
			FIELD_PREP(HS_WP_OFFSET, w->luma_offset[i]) |
			FIELD_PREP(HS_WP_WEIGHT, w->luma_weight[i]) |
			FIELD_PREP(HS_WP_DENOM, ld);
		msg[H264S_WP_BURST_U + base + i] =
			FIELD_PREP(HS_WP_OFFSET, w->chroma_offset[i][0]) |
			FIELD_PREP(HS_WP_WEIGHT, w->chroma_weight[i][0]) |
			FIELD_PREP(HS_WP_DENOM, cd);
		msg[H264S_WP_BURST_V + base + i] =
			FIELD_PREP(H264S_WP_CR_OFFSET, w->chroma_offset[i][1]) |
			FIELD_PREP(H264S_WP_CR_WEIGHT, w->chroma_weight[i][1]);
	}
}

void hisi_vdh_h264_build_slice(u32 *msg, const struct hisi_vdh_h264_frame *f,
			       const struct hisi_vdh_h264_slice *s)
{
	const struct v4l2_ctrl_h264_slice_params *sp = s->sp;
	const struct v4l2_ctrl_h264_pps *pps = f->pps;
	bool is_p = sp->slice_type == V4L2_H264_SLICE_TYPE_P;
	bool is_b = sp->slice_type == V4L2_H264_SLICE_TYPE_B;
	unsigned int nl0 = 0, nl1 = 0, i, j;
	u32 weight_flag = 0, type_hw = 0;
	u8 min_idx[32];

	memset(msg, 0, VDH_SLCMSG_WORDS * sizeof(*msg));

	if (is_p)
		type_hw = H264_SLICE_TYPE_P_HW;
	else if (is_b)
		type_hw = H264_SLICE_TYPE_B_HW;
	if (is_p || is_b)
		nl0 = min_t(unsigned int, sp->num_ref_idx_l0_active_minus1 + 1, 32);
	if (is_b)
		nl1 = min_t(unsigned int, sp->num_ref_idx_l1_active_minus1 + 1, 32);

	msg[HS_D0_SEG_OFFSET(0)] = s->seg_offset;
	msg[HS_D1_BIT_OFFSET(0)] = s->bit_offset & HS_D1_BIT_OFFSET_MASK;
	msg[HS_D2_VALID_BITS(0)] = s->valid_bits;

	/*
	 * cabac_init_idc is not in the header of an I slice, the control holds
	 * whatever user space left there, and the hardware picks its context
	 * table by it. UNVERIFIED M6: the vendor slice header parser leaves it
	 * 0 for an I slice, so 0 is what the hardware gets here too.
	 */
	msg[6] = FIELD_PREP(H264S_D6_SLICE_QP,
			    pps->pic_init_qp_minus26 + 26 + sp->slice_qp_delta) |
		 FIELD_PREP(H264S_D6_CABAC_INIT_IDC,
			    sp->slice_type == V4L2_H264_SLICE_TYPE_I ? 0 : sp->cabac_init_idc) |
		 FIELD_PREP(H264S_D6_FIRST_MB, sp->first_mb_in_slice);
	msg[7] = FIELD_PREP(H264S_D7_NUM_REF_L1_M1, nl1 ? nl1 - 1 : 0) |
		 FIELD_PREP(H264S_D7_NUM_REF_L0_M1, nl0 ? nl0 - 1 : 0) |
		 FIELD_PREP(H264S_D7_DIRECT_SPATIAL,
			    !!(sp->flags & V4L2_H264_SLICE_FLAG_DIRECT_SPATIAL_MV_PRED)) |
		 FIELD_PREP(H264S_D7_DIRECT_8X8_INF,
			    !!(f->sps->flags & V4L2_H264_SPS_FLAG_DIRECT_8X8_INFERENCE)) |
		 FIELD_PREP(H264S_D7_LIST1_SIZE, nl1) |
		 FIELD_PREP(H264S_D7_LIST0_SIZE, nl0) |
		 FIELD_PREP(H264S_D7_SLICE_TYPE, type_hw);

	/* B slices: motion vectors of the first picture of list 1 */
	if (is_b)
		msg[H264S_D8_COL_PMV] = f->ref_pmv[sp->ref_pic_list1[0].index & 0xf] & ~0xfU;

	if (is_p)
		weight_flag = !!(pps->flags & V4L2_H264_PPS_FLAG_WEIGHTED_PRED);
	else if (is_b)
		weight_flag = pps->weighted_bipred_idc;
	msg[10] = FIELD_PREP(H264S_D10_WEIGHT_FLAG, weight_flag) |
		  FIELD_PREP(H264S_D10_CB_QP_OFFSET, pps->chroma_qp_index_offset) |
		  FIELD_PREP(H264S_D10_CR_QP_OFFSET, pps->second_chroma_qp_index_offset);
	msg[11] = FIELD_PREP(H264S_D11_ALPHA_OFFSET_DIV2, sp->slice_alpha_c0_offset_div2) |
		  FIELD_PREP(H264S_D11_BETA_OFFSET_DIV2, sp->slice_beta_offset_div2) |
		  FIELD_PREP(H264S_D11_DISABLE_DEBLOCK_IDC, sp->disable_deblocking_filter_idc);
	msg[H264S_D44_LAST_MB] = s->last_mb;
	msg[H264S_D63_NEXT] = s->next_addr;

	if (!is_p && !is_b)
		return;

	put_list(msg, sp->ref_pic_list0, nl0, f, H264S_D12_LIST0_ATTR,
		 H264S_D20_LIST0_APC);
	put_list(msg, sp->ref_pic_list1, nl1, f, H264S_D16_LIST1_ATTR,
		 H264S_D28_LIST1_APC);

	/* Smallest list 0 index of every DPB entry (frame: both parities) */
	for (i = 0; i < 16; i++) {
		min_idx[2 * i] = 0;
		for (j = 0; j < nl0; j++) {
			if ((sp->ref_pic_list0[j].index & 0xf) == i) {
				min_idx[2 * i] = j;
				break;
			}
		}
		min_idx[2 * i + 1] = min_idx[2 * i];
	}
	for (i = 0; i < 32; i++)
		msg[H264S_D36_APC2REFIDX + i / 4] |= (min_idx[i] & 0x1f) << (5 * (i % 4));

	if (s->pw && ((is_p && (pps->flags & V4L2_H264_PPS_FLAG_WEIGHTED_PRED)) ||
		      (is_b && pps->weighted_bipred_idc == 1))) {
		put_weights(msg, s->pw, 0, nl0);
		put_weights(msg, s->pw, 1, nl1);
	}
}

/*
 * Bits of slice data counted from bit @first of byte @data to the end of the
 * NAL unit, which is held without its emulation prevention bytes
 * (hisi_vdh_unescape()). With CABAC the stop bit counts as data, with CAVLC
 * it does not. Proven on the board for intra pictures: a count one bit off
 * either way is flagged as an error, and one bit too few also corrupts the
 * picture.
 */
u32 hisi_vdh_h264_valid_bits(const u8 *buf, u32 data, u32 first, u32 end, bool cabac)
{
	u32 bits;

	while (end > data && buf[end - 1] == 0)
		end--;
	if (end <= data)
		return 0;

	bits = (end - data) * 8 - __ffs(buf[end - 1]) - !cabac;
	if (bits <= first)
		return 0;

	return bits - first;
}
