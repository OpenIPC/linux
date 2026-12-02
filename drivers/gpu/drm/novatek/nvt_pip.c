/**
	NVT DRM module
	@file nvt_pip.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/version.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/kthread.h>
#include <linux/device.h>
#include <linux/kernel.h>
#include <linux/fb.h>
#include <linux/uaccess.h>
#include <linux/soc/nvt/nvtmem.h>
#include <asm/io.h>
#include <asm/uaccess.h>
#include <asm/atomic.h>
//#include <asm/linux/soc/nvt-types.h>
#include <linux/miscdevice.h>
#include <linux/platform_device.h>
#include <linux/soc/nvt/fmem.h>

#include <drm/drm_modes.h>
#include <drm/nvt_drm.h>
#include <drm/drm_edid.h>
#include <drm/drm_print.h>
#include "nvt_pip.h"
#include "nvt_drv.h"

#ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE
static int ide_device_open = 0;
#endif

long (*hdal_flow_callback)(enum hdal_kflow_type, void *arg) = NULL;

/**
 * nvt_drm_disp_mode_to_kdrv_vddo_hdmi - Change the DRM resolution to HDAL resolution.
 * @adjusted_mode: The DRM display mode to be adjusted.
 * @dst: The destination for the adjusted resolution.
 * @connector_index: Connector index
 */
int nvt_drm_disp_mode_to_kdrv_vddo_hdmi(struct drm_display_mode *adjusted_mode, unsigned int *dst, unsigned int connector_index)
{
	KDRV_VDDO_HDMI kdrv_dst = VDDO_HDMI_1920X1080P60;
	u16 hdisplay = 0;
	u16 vdisplay = 0;
	int vrefresh = 0;
	int ret = 0;
	unsigned int resolution_key = 0;

	if (!adjusted_mode || !dst) {
		DRM_ERROR("%s: adjusted_mode or dst is NULL\n", __func__);
		return -EINVAL;
	}

	hdisplay = adjusted_mode->hdisplay;
	vdisplay = adjusted_mode->vdisplay;
	vrefresh = drm_mode_vrefresh(adjusted_mode);

	resolution_key = (hdisplay << 16) | vdisplay;
	switch (resolution_key) {
	case (1920 << 16) | 1080:
		switch (vrefresh) {
			case 24:
				kdrv_dst = VDDO_HDMI_1920X1080P24;
				break;
			case 25:
				kdrv_dst = VDDO_HDMI_1920X1080P25;
				break;
			case 30:
				kdrv_dst = VDDO_HDMI_1920X1080P30;
				break;
			case 50:
				kdrv_dst = VDDO_HDMI_1920X1080P50;
				break;
			default:
				kdrv_dst = VDDO_HDMI_1920X1080P60;
				break;
		}
		break;

	case (1280 << 16) | 720:
		switch (vrefresh) {
			case 24:
				kdrv_dst = VDDO_HDMI_1280X720P24;
				break;
			case 25:
				kdrv_dst = VDDO_HDMI_1280X720P25;
				break;
			case 30:
				kdrv_dst = VDDO_HDMI_1280X720P30;
				break;
			case 50:
				kdrv_dst = VDDO_HDMI_1280X720P50;
				break;
			case 100:
				kdrv_dst = VDDO_HDMI_1280X720P100;
				break;
			case 120:
				kdrv_dst = VDDO_HDMI_1280X720P120;
				break;
			default:
				kdrv_dst = VDDO_HDMI_1280X720P60;
				break;
		}
		break;

	case (720 << 16) | 480:
		switch (vrefresh) {
			case 120:
				kdrv_dst = VDDO_HDMI_720X480P120;
				break;
			case 240:
				kdrv_dst = VDDO_HDMI_720X480P240;
				break;
			default:
				kdrv_dst = VDDO_HDMI_720X480P60;
				break;
		}
		break;

	case (1440 << 16) | 900:
		kdrv_dst = VDDO_HDMI_1440X900P60;
		break;

	case (1680 << 16) | 1050:
		kdrv_dst = VDDO_HDMI_1680X1050P60;
		break;

	case (1920 << 16) | 1200:
		switch (vrefresh) {
			case 75:
				kdrv_dst = VDDO_HDMI_1920X1200P75;
				break;
			case 59:
				kdrv_dst = VDDO_HDMI_1920X1200P59;
				break;
			default:
				kdrv_dst = VDDO_HDMI_1920X1200P60;
				break;
		}
		break;

	case (3840 << 16) | 2160:
		switch (vrefresh) {
			case 24:
				kdrv_dst = VDDO_HDMI_3840X2160P24;
				break;
			case 25:
				kdrv_dst = VDDO_HDMI_3840X2160P25;
				break;
			case 30:
				kdrv_dst = VDDO_HDMI_3840X2160P30;
				break;
			case 50:
				if (connector_index == VDDO_HDMI_1) {
					kdrv_dst = VDDO_HDMI_3840X2160P50;
				} else if (connector_index == VDDO_HDMI_2) {
					DRM_INFO("HDMI_2 does not support 3840x2160@50");
					ret = -2;
				} else {
					ret = -2;
				}
				break;
			case 60:
				if (connector_index == VDDO_HDMI_1) {
					kdrv_dst = VDDO_HDMI_3840X2160P60;
				} else if (connector_index == VDDO_HDMI_2) {
					DRM_INFO("HDMI_2 does not support 3840x2160@60");
					ret = -2;
				} else {
					ret = -2;
				}
				break;
			default:
				kdrv_dst = VDDO_HDMI_3840X2160P30;
				ret = -1;
				break;
		}
		break;

	case (4096 << 16) | 2160:
		switch (vrefresh) {
			case 24:
				kdrv_dst = VDDO_HDMI_4096X2160P24;
				break;
			case 25:
				kdrv_dst = VDDO_HDMI_4096X2160P25;
				break;
			case 30:
				kdrv_dst = VDDO_HDMI_4096X2160P30;
				break;
			case 50:
				if (connector_index == VDDO_HDMI_1) {
					kdrv_dst = VDDO_HDMI_4096X2160P50;
				} else if (connector_index == VDDO_HDMI_2) {
					DRM_INFO("HDMI_2 does not support 4096x2160@50");
					ret = -2;
				} else {
					ret = -2;
				}
				break;
			case 60:
				if (connector_index == VDDO_HDMI_1) {
					kdrv_dst = VDDO_HDMI_4096X2160P60;
				} else if (connector_index == VDDO_HDMI_2) {
					DRM_INFO("HDMI_2 does not support 4096x2160@60");
					ret = -2;
				} else {
					ret = -2;
				}
				break;
			default:
				kdrv_dst = VDDO_HDMI_4096X2160P30;
				ret = -1;
				break;
		}
		break;

	case (1024 << 16) | 768:
		switch (vrefresh) {
			case 70:
				kdrv_dst = VDDO_HDMI_1024X768P70;
				break;
			case 75:
				kdrv_dst = VDDO_HDMI_1024X768P75;
				break;
			default:
				kdrv_dst = VDDO_HDMI_1024X768P60;
				break;
		}
		break;

	case (1280 << 16) | 1024:
		switch (vrefresh) {
			case 75:
				kdrv_dst = VDDO_HDMI_1280X1024P75;
				break;
			default:
				kdrv_dst = VDDO_HDMI_1280X1024P60;
				break;
		}
		break;

	case (1600 << 16) | 1200:
		kdrv_dst = VDDO_HDMI_1600X1200P60;
		break;

	case (2560 << 16) | 1440:
		switch (vrefresh) {
			case 30:
				kdrv_dst = VDDO_HDMI_2560X1440P30;
				break;
			default:
				kdrv_dst = VDDO_HDMI_2560X1440P60;
				break;
		}
		break;

	case (640 << 16) | 480:
		switch (vrefresh) {
			case 75:
				kdrv_dst = VDDO_HDMI_640X480P75;
				break;
			case 72:
				kdrv_dst = VDDO_HDMI_640X480P72;
				break;
			default:
				kdrv_dst = VDDO_HDMI_640X480P60;
				break;
		}
		break;

	case (1400 << 16) | 1050:
			kdrv_dst = VDDO_HDMI_1400X1050P60;
			break;

	case (720 << 16) | 240:
			kdrv_dst = VDDO_HDMI_720X240P60;
			break;

	case (800 << 16) | 600:
		switch (vrefresh) {
			case 56:
				kdrv_dst = VDDO_HDMI_800X600P56;
				break;
			case 72:
				kdrv_dst = VDDO_HDMI_800X600P72;
				break;
			case 75:
				kdrv_dst = VDDO_HDMI_800X600P75;
				break;
			default:
				kdrv_dst = VDDO_HDMI_800X600P60;
				break;
		}
		break;

	case (1440 << 16) | 240:
			kdrv_dst = VDDO_HDMI_1440X240P60;
			break;

	case (1440 << 16) | 480:
			kdrv_dst = VDDO_HDMI_1440X480P60;
			break;

	case (720 << 16) | 576:
		switch (vrefresh) {
			case 100:
				kdrv_dst = VDDO_HDMI_720X576P100;
				break;
			case 200:
				kdrv_dst = VDDO_HDMI_720X576P200;
				break;
			default:
				kdrv_dst = VDDO_HDMI_720X576P50;
				break;
		}
		break;

	case (720 << 16) | 288:
			kdrv_dst = VDDO_HDMI_720X288P50;
			break;

	case (1440 << 16) | 288:
			kdrv_dst = VDDO_HDMI_1440X288P50;
			break;

	case (1440 << 16) | 576:
			kdrv_dst = VDDO_HDMI_1440X576P50;
			break;

	case (1680 << 16) | 720:
			kdrv_dst = VDDO_HDMI_1680X720P60;
			break;
/*
	case (7680 << 16) | 4320:
		switch (vrefresh) {
			case 24:
				kdrv_dst = VDDO_HDMI_7680X4320P24;
				break;
			case 25:
				kdrv_dst = VDDO_HDMI_7680X4320P25;
				break;
			default:
				kdrv_dst = VDDO_HDMI_7680X4320P30;
				break;
		}
		break;
*/
	case (1280 << 16) | 800:
		kdrv_dst = VDDO_HDMI_1280X800P60;
		break;

	case (1920 << 16) | 720:
		kdrv_dst = VDDO_HDMI_1920X720P60;
		break;

	case (1600 << 16) | 900:
		kdrv_dst = VDDO_HDMI_1600X900P60;
		break;

	default:
		kdrv_dst = VDDO_HDMI_1920X1080P60;
		ret = -1;
		break;
	}
	DRM_DEBUG_DRIVER("kdrv_dst(0x%x)(%dx%d@%d)connector_index(%u)\n", kdrv_dst, hdisplay, vdisplay, vrefresh, connector_index);

	*dst = kdrv_dst;
	return ret;
}
#ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE

void nvt_drm_set_kflow_lcd_hdmi_id(int drm_dev_id, unsigned int *dev_id, unsigned int *hdmi_devid)
{
	if (!dev_id || !hdmi_devid) {
		DRM_ERROR("%s: NULL pointer in dev_id or hdmi_devid\n", __func__);
		return;
	}

	switch (drm_dev_id) {
	case 0:
		*dev_id = LCD_1ST_ID;
		*hdmi_devid = VDDO_HDMI_1;
		break;
	case 1:
		*dev_id = LCD_2ND_ID;
		*hdmi_devid = VDDO_HDMI_2;
		break;
/*
	case 2:
		*dev_id = LCD_3RD_ID;
		*hdmi_devid = VDDO_HDMI_3;
		break;
*/
	default:
		DRM_INFO("Unknown CRTC index (%d), switch to (LCD1 + HDMI1)\n", drm_dev_id);
		*dev_id = LCD_1ST_ID;
		*hdmi_devid = VDDO_HDMI_1;
		break;
	}
}

/**
 * nvt_init_kflow - Initialize HDAL output display control.
 * @drm_to_hdal_info: Information structure for DRM to HDAL conversion.
 */
void nvt_init_kflow(DRM_TO_HDAL_INFO *drm_to_hdal_info)
{
	int ret = 0;
	struct drm_plane_state *state;
	struct drm_display_mode *adjusted_mode;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	unsigned int video_id = VDDO_HDMI_1920X1080P60; /* VDDO_HDMI_1920X1080P60 = 16 */
	HDAL_IDE_INIT_INFO init_info;
	HDAL_IDE_OPEN_IDE_DEV ide_dev;
	uintptr_t y_addr;
	uintptr_t cbcr_addr;
	unsigned int size = 0;
	u16 hdisplay;
	u16 vdisplay;
	HDAL_IDE_FB1_INFO fb_addr;

	if (!drm_to_hdal_info) {
		DRM_ERROR("%s: drm_to_hdal_info is NULL\n", __func__);
		return;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return;
	}

	state = drm_to_hdal_info->state;
	adjusted_mode = drm_to_hdal_info->adjusted_mode;
	if (!state || !adjusted_mode) {
		DRM_ERROR("%s: state or adjusted_mode is NULL\n", __func__);
		return;
	}

	nvt_drm_set_kflow_lcd_hdmi_id(drm_to_hdal_info->dev_id, &dev_id, &hdmi_devid);

	ret = nvt_drm_disp_mode_to_kdrv_vddo_hdmi(adjusted_mode, &video_id, hdmi_devid);
	if (ret == -1) {
		DRM_INFO("Display mode does not support %dx%d@%d, FORCE 1920X1080P60\n",
						adjusted_mode->hdisplay, adjusted_mode->vdisplay,
						drm_mode_vrefresh(adjusted_mode));
	}

	memset(&init_info, 0, sizeof(init_info));
	init_info.dev_id = dev_id;
	init_info.video_id = video_id;
	ret = hdal_flow_callback(NVT_SET_INIT_INFO, &init_info);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_SET_INIT_INFO fail\n", __func__);
	}

	memset(&ide_dev, 0, sizeof(ide_dev));
	ide_dev.dev_id      = dev_id;
	ide_dev.hdmi_typeid = video_id;
	ide_dev.device_type = VDDO_DEV_HDMI;
	ide_dev.fb_fmt[0]   = NVT_IDE_FB_FMT_YUV420;     // YUV Plane
	ide_dev.fb_fmt[1]   = drm_to_hdal_info->format;  // OSD1
	ide_dev.fb_fmt[2]   = drm_to_hdal_info->format;  // OSD2
	ide_dev.hdmi_devid  = hdmi_devid;

	DRM_DEBUG_DRIVER("Enable HDAL dev_id(%d), hdmi_devid(%d)\n", dev_id, hdmi_devid);

	if (!(ide_device_open & BIT(dev_id))) {
		ret = hdal_flow_callback(NVT_IDE_SET_OPENDEV, &ide_dev);
		if (ret < 0) {
			DRM_ERROR("%s: NVT_IDE_SET_OPENDEV fail\n", __func__);
		}
		ide_device_open |= BIT(dev_id);
	}
	DRM_DEBUG_DRIVER("HDAL ide_device_open(0x%x)\n", ide_device_open);

	if (!drm_to_hdal_info->phyaddr) {
		DRM_ERROR("%s: drm_to_hdal_info->phyaddr is NULL\n", __func__);
		return;
	}
	if (drm_to_hdal_info->hdal_osd_index >= FB_MAX_ID) {
		DRM_ERROR("%s: hdal_osd_index(%d) is out of range\n",
					__func__, drm_to_hdal_info->hdal_osd_index);
		return;
	}

	y_addr = (uintptr_t) drm_to_hdal_info->phyaddr;
	cbcr_addr = y_addr;
	hdisplay = adjusted_mode->hdisplay;
	vdisplay = adjusted_mode->vdisplay;
	switch (drm_to_hdal_info->format) {
	case NVT_IDE_FB_FMT_ARGB8888:
	case NVT_IDE_FB_FMT_XRGB8888:
		cbcr_addr = y_addr;
		break;
	case NVT_IDE_FB_FMT_YUV420:
		/* Picture Size : 720x480_420_yuv.yuv */
		/* Y component size of YUV 420 */
		size = CALC_FMT_SIZE_YUV420_SP_Y(hdisplay, vdisplay);
		cbcr_addr = y_addr + size;
		break;
	default:
		DRM_INFO("%s: Unknown framebuffer format (%d), use y_addr as cbcr_addr\n",
							__func__, drm_to_hdal_info->format);
		break;
	}

	memset(&fb_addr, 0, sizeof(fb_addr));
	fb_addr.dev_id    = dev_id;
	fb_addr.fb_id     = drm_to_hdal_info->hdal_osd_index;
	fb_addr.enable    = 1;
	fb_addr.width     = (state->src_w >> 16);
	fb_addr.height    = (state->src_h >> 16);
	fb_addr.fmt       = drm_to_hdal_info->format;
	fb_addr.y_addr    = y_addr;
	fb_addr.cbcr_addr = cbcr_addr;

	if (fb_addr.fb_id < FB_CURSOR)
		ret = hdal_flow_callback(NVT_IDE_UPDATE_FB1_INFO, &fb_addr);
	if (ret < 0 && fb_addr.fb_id < FB_CURSOR) {
		DRM_ERROR("%s: NVT_IDE_UPDATE_FB1_INFO fail\n", __func__);
	}
}

/**
 * nvt_uninit_kflow - Shut down the LCD device.
 */
void nvt_uninit_kflow(DRM_TO_HDAL_INFO *drm_to_hdal_info)
{
	int ret = 0;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	HDAL_IDE_OPEN_IDE_DEV ide_dev;

	if (!drm_to_hdal_info) {
		DRM_ERROR("%s: drm_to_hdal_info is NULL\n", __func__);
		return;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return;
	}

	nvt_drm_set_kflow_lcd_hdmi_id(drm_to_hdal_info->dev_id, &dev_id, &hdmi_devid);
	DRM_DEBUG_DRIVER("Disable CRTC[%d]\n", dev_id);

	memset(&ide_dev, 0, sizeof(ide_dev));
	ide_dev.dev_id = dev_id;
	ret = hdal_flow_callback(NVT_IDE_SET_CLOSEDEV, &ide_dev);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_SET_CLOSEDEV fail\n", __func__);
	}
	ide_device_open &= ~BIT(dev_id);
}

void nvt_disable_hdal_hwcursor(DRM_TO_HDAL_INFO *drm_to_hdal_info)
{
	int ret = 0;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	HDAL_IDE_SET_CURSOR_INFO info_set_cursor;

	if (!drm_to_hdal_info) {
		DRM_ERROR("%s: drm_to_hdal_info is NULL\n", __func__);
		return;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return;
	}

	nvt_drm_set_kflow_lcd_hdmi_id(drm_to_hdal_info->dev_id, &dev_id, &hdmi_devid);

	memset(&info_set_cursor, 0, sizeof(info_set_cursor));
	info_set_cursor.dev_id = dev_id;
	info_set_cursor.en = 0;

	DRM_DEBUG_DRIVER("Disable CRTC[%d] HW Cursor\n", info_set_cursor.dev_id);

	ret = hdal_flow_callback(NVT_IDE_SET_CURSOR_INFO, &info_set_cursor);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_SET_CURSOR_INFO fail\n", __func__);
	}
}

void nvt_set_hdal_hwcursor(DRM_TO_HDAL_INFO *drm_to_hdal_info)
{
	int ret = 0;
	struct drm_plane_state *state;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	HDAL_IDE_SET_CURSOR_INFO info_set_cursor;

	if (!drm_to_hdal_info) {
		DRM_ERROR("%s: drm_to_hdal_info is NULL\n", __func__);
		return;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return;
	}

	state = drm_to_hdal_info->state;
	if (!state) {
		DRM_ERROR("%s: drm_to_hdal_info->state is NULL\n", __func__);
		return;
	}

	if (!drm_to_hdal_info->phyaddr) {
		DRM_ERROR("%s: phyaddr is NULL\n", __func__);
		return;
	}

	nvt_drm_set_kflow_lcd_hdmi_id(drm_to_hdal_info->dev_id, &dev_id, &hdmi_devid);

	memset(&info_set_cursor, 0, sizeof(info_set_cursor));
	info_set_cursor.dev_id     = dev_id;
	info_set_cursor.en         = drm_to_hdal_info->info_set_cursor.en;
	info_set_cursor.cursor_x   = (state->crtc_x < 0) ? 0 : state->crtc_x;
	info_set_cursor.cursor_y   = (state->crtc_y < 0) ? 0 : state->crtc_y;
	info_set_cursor.cursor_w   = state->crtc_w;
	info_set_cursor.cursor_h   = state->crtc_h;
	info_set_cursor.cursor_buf = (uintptr_t)drm_to_hdal_info->phyaddr;
	info_set_cursor.cursor_fmt = (drm_to_hdal_info->format == NVT_IDE_FB_FMT_ARGB8888) ? 1 : 0;
	/* ccursor_fmt = 0: ARGB1555, 1:ARGB8888 */

	DRM_DEBUG_DRIVER("Set CRTC[%d] HW Cursor for HDAL, en(%d),PA(0x%llx),cursor_fmt(%d),crtc_x=%d,crtc_y=%d,crtc_w=%d,crtc_h=%d \n",
				info_set_cursor.dev_id, info_set_cursor.en,
				drm_to_hdal_info->phyaddr, info_set_cursor.cursor_fmt,
				info_set_cursor.cursor_x, info_set_cursor.cursor_y,
				info_set_cursor.cursor_w, info_set_cursor.cursor_h);

	ret = hdal_flow_callback(NVT_IDE_SET_CURSOR_INFO, &info_set_cursor);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_SET_CURSOR_INFO fail\n", __func__);
	}
}

void nvt_move_hdal_hwcursor(DRM_TO_HDAL_INFO *drm_to_hdal_info)
{
	int ret = 0;
	struct drm_plane_state *state;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	HDAL_IDE_MOVE_CURSOR info_move_cursor;

	if (!drm_to_hdal_info) {
		DRM_ERROR("%s: drm_to_hdal_info is NULL\n", __func__);
		return;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return;
	}

	state = drm_to_hdal_info->state;
	if (!state) {
		DRM_ERROR("%s: drm_to_hdal_info->state is NULL\n", __func__);
		return;
	}

	nvt_drm_set_kflow_lcd_hdmi_id(drm_to_hdal_info->dev_id, &dev_id, &hdmi_devid);

	memset(&info_move_cursor, 0, sizeof(info_move_cursor));
	info_move_cursor.dev_id   = dev_id;
	info_move_cursor.en       = drm_to_hdal_info->info_set_cursor.en;
	info_move_cursor.cursor_x = (state->crtc_x < 0) ? 0 : state->crtc_x;
	info_move_cursor.cursor_y = (state->crtc_y < 0) ? 0 : state->crtc_y;

	DRM_DEBUG_DRIVER("Move CRTC[%d] HW Cursor for HDAL, en(%d),crtc_x=%d,crtc_y=%d \n",
				info_move_cursor.dev_id, info_move_cursor.en,
				info_move_cursor.cursor_x, info_move_cursor.cursor_y);

	ret = hdal_flow_callback(NVT_IDE_MOVE_CURSOR, &info_move_cursor);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_MOVE_CURSOR fail\n", __func__);
	}
}

/**
 * nvt_get_hdmi_edid - Retrieve the EDID information.
 * @edid: The structure to store the retrieved EDID.
 */
int nvt_get_hdmi_edid(struct drm_connector *connector, struct edid *edid)
{
	int ret = 0;
	unsigned int connector_index = 0;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	HDAL_IDE_OPEN_IDE_DEV ide_dev;
	int edid_length = 128;
	unsigned char *p_edid_data = NULL;
	HDAL_IDE_EDID_DATA temp_edid;

	if (!connector) {
		DRM_ERROR("%s: connector is NULL\n", __func__);
		return -ENODEV;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return -ENODEV;
	}

	if (!edid) {
		DRM_ERROR("%s: edid is NULL\n", __func__);
		return -EINVAL;
	}

	connector_index = drm_connector_index(connector);
	DRM_DEBUG_DRIVER("Retrieve the EDID through current connector[%d] \n", connector_index);

	nvt_drm_set_kflow_lcd_hdmi_id(connector_index, &dev_id, &hdmi_devid);

	memset(&ide_dev, 0, sizeof(ide_dev));
	ide_dev.dev_id      = dev_id;                 /* LCD controller index */
	ide_dev.hdmi_typeid = VDDO_HDMI_1920X1080P60; /* VDDO_HDMI_1920X1080P60 = 16 */
	ide_dev.device_type = VDDO_DEV_HDMI;          /* VDDO_DEV_HDMI = 2 */
	ide_dev.hdmi_devid  = hdmi_devid;
	/*
	 * Format setting is not required for GET EDID.
	 * This is set only to suppress log messages in hdal isf_vdoout_drm.c.
	 */
	ide_dev.fb_fmt[0]   = NVT_IDE_FB_FMT_YUV420;    /* YUV Plane */
	ide_dev.fb_fmt[1]   = NVT_IDE_FB_FMT_ARGB8888;  /* OSD1 */
	ide_dev.fb_fmt[2]   = NVT_IDE_FB_FMT_ARGB8888;  /* OSD2 */

	ret = hdal_flow_callback(NVT_IDE_SET_OPENDEV, &ide_dev);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_SET_OPENDEV fail\n", __func__);
		return -1;
	}

	memset(&temp_edid, 0, sizeof(temp_edid));
	temp_edid.dev_id        = dev_id;
	temp_edid.video_id_len  = 32;
	temp_edid.edid_data_len = 2 * edid_length;

	ret = hdal_flow_callback(NVT_GET_HDMI_EDID, &temp_edid);
	if (ret < 0) {
		DRM_ERROR("%s: Get edid error\n", __func__);
		return -1;
	}

	p_edid_data = temp_edid.p_edid_data;

	/* Fill the EDID raw data to struct edid *edid */
	if (p_edid_data) {
		memcpy(edid, p_edid_data, (2 * edid_length));
	}

	ret = hdal_flow_callback(NVT_IDE_SET_CLOSEDEV, &ide_dev);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_SET_CLOSEDEV fail\n", __func__);
		return -1;
	}

	return 0;
}

/**
 * nvt_get_hdmi_status - Retrieve the current HDMI connection status.
 *
 * This function checks if the HDAL is ready and retrieves the HDMI
 * connection status for the specified device and HDMI engine.
 *
 * Return: The status of the HDMI connection (0 for disconnected, 1 for connected)
 */
int nvt_get_hdmi_status(struct drm_connector *connector)
{
	int ret = 0;
	unsigned int connector_index = 0;
	unsigned int dev_id = 0;
	unsigned int hdmi_devid = 0;
	HDAL_IDE_HDMI_STS hdmi_sts;

	if (!connector) {
		DRM_ERROR("%s: connector is NULL\n", __func__);
		return -ENODEV;
	}

	if (!hdal_flow_callback) {
		DRM_ERROR("%s: hdal_flow_callback not registered\n", __func__);
		return -ENODEV;
	}

	connector_index = drm_connector_index(connector);

	nvt_drm_set_kflow_lcd_hdmi_id(connector_index, &dev_id, &hdmi_devid);

	memset(&hdmi_sts, 0, sizeof(hdmi_sts));
	hdmi_sts.dev_id     = dev_id;
	hdmi_sts.hdmi_devid = hdmi_devid;

	ret = hdal_flow_callback(NVT_IDE_GET_HDMI_STS, &hdmi_sts);
	if (ret < 0) {
		DRM_ERROR("%s: NVT_IDE_GET_HDMI_STS fails\n", __func__);
	}
	DRM_DEBUG_DRIVER("Current connector[%d] connection status(%d)(From HDAL)\n",
							connector_index, hdmi_sts.status);

	/* kdrv HDMI status: 1 = connected, 0 = disconnected. */
	return hdmi_sts.status;
}

#else  /* #ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE */

void nvt_init_kflow(DRM_TO_HDAL_INFO *drm_to_hdal_info) {}
void nvt_uninit_kflow(DRM_TO_HDAL_INFO *drm_to_hdal_info) {}
void nvt_disable_hdal_hwcursor(DRM_TO_HDAL_INFO *drm_to_hdal_info) {}
void nvt_set_hdal_hwcursor(DRM_TO_HDAL_INFO *drm_to_hdal_info) {}
void nvt_move_hdal_hwcursor(DRM_TO_HDAL_INFO *drm_to_hdal_info) {}
int nvt_get_hdmi_edid(struct drm_connector *connector, struct edid *edid)
{
	DRM_ERROR("%s: config DRM_NOVATEK_HDAL_ENABLE is n, so NVT_DRM_HDAL_EDID should be set to 0 or 1 only.\n", __func__);
	return -1;
}
int nvt_get_hdmi_status(struct drm_connector *connector)
{
	DRM_ERROR("%s: config DRM_NOVATEK_HDAL_ENABLE is n, so NVT_DRM_HDAL_HPD should be set to 0 only.\n", __func__);
	return -1;
}

#endif  /* #ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE */

#if IS_ENABLED(CONFIG_DRM_NOVATEK)
/**
 * nvt_drm_register_cb - Register a callback function for HDAL.
 * @cb: The callback function to be registered.
 */
int nvt_drm_register_cb(long (*cb)(enum hdal_kflow_type, void *arg))
{
	hdal_flow_callback = cb;
	return 0;
}
EXPORT_SYMBOL(nvt_drm_register_cb);
#endif