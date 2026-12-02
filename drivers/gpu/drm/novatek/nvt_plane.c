/**
	NVT DRM module
	@file nvt_plane.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_plane_helper.h>
#include <drm/nvt_drm.h>

#include "nvt_drv.h"
#include "nvt_pip.h"

static const u32 nvt_formats[] = {
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_RGB565
};

static const u32 nvt_cursor_formats[] = {
	DRM_FORMAT_ARGB8888,
};

static struct drm_plane_state *
nvt_plane_duplicate_state(struct drm_plane *plane)
{
	struct nvt_plane_state *nvt_state;
	struct nvt_composer *composer;

	nvt_state = kzalloc(sizeof(*nvt_state), GFP_KERNEL);
	if (!nvt_state)
		return NULL;

	composer = kzalloc(sizeof(*composer), GFP_KERNEL);
	if (!composer) {
		DRM_DEBUG_KMS("Couldn't allocate composer\n");
		kfree(nvt_state);
		return NULL;
	}

	nvt_state->composer = composer;

	__drm_atomic_helper_plane_duplicate_state(plane,
							&nvt_state->base);
	//coverity[leaked_storage]: kfree(nvt_state) in nvt_plane_destroy_state()
	return &nvt_state->base;
}

static void nvt_plane_destroy_state(struct drm_plane *plane,
					struct drm_plane_state *old_state)
{
	struct nvt_plane_state *nvt_state = to_nvt_plane_state(old_state);
	struct drm_crtc *crtc = nvt_state->base.crtc;

	if (crtc && nvt_state->composer) {
		/* dropping the reference we acquired in
		 * nvt_primary_plane_update()
		 */
		if (drm_framebuffer_read_refcount(&nvt_state->composer->fb))
			drm_framebuffer_put(&nvt_state->composer->fb);
	}

	kfree(nvt_state->composer);
	nvt_state->composer = NULL;

	__drm_atomic_helper_plane_destroy_state(old_state);
	kfree(nvt_state);
}

static void nvt_plane_reset(struct drm_plane *plane)
{
	struct nvt_plane_state *nvt_state;

	if (plane->state)
		nvt_plane_destroy_state(plane, plane->state);

	nvt_state = kzalloc(sizeof(*nvt_state), GFP_KERNEL);
	if (!nvt_state) {
		DRM_ERROR("Cannot allocate nvt_plane_state\n");
		return;
	}

	plane->state = &nvt_state->base;
	plane->state->plane = plane;
	//coverity[leaked_storage]: kfree(nvt_state) in nvt_plane_destroy_state()
}

static const struct drm_plane_funcs nvt_plane_funcs = {
	.update_plane		= drm_atomic_helper_update_plane,
	.disable_plane		= drm_atomic_helper_disable_plane,
	.destroy		= drm_plane_cleanup,
	.reset			= nvt_plane_reset,
	.atomic_duplicate_state = nvt_plane_duplicate_state,
	.atomic_destroy_state	= nvt_plane_destroy_state,
};

static void nvt_plane_atomic_update(struct drm_plane *plane,
						struct drm_plane_state *old_state)
{
	struct nvt_plane_state *nvt_plane_state;
	struct drm_crtc *crtc;
	struct drm_framebuffer *fb;
	DRM_TO_HDAL_INFO drm_to_hdal_info = {0};
	struct drm_gem_object *gem_obj;
	struct nvt_gem_object *nvt_obj;

	if (plane->type != DRM_PLANE_TYPE_CURSOR)
		return;

	nvt_plane_state = to_nvt_plane_state(plane->state);
	if (!nvt_plane_state)
		return;

	crtc = nvt_plane_state->base.crtc;
	if (!crtc)
		return;

	if (!plane->state)
		return;

	fb = plane->state->fb;
	if (!fb)
		return;

	drm_to_hdal_info.dev_id = drm_crtc_index(crtc);
	drm_to_hdal_info.state = &nvt_plane_state->base;
	drm_to_hdal_info.hdal_osd_index = FB_CURSOR;
	drm_to_hdal_info.info_set_cursor.en = 1;

	if (!nvt_plane_state->base.fb)
		return;

	/* Get GEM object backing the framebuffer */
	gem_obj = drm_gem_fb_get_obj(nvt_plane_state->base.fb, 0);
	if (!gem_obj)
		return;

	nvt_obj = drm_gem_to_nvt_gem(gem_obj);
	switch (nvt_plane_state->base.fb->format->format) {
	case DRM_FORMAT_ARGB8888:
	case DRM_FORMAT_XRGB8888:
		drm_to_hdal_info.format = NVT_IDE_FB_FMT_ARGB8888;
		/* bpp=32, get the plane framebuffer address */
		drm_to_hdal_info.phyaddr = nvt_obj->dma_addr
			+ ((nvt_plane_state->base.src_w >> 16) * (nvt_plane_state->base.src_y >> 16)
			+ (nvt_plane_state->base.src_x >> 16)) * 4;
		drm_to_hdal_info.afbc_info.afbc_layout = 3;
		drm_to_hdal_info.afbc_info.afbc_split = 1;
		break;
	case DRM_FORMAT_NV12:
	case DRM_FORMAT_NV21:
		drm_to_hdal_info.format = NVT_IDE_FB_FMT_YUV420;
		drm_to_hdal_info.phyaddr = nvt_obj->dma_addr;
		break;
	default:
		 DRM_ERROR("Invalid pixel format\n");
		return;
	}

	/*
	 * If old_state->fb == NULL and new_state->fb != NULL,
	 * the hw cursor should be enabled.
	 */
	if (!old_state->fb && fb) {
		nvt_set_hdal_hwcursor(&drm_to_hdal_info);
	}
	else if (old_state->fb && fb) {
		/*
		* If old_state->fb != NULL and new_state->fb != NULL,
		* the hw cursor is already enabled, so only update its position
		*/
		if (plane->state && (old_state->crtc_x != plane->state->crtc_x ||
			old_state->crtc_y != plane->state->crtc_y)) {
			nvt_move_hdal_hwcursor(&drm_to_hdal_info);
		}
	}

}

static int nvt_plane_atomic_check(struct drm_plane *plane,
					struct drm_plane_state *state)
{
	struct drm_crtc_state *crtc_state;
	bool can_position = false;
	int ret;
	struct drm_plane_state *old_plane_state = drm_atomic_get_old_plane_state(state->state, plane);

	if (!state->fb || WARN_ON(!state->crtc))
		return 0;

	crtc_state = drm_atomic_get_crtc_state(state->state, state->crtc);
	if (IS_ERR(crtc_state))
		return PTR_ERR(crtc_state);

	if (plane->type == DRM_PLANE_TYPE_CURSOR)
		can_position = true;

	ret = drm_atomic_helper_check_plane_state(state, crtc_state,
							DRM_PLANE_HELPER_NO_SCALING,
							DRM_PLANE_HELPER_NO_SCALING,
							can_position, true);
	if (ret != 0)
		return ret;

	/* for now primary plane must be visible and full screen */
	if (!state->visible && !can_position)
		return -EINVAL;

	/*
	 * Z-order dynamic modification is not supported. If the user modifies
	 * the z-order that differs from the driver's setting, return -EINVAL.
	 */
	if (old_plane_state && old_plane_state->zpos != state->zpos) {
#if 0 // Change to 1 to enable log
		switch (plane->type) {
		case DRM_PLANE_TYPE_PRIMARY:
			DRM_DEBUG_DRIVER("Primary plane[name(%s),ID(%d)] zpos: old/new(%u/%u)\n",
						plane->name, plane->base.id, old_plane_state->zpos, state->zpos);
			break;
		case DRM_PLANE_TYPE_OVERLAY:
			DRM_DEBUG_DRIVER("Overlay plane[name(%s),ID(%d)] zpos: old/new(%u/%u)\n",
						plane->name, plane->base.id, old_plane_state->zpos, state->zpos);
			break;
		case DRM_PLANE_TYPE_CURSOR:
			DRM_DEBUG_DRIVER("Cursor plane[name(%s),ID(%d)] zpos: old/new(%u/%u)\n",
						plane->name, plane->base.id, old_plane_state->zpos, state->zpos);
			break;
		default:
			DRM_DEBUG_DRIVER("Unknown plane[name(%s),ID(%d)] zpos: old/new(%u/%u)\n",
						plane->name, plane->base.id, old_plane_state->zpos, state->zpos);
			break;
		}
#endif
		return -EINVAL;
	}

	return 0;
}

static void nvt_plane_atomic_disable(struct drm_plane *plane,
					struct drm_plane_state *old_state)
{
	struct drm_crtc *crtc;
	DRM_TO_HDAL_INFO drm_to_hdal_info = {0};

	if (plane->type != DRM_PLANE_TYPE_CURSOR)
		return;

	if (!old_state || !old_state->crtc)
		return;

	crtc = old_state->crtc;

	drm_to_hdal_info.dev_id = drm_crtc_index(crtc);
	drm_to_hdal_info.hdal_osd_index = FB_CURSOR;
	nvt_disable_hdal_hwcursor(&drm_to_hdal_info);
}

static const struct drm_plane_helper_funcs nvt_primary_helper_funcs = {
	.atomic_update		= nvt_plane_atomic_update,
	.atomic_check		= nvt_plane_atomic_check,
	.atomic_disable  = nvt_plane_atomic_disable,
};

struct nvt_plane *nvt_plane_init(struct nvt_device *nvtdev,
				  enum drm_plane_type type, int index)
{
	struct drm_device *dev = &nvtdev->drm;
	struct nvt_plane *plane;
	const struct drm_plane_helper_funcs *funcs;
	const u32 *formats;
	int ret, nformats;
	unsigned int zpos = 0;

	plane = drmm_kzalloc(dev, sizeof(*plane), GFP_KERNEL);
	if (!plane)
		return ERR_PTR(-ENOMEM);

	if (type == DRM_PLANE_TYPE_CURSOR) {
		formats = nvt_cursor_formats;
		nformats = ARRAY_SIZE(nvt_cursor_formats);
		funcs = &nvt_primary_helper_funcs;
	} else {
		formats = nvt_formats;
		nformats = ARRAY_SIZE(nvt_formats);
		funcs = &nvt_primary_helper_funcs;
	}

	ret = drm_universal_plane_init(dev, &plane->base, 1 << index,
									&nvt_plane_funcs,
									formats, nformats,
									NULL, type, NULL);
	if (ret) {
//		kfree(plane);
		return ERR_PTR(ret);
	}

	drm_plane_helper_add(&plane->base, funcs);

	drm_plane_create_rotation_property(&plane->base, DRM_MODE_ROTATE_0,
								DRM_MODE_ROTATE_MASK | DRM_MODE_REFLECT_MASK);

	if (type == DRM_PLANE_TYPE_PRIMARY) {
		zpos = 0;
	} else if (type == DRM_PLANE_TYPE_OVERLAY) {
		zpos = 1;
	} else {
		zpos = 255;
	}

	ret = drm_plane_create_zpos_property(&plane->base, zpos, 0, 255);
	if (ret) {
		DRM_ERROR("Failed to create zpos property\n");
	}

	return plane;
}
