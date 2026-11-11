/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * HiSilicon motion detection unit (MDU): user-space API.
 *
 * Copyright (C) 2026 Dylan Corrales
 */

#ifndef _UAPI_LINUX_HISI_MDU_H
#define _UAPI_LINUX_HISI_MDU_H

#include <linux/types.h>
#include <linux/v4l2-controls.h>

/*
 * Private controls. The base, V4L2_CID_USER_HISI_MDU_BASE, is a block of 16
 * control IDs in the user class (reserved in v4l2-controls.h).
 *
 * The controls can be set at any time. A picture is processed with the values
 * that are current when its processing starts, and the header of its result
 * describes exactly those values.
 */

/* menu: HISI_MDU_ALG_*, default frame reference */
#define V4L2_CID_HISI_MDU_ALGORITHM		(V4L2_CID_USER_HISI_MDU_BASE + 0)
/* menu: HISI_MDU_BLOCK_*, default 8x8 */
#define V4L2_CID_HISI_MDU_BLOCK_SIZE		(V4L2_CID_USER_HISI_MDU_BASE + 1)
/* menu: HISI_MDU_SAD_*, default 16 bit */
#define V4L2_CID_HISI_MDU_SAD_BITS		(V4L2_CID_USER_HISI_MDU_BASE + 2)
/* integer 1..255: weight of the new picture in the background update (/256) */
#define V4L2_CID_HISI_MDU_BG_WEIGHT		(V4L2_CID_USER_HISI_MDU_BASE + 3)
/* integer 1..128: capacity of the object list */
#define V4L2_CID_HISI_MDU_MAX_OBJECTS		(V4L2_CID_USER_HISI_MDU_BASE + 4)
/* integer 1..255: smallest reported object width, in 4x4 blocks */
#define V4L2_CID_HISI_MDU_MIN_OBJ_WIDTH		(V4L2_CID_USER_HISI_MDU_BASE + 5)
/* integer 1..255: smallest reported object height, in 4x4 blocks */
#define V4L2_CID_HISI_MDU_MIN_OBJ_HEIGHT	(V4L2_CID_USER_HISI_MDU_BASE + 6)

/* Menu indices (identical to the values of the hardware fields) */
enum hisi_mdu_algorithm {
	HISI_MDU_ALG_BACKGROUND = 0,
	HISI_MDU_ALG_FRAME_REF = 1,
};

enum hisi_mdu_block_size {
	HISI_MDU_BLOCK_8x8 = 0,
	HISI_MDU_BLOCK_16x16 = 1,
};

enum hisi_mdu_sad_bits {
	HISI_MDU_SAD_8BIT = 0,
	HISI_MDU_SAD_16BIT = 1,
};

/*
 * struct hisi_mdu_result.flags. BACKGROUND and SAD16 give the algorithm and
 * the SAD entry width the picture was processed with.
 */
#define HISI_MDU_FLAG_ERROR		(1U << 0) /* job failed, header only */
#define HISI_MDU_FLAG_FIRST		(1U << 1) /* first frame: reference = itself */
#define HISI_MDU_FLAG_BACKGROUND	(1U << 2) /* background algorithm was used */
#define HISI_MDU_FLAG_SAD16		(1U << 3) /* SAD entries are 16 bit */

#define HISI_MDU_RESULT_VERSION		1

/**
 * struct hisi_mdu_obj - one motion object (rectangle)
 * @left: left edge
 * @top: top edge
 * @right: right edge
 * @bottom: bottom edge
 *
 * Written by the hardware (little endian) and passed on unchanged. Measured on
 * a Hi3520D: pixels, right and bottom being the first pixel of the last 4x4
 * block of the object.
 */
struct hisi_mdu_obj {
	__u16 left;
	__u16 top;
	__u16 right;
	__u16 bottom;
};

/**
 * struct hisi_mdu_stats - statistics of one object search
 * @obj_count: number of objects found
 * @max_obj_index: index of the largest object
 * @max_obj_size: size of the largest object
 * @total_obj_size: sum of all object sizes
 * @move_pix_count: number of moving pixels in the picture
 */
struct hisi_mdu_stats {
	__u32 obj_count;
	__u32 max_obj_index;
	__u32 max_obj_size;
	__u32 total_obj_size;
	__u32 move_pix_count;
};

/**
 * struct hisi_mdu_result - header of one V4L2_META_FMT_HISI_MDU buffer
 * @version: HISI_MDU_RESULT_VERSION
 * @flags: HISI_MDU_FLAG_*
 * @status: raw MDU_INTSTAT of the job (bit 0 end of picture, bit 1 timeout,
 *	    bit 30 configuration error, bit 31 bus error)
 * @width: picture width in pixels
 * @height: picture height in pixels
 * @sad_cols: SAD map columns (entries per row)
 * @sad_rows: SAD map rows
 * @sad_stride: SAD map row stride in bytes
 * @sad_offset: byte offset of the SAD map from the start of the buffer
 * @obj_offset: byte offset of the object array from the start of the buffer
 * @obj_capacity: capacity of the object array in entries (the value of
 *		  V4L2_CID_HISI_MDU_MAX_OBJECTS the picture was processed with)
 * @frame_sequence: sequence number of the picture
 * @stats: first search (frame reference, or background algorithm pass 1)
 * @stats_bg: second search, based on the background (background algorithm
 *	      only)
 * @obj_valid: number of valid entries in the object array: stats.obj_count
 *	       with the frame reference algorithm, stats_bg.obj_count with the
 *	       background algorithm (the hardware stores only the objects of
 *	       the background search then; the first search yields statistics
 *	       only)
 * @reserved: zero; may get a meaning in a later version
 *
 * The buffer holds this header, the object array (obj_valid entries are
 * valid, never more than obj_capacity) and the SAD map (sad_rows rows of
 * sad_stride bytes, each row sad_cols little endian 8 or 16 bit entries).
 * The layout fields describe the parameters the picture was processed with,
 * not the current values of the controls. Bytes of the buffer outside the
 * header, the valid object entries and the sad_cols entries of each SAD row
 * are unspecified.
 *
 * With HISI_MDU_FLAG_ERROR the buffer holds the header only (the payload is
 * the size of this structure, the statistics and obj_valid are zero) and the
 * buffer is returned with V4L2_BUF_FLAG_ERROR; status gives the cause, zero
 * meaning that the hardware did not answer in time or could not be powered.
 */
struct hisi_mdu_result {
	__u32 version;
	__u32 flags;
	__u32 status;
	__u32 width;
	__u32 height;
	__u32 sad_cols;
	__u32 sad_rows;
	__u32 sad_stride;
	__u32 sad_offset;
	__u32 obj_offset;
	__u32 obj_capacity;
	__u32 frame_sequence;
	struct hisi_mdu_stats stats;
	struct hisi_mdu_stats stats_bg;
	__u32 obj_valid;
	__u32 reserved;
};

#endif /* _UAPI_LINUX_HISI_MDU_H */
