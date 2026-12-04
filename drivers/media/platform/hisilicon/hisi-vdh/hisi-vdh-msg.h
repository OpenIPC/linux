/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VDH video decoder: message builders
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * The functions of hisi-vdh-hevc-msg.c and hisi-vdh-h264-msg.c turn the
 * V4L2 stateless controls into the words of the DDR messages the decoder
 * reads. They touch no device and no memory but the message they fill, so
 * the host test in scripts/tools/vdh-bringup can run them against a
 * reference implementation.
 */
#ifndef HISI_VDH_MSG_H
#define HISI_VDH_MSG_H

#include <linux/string.h>
#include <linux/types.h>
#include <linux/v4l2-controls.h>

#include "hisi-vdh-regs.h"

#define HISI_VDH_MAX_REFS	16

/*
 * The decoder does not remove the emulation prevention bytes (proven on the
 * board: a slice with a 00 00 03 inside its data decodes wrong, the same
 * stream without the 03 decodes byte exact), so the driver copies every NAL
 * unit into a stream buffer without them. @src holds @len bytes of a NAL unit
 * that begins with a @sc_len byte Annex B start code (@sc_len <= @len); the
 * start code is copied as it is and every 03 that follows two zero bytes
 * after it is dropped (a conforming NAL unit has no other 00 00 03). @dst
 * must hold @len bytes. *@off, when @off is not NULL, is a byte position in
 * @src on entry (the HEVC controls count in the stream as user space sees it,
 * N1) and the position of the same byte in @dst on return; the position of a
 * dropped byte becomes the one of the next byte kept. The H.264 slice
 * parameters count in the RBSP, which is the copy, and pass NULL. Returns the
 * length of the copy.
 */
static inline u32 hisi_vdh_unescape(u8 *dst, const u8 *src, u32 len, u32 sc_len,
				    u32 *off)
{
	u32 i, n = sc_len, zeros = 0, pos = off ? *off : 0;

	memcpy(dst, src, sc_len);
	for (i = sc_len; i < len; i++) {
		if (off && i == *off)
			pos = n;
		if (zeros >= 2 && src[i] == 3) {
			zeros = 0;
			continue;
		}
		zeros = src[i] ? 0 : zeros + 1;
		dst[n++] = src[i];
	}
	if (off) {
		if (*off >= len)
			pos = n;
		*off = pos;
	}

	return n;
}

/* HEVC ------------------------------------------------------------------ */

#define HISI_VDH_HEVC_MAX_CTB_LOG2	6
#define HISI_VDH_HEVC_MIN_CTB_LOG2	4

/*
 * Smallest tile the driver takes: a tile column is at least 2 CTBs and 64
 * pixels wide, a tile row at least 64 pixels high. Tile columns of one CTB
 * and, at CTB size 16 or 32, tiles narrower or lower than 64 pixels decoded
 * wrong on the board (Hi3536D V100: some CTBs next to the tile edges differ,
 * some pictures end in a decode error): 52 of the 74 tested streams that the
 * limits refuse. Of the 94 tested streams that stay within them, up to
 * 16 x 11 tiles of 3 x 2 CTBs of 64 pixels and rows of one CTB 64 pixels
 * high, 90 decoded byte exact; the other 4 are PCM streams with loop filters.
 */
#define HISI_VDH_HEVC_TILE_MIN_COL_CTBS	2
#define HISI_VDH_HEVC_TILE_MIN_PIXELS	64

/* Tile geometry of one picture, in CTBs */
struct hisi_vdh_tile_geom {
	u32 w_ctb, h_ctb;
	u32 ncols, nrows;
	u32 col_w[20], row_h[22];
	u32 col_bd[21], row_bd[23];
};

struct hisi_vdh_hevc_frame {
	const struct v4l2_ctrl_hevc_sps *sps;
	const struct v4l2_ctrl_hevc_pps *pps;
	const struct v4l2_ctrl_hevc_decode_params *dec;
	/* NULL when the scaling list is not enabled */
	const struct v4l2_ctrl_hevc_scaling_matrix *scaling;
	struct hisi_vdh_tile_geom geom;
	u32 ref_addr[HISI_VDH_MAX_REFS];	/* picture address of dpb[i] */
	u32 ref_pmv[HISI_VDH_MAX_REFS];		/* motion vector buffer of dpb[i] */
	u32 cur_pmv;
	u32 mn_addr, sed_top, pmv_top, rcn_top, pmv_left;
	u32 sao_left, dblk_left, sao_top, dblk_top;
	u32 tile_addr, first_slice_addr;
};

struct hisi_vdh_hevc_slice {
	const struct v4l2_ctrl_hevc_slice_params *sp;	/* this segment */
	const struct v4l2_ctrl_hevc_slice_params *ind;	/* its independent segment */
	u32 indep_addr;		/* slice_segment_addr of the independent segment */
	u32 end_rs, end_ts;	/* last CTB of this segment */
	u32 seg_offset, bit_offset, valid_bits;	/* D0..D2 */
	u32 next_addr;		/* next slice message, 0 ends the chain */
};

/*
 * bit_size and data_byte_offset of a V4L2 HEVC slice segment are counted
 * from the same place, the first byte of the segment in the OUTPUT buffer,
 * which is its Annex B start code (the cedrus driver reads data_byte_offset
 * that way), in the stream as it is in the OUTPUT buffer, with its emulation
 * prevention bytes (hisi_vdh_unescape() maps the offsets onto the copy the
 * hardware reads). The segment is bit_size bits long, so it ends with the
 * last byte of its NAL unit. The driver and the host tools both take the
 * length of a segment from here. Confirmed on the board with a test program
 * that fills the controls that way and with GStreamer's v4l2slh265dec; what
 * FFmpeg sends was not tested.
 */
static inline u32 hisi_vdh_hevc_seg_bytes(const struct v4l2_ctrl_hevc_slice_params *sp)
{
	return (sp->bit_size + 7) / 8;
}

int hisi_vdh_hevc_tile_geom_init(struct hisi_vdh_tile_geom *g,
				 const struct v4l2_ctrl_hevc_sps *sps,
				 const struct v4l2_ctrl_hevc_pps *pps);
u32 hisi_vdh_hevc_rs_to_ts(const struct hisi_vdh_tile_geom *g, u32 rs);
u32 hisi_vdh_hevc_ts_to_rs(const struct hisi_vdh_tile_geom *g, u32 ts);
void hisi_vdh_hevc_build_pic(u32 *msg, const struct hisi_vdh_hevc_frame *f);
void hisi_vdh_hevc_build_tiles(u32 *tab, const struct hisi_vdh_hevc_frame *f);
void hisi_vdh_hevc_build_slice(u32 *msg, const struct hisi_vdh_hevc_frame *f,
			       const struct hisi_vdh_hevc_slice *s);
bool hisi_vdh_hevc_low_delay(const struct hisi_vdh_hevc_frame *f,
			     const struct v4l2_ctrl_hevc_slice_params *ind);
void hisi_vdh_hevc_build_cabac(u8 *tab);
u32 hisi_vdh_hevc_valid_bits(const u8 *buf, u32 data_start, u32 end);
bool hisi_vdh_hevc_start_code_at(const u8 *buf, u32 pos, u32 limit, u32 *len);

/* H.264 ----------------------------------------------------------------- */

struct hisi_vdh_h264_frame {
	const struct v4l2_ctrl_h264_sps *sps;
	const struct v4l2_ctrl_h264_pps *pps;
	const struct v4l2_ctrl_h264_decode_params *dec;
	/* NULL: flat 16 lists (no scaling matrix in SPS or PPS) */
	const struct v4l2_ctrl_h264_scaling_matrix *scaling;
	u32 cur_addr;
	u32 ref_addr[HISI_VDH_MAX_REFS];
	u32 ref_pmv[HISI_VDH_MAX_REFS];
	u32 cur_pmv;
	u32 mn_addr, sed_top, pmv_top, rcn_top, dblk_top;
	u32 first_slice_addr;
};

struct hisi_vdh_h264_slice {
	const struct v4l2_ctrl_h264_slice_params *sp;
	const struct v4l2_ctrl_h264_pred_weights *pw;	/* NULL: none */
	u32 seg_offset, bit_offset, valid_bits;
	u32 last_mb;
	u32 next_addr;
};

void hisi_vdh_h264_build_pic(u32 *msg, const struct hisi_vdh_h264_frame *f);
void hisi_vdh_h264_build_slice(u32 *msg, const struct hisi_vdh_h264_frame *f,
			       const struct hisi_vdh_h264_slice *s);
u32 hisi_vdh_h264_valid_bits(const u8 *buf, u32 data, u32 first, u32 end, bool cabac);
extern const u32 hisi_vdh_h264_cabac_mn[160 * 8];

#endif /* HISI_VDH_MSG_H */
