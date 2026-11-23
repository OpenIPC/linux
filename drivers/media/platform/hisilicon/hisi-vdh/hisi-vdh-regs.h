/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VDH video decoder: register and message layout
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * No data sheet has a register table for the VDH. Offsets, values and the
 * words of the DDR messages come from the vendor kernel module of the
 * Hi3536D V100 (offsets and values read there) and from the GPL source of a
 * later generation of the same IP (names and bit layouts). Board runs on
 * Hi3536D silicon decode H.265 and H.264 streams (I, P and B pictures,
 * several slices, tiles, weighted prediction, scaling lists, real players)
 * byte exact against FFmpeg; what the runs proved or corrected is noted at
 * the items. Every item that is still only inferred is tagged "UNVERIFIED"
 * with the item number of the design notes:
 *
 *   M1  output format select (linear NV12 proven, tiled layout not understood)
 *   M2  size and use of the scratch (line) buffers (proven for the layouts used)
 *   M3  version and revision information (informational)
 *   M4  interrupt and status behavior, also for failed pictures (the slice
 *       count is proven; the error flag also appears on exact H.264 CABAC
 *       pictures and its meaning is unknown)
 *   M5  EMAR_ID fields, CK_GT, SELRST, AVS_FLAG, BASIC_CFG0 bit 28 (the
 *       meaning of most fields is still unknown)
 *   M6  H.264 only: CABAC table set selection, scaling matrix packing (exact
 *       on all test streams)
 *   M7  stream conventions (offsets and lengths proven; the tail margin is not)
 *   M8  DDR QoS values and the decoder clock rate (not measured under load)
 *   M9  tiles and wavefront processing (proven inside the limits the driver
 *       enforces)
 *   M10 reset hold time and acknowledge (proven adequate)
 *   N1  how user space counts the slice data offsets of the V4L2 controls
 *       (proven for the convention of the players that were tested)
 *   N2  polarity of the SCD interrupt mask (the SCD is not used)
 *   N3  low delay flag and collocated picture of HEVC slices (proven on
 *       silicon)
 *   N4  DPB index i of the V4L2 control array is the picture index (APC) i
 *       in the reference address, POC and list words of both codecs (proven
 *       on silicon with reference lists of different lengths)
 */
#ifndef HISI_VDH_REGS_H
#define HISI_VDH_REGS_H

#include <linux/bits.h>

/* Decoder window ("vdh") */
#define VDH_START			0x000	/* write 0, 1, 0: start one picture */
#define VDH_BASIC_CFG0			0x008
#define VDH_BASIC_CFG1			0x00c
#define VDH_AVM_ADDR			0x010	/* down message (picture + slices) */
#define VDH_VAM_ADDR			0x014	/* up message (per slice report) */
#define VDH_STREAM_BASE			0x018
#define VDH_STATE			0x01c
#define VDH_INT_STATE			0x020
#define VDH_INT_MASK			0x024
#define VDH_VCTRL_STATE			0x028
#define VDH_TIMEOUT(n)			(0x03c + 4 * (n))	/* n = 0..6 */
#define VDH_NUM_TIMEOUTS		7
#define VDH_YSTADDR_1D			0x060
#define VDH_YSTRIDE_1D			0x064
#define VDH_UVOFFSET_1D			0x068
#define VDH_HEAD_INF_OFFSET		0x06c
#define VDH_PPFD_BUF_ADDR		0x080
#define VDH_PPFD_BUF_LEN		0x084
#define VDH_REF_PIC_TYPE		0x094
#define VDH_FF_APT_EN			0x098

/* BASIC_CFG0 */
#define CFG0_MBAMT_TO_DEC		GENMASK(19, 0)	/* CTB or MB count - 1 */
#define CFG0_COEF_IDX_DETECT_EN		BIT(24)
/* UNVERIFIED M5: written 1 by the vendor for both codecs, meaning guessed */
#define CFG0_LUMA_SUM_EN		BIT(28)
#define CFG0_LOAD_QMATRIX		BIT(30)

/* BASIC_CFG1 */
#define CFG1_VIDEO_STANDARD		GENMASK(3, 0)
#define CFG1_STANDARD_H264		0x0
#define CFG1_STANDARD_HEVC		0xd
#define CFG1_DDR_STRIDE_H264		GENMASK(12, 4)	/* stride >> 6, H.264 only */
/*
 * Chroma order. Proven on silicon (first board run): 1 = NV12 (U first),
 * 0 = NV21. The vendor stack writes 1 in its "NV12" paths as well; the first
 * reading of its code had the polarity the wrong way round.
 */
#define CFG1_UV_ORDER_EN		BIT(13)
#define CFG1_FST_SLC_GRP		BIT(14)		/* first slice group of the picture */
#define CFG1_MV_OUTPUT_EN		BIT(15)		/* HEVC 1, H.264 = nal_ref_idc != 0 */
#define CFG1_MAX_SLCGRP_NUM		GENMASK(27, 16)
#define CFG1_MAX_SLCGRP_HEVC		3
#define CFG1_MAX_SLCGRP_H264		4	/* UNVERIFIED M6: later generation writes 2 */
/*
 * Proven on silicon (first board run): 1 = linear raster output, also the
 * reset state. 0 gives a tiled layout (64 byte wide, 16 row tiles in an order
 * that was not worked out), which this driver does not use.
 */
#define CFG1_LINEAR_OUT			BIT(29)

/*
 * VDH_STATE. First board run: a clean picture reads [18:17] = 01 and the
 * number of decoded slices in [16:0]; a damaged picture reads 11. The value
 * is not cleared by a reset (it keeps the last picture's). UNVERIFIED M4:
 * 11 is also read for many H.264 CABAC pictures that decode byte exact (the
 * hardware's SED unit reports a "data error" class for them, see
 * hisi_vdh_job_done()); the meaning of bit 18 is therefore not "the picture
 * is wrong" for that case.
 */
#define STATE_SLICE_NUM			GENMASK(16, 0)
#define STATE_DEC_OVER			BIT(17)
#define STATE_DEC_ERR			BIT(18)
/* The later generation names [26:19] version_id; it reads 0 on the Hi3536D, informational only */
#define STATE_VERSION			GENMASK(26, 19)

/* INT_STATE (write all ones to clear) and INT_MASK (1 = masked) */
#define INT_DEC_OVER			BIT(0)
/* Bit 1 (decode error) is never examined by the vendor code and was never seen set on the board */
#define INT_DEC_ERR			BIT(1)
#define INT_ALL				0xffffffff
#define INT_MASK_ALL			0xffffffff
#define INT_MASK_DEC_OVER		0xfffffffe

/* VCTRL_STATE: exactly this value when the decoder is idle */
#define VCTRL_IDLE			0x1

/* Same value in all seven module timeout registers (vendor value) */
#define VDH_TIMEOUT_VAL			0x00300c03

/* "Top" window: glue next to the SCD registers (offsets from 0x1320c000) */
#define TOP_AVS_FLAG			0x000
#define TOP_EMAR_ID			0x004
#define TOP_SELRST			0x008
#define TOP_CK_GT			0x00c
#define TOP_SCD_INT_MASK		0x81c	/* UNVERIFIED N2: 1 = masked (reset value) */
/* Needed clear for pictures wider than 2048 (proven: 384 luma bytes wrong when set at 2304) */
#define TOP_EMAR_BIT16			BIT(16)
/* UNVERIFIED M5: the vendor values; no visible effect for 0, 2 or 3 on intra pictures */
#define TOP_CK_GT_HEVC			0x2
#define TOP_CK_GT_H264			0x3

/* Up message: 4 words per decoded slice, at most 300 records */
#define VDH_UPMSG_REC_WORDS		4
#define VDH_UPMSG_MAX_REC		300
#define VDH_UPMSG_BYTES			(VDH_UPMSG_MAX_REC * 16)

/* DDR messages: slots of 0x500 bytes, 64 words per burst */
#define VDH_MSG_SLOT_BYTES		0x500
#define VDH_MSG_BURST_WORDS		64
#define VDH_PICMSG_WORDS		(5 * VDH_MSG_BURST_WORDS)
#define VDH_SLCMSG_WORDS		(5 * VDH_MSG_BURST_WORDS)

/*
 * HEVC picture message (burst 0, words D0..D63). UNVERIFIED M2/M5/M7 for
 * the use of the buffers; the word positions were checked against the vendor
 * module of this chip.
 */
#define HP_D0_W_CTB_M1			GENMASK(8, 0)
#define HP_D0_H_CTB_M1			GENMASK(17, 9)
#define HP_D0_PCM_ENABLED		BIT(18)
#define HP_D0_CHROMA_FORMAT		GENMASK(20, 19)
#define HP_D0_AMP_ENABLED		BIT(21)
#define HP_D0_SAO_ENABLED		BIT(22)
#define HP_D0_PCM_LF_DISABLED		BIT(23)
#define HP_D0_SCALING_LIST		BIT(24)
#define HP_D0_STRONG_INTRA		BIT(25)
#define HP_D1_POC			1
#define HP_D2_CTB_LOG2			GENMASK(2, 0)
#define HP_D2_MIN_CB_LOG2		GENMASK(5, 3)
#define HP_D2_MAX_CU_DEPTH		GENMASK(8, 6)
#define HP_D2_MAX_TB_LOG2		GENMASK(11, 9)
#define HP_D2_MIN_TB_LOG2		GENMASK(14, 12)
#define HP_D2_MAX_PCM_LOG2		GENMASK(17, 15)
#define HP_D2_MIN_PCM_LOG2		GENMASK(20, 18)
#define HP_D2_MAX_TH_DEPTH_INTRA	GENMASK(23, 21)
#define HP_D2_MAX_TH_DEPTH_INTER	GENMASK(26, 24)
#define HP_D2_WEIGHTED_PRED		BIT(27)
#define HP_D2_WEIGHTED_BIPRED		BIT(28)
#define HP_D2_PAR_MRG_LEVEL_M2		GENMASK(31, 29)
#define HP_D3_BIT_DEPTH_Y		GENMASK(3, 0)
#define HP_D3_BIT_DEPTH_C		GENMASK(7, 4)
#define HP_D3_PCM_DEPTH_Y		GENMASK(11, 8)
#define HP_D3_PCM_DEPTH_C		GENMASK(15, 12)
#define HP_D3_QP_BD_OFFSET_Y		GENMASK(21, 16)
#define HP_D3_QP_BD_OFFSET_C		GENMASK(27, 22)
#define HP_D4_SED_TOP			4
#define HP_D5_PMV_TOP			5
#define HP_D6_PMV_CUR			6
#define HP_D7_RCN_TOP			7
#define HP_D8_REF_ADDR(i)		(8 + (i))	/* i = 0..15 */
#define HP_D25_MN_TABLE			25
#define HP_D26_REF_POC(i)		(26 + (i))	/* i = 0..15 */
#define HP_D43_PMV_LEFT			43
#define HP_D54_SIZE			54
#define HP_D54_W			GENMASK(15, 0)
#define HP_D54_H			GENMASK(31, 16)
#define HP_D55_TILE_TABLE		55
#define HP_D56_SAO_LEFT			56
#define HP_D57_DBLK_LEFT		57
#define HP_D58_SAO_TOP			58
#define HP_D59_DBLK_TOP			59
#define HP_D60_PPS_CR_QP_OFFSET		GENMASK(4, 0)
#define HP_D60_PPS_CB_QP_OFFSET		GENMASK(9, 5)
#define HP_D60_CONSTRAINED_INTRA	BIT(10)
#define HP_D60_TRANSQUANT_BYPASS	BIT(11)
#define HP_D60_CU_QP_DELTA		BIT(12)
#define HP_D60_DIFF_CU_QP_DELTA_DEPTH	GENMASK(15, 13)
#define HP_D60_LOG2_MIN_CU_QP_DELTA	GENMASK(18, 16)
#define HP_D60_TILES			BIT(19)
#define HP_D60_UNIFORM_SPACING		BIT(20)
#define HP_D60_ENTROPY_SYNC		BIT(21)	/* wavefront: proven on the board (M9) */
#define HP_D60_SIGN_HIDING		BIT(22)
#define HP_D60_TRANSFORM_SKIP		BIT(23)
#define HP_D60_LF_ACROSS_TILES		BIT(24)
#define HP_D61_TILE_COLS_M1		GENMASK(15, 0)
#define HP_D61_TILE_ROWS_M1		GENMASK(31, 16)
#define HP_D63_FIRST_SLICE		63
/* Scaling lists: bursts 1..4 (words 64..319), see pack_scaling() */
#define HP_SCALING_DC_16		(3 * 64 + 56)	/* burst 4, words 56, 57 */
#define HP_SCALING_DC_32		(3 * 64 + 57)

/* HEVC slice message */
#define HS_D0_SEG_OFFSET(i)		(3 * (i))	/* i = stream segment 0, 1 */
#define HS_D1_BIT_OFFSET(i)		(3 * (i) + 1)
#define HS_D2_VALID_BITS(i)		(3 * (i) + 2)
#define HS_D1_BIT_OFFSET_MASK		GENMASK(6, 0)
#define HS_D6_INDEP_ADDR		GENMASK(17, 0)
#define HS_D6_CABAC_INIT		BIT(18)
#define HS_D6_SLICE_QP			GENMASK(24, 19)
#define HS_D6_DEPENDENT			BIT(26)
#define HS_D6_LOW_DELAY			BIT(27)
#define HS_D7_SLICE_TYPE		GENMASK(1, 0)
#define HS_D7_LIST0_SIZE		GENMASK(7, 2)
#define HS_D7_LIST1_SIZE		GENMASK(13, 8)
#define HS_D7_MVD_L1_ZERO		BIT(14)
#define HS_D7_TEMPORAL_MVP		BIT(15)
#define HS_D7_NUM_REF_L0_M1		GENMASK(19, 16)
#define HS_D7_NUM_REF_L1_M1		GENMASK(23, 20)
#define HS_D7_MAX_MERGE_CAND		GENMASK(26, 24)
#define HS_D7_COL_FROM_L0		BIT(27)
#define HS_D7_COL_PIC_APC		GENMASK(31, 28)
#define HS_D8_SEGMENT_ADDR		8
#define HS_D9_XY			9
#define HS_D9_X				GENMASK(15, 0)
#define HS_D9_Y				GENMASK(31, 16)
#define HS_D10_TILE_ADDR		10
#define HS_D11_CR_QP_OFFSET		GENMASK(4, 0)
#define HS_D11_CB_QP_OFFSET		GENMASK(12, 8)
#define HS_D12_LF_ACROSS_SLICES		BIT(0)
#define HS_D12_DEBLOCK_DISABLED		BIT(1)
#define HS_D12_SAO_CHROMA		BIT(2)
#define HS_D12_SAO_LUMA			BIT(3)
#define HS_D12_BETA_OFFSET_DIV2		GENMASK(11, 8)
#define HS_D12_TC_OFFSET_DIV2		GENMASK(19, 16)
#define HS_D13_LT_L0			13
#define HS_D14_LT_L1			14
#define HS_D15_APC_L0			15	/* D15, D16: 4 bits per entry */
#define HS_D17_APC_L1			17	/* D17, D18 */
#define HS_D23_COL_MV_ADDR		23
#define HS_D43_END_CTB_RS		43
#define HS_D44_END_CTB_TS		44
#define HS_D63_NEXT			63
/* Weight bursts: luma at burst 1, chroma at burst 2 */
#define HS_WP_BURST_LUMA		64
#define HS_WP_BURST_CHROMA		128
#define HS_WP_OFFSET			GENMASK(19, 12)
#define HS_WP_WEIGHT			GENMASK(11, 3)
#define HS_WP_DENOM			GENMASK(2, 0)
#define HS_WP_CR_OFFSET			GENMASK(16, 9)
#define HS_WP_CR_WEIGHT			GENMASK(8, 0)

/* Tile table (UNVERIFIED M9: content and hardware use) */
#define TILE_TAB_WORDS			298
#define TILE_ID_WORDS			128	/* 4 bytes per word, 16 pixel units */
#define TILE_ID_UNITS			256
#define TILE_POSX_WORD			256
#define TILE_POSY_WORD			276
#define TILE_MAX_COLS			16
#define TILE_MAX_ROWS			11

/* H.264 picture message */
#define H264P_D0_REF_IDC		BIT(31)
#define H264P_D0_T8X8			BIT(28)
#define H264P_D0_CABAC			BIT(27)
#define H264P_D0_CONSTRAINED_INTRA	BIT(26)
#define H264P_D0_CHROMA_420		BIT(25)
#define H264P_D0_H_MB_M1		GENMASK(24, 16)
#define H264P_D0_STRUCT			GENMASK(15, 14)
#define H264P_D0_W_MB_M1		GENMASK(8, 0)
#define H264P_D1_CUR_ADDR		1
#define H264P_D2_POC			2
/* D3, D4: top and bottom POC, written for MBAFF only; MBAFF pictures are refused */
#define H264P_D3_TOP_POC		3
#define H264P_D4_BOTTOM_POC		4
#define H264P_D5_SED_TOP		5
#define H264P_D6_PMV_TOP		6
#define H264P_D7_PMV_CUR		7
#define H264P_D8_RCN_TOP		8
#define H264P_D9_FIRST_SLICE		9
#define H264P_D10_REF_ADDR(i)		(10 + (i))	/* i = 0..15 */
#define H264P_D26_MN_TABLE		26
#define H264P_D27_REF_POC(i, f)		(27 + 2 * (i) + (f))	/* f = 0 top, 1 bottom */
#define H264P_D59_DBLK_TOP		59
#define H264P_SCALING_WORDS		56
#define H264P_SCALING_4X4_WORDS		24
#define H264P_STRUCT_FRAME		0

/* H.264 slice message */
#define H264S_D6_SLICE_QP		GENMASK(31, 26)
#define H264S_D6_CABAC_INIT_IDC		GENMASK(25, 24)
#define H264S_D6_FIRST_MB		GENMASK(19, 0)
#define H264S_D7_NUM_REF_L1_M1		GENMASK(25, 21)
#define H264S_D7_NUM_REF_L0_M1		GENMASK(20, 16)
#define H264S_D7_DIRECT_SPATIAL		BIT(15)
#define H264S_D7_DIRECT_8X8_INF		BIT(14)
#define H264S_D7_LIST1_SIZE		GENMASK(13, 8)
#define H264S_D7_LIST0_SIZE		GENMASK(7, 2)
#define H264S_D7_SLICE_TYPE		GENMASK(1, 0)
#define H264S_D8_COL_PMV		8
#define H264S_D9_COL_PMV_BOTTOM		9
#define H264S_D10_WEIGHT_FLAG		GENMASK(17, 16)
#define H264S_D10_CB_QP_OFFSET		GENMASK(9, 5)
#define H264S_D10_CR_QP_OFFSET		GENMASK(4, 0)
#define H264S_D11_ALPHA_OFFSET_DIV2	GENMASK(19, 16)
#define H264S_D11_BETA_OFFSET_DIV2	GENMASK(11, 8)
#define H264S_D11_DISABLE_DEBLOCK_IDC	GENMASK(7, 0)
#define H264S_D12_LIST0_ATTR		12	/* D12..D15, 4 bits per entry */
#define H264S_D16_LIST1_ATTR		16	/* D16..D19 */
#define H264S_D20_LIST0_APC		20	/* D20..D27, 5 bits per entry */
#define H264S_D28_LIST1_APC		28	/* D28..D35 */
#define H264S_D36_APC2REFIDX		36	/* D36..D43, 5 bits per entry */
#define H264S_D44_LAST_MB		44
#define H264S_D63_NEXT			63
#define H264S_WP_BURST_Y		64
#define H264S_WP_BURST_U		128
#define H264S_WP_BURST_V		192
#define H264S_WP_L1_OFFSET		32
#define H264S_WP_CR_OFFSET		GENMASK(16, 9)
#define H264S_WP_CR_WEIGHT		GENMASK(8, 0)

#endif /* HISI_VDH_REGS_H */
