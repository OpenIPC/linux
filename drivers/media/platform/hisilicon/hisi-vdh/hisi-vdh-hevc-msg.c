// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon VDH video decoder: HEVC message builders
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * Builds the picture message (64 words plus the scaling lists), the slice
 * messages and the tile table of the decoder from the V4L2 stateless HEVC
 * controls. The word positions and shifts follow the vendor module of the
 * Hi3536D V100 (checked word by word) and the open source of the later
 * generation of the same IP; the code is a fresh implementation. Board runs
 * decode I, P and B pictures (also with wavefront processing, tiles, scaling
 * lists and weighted prediction) byte exact; what is still inferred is
 * tagged UNVERIFIED, see hisi-vdh-regs.h for the item numbers.
 */

#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/bits.h>
#include <linux/errno.h>
#include <linux/math.h>
#include <linux/minmax.h>
#include <linux/string.h>
#include <linux/types.h>

#include "hisi-vdh-msg.h"

/* Tile geometry ---------------------------------------------------------- */

int hisi_vdh_hevc_tile_geom_init(struct hisi_vdh_tile_geom *g,
				 const struct v4l2_ctrl_hevc_sps *sps,
				 const struct v4l2_ctrl_hevc_pps *pps)
{
	u32 ctb_log2 = sps->log2_min_luma_coding_block_size_minus3 + 3 +
		       sps->log2_diff_max_min_luma_coding_block_size;
	u32 ctb;
	u32 i, sum;

	memset(g, 0, sizeof(*g));
	/* Never shift by a user value; the hardware takes CTB sizes 16 to 64 */
	if (ctb_log2 < 4 || ctb_log2 > 6)
		return -EINVAL;
	ctb = 1 << ctb_log2;
	g->w_ctb = DIV_ROUND_UP(sps->pic_width_in_luma_samples, ctb);
	g->h_ctb = DIV_ROUND_UP(sps->pic_height_in_luma_samples, ctb);
	/* The rest divides by these */
	if (!g->w_ctb || !g->h_ctb)
		return -EINVAL;

	if (!(pps->flags & V4L2_HEVC_PPS_FLAG_TILES_ENABLED)) {
		g->ncols = 1;
		g->nrows = 1;
		g->col_w[0] = g->w_ctb;
		g->row_h[0] = g->h_ctb;
	} else {
		g->ncols = pps->num_tile_columns_minus1 + 1;
		g->nrows = pps->num_tile_rows_minus1 + 1;
		/* UNVERIFIED M9: the hardware tables hold 16 columns, 11 rows */
		if (g->ncols > TILE_MAX_COLS || g->nrows > TILE_MAX_ROWS ||
		    g->ncols > g->w_ctb || g->nrows > g->h_ctb)
			return -EINVAL;

		if (pps->flags & V4L2_HEVC_PPS_FLAG_UNIFORM_SPACING) {
			for (i = 0; i < g->ncols; i++)
				g->col_w[i] = ((i + 1) * g->w_ctb) / g->ncols -
					      (i * g->w_ctb) / g->ncols;
			for (i = 0; i < g->nrows; i++)
				g->row_h[i] = ((i + 1) * g->h_ctb) / g->nrows -
					      (i * g->h_ctb) / g->nrows;
		} else {
			for (i = 0, sum = 0; i < g->ncols - 1; i++) {
				g->col_w[i] = pps->column_width_minus1[i] + 1;
				sum += g->col_w[i];
			}
			if (sum >= g->w_ctb)
				return -EINVAL;
			g->col_w[i] = g->w_ctb - sum;

			for (i = 0, sum = 0; i < g->nrows - 1; i++) {
				g->row_h[i] = pps->row_height_minus1[i] + 1;
				sum += g->row_h[i];
			}
			if (sum >= g->h_ctb)
				return -EINVAL;
			g->row_h[i] = g->h_ctb - sum;
		}
	}

	/* Smallest tiles: see hisi-vdh-msg.h */
	for (i = 0; g->ncols > 1 && i < g->ncols; i++)
		if (g->col_w[i] < HISI_VDH_HEVC_TILE_MIN_COL_CTBS ||
		    (g->col_w[i] << ctb_log2) < HISI_VDH_HEVC_TILE_MIN_PIXELS)
			return -ERANGE;
	for (i = 0; g->nrows > 1 && i < g->nrows; i++)
		if ((g->row_h[i] << ctb_log2) < HISI_VDH_HEVC_TILE_MIN_PIXELS)
			return -ERANGE;

	for (i = 0; i < g->ncols; i++)
		g->col_bd[i + 1] = g->col_bd[i] + g->col_w[i];
	for (i = 0; i < g->nrows; i++)
		g->row_bd[i + 1] = g->row_bd[i] + g->row_h[i];

	return 0;
}

/* CtbAddrRsToTs of the standard (6.5.1) without a lookup table */
u32 hisi_vdh_hevc_rs_to_ts(const struct hisi_vdh_tile_geom *g, u32 rs)
{
	u32 x = rs % g->w_ctb, y = rs / g->w_ctb;
	u32 tx = 0, ty = 0, i, ts = 0;

	while (tx + 1 < g->ncols && x >= g->col_bd[tx + 1])
		tx++;
	while (ty + 1 < g->nrows && y >= g->row_bd[ty + 1])
		ty++;

	for (i = 0; i < tx; i++)
		ts += g->row_h[ty] * g->col_w[i];
	for (i = 0; i < ty; i++)
		ts += g->w_ctb * g->row_h[i];

	return ts + (y - g->row_bd[ty]) * g->col_w[tx] + x - g->col_bd[tx];
}

/* CtbAddrTsToRs of the standard */
u32 hisi_vdh_hevc_ts_to_rs(const struct hisi_vdh_tile_geom *g, u32 ts)
{
	u32 tx, ty, size, base = 0;
	u32 x, y, in;

	for (ty = 0; ty < g->nrows; ty++) {
		for (tx = 0; tx < g->ncols; tx++) {
			size = g->col_w[tx] * g->row_h[ty];
			if (ts < base + size)
				goto found;
			base += size;
		}
	}
	return g->w_ctb * g->h_ctb;	/* out of range: caller checks */

found:
	in = ts - base;
	x = g->col_bd[tx] + in % g->col_w[tx];
	y = g->row_bd[ty] + in / g->col_w[tx];

	return y * g->w_ctb + x;
}

void hisi_vdh_hevc_build_tiles(u32 *tab, const struct hisi_vdh_hevc_frame *f)
{
	const struct hisi_vdh_tile_geom *g = &f->geom;
	u32 shift = f->sps->log2_min_luma_coding_block_size_minus3 + 3 +
		    f->sps->log2_diff_max_min_luma_coding_block_size - 4;
	u8 *id = (u8 *)tab;
	u32 i, u;

	memset(tab, 0, TILE_TAB_WORDS * sizeof(*tab));

	/*
	 * TileId[0] (columns) and TileId[1] (rows): one byte per 16 pixel unit,
	 * the index of the tile holding it; 256 units of 512 bytes are used.
	 * UNVERIFIED M9: unit size and use by the hardware.
	 */
	for (i = 0; i < g->ncols; i++)
		for (u = g->col_bd[i] << shift; u < (g->col_bd[i + 1] << shift) &&
		     u < TILE_ID_UNITS; u++)
			id[u] = i;
	for (i = 0; i < g->nrows; i++)
		for (u = g->row_bd[i] << shift; u < (g->row_bd[i + 1] << shift) &&
		     u < TILE_ID_UNITS; u++)
			id[TILE_ID_WORDS * 4 + u] = i;

	for (i = 0; i < g->ncols; i++)
		tab[TILE_POSX_WORD + i] = ((g->col_bd[i + 1] - 1) << 16) |
					  g->col_bd[i];
	for (i = 0; i < g->nrows; i++)
		tab[TILE_POSY_WORD + i] = ((g->row_bd[i + 1] - 1) << 16) |
					  g->row_bd[i];
}

/* Scaling lists ---------------------------------------------------------- */

/* The lists arrive in raster order, the hardware wants them transposed */
static void pack_4x4(u32 *dst, const u8 *l)
{
	unsigned int w;

	for (w = 0; w < 4; w++)
		dst[w] = l[w] | l[8 + w] << 8 | l[4 + w] << 16 | l[12 + w] << 24;
}

static void pack_8x8(u32 *dst, const u8 *l)
{
	unsigned int c, r;

	for (c = 0; c < 8; c++)
		for (r = 0; r < 2; r++)
			dst[2 * c + r] = l[8 * r + c] | l[8 * r + c + 16] << 8 |
					 l[8 * r + c + 32] << 16 |
					 l[8 * r + c + 48] << 24;
}

/* 16x16 and 32x32 lists: the 8x8 base list, other word order */
static void pack_big(u32 *dst, const u8 *l)
{
	unsigned int c, r;

	for (c = 0; c < 8; c++)
		for (r = 0; r < 2; r++)
			dst[2 * c + r] = l[32 * r + c] | l[32 * r + c + 8] << 8 |
					 l[32 * r + c + 16] << 16 |
					 l[32 * r + c + 24] << 24;
}

static void pack_scaling(u32 *dst, const struct v4l2_ctrl_hevc_scaling_matrix *m)
{
	unsigned int i;

	/* Burst 1: 8x8 lists 0..3 */
	for (i = 0; i < 4; i++)
		pack_8x8(dst + 16 * i, m->scaling_list_8x8[i]);
	/* Burst 2: 8x8 lists 4, 5, 16x16 lists 0, 1 */
	for (i = 0; i < 2; i++) {
		pack_8x8(dst + 64 + 16 * i, m->scaling_list_8x8[i + 4]);
		pack_big(dst + 64 + 32 + 16 * i, m->scaling_list_16x16[i]);
	}
	/* Burst 3: 16x16 lists 2..5 */
	for (i = 0; i < 4; i++)
		pack_big(dst + 128 + 16 * i, m->scaling_list_16x16[i + 2]);
	/* Burst 4: 32x32 lists, 4x4 lists, DC values */
	for (i = 0; i < 2; i++)
		pack_big(dst + 192 + 16 * i, m->scaling_list_32x32[i]);
	for (i = 0; i < 6; i++)
		pack_4x4(dst + 192 + 32 + 4 * i, m->scaling_list_4x4[i]);

	dst[HP_SCALING_DC_16] = m->scaling_list_dc_coef_16x16[0] |
				m->scaling_list_dc_coef_16x16[1] << 8 |
				m->scaling_list_dc_coef_16x16[2] << 16 |
				m->scaling_list_dc_coef_16x16[3] << 24;
	dst[HP_SCALING_DC_32] = m->scaling_list_dc_coef_16x16[4] |
				m->scaling_list_dc_coef_16x16[5] << 8 |
				m->scaling_list_dc_coef_32x32[0] << 16 |
				m->scaling_list_dc_coef_32x32[1] << 24;
}

/* Picture message -------------------------------------------------------- */

void hisi_vdh_hevc_build_pic(u32 *msg, const struct hisi_vdh_hevc_frame *f)
{
	const struct v4l2_ctrl_hevc_sps *sps = f->sps;
	const struct v4l2_ctrl_hevc_pps *pps = f->pps;
	const struct v4l2_ctrl_hevc_decode_params *dec = f->dec;
	u32 min_cb = sps->log2_min_luma_coding_block_size_minus3 + 3;
	u32 ctb_log2 = min_cb + sps->log2_diff_max_min_luma_coding_block_size;
	u32 min_tb = sps->log2_min_luma_transform_block_size_minus2 + 2;
	u32 max_tb = min_tb + sps->log2_diff_max_min_luma_transform_block_size;
	u32 add_depth = min_cb > min_tb ? min_cb - min_tb : 0;
	u32 pcm_min = 0, pcm_max = 0, pcm_dy = 0, pcm_dc = 0;
	bool tiles = pps->flags & V4L2_HEVC_PPS_FLAG_TILES_ENABLED;
	u32 nref = min_t(u32, dec->num_active_dpb_entries, HISI_VDH_MAX_REFS);
	u32 qp_bd_y = 6 * sps->bit_depth_luma_minus8;
	u32 qp_bd_c = 6 * sps->bit_depth_chroma_minus8;
	u32 i;

	memset(msg, 0, VDH_PICMSG_WORDS * sizeof(*msg));

	if (sps->flags & V4L2_HEVC_SPS_FLAG_PCM_ENABLED) {
		pcm_min = sps->log2_min_pcm_luma_coding_block_size_minus3 + 3;
		pcm_max = pcm_min + sps->log2_diff_max_min_pcm_luma_coding_block_size;
		pcm_dy = sps->pcm_sample_bit_depth_luma_minus1 + 1;
		pcm_dc = sps->pcm_sample_bit_depth_chroma_minus1 + 1;
	}

	msg[0] = FIELD_PREP(HP_D0_W_CTB_M1, f->geom.w_ctb - 1) |
		 FIELD_PREP(HP_D0_H_CTB_M1, f->geom.h_ctb - 1) |
		 FIELD_PREP(HP_D0_PCM_ENABLED,
			    !!(sps->flags & V4L2_HEVC_SPS_FLAG_PCM_ENABLED)) |
		 FIELD_PREP(HP_D0_CHROMA_FORMAT, sps->chroma_format_idc) |
		 FIELD_PREP(HP_D0_AMP_ENABLED,
			    !!(sps->flags & V4L2_HEVC_SPS_FLAG_AMP_ENABLED)) |
		 FIELD_PREP(HP_D0_SAO_ENABLED,
			    !!(sps->flags & V4L2_HEVC_SPS_FLAG_SAMPLE_ADAPTIVE_OFFSET)) |
		 FIELD_PREP(HP_D0_PCM_LF_DISABLED,
			    !!(sps->flags & V4L2_HEVC_SPS_FLAG_PCM_LOOP_FILTER_DISABLED)) |
		 FIELD_PREP(HP_D0_SCALING_LIST,
			    !!(sps->flags & V4L2_HEVC_SPS_FLAG_SCALING_LIST_ENABLED)) |
		 FIELD_PREP(HP_D0_STRONG_INTRA,
			    !!(sps->flags & V4L2_HEVC_SPS_FLAG_STRONG_INTRA_SMOOTHING_ENABLED));
	msg[HP_D1_POC] = dec->pic_order_cnt_val;
	msg[2] = FIELD_PREP(HP_D2_CTB_LOG2, ctb_log2) |
		 FIELD_PREP(HP_D2_MIN_CB_LOG2, min_cb) |
		 FIELD_PREP(HP_D2_MAX_CU_DEPTH,
			    sps->log2_diff_max_min_luma_coding_block_size + add_depth) |
		 FIELD_PREP(HP_D2_MAX_TB_LOG2, max_tb) |
		 FIELD_PREP(HP_D2_MIN_TB_LOG2, min_tb) |
		 FIELD_PREP(HP_D2_MAX_PCM_LOG2, pcm_max) |
		 FIELD_PREP(HP_D2_MIN_PCM_LOG2, pcm_min) |
		 FIELD_PREP(HP_D2_MAX_TH_DEPTH_INTRA,
			    sps->max_transform_hierarchy_depth_intra) |
		 FIELD_PREP(HP_D2_MAX_TH_DEPTH_INTER,
			    sps->max_transform_hierarchy_depth_inter) |
		 FIELD_PREP(HP_D2_WEIGHTED_PRED,
			    !!(pps->flags & V4L2_HEVC_PPS_FLAG_WEIGHTED_PRED)) |
		 FIELD_PREP(HP_D2_WEIGHTED_BIPRED,
			    !!(pps->flags & V4L2_HEVC_PPS_FLAG_WEIGHTED_BIPRED)) |
		 FIELD_PREP(HP_D2_PAR_MRG_LEVEL_M2, pps->log2_parallel_merge_level_minus2);
	msg[3] = FIELD_PREP(HP_D3_BIT_DEPTH_Y, sps->bit_depth_luma_minus8 + 8) |
		 FIELD_PREP(HP_D3_BIT_DEPTH_C, sps->bit_depth_chroma_minus8 + 8) |
		 FIELD_PREP(HP_D3_PCM_DEPTH_Y, pcm_dy) |
		 FIELD_PREP(HP_D3_PCM_DEPTH_C, pcm_dc) |
		 FIELD_PREP(HP_D3_QP_BD_OFFSET_Y, qp_bd_y) |
		 FIELD_PREP(HP_D3_QP_BD_OFFSET_C, qp_bd_c);
	msg[HP_D4_SED_TOP] = f->sed_top;
	msg[HP_D5_PMV_TOP] = f->pmv_top;
	msg[HP_D6_PMV_CUR] = f->cur_pmv;
	msg[HP_D7_RCN_TOP] = f->rcn_top;

	/* Reference pictures by DPB index, unused entries repeat the first one */
	for (i = 0; i < HISI_VDH_MAX_REFS; i++)
		msg[HP_D8_REF_ADDR(i)] = f->ref_addr[i < nref ? i : 0];
	msg[HP_D25_MN_TABLE] = f->mn_addr;
	for (i = 0; i < nref; i++)
		msg[HP_D26_REF_POC(i)] = dec->dpb[i].pic_order_cnt_val;

	msg[HP_D43_PMV_LEFT] = f->pmv_left;
	msg[HP_D54_SIZE] = FIELD_PREP(HP_D54_W, sps->pic_width_in_luma_samples) |
			   FIELD_PREP(HP_D54_H, sps->pic_height_in_luma_samples);
	msg[HP_D55_TILE_TABLE] = f->tile_addr;
	msg[HP_D56_SAO_LEFT] = f->sao_left;
	msg[HP_D57_DBLK_LEFT] = f->dblk_left;
	msg[HP_D58_SAO_TOP] = f->sao_top;
	msg[HP_D59_DBLK_TOP] = f->dblk_top;
	msg[60] = FIELD_PREP(HP_D60_PPS_CR_QP_OFFSET, pps->pps_cr_qp_offset) |
		  FIELD_PREP(HP_D60_PPS_CB_QP_OFFSET, pps->pps_cb_qp_offset) |
		  FIELD_PREP(HP_D60_CONSTRAINED_INTRA,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_CONSTRAINED_INTRA_PRED)) |
		  FIELD_PREP(HP_D60_TRANSQUANT_BYPASS,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_TRANSQUANT_BYPASS_ENABLED)) |
		  FIELD_PREP(HP_D60_CU_QP_DELTA,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_CU_QP_DELTA_ENABLED)) |
		  FIELD_PREP(HP_D60_DIFF_CU_QP_DELTA_DEPTH, pps->diff_cu_qp_delta_depth) |
		  FIELD_PREP(HP_D60_LOG2_MIN_CU_QP_DELTA,
			     ctb_log2 - pps->diff_cu_qp_delta_depth) |
		  FIELD_PREP(HP_D60_TILES, tiles) |
		  FIELD_PREP(HP_D60_UNIFORM_SPACING,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_UNIFORM_SPACING)) |
		  FIELD_PREP(HP_D60_ENTROPY_SYNC,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_ENTROPY_CODING_SYNC_ENABLED)) |
		  FIELD_PREP(HP_D60_SIGN_HIDING,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_SIGN_DATA_HIDING_ENABLED)) |
		  FIELD_PREP(HP_D60_TRANSFORM_SKIP,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_TRANSFORM_SKIP_ENABLED)) |
		  FIELD_PREP(HP_D60_LF_ACROSS_TILES,
			     !!(pps->flags & V4L2_HEVC_PPS_FLAG_LOOP_FILTER_ACROSS_TILES_ENABLED));
	msg[61] = FIELD_PREP(HP_D61_TILE_COLS_M1, tiles ? f->geom.ncols - 1 : 0) |
		  FIELD_PREP(HP_D61_TILE_ROWS_M1, tiles ? f->geom.nrows - 1 : 0);
	msg[HP_D63_FIRST_SLICE] = f->first_slice_addr;

	if (f->scaling)
		pack_scaling(msg + VDH_MSG_BURST_WORDS, f->scaling);
}

/* Slice messages --------------------------------------------------------- */

static u32 slice_qp(const struct hisi_vdh_hevc_frame *f,
		    const struct v4l2_ctrl_hevc_slice_params *s)
{
	return 26 + f->pps->init_qp_minus26 + s->slice_qp_delta;
}

/* Low delay when no reference follows the picture in POC order (proven on the board) */
bool hisi_vdh_hevc_low_delay(const struct hisi_vdh_hevc_frame *f,
			     const struct v4l2_ctrl_hevc_slice_params *ind)
{
	/* The lists have 16 entries: never trust the active counts of the controls */
	unsigned int n0 = min_t(u32, ind->num_ref_idx_l0_active_minus1, HISI_VDH_MAX_REFS - 1);
	unsigned int n1 = min_t(u32, ind->num_ref_idx_l1_active_minus1, HISI_VDH_MAX_REFS - 1);
	unsigned int i;

	if (ind->slice_type == V4L2_HEVC_SLICE_TYPE_I)
		return true;

	for (i = 0; i <= n0; i++)
		if (f->dec->pic_order_cnt_val <
		    f->dec->dpb[ind->ref_idx_l0[i] & 0xf].pic_order_cnt_val)
			return false;

	if (ind->slice_type == V4L2_HEVC_SLICE_TYPE_B)
		for (i = 0; i <= n1; i++)
			if (f->dec->pic_order_cnt_val <
			    f->dec->dpb[ind->ref_idx_l1[i] & 0xf].pic_order_cnt_val)
				return false;

	return true;
}

static void put_weights(u32 *msg, const struct v4l2_ctrl_hevc_slice_params *ind,
			unsigned int nl0, unsigned int nl1)
{
	const struct v4l2_hevc_pred_weight_table *w = &ind->pred_weight_table;
	u32 *luma = msg + HS_WP_BURST_LUMA;
	u32 *chroma = msg + HS_WP_BURST_CHROMA;
	u32 ld = w->luma_log2_weight_denom & 7;
	u32 cd = (w->luma_log2_weight_denom + w->delta_chroma_log2_weight_denom) & 7;
	unsigned int i;

	for (i = 0; i < nl0; i++) {
		luma[i] = FIELD_PREP(HS_WP_OFFSET, w->luma_offset_l0[i]) |
			  FIELD_PREP(HS_WP_WEIGHT,
				     (1 << ld) + w->delta_luma_weight_l0[i]) |
			  FIELD_PREP(HS_WP_DENOM, ld);
		chroma[i] = FIELD_PREP(HS_WP_OFFSET, w->chroma_offset_l0[i][0]) |
			    FIELD_PREP(HS_WP_WEIGHT,
				       (1 << cd) + w->delta_chroma_weight_l0[i][0]) |
			    FIELD_PREP(HS_WP_DENOM, cd);
		chroma[i + 32] = FIELD_PREP(HS_WP_CR_OFFSET, w->chroma_offset_l0[i][1]) |
				 FIELD_PREP(HS_WP_CR_WEIGHT,
					    (1 << cd) + w->delta_chroma_weight_l0[i][1]);
	}
	for (i = 0; i < nl1; i++) {
		luma[i + 16] = FIELD_PREP(HS_WP_OFFSET, w->luma_offset_l1[i]) |
			       FIELD_PREP(HS_WP_WEIGHT,
					  (1 << ld) + w->delta_luma_weight_l1[i]) |
			       FIELD_PREP(HS_WP_DENOM, ld);
		chroma[i + 16] = FIELD_PREP(HS_WP_OFFSET, w->chroma_offset_l1[i][0]) |
				 FIELD_PREP(HS_WP_WEIGHT,
					    (1 << cd) + w->delta_chroma_weight_l1[i][0]) |
				 FIELD_PREP(HS_WP_DENOM, cd);
		chroma[i + 48] = FIELD_PREP(HS_WP_CR_OFFSET, w->chroma_offset_l1[i][1]) |
				 FIELD_PREP(HS_WP_CR_WEIGHT,
					    (1 << cd) + w->delta_chroma_weight_l1[i][1]);
	}
}

#define SF(name)	(!!(ind->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_##name))

void hisi_vdh_hevc_build_slice(u32 *msg, const struct hisi_vdh_hevc_frame *f,
			       const struct hisi_vdh_hevc_slice *s)
{
	const struct v4l2_ctrl_hevc_slice_params *sp = s->sp;
	const struct v4l2_ctrl_hevc_slice_params *ind = s->ind;
	const struct v4l2_ctrl_hevc_pps *pps = f->pps;
	bool is_b = ind->slice_type == V4L2_HEVC_SLICE_TYPE_B;
	bool is_p = ind->slice_type == V4L2_HEVC_SLICE_TYPE_P;
	unsigned int nl0 = 0, nl1 = 0, i, col_apc = 0;
	u32 lt0 = 0, lt1 = 0, apc;
	u32 rs = sp->slice_segment_addr;

	memset(msg, 0, VDH_SLCMSG_WORDS * sizeof(*msg));

	if (is_p || is_b)
		nl0 = ind->num_ref_idx_l0_active_minus1 + 1;
	if (is_b)
		nl1 = ind->num_ref_idx_l1_active_minus1 + 1;
	nl0 = min_t(unsigned int, nl0, HISI_VDH_MAX_REFS);
	nl1 = min_t(unsigned int, nl1, HISI_VDH_MAX_REFS);

	msg[HS_D0_SEG_OFFSET(0)] = s->seg_offset;
	msg[HS_D1_BIT_OFFSET(0)] = s->bit_offset & HS_D1_BIT_OFFSET_MASK;
	msg[HS_D2_VALID_BITS(0)] = s->valid_bits;

	msg[6] = FIELD_PREP(HS_D6_LOW_DELAY, hisi_vdh_hevc_low_delay(f, ind)) |
		 FIELD_PREP(HS_D6_DEPENDENT,
			    !!(sp->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_DEPENDENT_SLICE_SEGMENT)) |
		 FIELD_PREP(HS_D6_SLICE_QP, slice_qp(f, ind)) |
		 FIELD_PREP(HS_D6_CABAC_INIT, SF(CABAC_INIT)) |
		 FIELD_PREP(HS_D6_INDEP_ADDR, s->indep_addr);

	/*
	 * The DPB index of the control array is used as the picture index of
	 * the hardware, here and in the picture message (proven on the board).
	 */
	for (i = 0; i < nl0; i++) {
		apc = ind->ref_idx_l0[i] & 0xf;
		lt0 |= !!(f->dec->dpb[apc].flags & V4L2_HEVC_DPB_ENTRY_LONG_TERM_REFERENCE) << i;
		msg[HS_D15_APC_L0 + i / 8] |= apc << (4 * (i & 7));
	}
	for (i = 0; i < nl1; i++) {
		apc = ind->ref_idx_l1[i] & 0xf;
		lt1 |= !!(f->dec->dpb[apc].flags & V4L2_HEVC_DPB_ENTRY_LONG_TERM_REFERENCE) << i;
		msg[HS_D17_APC_L1 + i / 8] |= apc << (4 * (i & 7));
	}

	/* collocated_from_l0 is inferred as 1 when it is not coded: P slices */
	if (is_b && !(ind->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_COLLOCATED_FROM_L0))
		col_apc = ind->ref_idx_l1[ind->collocated_ref_idx & 0xf] & 0xf;
	else if (is_b || is_p)
		col_apc = ind->ref_idx_l0[ind->collocated_ref_idx & 0xf] & 0xf;

	msg[7] = FIELD_PREP(HS_D7_SLICE_TYPE,
			    ind->slice_type == V4L2_HEVC_SLICE_TYPE_B ? 2 :
			    ind->slice_type == V4L2_HEVC_SLICE_TYPE_P ? 1 : 0) |
		 FIELD_PREP(HS_D7_LIST0_SIZE, nl0) |
		 FIELD_PREP(HS_D7_LIST1_SIZE, nl1) |
		 FIELD_PREP(HS_D7_MVD_L1_ZERO, SF(MVD_L1_ZERO)) |
		 FIELD_PREP(HS_D7_TEMPORAL_MVP, SF(SLICE_TEMPORAL_MVP_ENABLED)) |
		 FIELD_PREP(HS_D7_NUM_REF_L0_M1, nl0 ? nl0 - 1 : 0) |
		 FIELD_PREP(HS_D7_NUM_REF_L1_M1, nl1 ? nl1 - 1 : 0) |
		 FIELD_PREP(HS_D7_MAX_MERGE_CAND,
			    (is_p || is_b) ? 5 - ind->five_minus_max_num_merge_cand : 0) |
		 FIELD_PREP(HS_D7_COL_FROM_L0, is_p || SF(COLLOCATED_FROM_L0)) |
		 FIELD_PREP(HS_D7_COL_PIC_APC, col_apc);

	msg[HS_D8_SEGMENT_ADDR] = rs;
	msg[HS_D9_XY] = FIELD_PREP(HS_D9_Y, rs / f->geom.w_ctb) |
			FIELD_PREP(HS_D9_X, rs % f->geom.w_ctb);
	msg[HS_D10_TILE_ADDR] = hisi_vdh_hevc_rs_to_ts(&f->geom, rs);
	msg[11] = FIELD_PREP(HS_D11_CB_QP_OFFSET, ind->slice_cb_qp_offset) |
		  FIELD_PREP(HS_D11_CR_QP_OFFSET, ind->slice_cr_qp_offset);
	msg[12] = FIELD_PREP(HS_D12_TC_OFFSET_DIV2, ind->slice_tc_offset_div2) |
		  FIELD_PREP(HS_D12_BETA_OFFSET_DIV2, ind->slice_beta_offset_div2) |
		  FIELD_PREP(HS_D12_SAO_LUMA, SF(SLICE_SAO_LUMA)) |
		  FIELD_PREP(HS_D12_SAO_CHROMA, SF(SLICE_SAO_CHROMA)) |
		  FIELD_PREP(HS_D12_DEBLOCK_DISABLED, SF(SLICE_DEBLOCKING_FILTER_DISABLED)) |
		  FIELD_PREP(HS_D12_LF_ACROSS_SLICES, SF(SLICE_LOOP_FILTER_ACROSS_SLICES_ENABLED));
	msg[HS_D13_LT_L0] = lt0;
	msg[HS_D14_LT_L1] = lt1;
	if (ind->flags & V4L2_HEVC_SLICE_PARAMS_FLAG_SLICE_TEMPORAL_MVP_ENABLED)
		msg[HS_D23_COL_MV_ADDR] = f->ref_pmv[col_apc];
	msg[HS_D43_END_CTB_RS] = s->end_rs;
	msg[HS_D44_END_CTB_TS] = s->end_ts;
	msg[HS_D63_NEXT] = s->next_addr;

	if (((pps->flags & V4L2_HEVC_PPS_FLAG_WEIGHTED_PRED) && is_p) ||
	    ((pps->flags & V4L2_HEVC_PPS_FLAG_WEIGHTED_BIPRED) && is_b))
		put_weights(msg, ind, nl0, nl1);
}

#undef SF

/* Stream positions --------------------------------------------------------- */

/*
 * Bits of slice data of one segment: from the first data byte to the end of
 * the NAL unit up to and including the stop bit, without the alignment zeros
 * and the cabac_zero_words that may follow. @buf holds the NAL unit without
 * its emulation prevention bytes (hisi_vdh_unescape()), so cabac_zero_words
 * are plain zero bytes here. Proven on the board: this exact count gives a
 * clean picture; a count without the stop bit (one less), and one 7 or 31
 * more, make the decoder report an error for the picture.
 * Returns 0 for a segment without data.
 */
u32 hisi_vdh_hevc_valid_bits(const u8 *buf, u32 data_start, u32 end)
{
	while (end > data_start && buf[end - 1] == 0)
		end--;
	if (end <= data_start)
		return 0;

	return (end - data_start) * 8 - __ffs(buf[end - 1]);
}

bool hisi_vdh_hevc_start_code_at(const u8 *buf, u32 pos, u32 limit, u32 *len)
{
	if (pos + 3 > limit)
		return false;
	if (buf[pos] == 0 && buf[pos + 1] == 0 && buf[pos + 2] == 1) {
		*len = 3;
		return true;
	}
	if (pos + 4 <= limit && buf[pos] == 0 && buf[pos + 1] == 0 &&
	    buf[pos + 2] == 0 && buf[pos + 3] == 1) {
		*len = 4;
		return true;
	}
	return false;
}
