/**
	NVT DRM module
	@file nvt_drv.h

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#ifndef _DRM_NVT_DRV_H_
#define _DRM_NVT_DRV_H_

#include <linux/hrtimer.h>

#include <drm/drm.h>
#include <drm/drm_gem.h>
#include <drm/drm_encoder.h>
#include <drm/drm_writeback.h>
#include <drm/drm_managed.h>

#define DRIVER_NAME	"nvt-drm"
#define DRIVER_DESC	"Novatek DRM"
#define DRIVER_DATE	"20250918"
#define DRIVER_MAJOR	1
#define DRIVER_MINOR	0
#define DRIVER_VERSION "1.00.007"
#define PIP_CURRENT_VERSION "1.00.001"
#define MAX_COMPARE_LENGTH 8


#ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE

/* HDMI Hotplug function */
#define NVT_DRM_HDAL_HPD		1

/* HDMI Get EDID function */
#define NVT_DRM_HDAL_EDID		2 /* 0:No EDID, 1:Built-in EDID, 2:Real EDID */

/* HDAL KDRV Vsync interrupt */
#define NVT_DRM_HDAL_VSYNC		1

#else  /* #ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE */

#define NVT_DRM_HDAL_HPD		0
#define NVT_DRM_HDAL_EDID		0
#define NVT_DRM_HDAL_VSYNC		0

#endif  /* #ifdef CONFIG_DRM_NOVATEK_HDAL_ENABLE */


/* Define the number of CRTCs */
#define NUM_CRTCS 		2  // 2

/* Define the number of Connectors */
#define NUM_OUTPUTS		2  // 2

extern struct platform_driver nvt_crtc_driver;
extern struct platform_driver nvt_output_driver;

struct nvt_drm_vsync_work_data {
	struct work_struct drm_workq;
	unsigned int crtc_index;
	unsigned int condition;
	unsigned int exit_flag;
	struct drm_crtc *crtc;
	struct drm_crtc_state *crtc_state;
};

struct nvt_crtc_data {
	const char *name;
};

struct nvt_pv_data {
	struct nvt_crtc_data	base;
	unsigned int encoder_types[3];
};

/*
extern bool enable_cursor;
extern bool enable_overlay;
*/

/**
 * nvt_plane_state - Driver specific plane state
 * @base: base plane state
 * @composer: data required for composing computation
 */
struct nvt_plane_state {
	struct drm_plane_state base;
	struct nvt_composer *composer;
};

struct nvt_plane {
	struct drm_plane base;
};

struct nvt_crtc {
	struct drm_crtc base;
	struct platform_device *pdev;
	const struct nvt_crtc_data *data;
	void __iomem *regs;
	struct hrtimer vblank_hrtimer;
	ktime_t period_ns;
	struct drm_pending_vblank_event *event;
	/* ordered wq for composer_work */
	struct workqueue_struct *composer_workq;
	/* protects concurrent access to composer */
	spinlock_t lock;

	/* protected by @lock */
	bool composer_enabled;
	struct nvt_crtc_state *composer_state;

	spinlock_t composer_lock;

	struct drm_writeback_connector writeback;
};

struct nvt_encoder {
	struct drm_encoder base;
	unsigned int type;
	unsigned int crtc_index;
};

#define to_nvt_encoder(_encoder)				\
	container_of(_encoder, struct nvt_encoder, base)

#define wb_to_nvt_crtc(c)	container_of(c, struct nvt_crtc, writeback)

struct nvt_composer {
	struct drm_framebuffer fb;
	struct drm_rect src, dst;
	unsigned int offset;
	unsigned int pitch;
	unsigned int cpp;
};

/**
 * nvt_crtc_state - Driver specific CRTC state
 * @base: base CRTC state
 * @composer_work: work struct to compose and add CRC entries
 * @n_frame_start: start frame number for computed CRC
 * @n_frame_end: end frame number for computed CRC
 */
struct nvt_crtc_state {
	struct drm_crtc_state base;
	struct work_struct composer_work;

	int num_active_planes;
	/* stack of active planes for crc computation, should be in z order */
	struct nvt_plane_state **active_planes;
	void *active_writeback;

	/* below four are protected by nvt_output.composer_lock */
	bool crc_pending;
	bool wb_pending;
	u64 frame_start;
	u64 frame_end;
};

struct nvt_output {
	struct nvt_encoder encoder;
	struct drm_connector connector;
};

struct nvt_output_wb {
	struct drm_encoder encoder;
	struct drm_writeback_connector wb_connector;
};

struct nvt_config {
	bool writeback;
	bool cursor;
	bool overlay;
	unsigned int overlay_plane_num;
	/* only set when instantiated */
	struct nvt_device *dev;
};

struct nvt_device {
	struct drm_device drm;
	struct platform_device *platform;
	struct nvt_crtc *nvt_crtc[NUM_CRTCS];
	struct nvt_output output[NUM_OUTPUTS];
	struct nvt_output_wb output_wb;
	const struct nvt_config *config;
};

struct nvt_gem_object {
	struct drm_gem_object gem;
	struct mutex pages_lock; /* Page lock used in page fault handler */
	struct page **pages;
	unsigned int vmap_count;
	dma_addr_t dma_addr;
	void *vaddr;
	struct sg_table *sgt;
	u64 size;
};

#define drm_crtc_to_nvt_output(target) \
	container_of(target, struct nvt_output, crtc)

#define drm_device_to_nvt_device(target) \
	container_of(target, struct nvt_device, drm)

#define drm_gem_to_nvt_gem(target)\
	container_of(target, struct nvt_gem_object, gem)

#define to_nvt_crtc_state(target)\
	container_of(target, struct nvt_crtc_state, base)

#define to_nvt_plane_state(target)\
	container_of(target, struct nvt_plane_state, base)

#define to_nvt_crtc(_crtc)					\
	container_of(_crtc, struct nvt_crtc, base)

static inline const struct nvt_crtc_data *
nvt_crtc_to_nvt_crtc_data(const struct nvt_crtc *crtc)
{
	return crtc->data;
}

static inline const struct nvt_pv_data *
nvt_crtc_to_nvt_pv_data(const struct nvt_crtc *crtc)
{
	const struct nvt_crtc_data *data = nvt_crtc_to_nvt_crtc_data(crtc);

	return container_of(data, struct nvt_pv_data, base);
}

/* CRTC */
int nvt_crtc_init(struct drm_device *dev, struct drm_crtc *crtc,
			struct drm_plane *primary, struct drm_plane *cursor, const struct nvt_crtc_data *data);

int nvt_output_init(struct nvt_device *nvtdev, int index);

struct nvt_plane *nvt_plane_init(struct nvt_device *nvtdev,
					enum drm_plane_type type, int index);

/* Gem stuff */
vm_fault_t nvt_gem_fault(struct vm_fault *vmf);

int nvt_dumb_create(struct drm_file *file, struct drm_device *dev,
				struct drm_mode_create_dumb *args);

void nvt_gem_free_object(struct drm_gem_object *obj);

int nvt_gem_vmap(struct drm_gem_object *obj);

void nvt_gem_vunmap(struct drm_gem_object *obj);

/* Prime */
struct drm_gem_object *
nvt_prime_import_sg_table(struct drm_device *dev,
				struct dma_buf_attachment *attach,
				struct sg_table *sg);

/* CRC Support */
const char *const *nvt_get_crc_sources(struct drm_crtc *crtc,
					size_t *count);
int nvt_set_crc_source(struct drm_crtc *crtc, const char *src_name);
int nvt_verify_crc_source(struct drm_crtc *crtc, const char *source_name,
			   size_t *values_cnt);

/* Composer Support */
void nvt_composer_worker(struct work_struct *work);
void nvt_set_composer(struct nvt_crtc *out, bool enabled);

/* Writeback */
int nvt_enable_writeback_connector(struct nvt_device *nvtdev);

#endif /* _DRM_NVT_DRV_H_ */
