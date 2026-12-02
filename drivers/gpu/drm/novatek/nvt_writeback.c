/**
	NVT DRM module
	@file nvt_writeback.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include "nvt_drv.h"
#include <drm/drm_fourcc.h>
#include <drm/drm_writeback.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>

static const u32 nvt_wb_formats[] = {
	DRM_FORMAT_XRGB8888,
};

static const struct drm_connector_funcs nvt_wb_connector_funcs = {
	.fill_modes = drm_helper_probe_single_connector_modes,
	.destroy = drm_connector_cleanup,
	.reset = drm_atomic_helper_connector_reset,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_connector_destroy_state,
};

static int nvt_wb_encoder_atomic_check(struct drm_encoder *encoder,
					struct drm_crtc_state *crtc_state,
					struct drm_connector_state *conn_state)
{
	struct drm_framebuffer *fb;
	const struct drm_display_mode *mode = &crtc_state->mode;

	if (!conn_state->writeback_job || !conn_state->writeback_job->fb)
		return 0;

	fb = conn_state->writeback_job->fb;
	if (fb->width != mode->hdisplay || fb->height != mode->vdisplay) {
		DRM_DEBUG_KMS("Invalid framebuffer size %ux%u\n",
			      fb->width, fb->height);
		return -EINVAL;
	}

	if (fb->format->format != nvt_wb_formats[0]) {
		struct drm_format_name_buf format_name;

		DRM_DEBUG_KMS("Invalid pixel format %s\n",
					drm_get_format_name(fb->format->format,
						&format_name));
		return -EINVAL;
	}

	return 0;
}

static const struct drm_encoder_helper_funcs nvt_wb_encoder_helper_funcs = {
	.atomic_check = nvt_wb_encoder_atomic_check,
};

static int nvt_wb_connector_get_modes(struct drm_connector *connector)
{
	struct drm_device *dev = connector->dev;

	return drm_add_modes_noedid(connector, dev->mode_config.max_width,
					dev->mode_config.max_height);
}

static int nvt_wb_prepare_job(struct drm_writeback_connector *wb_connector,
				struct drm_writeback_job *job)
{
	struct nvt_gem_object *nvt_obj;
	struct drm_gem_object *gem_obj;
	int ret;

	if (!job->fb)
		return 0;

	gem_obj = drm_gem_fb_get_obj(job->fb, 0);
	ret = nvt_gem_vmap(gem_obj);
	if (ret) {
		DRM_ERROR("vmap failed: %d\n", ret);
		return ret;
	}

	nvt_obj = drm_gem_to_nvt_gem(gem_obj);
	job->priv = nvt_obj->vaddr;

	return 0;
}

static void nvt_wb_cleanup_job(struct drm_writeback_connector *connector,
				struct drm_writeback_job *job)
{
	struct drm_gem_object *gem_obj;
//	struct nvt_device *nvtdev;
	struct nvt_crtc *nvt_crtc = wb_to_nvt_crtc(connector);

	if (!job->fb)
		return;

	gem_obj = drm_gem_fb_get_obj(job->fb, 0);
	nvt_gem_vunmap(gem_obj);

//	nvtdev = drm_device_to_nvt_device(gem_obj->dev);
//	nvt_set_composer(&nvtdev->output, false);
	nvt_set_composer(nvt_crtc, false);
}

static void nvt_wb_atomic_commit(struct drm_connector *conn,
					struct drm_connector_state *state)
{
	struct nvt_device *nvtdev = drm_device_to_nvt_device(conn->dev);
	struct nvt_output_wb *output = &nvtdev->output_wb;
	struct drm_writeback_connector *wb_conn = &output->wb_connector;
	struct drm_connector_state *conn_state = wb_conn->base.state;
	struct nvt_crtc *nvt_crtc = wb_to_nvt_crtc(wb_conn);
	struct nvt_crtc_state *crtc_state = nvt_crtc->composer_state;

	if (!conn_state){
		DRM_ERROR("wb_conn->base.state is NULL!\n");
		return;
	}

	if (!conn_state->writeback_job){
		DRM_ERROR("conn_state->writeback_job is NULL!\n");
		return;
	}

	nvt_set_composer(nvt_crtc, true);

	spin_lock_irq(&nvt_crtc->composer_lock);
	crtc_state->active_writeback = conn_state->writeback_job->priv;
	crtc_state->wb_pending = true;
	spin_unlock_irq(&nvt_crtc->composer_lock);
	drm_writeback_queue_job(wb_conn, state);
}

static const struct drm_connector_helper_funcs nvt_wb_conn_helper_funcs = {
	.get_modes = nvt_wb_connector_get_modes,
	.prepare_writeback_job = nvt_wb_prepare_job,
	.cleanup_writeback_job = nvt_wb_cleanup_job,
	.atomic_commit = nvt_wb_atomic_commit,
};

int nvt_enable_writeback_connector(struct nvt_device *nvtdev)
{
	struct drm_writeback_connector *wb = &nvtdev->output_wb.wb_connector;

	nvtdev->output_wb.wb_connector.encoder.possible_crtcs = 1;
	drm_connector_helper_add(&wb->base, &nvt_wb_conn_helper_funcs);

	return drm_writeback_connector_init(&nvtdev->drm, wb,
						&nvt_wb_connector_funcs,
						&nvt_wb_encoder_helper_funcs,
						nvt_wb_formats,
						ARRAY_SIZE(nvt_wb_formats));
}
