/**
	NVT DRM module
	@file nvt_drm.h

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#ifndef _NVT_DRM_H_
#define _NVT_DRM_H_

#include <linux/types.h>


/**************************************************
 *
 * Beflow enum and struct are copied from kflow_videoout_ioctl.h
 * @ code/hdal/drivers/k_flow/include/kflow_videoout/kflow_videoout_ioctl.h
 *
 **************************************************/

/*
 * NVT HDAL kflow case for DRM
 *
 * The enum hdal_kflow_type is copied from IOCTL_xxx in kflow_videoout_ioctl.h.
 * This is where the cases that DRM will call HDAL are stored.
 *
 */
enum hdal_kflow_type {
	NVT_SET_INIT_INFO,
	NVT_IDE_GET_DEF_HDMIID,
	NVT_IDE_SET_OPENDEV,
	NVT_IDE_INIT_LCDVG,
	NVT_IDE_UPDATE_FBADDR,
	NVT_IDE_UPDATE_FB1_INFO,
	NVT_IDE_GET_FB_DIM,
	NVT_GET_HDMI_EDID,
	NVT_IDE_GET_HDMI_STS,
	NVT_IDE_SET_CURSOR_INFO,
	NVT_IDE_MOVE_CURSOR,
	NVT_IDE_UNINIT_LCDVG,
	NVT_IDE_SET_CLOSEDEV,
	NVT_IDE_UPDATE_FBADDR_EN
};


/*
 * These color formats belonging to HDAL are copied from kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef enum {
	NVT_IDE_FB_FMT_UNKNOWN         = 0x00,
	NVT_IDE_FB_FMT_YUV420          = 0x10,
	NVT_IDE_FB_FMT_YUV420_YCC      = 0x14,
	NVT_IDE_FB_FMT_ARGB1555        = 0x16,
	NVT_IDE_FB_FMT_YUV422          = 0x22,
	NVT_IDE_FB_FMT_ARGB8888        = 0x23,
	NVT_IDE_FB_FMT_XRGB8888        = 0x24,
	NVT_IDE_FB_FMT_RLD_ARGB1555    = 0x63,
	NVT_IDE_FB_FMT_RLD_ARGB8888    = 0x64,
	NVT_IDE_FB_FMT_AFBC_ARGB8888   = 0x123,
	NVT_IDE_FB_FMT_AFBC_ARGB1555   = 0x116,
	NVT_IDE_FB_FMT_AFBC_ARGB4444   = 0x117,
	NVT_IDE_FB_FMT_AFBC_RGB565     = 0x111,
	NVT_IDE_FB_FMT_DUMMY           = 0x10000000,
} HDAL_IDE_FB_FMT;

/*
 * This struct is copied from IDE_INIT_INFO in kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef struct {
	unsigned int dev_id;
	unsigned int video_id;
	struct {
		unsigned int max_w;
		unsigned int max_h;
		unsigned int fps;
	} plane[3];
} HDAL_IDE_INIT_INFO;

/*
 * This struct is copied from IDE_OPEN_IDE_DEV in kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef struct {
	u32 device_type;  /* 0: HDMI */
	u32 dev_id;
	u32 hdmi_typeid;
	u32 hdmi_vid;
	u32 hdmi_aid;
	u32 hdmi_devid;
	HDAL_IDE_FB_FMT fb_fmt[3];
} HDAL_IDE_OPEN_IDE_DEV;

/*
 * This struct is copied from IDE_INIT_LCDVG in kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef struct {
	u32 dev_id;
	u32 init;
} HDAL_IDE_INIT_LCDVG;

/*
 * This struct is copied from IDE_AFBC_INFO in kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef struct {
	uintptr_t afbc_addr;        /* physical base address */
	unsigned int layer;
	unsigned int afbc_on;
	unsigned int afbc_wid;
	unsigned int afbc_hei;
	unsigned int afbc_format;//source pic format 0:RGB565 1:ARGB1555 3: ARGB8888
	unsigned int dev_id;
	unsigned int afbc_layout;
	unsigned int afbc_split;
	unsigned int afbc_trans;
} HDAL_IDE_AFBC_INFO;

/*
 * This struct is copied from IDE_FB1_INFO in kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef struct _HDAL_IDE_FB1_INFO {
	uintptr_t y_addr;
	uintptr_t cbcr_addr;
	unsigned int y_size;
	unsigned int cbcr_size;
	unsigned int dev_id;
	unsigned int fb_id;
	unsigned int enable;
	unsigned int width;
	unsigned int height;
	HDAL_IDE_FB_FMT fmt;
	HDAL_IDE_AFBC_INFO afbc_info;
} HDAL_IDE_FB1_INFO;

/*
 * This struct is copied from IDE_EDID_DATA in kflow_videoout_ioctl.h.
 * It will be applied to HDAL kflow through pip_module_drm().
 *
 */
typedef struct {
	unsigned int p_video_id[32];       /* supported EDID buffer,user should allocate buffer. */
	unsigned int video_id_len;         /* in:number of p_video_id,out:Number of video formats supported. */
	unsigned char p_edid_data[256];    /* EDID data buffer ,user should allocate buffer. */
	unsigned int edid_data_len;        /* in:number of p_edid_data,out:Number of valid edid data. */
	unsigned int interface_id;         /* in:from dts interface id */
	unsigned int dev_id;               /* lcd devid */
} HDAL_IDE_EDID_DATA;

typedef struct {
	u32 dev_id;
	u32 hdmi_devid;
	u32 status;
} HDAL_IDE_HDMI_STS;

typedef struct _HDAL_IDE_SET_CURSOR_INFO {
	unsigned int dev_id;
	unsigned int en;
	unsigned int cursor_x;       /* cursor x */
	unsigned int cursor_y;       /* cursor y */
	unsigned int cursor_w;       /* cursor w */
	unsigned int cursor_h;       /* cursor h */
	uintptr_t      cursor_buf;   /* cursor image buf */
	unsigned int cursor_fmt;     /* cursor fmt. 0: ARGB1555, 1:ARGB8888 */
} HDAL_IDE_SET_CURSOR_INFO;

typedef struct _HDAL_IDE_MOVE_CURSOR {
	unsigned int dev_id;
	unsigned int en;
	unsigned int cursor_x;       /* cursor x */
	unsigned int cursor_y;       /* cursor y */
} HDAL_IDE_MOVE_CURSOR;

typedef struct {
	dma_addr_t phyaddr;
	HDAL_IDE_FB_FMT format;
	struct drm_display_mode *adjusted_mode;
	struct drm_plane_state *state;
	int hdal_osd_index;        /* Display layer index */
	unsigned int dev_id;       /* LCD controller index */
	unsigned int hdmi_devid;   /* HDMI index */
	HDAL_IDE_SET_CURSOR_INFO info_set_cursor;
	HDAL_IDE_AFBC_INFO afbc_info;
} DRM_TO_HDAL_INFO;

/**
 * enum nvt_drm_notifier_hdal - DRM notifier types for HDAL
 * @NVT_DRM_NOTIFIER_KFLOW_SIGNAL: Signal for KFLOW event
 * @NVT_DRM_NOTIFIER_KDRV_SIGNAL: Signal for KDRV event
 */
typedef enum {
	NVT_DRM_NOTIFIER_KFLOW_SIGNAL = 0,
	NVT_DRM_NOTIFIER_KDRV_SIGNAL = 1
} nvt_drm_notifier_hdal_t;


/**************************************************
 *
 * The function nvt_drm_register_cb() is a callback registration function used in pip.c.
 * @ code/hdal/drivers/k_flow/source/kflow_videoout/ide/pip.c
 * HDAL registers a callback function for NVT DRM using nvt_drm_register_cb() - pip_module_drm().
 * DRM will call HDAL Kflow through pip_module_drm().
 *
 **************************************************/
#if IS_ENABLED(CONFIG_DRM_NOVATEK)

int nvt_drm_register_cb(long (*cb)(enum hdal_kflow_type, void *arg));
void nvt_hdal_vsync_intr(unsigned int, unsigned int);
void nvt_drm_hdal_pip_version(const char *);
extern struct blocking_notifier_head nvt_drm_notifier_chain;
#define NVT_CALL_DRM_NOTIFIER_CHAIN(event, ptr) \
		blocking_notifier_call_chain(&nvt_drm_notifier_chain, event, ptr)

#else

static inline int nvt_drm_register_cb(long (*cb)(enum hdal_kflow_type, void *arg)) {
	return 0;
}
static inline void nvt_hdal_vsync_intr(unsigned int dev, unsigned int sta) {}
static inline void nvt_drm_hdal_pip_version(const char *version) {}
#define NVT_CALL_DRM_NOTIFIER_CHAIN(event, ptr) ((void)0)

#endif

#endif /* _NVT_DRM_H_ */
