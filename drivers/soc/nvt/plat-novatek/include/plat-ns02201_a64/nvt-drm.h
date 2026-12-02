/*
	Structure definition for NVT DRM.
	This file will setup drm parameters
	@file       nvt-drm.h
	Copyright   Novatek Microelectronics Corp. 2025.  All rights reserved
	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/
#ifndef __NVT_SOC_DRM_H
#define __NVT_SOC_DRM_H

/*
 * XRES_MAX, YRES_MAX, XRES_MIN, and YRES_MIN will be set in
 * the struct drm_mode_config within the nvt_modeset_init() function.
 * @XRES_MIN(= min_width): minimum fb pixel width on this device
 * @YRES_MIN(= min_height): minimum fb pixel height on this device
 * @XRES_MAX(= max_width): maximum fb pixel width on this device
 * @YRES_MAX(= max_height): maximum fb pixel height on this device
 *
 */
#define XRES_MIN       64
#define YRES_MIN       64

#define XRES_MAX       4096
#define YRES_MAX       2160

#define CURSOR_WIDTH   128
#define CURSOR_HEIGHT  128

/* @NUM_OVERLAY_PLANES: the number of DRM_PLANE_TYPE_OVERLAY planes. */
#define NUM_OVERLAY_PLANES 1

/* @NVT_LUT_SIZE(= gamma_size): size of the gamma table */
#define NVT_LUT_SIZE 256

#endif /* __NVT_SOC_DRM_H */
