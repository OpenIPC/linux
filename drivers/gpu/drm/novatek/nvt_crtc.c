/**
	NVT DRM module
	@file nvt_crtc.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/of.h>
#include <linux/of_device.h>

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_vblank.h>

#include <plat/nvt-drm.h>

#include "nvt_drv.h"

#if (NVT_DRM_HDAL_VSYNC == 0)
static enum hrtimer_restart nvt_vblank_simulate(struct hrtimer *timer)
{
	struct nvt_crtc *nvt_crtc = container_of(timer, struct nvt_crtc,
						  vblank_hrtimer);
	struct drm_crtc *crtc = &nvt_crtc->base;
	struct nvt_crtc_state *state;
	u64 ret_overrun;
	bool ret;

	ret_overrun = hrtimer_forward_now(&nvt_crtc->vblank_hrtimer,
					  nvt_crtc->period_ns);
	if (ret_overrun != 1)
		pr_warn("%s: vblank timer overrun\n", __func__);

	spin_lock(&nvt_crtc->lock);
	ret = drm_crtc_handle_vblank(crtc);
	if (!ret)
		DRM_ERROR("nvt failure on handling vblank");

	state = nvt_crtc->composer_state;
	spin_unlock(&nvt_crtc->lock);

	if (state && nvt_crtc->composer_enabled) {
		u64 frame = drm_crtc_accurate_vblank_count(crtc);

		/* update frame_start only if a queued nvt_composer_worker()
		 * has read the data
		 */
		spin_lock(&nvt_crtc->composer_lock);
		if (!state->crc_pending)
			state->frame_start = frame;
		else
			DRM_DEBUG_DRIVER("crc worker falling behind, frame_start: %llu, frame_end: %llu\n",
					 state->frame_start, frame);
		state->frame_end = frame;
		state->crc_pending = true;
		spin_unlock(&nvt_crtc->composer_lock);

		ret = queue_work(nvt_crtc->composer_workq, &state->composer_work);
		if (!ret)
			DRM_DEBUG_DRIVER("Composer worker already queued\n");
	}

	return HRTIMER_RESTART;
}

static int nvt_enable_vblank(struct drm_crtc *crtc)
{
	struct drm_device *dev = crtc->dev;
	unsigned int pipe = drm_crtc_index(crtc);
	struct drm_vblank_crtc *vblank = &dev->vblank[pipe];
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);

	drm_calc_timestamping_constants(crtc, &crtc->mode);

	hrtimer_init(&nvt_crtc->vblank_hrtimer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	nvt_crtc->vblank_hrtimer.function = &nvt_vblank_simulate;
	nvt_crtc->period_ns = ktime_set(0, vblank->framedur_ns);
	hrtimer_start(&nvt_crtc->vblank_hrtimer, nvt_crtc->period_ns, HRTIMER_MODE_REL);

	return 0;
}

static void nvt_disable_vblank(struct drm_crtc *crtc)
{
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);

	hrtimer_cancel(&nvt_crtc->vblank_hrtimer);
}

static bool nvt_get_vblank_timestamp(struct drm_crtc *crtc,
						int *max_error, ktime_t *vblank_time,
						bool in_vblank_irq)
{
	struct drm_device *dev = crtc->dev;
	unsigned int pipe = crtc->index;
	//struct nvt_device *nvtdev = drm_device_to_nvt_device(dev);
	//struct nvt_output *output = &nvtdev->output;
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);
	struct drm_vblank_crtc *vblank = &dev->vblank[pipe];

	if (!READ_ONCE(vblank->enabled)) {
		*vblank_time = ktime_get();
		return true;
	}

	*vblank_time = READ_ONCE(nvt_crtc->vblank_hrtimer.node.expires);

	if (WARN_ON(*vblank_time == vblank->time))
		return true;

	/*
	 * To prevent races we roll the hrtimer forward before we do any
	 * interrupt processing - this is how real hw works (the interrupt is
	 * only generated after all the vblank registers are updated) and what
	 * the vblank core expects. Therefore we need to always correct the
	 * timestampe by one frame.
	 */
	*vblank_time -= nvt_crtc->period_ns;

	return true;
}

#else

static int nvt_enable_vblank(struct drm_crtc *crtc)
{
	drm_calc_timestamping_constants(crtc, &crtc->mode);

	return 0;
}

static void nvt_disable_vblank(struct drm_crtc *crtc)
{

}

#endif



static struct drm_crtc_state *
nvt_atomic_crtc_duplicate_state(struct drm_crtc *crtc)
{
	struct nvt_crtc_state *nvt_state;

	if (WARN_ON(!crtc->state))
		return NULL;

	nvt_state = kzalloc(sizeof(*nvt_state), GFP_KERNEL);
	if (!nvt_state)
		return NULL;

	__drm_atomic_helper_crtc_duplicate_state(crtc, &nvt_state->base);

	INIT_WORK(&nvt_state->composer_work, nvt_composer_worker);
	//coverity[leaked_storage]: kfree(nvt_state) in nvt_atomic_crtc_destroy_state();
	return &nvt_state->base;
}

static void nvt_atomic_crtc_destroy_state(struct drm_crtc *crtc,
						struct drm_crtc_state *state)
{
	struct nvt_crtc_state *nvt_state = to_nvt_crtc_state(state);

	__drm_atomic_helper_crtc_destroy_state(state);

	WARN_ON(work_pending(&nvt_state->composer_work));
	kfree(nvt_state->active_planes);
	kfree(nvt_state);
}

static void nvt_atomic_crtc_reset(struct drm_crtc *crtc)
{
	struct nvt_crtc_state *nvt_state =
		kzalloc(sizeof(*nvt_state), GFP_KERNEL);

	if (nvt_state == NULL) {
		DRM_ERROR("struct nvt_crtc_state allocate fail !\n");
		return;
	}

	if (crtc->state)
		nvt_atomic_crtc_destroy_state(crtc, crtc->state);

	__drm_atomic_helper_crtc_reset(crtc, &nvt_state->base);
	//coverity[leaked_storage]: kfree(nvt_state) in nvt_exit(), platform_unregister_drivers();
	if (nvt_state)
		INIT_WORK(&nvt_state->composer_work, nvt_composer_worker);
	//coverity[leaked_storage]: kfree(nvt_state) in nvt_exit(), platform_unregister_drivers();
}

static const struct drm_crtc_funcs nvt_crtc_funcs = {
	.set_config             = drm_atomic_helper_set_config,
	.destroy                = drm_crtc_cleanup,
	.page_flip              = drm_atomic_helper_page_flip,
	.reset                  = nvt_atomic_crtc_reset,
	.atomic_duplicate_state = nvt_atomic_crtc_duplicate_state,
	.atomic_destroy_state   = nvt_atomic_crtc_destroy_state,
	.enable_vblank		= nvt_enable_vblank,
	.disable_vblank		= nvt_disable_vblank,
#if (NVT_DRM_HDAL_VSYNC == 0)
	.get_vblank_timestamp	= nvt_get_vblank_timestamp,
#endif
	.get_crc_sources	= nvt_get_crc_sources,
	.set_crc_source		= nvt_set_crc_source,
	.verify_crc_source	= nvt_verify_crc_source,
	.gamma_set		= drm_atomic_helper_legacy_gamma_set,
};

static int nvt_crtc_atomic_check(struct drm_crtc *crtc,
					struct drm_crtc_state *state)
{
	struct nvt_crtc_state *nvt_state = to_nvt_crtc_state(state);
	struct drm_plane *plane;
	struct drm_plane_state *plane_state;
	int i = 0, ret;

	if (nvt_state->active_planes)
		return 0;

	ret = drm_atomic_add_affected_planes(state->state, crtc);
	if (ret < 0)
		return ret;

	drm_for_each_plane_mask(plane, crtc->dev, state->plane_mask) {
		plane_state = drm_atomic_get_existing_plane_state(state->state,
								  plane);
		WARN_ON(!plane_state);

		if (!plane_state->visible)
			continue;

		i++;
	}

	nvt_state->active_planes = kcalloc(i, sizeof(plane), GFP_KERNEL);
	if (!nvt_state->active_planes)
		return -ENOMEM;
	nvt_state->num_active_planes = i;

	i = 0;
	drm_for_each_plane_mask(plane, crtc->dev, state->plane_mask) {
		plane_state = drm_atomic_get_existing_plane_state(state->state,
								  plane);

		if (!plane_state->visible)
			continue;

		nvt_state->active_planes[i++] =
			to_nvt_plane_state(plane_state);
	}

	return 0;
}

static void nvt_crtc_atomic_enable(struct drm_crtc *crtc,
					struct drm_crtc_state *old_state)
{
	drm_crtc_vblank_on(crtc);
}

static void nvt_crtc_atomic_disable(struct drm_crtc *crtc,
						struct drm_crtc_state *old_state)
{
	drm_crtc_vblank_off(crtc);
}

static void nvt_crtc_atomic_begin(struct drm_crtc *crtc,
					struct drm_crtc_state *old_crtc_state)
{
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);

	/* This lock is held across the atomic commit to block vblank timer
	 * from scheduling nvt_composer_worker until the composer is updated
	 */
	spin_lock_irq(&nvt_crtc->lock);
}

static void nvt_crtc_atomic_flush(struct drm_crtc *crtc,
					struct drm_crtc_state *old_crtc_state)
{
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);

	if (!crtc->state)
		return;

	if (crtc->state->event) {
		spin_lock(&crtc->dev->event_lock);

		if (drm_crtc_vblank_get(crtc) != 0)
			drm_crtc_send_vblank_event(crtc, crtc->state->event);
		else
			drm_crtc_arm_vblank_event(crtc, crtc->state->event);

		spin_unlock(&crtc->dev->event_lock);

		crtc->state->event = NULL;
	}

	nvt_crtc->composer_state = to_nvt_crtc_state(crtc->state);

	spin_unlock_irq(&nvt_crtc->lock);
}

static const struct drm_crtc_helper_funcs nvt_crtc_helper_funcs = {
	.atomic_check	= nvt_crtc_atomic_check,
	.atomic_begin	= nvt_crtc_atomic_begin,
	.atomic_flush	= nvt_crtc_atomic_flush,
	.atomic_enable	= nvt_crtc_atomic_enable,
	.atomic_disable	= nvt_crtc_atomic_disable,
};

static void nvt_set_crtc_possible_masks(struct drm_device *drm,
					struct drm_crtc *crtc)
{
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);
	const struct nvt_pv_data *pv_data = nvt_crtc_to_nvt_pv_data(nvt_crtc);
	const unsigned int *encoder_types = pv_data->encoder_types;
	struct drm_encoder *encoder;

	drm_for_each_encoder(encoder, drm) {
		struct nvt_encoder *nvt_encoder;
		int i;
		int matched = 0;

		if (encoder->encoder_type == DRM_MODE_ENCODER_VIRTUAL)
			continue;

		nvt_encoder = to_nvt_encoder(encoder);
		for (i = 0; i < ARRAY_SIZE(pv_data->encoder_types); i++) {
			if (nvt_encoder->type == encoder_types[i]) {
				matched = 1;
				break;
			}
		}

		if (!matched)
			continue;

		if (nvt_encoder->crtc_index < NUM_CRTCS) {
			encoder->possible_crtcs = 1 << nvt_encoder->crtc_index;
			DRM_INFO("output-%d bound to crtc-%d\n", encoder->index, nvt_encoder->crtc_index);
		} else {
			encoder->possible_crtcs = 0;
			DRM_ERROR("output-%d: invalid crtc_index %d\n", encoder->index, nvt_encoder->crtc_index);
		}

		DRM_INFO("Encoder[%d] name(%s),ID(%d),possible_crtcs(0x%x)\n",
				encoder->index,
				encoder->name ? encoder->name : "unknown",
				encoder->base.id, encoder->possible_crtcs);
	}
}


int nvt_crtc_init(struct drm_device *dev, struct drm_crtc *crtc,
			struct drm_plane *primary, struct drm_plane *cursor,  const struct nvt_crtc_data *data)
{
	struct nvt_crtc *nvt_crtc = to_nvt_crtc(crtc);
	int ret;

	nvt_crtc->data = data;

	ret = drm_crtc_init_with_planes(dev, crtc, primary, cursor,
					&nvt_crtc_funcs, NULL);
	if (ret) {
		DRM_ERROR("Failed to init CRTC\n");
		return ret;
	}

	drm_crtc_helper_add(crtc, &nvt_crtc_helper_funcs);

	drm_mode_crtc_set_gamma_size(crtc, NVT_LUT_SIZE);
	drm_crtc_enable_color_mgmt(crtc, 0, false, NVT_LUT_SIZE);

	spin_lock_init(&nvt_crtc->lock);
	//coverity[USELESS_CALL]: no return value
	spin_lock_init(&nvt_crtc->composer_lock);

	nvt_crtc->composer_workq = alloc_ordered_workqueue("nvt_composer", 0);
	if (!nvt_crtc->composer_workq)
		return -ENOMEM;

	return ret;
}


static int nvt_add_overlay_plane(struct nvt_device *nvtdev, int index,
				  struct drm_crtc *crtc)
{
	struct nvt_plane *overlay;

	overlay = nvt_plane_init(nvtdev, DRM_PLANE_TYPE_OVERLAY, index);
	if (IS_ERR(overlay))
		return PTR_ERR(overlay);

	if (!overlay->base.possible_crtcs)
		overlay->base.possible_crtcs = drm_crtc_mask(crtc);

	return 0;
}

static const char *plane_type_str(enum drm_plane_type type)
{
	switch (type) {
	case DRM_PLANE_TYPE_PRIMARY:
		return "PRIMARY";
	case DRM_PLANE_TYPE_OVERLAY:
		return "OVERLAY";
	case DRM_PLANE_TYPE_CURSOR:
		return "CURSOR";
	default:
		return "UNKNOWN";
	}
}

/*
 * This function iterates over the list of planes in the DRM device and prints
 * information about all planes associated with the given CRTC based on the
 * possible_crtcs bitmap.
 */
static void nvt_show_crtc_planes_info(struct drm_device *drm, struct nvt_crtc *nvt_crtc, unsigned int index)
{
	struct drm_plane *plane;
	struct list_head *plane_list;

	/* Print basic information about the CRTC, including index and name */
	DRM_INFO("CRTC[%d]: name(%s),ID(%d)\n",
					index, nvt_crtc->base.name, nvt_crtc->base.base.id);

	DRM_INFO("Show the planes which are compatible with the current CRTC[%d].\n", index);
	list_for_each(plane_list, &drm->mode_config.plane_list) {
		plane = list_entry(plane_list, struct drm_plane, head);

		/* Show the planes which are compatible with the current CRTC */
		if (plane->possible_crtcs & (1 << index)) {
			/* Print the plane's ID, name, and possible_crtcs bitmap */
			DRM_INFO("PLANE: name(%s),ID(%d),Type(%s),possible_crtcs(0x%x)\n",
					plane->name, plane->base.id,
					plane_type_str(plane->type), plane->possible_crtcs);
		}
	}
}

static int nvt_crtc_bind(struct device *dev, struct device *master, void *data)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct drm_device *drm = dev_get_drvdata(master);
	struct nvt_device *nvtdev = drm_device_to_nvt_device(drm);
	struct nvt_crtc *nvt_crtc;
	struct nvt_plane *primary, *cursor = NULL;
	const struct nvt_pv_data *pv_data;
	int ret;
	unsigned int n;
	unsigned int index = 0; /* For crtcs */
	struct device_node *np = dev->of_node;
	unsigned int plane_num;

	nvt_crtc = drmm_kzalloc(drm, sizeof(*nvt_crtc), GFP_KERNEL);

	if (!nvt_crtc)
		return -ENOMEM;

	pv_data = of_device_get_match_data(dev);
	if (!pv_data)
		return -ENODEV;

	if (!of_property_read_u32(np, "index", &index)) {
		dev_info(dev, "CRTC[%d]: index(%d) get from device tree\n", index, index);
	} else {
		dev_info(dev, "Failed to read crtc index from device tree\n");
	}

	if (index >= NUM_CRTCS) {
		dev_info(dev, "CRTC index %d > supported %d CRTCs \n", index, NUM_CRTCS);
		return -EINVAL;
	}

	nvtdev->nvt_crtc[index] = nvt_crtc;

	primary = nvt_plane_init(nvtdev, DRM_PLANE_TYPE_PRIMARY, index);
	if (IS_ERR(primary))
		return PTR_ERR(primary);

	if (!of_property_read_u32(np, "plane_num", &plane_num)) {
		dev_info(dev, "CRTC[%d]: plane_num  = %d, from device tree \n", index, plane_num);
		plane_num -= 1;	/* the number of DRM_PLANE_TYPE_OVERLAY planes. */
	} else {
		dev_info(dev, "Failed to read plane_num from device tree, using default value\n");
		plane_num = NUM_OVERLAY_PLANES;	/* the number of DRM_PLANE_TYPE_OVERLAY planes. */
	}

	/* Initialize the overlay plane for each CRTC. */
	if (nvtdev->config->overlay) {
		for (n = 0; n < plane_num; n++) {
			ret = nvt_add_overlay_plane(nvtdev, index, &nvt_crtc->base);
			if (ret)
				return ret;
		}
	}

	/* Initialize the hw cursor plane for each CRTC. */
	if (nvtdev->config->cursor) {
		cursor = nvt_plane_init(nvtdev, DRM_PLANE_TYPE_CURSOR, index);
		if (IS_ERR(cursor))
			return PTR_ERR(cursor);
	}

	/* Initialize the CRTC with specified primary and cursor planes, and attaches helper functions */
	if(cursor) {
		ret = nvt_crtc_init(drm, &nvt_crtc->base, &primary->base, &cursor->base, &pv_data->base);
	} else {
		ret = nvt_crtc_init(drm, &nvt_crtc->base, &primary->base, NULL, &pv_data->base);
	}
	if (ret)
		return ret;

	/* Iterates over all encoders and updates their possible CRTC masks. */
	nvt_set_crtc_possible_masks(drm, &nvt_crtc->base);

	platform_set_drvdata(pdev, nvt_crtc);

	/* Print CRTC index and name, planes which are compatible with the current CRTC. */
	nvt_show_crtc_planes_info(drm, nvt_crtc, index);

	return 0;
}

static void nvt_crtc_unbind(struct device *dev, struct device *master, void *data)
{
	struct platform_device *pdev = to_platform_device(dev);

	platform_set_drvdata(pdev, NULL);
}

static const struct component_ops nvt_crtc_ops = {
	.bind   = nvt_crtc_bind,
	.unbind = nvt_crtc_unbind,
};

static int nvt_crtc_dev_probe(struct platform_device *pdev)
{
	return component_add(&pdev->dev, &nvt_crtc_ops);
}

static int nvt_crtc_dev_remove(struct platform_device *pdev)
{
	component_del(&pdev->dev, &nvt_crtc_ops);
	return 0;
}

const struct nvt_pv_data ns02401_pv0_data = {
	.base = {
		.name = "ns02401_pv0_data",
	},
	.encoder_types = {
		[0] = DRM_MODE_ENCODER_TMDS,
	},
};



static const struct of_device_id nvt_crtc_dt_match[] = {
	{ .compatible = "nvt,crtc", .data = &ns02401_pv0_data},
	{}
};

struct platform_driver nvt_crtc_driver = {
	.probe = nvt_crtc_dev_probe,
	.remove = nvt_crtc_dev_remove,
	.driver = {
			.name = "nvt_crtc",
			.of_match_table = nvt_crtc_dt_match,
	},
};
