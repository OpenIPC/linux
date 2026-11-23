/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon VGS video graphics system: register and node layout
 *
 * Copyright (c) 2026 Dylan Corrales <deathcamel58@gmail.com>
 *
 * No data sheet has a register table for the VGS. The layout comes from the
 * vendor kernel module of the Hi3536D V100 (hi3536dv100_vgs.ko and the scale
 * coefficient provider hi3536dv100_sys.ko): its node builder was run under an
 * emulator and its inputs were swept one at a time, which gives the node words
 * below (offsets, values and formulas), see docs/drivers/vgs-design.md of the
 * project notes. The first run on a Hi3536D (board run 1, 2026-11-23: all
 * kit jobs at the register level, then through this driver) confirmed the
 * node image, the job protocol and the scale tables. What the run left open is
 * tagged "UNVERIFIED" with an item number; everything else carries the
 * observation that settled it:
 *
 *   V1  scale coefficient tables: the engine reads the four tables from the
 *       physical addresses in node words 0x200..0x20c (board: confirmed); 17
 *       phases, phase order, direction and tap order (confirmed: one
 *       dimensional scalings are bit exact against a triangle cut at the
 *       taps); the vertical chroma table is built for the chroma line ratio
 *       (confirmed). The filter shape is this driver's own. Open: how the
 *       engine rounds the sample position to the 1/32 phase (one
 *       dimensional scalings match the model bit for bit, two dimensional
 *       ones reach 42 to 75 dB)
 *   V2  MISC_CTRL2 bit 7 (vgs_bootram_mode, reset value 1: seen as 0x30c0 at
 *       a Linux boot) and PERI_CRG38 bits 3:2 (reserved, read 0 at a Linux
 *       boot): the vendor enable path clears both, so does the driver, and
 *       reads both back (confirmed to stick); every job of the board run ran
 *       with both clear. Open: whether the block fails when they are set
 *   V3  OUTSTANDING: reset value 0x00006466; 0x03006411 (the vendor module
 *       init value, programmed by the driver, every job of the board run ran
 *       with it) and 0x6411 (the vendor resume value) both write and read
 *       back. Open: what the bits do and whether 0x6411 works
 *   V4  interrupt status: 0x01 = done (confirmed), NODE_ID 0 / 1 (the id of
 *       the last node, confirmed). The error bits 0x02 / 0x04 / 0x80 were
 *       never raised: the engine validates nothing, a bad node stalls it
 *       without an interrupt, and only the watchdog and a reset recover it
 *       (a reset pulse did on the board). Mask 0x87 on the last node only, so
 *       an error on an earlier node is only seen by the watchdog
 *   V6  rotation: 90 / 270 degrees are two nodes (luma pass, chroma pass; 90
 *       is clockwise: confirmed), 180 degrees is one 1:1 node with 0x68 bits
 *       5:4 set and works with 4:2:2 and with a 4:2:2 to 4:2:0 conversion
 *       (confirmed; the vendor check that refuses them is software). Open: 90 /
 *       270 degrees with 4:2:2 (the driver keeps the vendor's 4:2:0 limit),
 *       crop with rotation (not combined), the two flip bits separately
 *   V8  size and scale ratio limits: 32 x 32 .. 2048 x 4096 ran exact; the
 *       hardware is looser (16 x 16 and 2050 x 2 completed) but a 1 x 1 node
 *       or a ratio far beyond the tables stalls the engine, so the driver
 *       keeps the vendor's limits (15x down, 16x up, even sizes, strides
 *       that are a multiple of 4; the driver aligns them to 16). Open: the
 *       exact 15x / 16x ratios have only run on the host
 *   V14 the scaler is corner aligned: output sample o reads the input at o x
 *       ratio. The node words 0x344 / 0x348 / 0x354 (zero in every vendor
 *       job of an unsplit picture; the two first look like a luma start
 *       position and its half) might move the start phase; the driver leaves
 *       them zero as the vendor does. Open: what they do
 *
 * Settled by the run, no longer tagged: V5 (nodes linked through 0x2fc, first
 * node through NEXT_NODE and START, read back at once), V7 (the chroma plane
 * is opaque interleaved pairs: NV12 / NV21 and NV16 / NV61 give identical
 * bytes for the same input, input and output have the same order), V9 (chroma
 * address offset of a crop, 4:2:0 and 4:2:2), V10 (cache coherency: buffers
 * are synchronized by vb2, nodes and tables are coherent DMA memory; 29 jobs
 * identical with DMA_API_DEBUG), V11 (INT_CLEAR with all ones clears
 * INT_STATUS), V12 (job time-out: 7.3 ms for 1080p, 28 ms for 2048 x 4096),
 * V13 (see V1).
 */
#ifndef HISI_VGS_REGS_H
#define HISI_VGS_REGS_H

#include <linux/bits.h>

/* MMIO registers (window 0x13100000, 64 KiB) */
#define VGS_NODE_ID		0x0f4	/* read: id of the node being processed */
#define VGS_NEXT_NODE		0x2fc	/* write: DMA address of the first node, read back */
#define VGS_START		0x300	/* write 1: start the list */
#define VGS_INT_STATUS		0x304	/* low byte: 0x01 done, 0x02 / 0x04 / 0x80 errors */
#define VGS_INT_CLEAR		0x308	/* write all ones: clears INT_STATUS (board run 1) */
#define VGS_OUTSTANDING		0x314	/* bus configuration, meaning unknown (V3) */

#define VGS_INT_DONE		BIT(0)
#define VGS_INT_ERR_1		BIT(1)
#define VGS_INT_ERR_2		BIT(2)
#define VGS_INT_ERR_7		BIT(7)
#define VGS_INT_CAUSES		(VGS_INT_DONE | VGS_INT_ERR_1 | VGS_INT_ERR_2 | VGS_INT_ERR_7)

#define VGS_OUTSTANDING_VAL	0x03006411	/* UNVERIFIED V3: the reset value is 0x6466 */
#define VGS_START_GO		1

/*
 * MISC_CTRL2 fact the driver programs and checks (V2: the effect of leaving it
 * set is unobserved). The gate and the reset of the block are PERI_CRG38 bits 1
 * and 0, handled by the CRG clock and reset providers; the reserved bits 3:2 of
 * that register are cleared by the CRG driver.
 */
#define VGS_MISC_CTRL2		0x008
#define VGS_MISC_BOOTRAM	BIT(7)	/* 1 = the VGS RAM is the boot RAM (reset value) */
#define VGS_MISC_WQOS		0x078	/* MISC_CTRL30: DDR write priorities, VGS in bits 19:16 */
#define VGS_MISC_RQOS		0x084	/* MISC_CTRL33: DDR read priorities, VGS in bits 19:16 */
#define VGS_MISC_QOS_MASK	GENMASK(19, 16)

/* Node image (DDR): 0x670 bytes, 16 byte aligned; offset = register offset */
#define VGS_NODE_SIZE		0x670
#define VGS_NODE_ALIGN		16
#define VGS_NODE_MAX		2	/* luma and chroma pass of a 90 / 270 degree rotation */

#define VGS_N_MODE		0x000	/* 0x80000008 + rotation bits */
#define VGS_N_MODE_BASE		0x80000008
#define VGS_N_MODE_ROT_LUMA	BIT(11)
#define VGS_N_MODE_ROT_CHROMA	BIT(12)
#define VGS_N_MODE_ROT_270	BIT(21)
#define VGS_N_MODE_ROT		BIT(22)
#define VGS_N_SCALER		0x008	/* 8 on scale nodes, 0 on rotation nodes */
#define VGS_N_FMT		0x004	/* out 4:2:2 << 12 | in 4:2:2 << 16 */
#define VGS_N_FMT_OUT_422	BIT(12)
#define VGS_N_FMT_IN_422	BIT(16)
#define VGS_N_IN_SIZE		0x00c	/* (h - 1) << 16 | (w - 1) of the cropped input */
#define VGS_N_IN_MODE		0x020	/* 0x20; bit 0 compressed, bit 6 TILE64 (unused) */
#define VGS_N_IN_MODE_BASE	0x20
#define VGS_N_IN_Y		0x02c
#define VGS_N_IN_C		0x030
#define VGS_N_IN_STRIDE		0x034	/* stride_c << 16 | stride_y */
#define VGS_N_FLIP		0x068	/* bits 5:4 set for a 180 degree turn */
#define VGS_N_FLIP_180		(BIT(4) | BIT(5))
#define VGS_N_OUT_SIZE		0x070	/* (h - 1) << 16 | (w - 1) of the output */
#define VGS_N_OUT_Y		0x074
#define VGS_N_OUT_C		0x078
#define VGS_N_OUT_STRIDE	0x07c
#define VGS_N_ID		0x0f4
#define VGS_N_MASK		0x0fc	/* 0x87 on the last node, else 0 */
#define VGS_N_MASK_LAST		0x87
#define VGS_N_ENABLE		0x1d4	/* 0x80000000 */
#define VGS_N_COEF		0x200	/* four table addresses, 4 bytes apart */
#define VGS_N_BLK0		0x240	/* node address + 0x340 */
#define VGS_N_BLK1		0x244	/* node address + 0x5a0 */
#define VGS_N_BLK2		0x248	/* node address + 0x380 */
#define VGS_N_BLK3		0x24c	/* node address + 0x620 */
#define VGS_N_BLK4		0x260	/* node address + 0x420 */
#define VGS_N_BLK5		0x270	/* node address + 0x520 */
#define VGS_N_NEXT		0x2fc	/* DMA address of the next node, 0 ends the list */
#define VGS_N_HSTEP		0x340	/* 0x07000000 | hfilter << 30 | floor(in_w << 20 / out_w) */
#define VGS_N_HSTEP_FILT	(BIT(30) | BIT(31))
#define VGS_N_HSTEP_BASE	0x07000000
#define VGS_N_SCL_FLAGS		0x34c	/* 0x41a80000 + v filter (31), 4:2:0 in (19) / out (21) */
#define VGS_N_SCL_VFILT		BIT(31)
#define VGS_N_SCL_IN_420	BIT(19)
#define VGS_N_SCL_OUT_420	BIT(21)
#define VGS_N_SCL_BASE		(BIT(30) | BIT(24) | BIT(23))
#define VGS_N_VSTEP		0x350	/* floor(in_h << 12 / out_h) */
#define VGS_N_SCL_OUT_SIZE	0x358	/* same as 0x070 */
#define VGS_N_SCL_IN_SIZE	0x35c	/* same as 0x00c */
#define VGS_N_IN_W3A		0x628	/* in_w << 16 */
#define VGS_N_IN_H3A		0x62c	/* in_h << 16 */
#define VGS_N_IN_W3B		0x654
#define VGS_N_IN_H3B		0x658

/* Scale coefficient tables (V1) */
#define VGS_COEF_PHASES		17	/* phase p = position p / 32 of the output sample */
#define VGS_COEF_TAPS_HLUMA	6
#define VGS_COEF_TAPS_OTHER	4
#define VGS_COEF_ONE		512	/* unity gain: 10 bit two's complement taps, 16 bit lanes */
#define VGS_COEF_SLOT		0x100	/* bytes per table */
#define VGS_COEF_TABLES		4	/* h luma, v luma, h chroma, v chroma */

#endif /* HISI_VGS_REGS_H */
