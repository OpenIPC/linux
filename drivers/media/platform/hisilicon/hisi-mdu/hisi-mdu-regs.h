/* SPDX-License-Identifier: GPL-2.0 */
/*
 * HiSilicon motion detection unit (MDU): registers.
 *
 * Layout from the Hi3520D V100 data sheet and the vendor motion detection
 * module of that SoC.
 *
 * Copyright (C) 2026 Dylan Corrales
 */

#ifndef HISI_MDU_REGS_H
#define HISI_MDU_REGS_H

#include <linux/bits.h>

#define MDU_INTSTAT		0x00	/* masked interrupt status */
#define MDU_INTEN		0x04
#define MDU_RAWINT		0x08
#define MDU_INTCLR		0x0c
#define  MDU_INT_ENDOFPIC	BIT(0)
#define  MDU_INT_TIMEOUT	BIT(1)
#define  MDU_INT_CFG_ERR	BIT(30)
#define  MDU_INT_BUS_ERR	BIT(31)
#define  MDU_INT_ALL		(MDU_INT_ENDOFPIC | MDU_INT_TIMEOUT | \
				 MDU_INT_CFG_ERR | MDU_INT_BUS_ERR)

#define MDU_VEDIMGSIZE		0x20	/* [28:16] height - 1, [12:0] width - 1 */
#define  MDU_IMG_HEIGHT_SHIFT	16

#define MDU_MODE		0x24
#define  MDU_MODE_SAD16		BIT(0)	/* sad_mad_sel */
#define  MDU_MODE_SAD_OUT	BIT(1)
#define  MDU_MODE_OBJ_OUT	BIT(2)
#define  MDU_MODE_EG_FIND	BIT(3)
#define  MDU_MODE_BG_UPDATE	BIT(4)
#define  MDU_MODE_FRAME_REF	BIT(5)	/* md_mod: 0 background, 1 frame reference */
#define  MDU_MODE_TIMEOUT_EN	BIT(6)
#define  MDU_MODE_WRLOCK	BIT(7)
#define  MDU_MODE_CLKGATE	BIT(8)

#define MDU_START		0x28
#define MDU_AXI_OUTSTD_NUM	0x2c

#define MDU_REF_YADDR		0x40
#define MDU_REF_YSTRIDE		0x44
#define MDU_CUR_YADDR		0x48
#define MDU_CUR_YSTRIDE		0x4c
#define MDU_MBSAD_ADDR		0x60
#define MDU_MBSAD_STRIDE	0x64
#define MDU_BACKGROUND_ADDR	0x70
#define MDU_BACKGROUND_STRIDE	0x74
#define MDU_OBJ_ADDR		0x78

#define MDU_BG_UP_WEIGHT	0x7c	/* [15:8] source weight, [7:0] log2 of the sum */
#define  MDU_WEIGHT_SUM_EXP	8	/* sum of weights 256 */
#define MDU_MBSAD_TH		0x80	/* [15:0] threshold per 4x4 block */
#define MDU_TIMEOUT		0x84
#define MDU_WND_SIZE		0x90	/* bit 0: 0 = 8x8, 1 = 16x16 */
#define MDU_MIN_OBJ_SIZE	0x94	/* [31:16] search timeout, [15:8] h, [7:0] w */
#define MDU_MAX_OBJ_CNT		0x98	/* [15:0] */

/* Result registers (first search, then the search based on the background) */
#define MDU_OBJ_CNT		0x9c	/* [31:16] index of the largest, [15:0] count */
#define MDU_MAX_OBJ_SIZE	0xa0
#define MDU_TOTAL_OBJ_SIZE	0xa4
#define MDU_MOVE_PIX_CNT	0xa8
#define MDU_OBJ_CNT1		0xac
#define MDU_MAX_OBJ_SIZE1	0xb0
#define MDU_TOTAL_OBJ_SIZE1	0xb4
#define MDU_MOVE_PIX_CNT1	0xb8

#endif /* HISI_MDU_REGS_H */
