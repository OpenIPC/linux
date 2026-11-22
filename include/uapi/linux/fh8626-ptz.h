/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * Fullhan FH8626 pan/tilt stepper driver (fh8626-ptz) private V4L2 controls.
 *
 * The standard camera controls carry the motion itself:
 *   V4L2_CID_PAN_ABSOLUTE / V4L2_CID_TILT_ABSOLUTE   position, whole cycles
 *                                                    over [0, range]; the
 *                                                    default value is the
 *                                                    board's default position
 *   V4L2_CID_PAN_RELATIVE / V4L2_CID_TILT_RELATIVE   displacement, cycles
 *   V4L2_CID_PAN_SPEED / V4L2_CID_TILT_SPEED         signed continuous rate in
 *                                                    phase transitions per
 *                                                    second; 0 stops the axis
 *   V4L2_CID_PAN_RESET / V4L2_CID_TILT_RESET         run the board's reference
 *                                                    (homing) sequence
 * Positive pan is to the right, positive tilt is up.
 */
#ifndef _UAPI_LINUX_FH8626_PTZ_H
#define _UAPI_LINUX_FH8626_PTZ_H

#include <linux/v4l2-controls.h>

/* 16 controls, next to the fh8626 ISP block at V4L2_CID_USER_BASE + 0x10f0 */
#define V4L2_CID_FH8626_PTZ_BASE (V4L2_CID_USER_BASE + 0x10d0)

/*
 * Reference state of one axis, read-only menu:
 *   0 unknown  - not referenced since probe, a limit change or a rebase
 *   1 homing   - reference sequence running
 *   2 trusted  - reference sequence completed; positions are meaningful
 *   3 fault    - reference sequence interrupted
 * With "require-homing" in the device tree, motion commands other than a
 * reset or a zero speed fail with EBUSY unless the axis is trusted.
 */
#define V4L2_CID_FH8626_PTZ_PAN_REFERENCE (V4L2_CID_FH8626_PTZ_BASE + 0)
#define V4L2_CID_FH8626_PTZ_TILT_REFERENCE (V4L2_CID_FH8626_PTZ_BASE + 1)

enum v4l2_fh8626_ptz_reference {
	V4L2_FH8626_PTZ_REF_UNKNOWN	= 0,
	V4L2_FH8626_PTZ_REF_HOMING	= 1,
	V4L2_FH8626_PTZ_REF_TRUSTED	= 2,
	V4L2_FH8626_PTZ_REF_FAULT	= 3,
};

/* Read-only bitmask of moving axes */
#define V4L2_CID_FH8626_PTZ_MOVING (V4L2_CID_FH8626_PTZ_BASE + 2)
#define V4L2_FH8626_PTZ_MOVING_PAN		(1 << 0)
#define V4L2_FH8626_PTZ_MOVING_TILT		(1 << 1)

/* Rate of absolute and relative moves, transitions per second */
#define V4L2_CID_FH8626_PTZ_POSITION_RATE (V4L2_CID_FH8626_PTZ_BASE + 3)

/* Read-only lower bound of relative and continuous tilt/pan, in cycles */
#define V4L2_CID_FH8626_PTZ_PAN_SOFT_MIN (V4L2_CID_FH8626_PTZ_BASE + 4)
#define V4L2_CID_FH8626_PTZ_TILT_SOFT_MIN (V4L2_CID_FH8626_PTZ_BASE + 5)

#endif /* _UAPI_LINUX_FH8626_PTZ_H */
