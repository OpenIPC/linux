/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VDH video decoder: register sequence of one picture
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * The register writes that set up and start one picture, kept apart from
 * the rest of the driver so that a host test can record them and compare
 * them with what the vendor code writes (scripts/tools/vdh-bringup). The
 * sequence decodes pictures of both codecs on silicon; what is still
 * unconfirmed is tagged in hisi-vdh-regs.h.
 */
#ifndef HISI_VDH_HW_H
#define HISI_VDH_HW_H

#include <linux/align.h>
#include <linux/bitfield.h>
#include <linux/io.h>

#include "hisi-vdh-regs.h"

/* HEVC tile table slot: 298 words are used (hisi-vdh-hevc-msg.c), all of it is zeroed */
#define HISI_VDH_TILE_SLOT_BYTES	2048

/*
 * Layout of the scratch memory of a context (message pool, context tables
 * and line buffers). The sizes of the line buffers depend on the largest
 * picture the context is set up for only and on the codec: HEVC uses the
 * sizes of HEVCHAL_V400R001_InitHal (SED top A, PMV top 3A, RCN top 2.5A,
 * DBLK top 11A + 256, SAO top 3.5A and the left buffers 3B, 11B and 21B, with
 * A = ALIGN128(width), B = ALIGN128(height)); H.264 uses the different sizes
 * of H264HAL_V400R001_InitHal (SED top 3A, PMV top 4A, RCN/ITRANS top 3A and
 * one 8A block for the DBLK top: 18A in total, no left buffers). M2: both sets
 * are the vendor's, found by running its allocator for 392 picture sizes (72
 * HEVC and 8 H.264 sweep points for the line buffers). For pictures up to
 * 2048 pixels wide the vendor allocates no top line buffers because
 * EMAR_ID bit 16 selects an on-chip RAM; this driver allocates them all the
 * same, so that nothing depends on the on-chip RAM. Offsets are from the start
 * of the allocation, which is 1024 byte aligned. The last region is the
 * stream buffer the decoder reads the slice data from (both codecs), of the
 * size the caller gives.
 */
struct hisi_vdh_layout {
	u32 size;
	u32 slices;		/* number of slice message slots */
	u32 stream_size;	/* stream buffer, NAL units without emulation prevention bytes */
	u32 off_stream;
	u32 off_pic, off_slice, off_h264_mn, off_hevc_mn, off_tile;
	u32 off_sed_top, off_pmv_top, off_pmv_left, off_rcn_top;
	u32 off_dblk_left, off_dblk_top, off_sao_left, off_sao_top;
};

static inline void hisi_vdh_layout_calc(struct hisi_vdh_layout *l, u32 w, u32 h,
					u32 slices, bool h264, bool hevc,
					u32 stream_bytes)
{
	u32 a = ALIGN(w, 128), b = ALIGN(h, 128);
	u32 off;

	l->slices = slices;
	l->off_pic = 0x1400;	/* slots 0..3 hold the up message */
	l->off_slice = l->off_pic + VDH_MSG_SLOT_BYTES;
	off = ALIGN(l->off_slice + slices * VDH_MSG_SLOT_BYTES, 1024);
	l->off_h264_mn = 0;
	l->off_hevc_mn = 0;
	if (h264) {
		l->off_h264_mn = off;
		off += 5120;
	}
	if (hevc) {
		l->off_hevc_mn = off;
		off += 1024;
	}
	off = ALIGN(off, 1024);
	l->off_tile = 0;
	l->off_pmv_left = 0;
	l->off_dblk_left = 0;
	l->off_sao_left = 0;
	l->off_sao_top = 0;
	if (h264) {
		/* M2: H264HAL_V400R001_InitHal, D5, D6, D8, D59; proven up to 1920x1088 intra */
		l->off_sed_top = off;		off += ALIGN(3 * a, 16);
		l->off_pmv_top = off;		off += ALIGN(4 * a, 16);
		l->off_rcn_top = off;		off += ALIGN(3 * a, 16);
		l->off_dblk_top = off;		off += ALIGN(8 * a, 16);
	} else {
		/* M2: HEVCHAL_V400R001_InitHal; proven intra up to 2304x128 and 1920x1088 */
		l->off_tile = off;		off += HISI_VDH_TILE_SLOT_BYTES;
		l->off_sed_top = off;		off += ALIGN(a, 16);
		l->off_pmv_top = off;		off += ALIGN(3 * a, 16);
		l->off_rcn_top = off;		off += ALIGN(5 * a / 2, 16);
		l->off_dblk_top = off;		off += ALIGN(11 * a + 256, 16);
		l->off_sao_top = off;		off += ALIGN(7 * a / 2, 16);
		l->off_pmv_left = off;		off += ALIGN(3 * b, 16);
		l->off_dblk_left = off;		off += ALIGN(11 * b, 16);
		l->off_sao_left = off;		off += ALIGN(21 * b, 16);
	}
	off = ALIGN(off, 1024);
	l->stream_size = 0;
	l->off_stream = 0;
	if (stream_bytes) {
		l->stream_size = stream_bytes;
		l->off_stream = off;
		off += stream_bytes;
	}
	l->size = off;
}

/* Values the sequence needs from the job and from the variant */
struct hisi_vdh_seq {
	u32 cfg0, cfg1;
	u32 avm_addr, vam_addr, stream_base;
	u32 y_addr, y_stride, uv_offset;
	u32 ff_apt_en, ck_gt, emar_id;
	bool h264;
};

/*
 * BASIC_CFG1 as both codecs write it: linear raster output in NV12 order
 * (both bits proven on the board; a clear CFG1_UV_ORDER_EN gives NV21), the
 * first slice group flag, and the slice group count of the standard. The
 * caller adds the codec specific bits (stride, motion vector output).
 */
static inline u32 hisi_vdh_cfg1(u32 standard, u32 max_slcgrp)
{
	return FIELD_PREP(CFG1_VIDEO_STANDARD, standard) |
	       FIELD_PREP(CFG1_MAX_SLCGRP_NUM, max_slcgrp) |
	       CFG1_FST_SLC_GRP | CFG1_LINEAR_OUT | CFG1_UV_ORDER_EN;
}

static inline void hisi_vdh_program(void __iomem *regs, void __iomem *top,
				    const struct hisi_vdh_seq *s)
{
	unsigned int i;

	writel(0, top + TOP_AVS_FLAG);
	writel(1, top + TOP_SELRST);
	writel(s->emar_id, top + TOP_EMAR_ID);

	writel(s->cfg0, regs + VDH_BASIC_CFG0);
	writel(s->cfg1, regs + VDH_BASIC_CFG1);
	writel(s->avm_addr, regs + VDH_AVM_ADDR);
	writel(s->vam_addr, regs + VDH_VAM_ADDR);
	writel(s->stream_base, regs + VDH_STREAM_BASE);
	for (i = 0; i < VDH_NUM_TIMEOUTS; i++)
		writel(VDH_TIMEOUT_VAL, regs + VDH_TIMEOUT(i));
	writel(s->y_addr, regs + VDH_YSTADDR_1D);
	writel(s->y_stride, regs + VDH_YSTRIDE_1D);
	writel(s->uv_offset, regs + VDH_UVOFFSET_1D);
	writel(0, regs + VDH_HEAD_INF_OFFSET);
	writel(0, regs + VDH_PPFD_BUF_ADDR);
	writel(0, regs + VDH_PPFD_BUF_LEN);
	if (s->h264)
		writel(0, regs + VDH_REF_PIC_TYPE);	/* all frames */
	writel(s->ff_apt_en, regs + VDH_FF_APT_EN);
	writel(INT_ALL, regs + VDH_INT_STATE);
	writel(INT_MASK_DEC_OVER, regs + VDH_INT_MASK);
	writel(s->ck_gt, top + TOP_CK_GT);

	/* writel() orders the message writes in memory before the start */
	writel(0, regs + VDH_START);
	writel(1, regs + VDH_START);
	writel(0, regs + VDH_START);
}

#endif /* HISI_VDH_HW_H */
