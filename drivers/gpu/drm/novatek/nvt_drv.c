/**
	NVT DRM module
	@file nvt_drv.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/dma-mapping.h>
#include <linux/of_reserved_mem.h>
#include <linux/of_address.h>
#include <drm/drm_gem.h>
#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_drv.h>
#include <drm/drm_fb_helper.h>
#include <drm/drm_file.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_ioctl.h>
#include <drm/drm_managed.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_vblank.h>
#include <drm/drm_fourcc.h>
#include <drm/nvt_drm.h>
#include <linux/notifier.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/atomic.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <plat/nvt-drm.h>
#include "nvt_drv.h"
#include "nvt_pip.h"

static struct nvt_config *default_config;
static DRM_TO_HDAL_INFO drm_to_hdal_info = {0};
static int nvt_mode_config_num_crtc = 0;

static bool enable_cursor = true;
module_param_named(enable_cursor, enable_cursor, bool, 0444);
MODULE_PARM_DESC(enable_cursor, "Enable/Disable cursor support");

static bool enable_writeback;
module_param_named(enable_writeback, enable_writeback, bool, 0444);
MODULE_PARM_DESC(enable_writeback, "Enable/Disable writeback connector support");

static bool enable_overlay = true;
module_param_named(enable_overlay, enable_overlay, bool, 0444);
MODULE_PARM_DESC(enable_overlay, "Enable/Disable overlay support");


/*
 * Define a notification chain for DRM and HDAL events.
 */
BLOCKING_NOTIFIER_HEAD(nvt_drm_notifier_chain);
EXPORT_SYMBOL(nvt_drm_notifier_chain);

/*
 * Wait queue for blocking the DRM probe thread
 * until both kflow and kdrv probes are complete.
 */
static DECLARE_WAIT_QUEUE_HEAD(drm_probe_wait_queue);
/*
 * Pointer to the kernel thread responsible
 * for DRM driver registration.
 */
static struct task_struct *nvt_drm_task = NULL;

/* Indicates whether the HDAL kflow probe has completed successfully. */
static atomic_t kflow_ready = ATOMIC_INIT(0);
/* Indicates whether the HDAL kdrv probe has completed successfully. */
static atomic_t kdvr_ready = ATOMIC_INIT(0);

/**
 * nvt_drm_event_handler - Handle DRM events from HDAL.
 * @nb: Notifier block structure.
 * @event: Event type received.
 * @data: Associated data with the event.
 *
 * Handles the notification events for kflow and kdvr events.
 * If both are ready, wakes up the DRM probe thread.
 *
 * Returns NOTIFY_OK on successful handling of the event.
 */
int nvt_drm_event_handler(struct notifier_block *nb, unsigned long event, void *data) {

	const char *event_str;
	const char *version = (const char *)data;

	switch (event) {
	case NVT_DRM_NOTIFIER_KFLOW_SIGNAL:
		event_str = "kflow";
		atomic_set(&kflow_ready, 1);

		if (version != NULL) {
			DRM_INFO("PIP version: %s\n", version);

			if (strncmp(PIP_CURRENT_VERSION, version, MAX_COMPARE_LENGTH) == 0) {
				DRM_INFO("PIP version match: Current version is up-to-date.\n");
			} else {
				DRM_INFO("PIP version mismatch: Current version is %s, but provided version is %s.\n",
							PIP_CURRENT_VERSION, version);
			}
		} else {
			DRM_ERROR("Invalid PIP version string!\n");
		}
		break;
	case NVT_DRM_NOTIFIER_KDRV_SIGNAL:
		event_str = "kdrv";
		atomic_set(&kdvr_ready, 1);
		break;
	default:
		event_str = "unknown event";
		break;
	}

	DRM_INFO("Received event from hdal: %s\n", event_str);

	if (atomic_read(&kdvr_ready) && atomic_read(&kflow_ready)) {
		DRM_INFO("wake_up nvt_drm_thread to register drm driver\n");
		wake_up(&drm_probe_wait_queue);
	}

	return NOTIFY_OK;
}

/* Define a notifier block for drm, hdal */
static struct notifier_block drm_nb = {
	.notifier_call = nvt_drm_event_handler,
};

#if (NVT_DRM_HDAL_VSYNC == 1)

static struct nvt_drm_vsync_work_data nvt_drm_workq[NUM_CRTCS];
static wait_queue_head_t drm_wait_queue[NUM_CRTCS];
static unsigned int is_drm_wait_queue_initialized = 0;

void drm_workqueue_handler(struct work_struct *work)
{
	struct nvt_drm_vsync_work_data *work_data = container_of(work, struct nvt_drm_vsync_work_data, drm_workq);

	/* This loop needs to continuously run to handle Vsync interrupts */
	//coverity[no_escape]
	while (!work_data->exit_flag) {
		/* Block until Vsync interrupt occurs */
		wait_event_interruptible(drm_wait_queue[work_data->crtc_index], work_data->condition || work_data->exit_flag);

		if(work_data->exit_flag) {
			break;
		}
		if(work_data->crtc) {
			drm_crtc_handle_vblank(work_data->crtc);
		}
		/* Reset condition, prepare for next Vsync interrupt */
		work_data->condition = 0;
	}
}

#endif

int nvt_gem_mmap(struct file *filp, struct vm_area_struct *vma)
{
	struct drm_gem_object *obj;
	int ret;
	struct drm_device *drm;
	struct nvt_gem_object *nvt_obj;

	ret = drm_gem_mmap(filp, vma);
	if (ret)
		return ret;

	/*
	 * Set vm_pgoff (used as a fake buffer offset by DRM) to 0 and map the
	 * whole buffer from the start.
	 */
	vma->vm_pgoff = 0;

	obj = vma->vm_private_data;
	if (!obj) {
		DRM_ERROR("%s: vm_private_data is NULL!\n", __FUNCTION__);
		return -EINVAL;
	}
	drm = obj->dev;
	nvt_obj = drm_gem_to_nvt_gem(obj);

	return dma_mmap_attrs(drm->dev, vma, nvt_obj->vaddr, nvt_obj->dma_addr,
					obj->size, DMA_ATTR_WRITE_COMBINE);
}


static const struct file_operations nvt_driver_fops = {
	.owner		= THIS_MODULE,
	.open		= drm_open,
	.mmap		= nvt_gem_mmap,
	.unlocked_ioctl	= drm_ioctl,
	.compat_ioctl	= drm_compat_ioctl,
	.poll		= drm_poll,
	.read		= drm_read,
	.llseek		= no_llseek,
	.release	= drm_release,
};

static const struct vm_operations_struct nvt_gem_vm_ops = {
	.fault = nvt_gem_fault,
	.open = drm_gem_vm_open,
	.close = drm_gem_vm_close,
};

static void nvt_release(struct drm_device *dev)
{
	struct nvt_device *nvt = drm_device_to_nvt_device(dev);
	int i;
	for (i = 0; i < nvt_mode_config_num_crtc; i++) {
		if (nvt->nvt_crtc[i] && nvt->nvt_crtc[i]->composer_workq) {
			destroy_workqueue(nvt->nvt_crtc[i]->composer_workq);
		}
	}
}

#if IS_ENABLED(CONFIG_DRM_NOVATEK)
/**
 * nvt_hdal_vsync_intr - Executes after the VSync interrupt (ide_isr).
 * @dev: The device identifier.
 * @sta: The status of the interrupt.
 *
 * This function is triggered following a vertical synchronization interrupt
 * and processes the related tasks.
 */

void nvt_hdal_vsync_intr(unsigned int dev, unsigned int sta)
{
#if (NVT_DRM_HDAL_VSYNC == 1)
	struct nvt_drm_vsync_work_data *work_data = &nvt_drm_workq[dev];

	if (!is_drm_wait_queue_initialized) {
		DRM_ERROR("Wait queue - drm_wait_queue is not ready !\n");
		return;
	}
	if (dev >= nvt_mode_config_num_crtc) {
		DRM_ERROR("Vsync from invalid CRTC Index(%d) !\n", work_data->crtc_index);
		return;
	}
	work_data->condition = 1;
	wake_up(&drm_wait_queue[work_data->crtc_index]);
#endif
}
EXPORT_SYMBOL(nvt_hdal_vsync_intr);

/**
 * nvt_drm_hdal_pip_version - Logs and compares the HDAL PIP version.
 * @version: The version string to be displayed and compared.
 *
 * - Logs the provided HDAL PIP version.
 * - Compares with PIP_CURRENT_VERSION if version is not NULL.
 * - Ensures version consistency for DRM.
 */
void nvt_drm_hdal_pip_version(const char *version)
{
	if (version != NULL) {
		DRM_INFO("PIP version: %s\n", version);

		if (strncmp(PIP_CURRENT_VERSION, version, MAX_COMPARE_LENGTH) == 0) {
			DRM_INFO("PIP version match: Current version is up-to-date.\n");
		} else {
			DRM_INFO("PIP version mismatch: Current version is %s, but provided version is %s.\n", PIP_CURRENT_VERSION, version);
		}
	} else {
		DRM_ERROR("Invalid PIP version string!\n");
	}
}
EXPORT_SYMBOL(nvt_drm_hdal_pip_version);

#endif

/*
 * @state->fb->format: framebuffer format information
 * @state->fb->format->format: 4CC format identifier
 */
static void nvt_drm_format_to_kflow_format(struct drm_plane_state *state, struct nvt_gem_object *nvt_obj)
{
	//coverity[NULL_FIELD]: detect in nvt_atomic_commit_tail();
	switch (state->fb->format->format) {
	case DRM_FORMAT_ARGB8888:
		DRM_DEBUG_DRIVER("Func: %s, DRM_FORMAT_ARGB8888\n", __FUNCTION__);
		drm_to_hdal_info.format = NVT_IDE_FB_FMT_ARGB8888;
		/* bpp=32, get the plane framebuffer address */
		drm_to_hdal_info.phyaddr = nvt_obj->dma_addr
			+ ( (state->src_w >> 16) * (state->src_y >> 16) + (state->src_x >> 16) ) * 4;
		break;
	case DRM_FORMAT_XRGB8888:
		DRM_DEBUG_DRIVER("Func: %s, DRM_FORMAT_XRGB8888\n", __FUNCTION__);
		drm_to_hdal_info.format = NVT_IDE_FB_FMT_XRGB8888;
		/* bpp=32, get the plane framebuffer address */
		drm_to_hdal_info.phyaddr = nvt_obj->dma_addr
			+ ( (state->src_w >> 16) * (state->src_y >> 16) + (state->src_x >> 16) ) * 4;
		break;
	case DRM_FORMAT_NV12:
	case DRM_FORMAT_NV21:
		drm_to_hdal_info.format = NVT_IDE_FB_FMT_YUV420;
		break;
	default:
		DRM_ERROR("Invalid pixel format %p4cc\n", &state->fb->format->format);
		break;
	}
}

static void nvt_drm_plane_type_to_kflow_osd(struct drm_plane *plane)
{
	switch (plane->type) {
	case DRM_PLANE_TYPE_PRIMARY:
		drm_to_hdal_info.hdal_osd_index = FB_OSD1;
		DRM_DEBUG_DRIVER("Func: %s, Primary plane[name(%s),ID(%d)] drm_framebuffer(state->fb) exist !\n",
					__FUNCTION__, plane->name, plane->base.id);
		break;
	case DRM_PLANE_TYPE_OVERLAY:
		drm_to_hdal_info.hdal_osd_index = FB_V2;
		DRM_DEBUG_DRIVER("Func: %s, Overlay plane[name(%s),ID(%d)] drm_framebuffer(state->fb) exist !\n",
					__FUNCTION__, plane->name, plane->base.id);
		break;
	case DRM_PLANE_TYPE_CURSOR:
		drm_to_hdal_info.hdal_osd_index = FB_CURSOR;
		drm_to_hdal_info.info_set_cursor.en = 1;
		DRM_DEBUG_DRIVER("Func: %s, Cursor plane[name(%s),ID(%d)] drm_framebuffer(state->fb) exist !\n",
					__FUNCTION__, plane->name, plane->base.id);
		break;
	default:
		DRM_DEBUG_DRIVER("Func: %s, Unknown plane[name(%s),ID(%d)] drm_framebuffer(state->fb) exist !\n",
					__FUNCTION__, plane->name, plane->base.id);
		break;
	}
}

static void nvt_atomic_commit_tail(struct drm_atomic_state *old_state)
{
	struct drm_device *dev = old_state->dev;
	struct drm_crtc *crtc;
	struct drm_crtc_state *old_crtc_state;
	unsigned int crtc_index = 0, plane_index = 0;
	unsigned int primary_plane_num_per_crtc = 1;
	int i;
	struct drm_plane *plane;
	struct drm_plane_state *state;
	struct drm_crtc_state *crtc_state;

#if (NVT_DRM_HDAL_VSYNC == 1)
	unsigned long flags;
	/* Store struct drm_crtc, so that drm_atomic_helper_wait_for_flip_done can be completed on vsync. */
	spin_lock_irqsave(&old_state->dev->event_lock, flags);
	for (i = 0; i < dev->mode_config.num_crtc; i++) {
		struct drm_crtc_commit *commit = old_state->crtcs[i].commit;

		crtc = old_state->crtcs[i].ptr;
		if (!crtc || !commit) {
			/*
			* Skip if this crtc was not use or has no commit this time.
			* Do not set nvt_drm_workq[i].crtc to NULL
			* since previous state is retained. (Avoid flip_done timed out)
			*/
			continue;
		} else {
			nvt_drm_workq[i].crtc = old_state->crtcs[i].ptr;
		}
	}
	spin_unlock_irqrestore(&old_state->dev->event_lock, flags);
#endif

	drm_atomic_helper_commit_modeset_disables(dev, old_state);

	drm_atomic_helper_commit_planes(dev, old_state, 0);

	drm_atomic_helper_commit_modeset_enables(dev, old_state);

	/* Iterate over all CRTCs */
	drm_for_each_crtc(crtc, dev) {

		crtc_index = drm_crtc_index(crtc);
		if (crtc_index >= dev->mode_config.num_crtc) {
			DRM_ERROR("CRTC index out of bounds: %u\n", crtc_index);
			continue;
		}
		drm_to_hdal_info.dev_id = crtc_index;
		crtc_state = old_state->crtcs[crtc_index].new_state;
		if (!crtc_state) {
			DRM_DEBUG_DRIVER("Func: %s, No CRTC state, CRTC:name(%s),ID(%d) !\n", __FUNCTION__, crtc->name, crtc->base.id);
			continue;
		}

		/*
		* Primary plane of each CRTC is necessary.
		* Find primary plane for each CRTC.
		*/
		plane_index = crtc_index * (primary_plane_num_per_crtc + default_config->overlay_plane_num + default_config->cursor);
		state = old_state->planes[plane_index].new_state;

		DRM_DEBUG_DRIVER("Func: %s, Primary plane index[%d] of CRTC[%d]name(%s),ID(%d), overlay_plane_num(%d)\n",
				__FUNCTION__, plane_index, crtc_index, crtc->name, crtc->base.id, default_config->overlay_plane_num);

		drm_to_hdal_info.format = NVT_IDE_FB_FMT_DUMMY;
		drm_to_hdal_info.info_set_cursor.en = 0;

		/*
		* Check if there are any programs currently opening the DRM device.
		* Execute hdal only if the DRM device is open.
		*/
		if(atomic_read(&dev->open_count) <= 0) {
			DRM_INFO("DRM device is closed. %d CRTCs in nvt device tree\n", dev->mode_config.num_crtc);
			for (i = 0; i < dev->mode_config.num_crtc; i++) {
				crtc_state = old_state->crtcs[i].new_state;
				if (crtc_state && crtc_state->enable) {
					DRM_DEBUG_DRIVER("Func: %s, Close CRTC[%d].\n", __FUNCTION__, i);
#if (NVT_DRM_HDAL_VSYNC == 1)
					drm_crtc_handle_vblank(nvt_drm_workq[i].crtc);
#endif
					drm_to_hdal_info.dev_id = i;
					nvt_uninit_kflow(&drm_to_hdal_info);
				}
			}
		/* Detect whether the framebuffer associated with the current plane exists. */
		} else if (state && !state->fb) {
			DRM_DEBUG_DRIVER("Func: %s, Primary plane of CRTC[%d] drm_framebuffer(state->fb) not exist !\n",
					__FUNCTION__, crtc_index);
#if (NVT_DRM_HDAL_VSYNC == 1)
			drm_crtc_handle_vblank(crtc);
#endif
			nvt_uninit_kflow(&drm_to_hdal_info);
		} else {
			/* Iterate over all planes associated with a specific CRTC. */
			if (crtc_state && crtc_state->plane_mask) {
				drm_to_hdal_info.adjusted_mode = &crtc_state->adjusted_mode;
				drm_for_each_plane_mask(plane, dev, crtc_state->plane_mask) {
					plane_index = drm_plane_index(plane);
					/* num_total_plane: Total planes of all CRTCs */
					if (plane_index >= dev->mode_config.num_total_plane) {
						DRM_ERROR("Invalid plane :name(%s),ID(%d). Out of plane numbers(%d)\n",
									plane->name, plane->base.id, dev->mode_config.num_total_plane);
						return;
					}
					state = old_state->planes[plane_index].new_state;
					if (!state) {
						DRM_ERROR("Plane no state :name(%s),ID(%d) !\n", plane->name, plane->base.id);
						continue;
					}
					DRM_DEBUG_DRIVER("Func: %s, Plane link to CRTC[%d]: name(%s),ID(%d),bitmask(0x%x),index(%d),src_x(0x%x),src_y(0x%x),src_w(0x%x),src_h(0x%x)\n",
										__FUNCTION__, crtc_index, plane->name, plane->base.id, crtc_state->plane_mask, plane_index,
										state->src_x, state->src_y, state->src_w, state->src_h);
					if (state->fb) {
						/*
						* Get the DMA GEM object of the framebuffer for a specific plane,
						* such as Plane 0, 1, or 2.
						*/
						struct drm_gem_object *gem_obj = drm_gem_fb_get_obj(state->fb, 0);
						/* If the gem_obj is not obtained, the HDAL Kflow cannot be called. */
						if (gem_obj) {
							struct nvt_gem_object *nvt_obj = drm_gem_to_nvt_gem(gem_obj);
							DRM_DEBUG_DRIVER("Func: %s, PA(0x%llx),src_x(0x%x),src_y(0x%x),src_w(0x%x),src_h(0x%x)\n",
								__FUNCTION__, nvt_obj->dma_addr, state->src_x, state->src_y, state->src_w, state->src_h);

							drm_to_hdal_info.phyaddr = nvt_obj->dma_addr;
							nvt_drm_format_to_kflow_format(state, nvt_obj);
							nvt_drm_plane_type_to_kflow_osd(plane);
							drm_to_hdal_info.state = state;
							nvt_init_kflow(&drm_to_hdal_info);
						}
					}
				}
			}
		}
	}

	drm_atomic_helper_fake_vblank(old_state);

	drm_atomic_helper_commit_hw_done(old_state);

	drm_atomic_helper_wait_for_flip_done(dev, old_state);

	for_each_old_crtc_in_state(old_state, crtc, old_crtc_state, i) {
		struct nvt_crtc_state *nvt_state =
			to_nvt_crtc_state(old_crtc_state);

		flush_work(&nvt_state->composer_work);
	}

	drm_atomic_helper_cleanup_planes(dev, old_state);
}

static struct drm_driver nvt_driver = {
	.driver_features	= DRIVER_MODESET | DRIVER_ATOMIC | DRIVER_GEM,
	.release		= nvt_release,
	.fops			= &nvt_driver_fops,
	.dumb_create		= nvt_dumb_create,
	.gem_vm_ops		= &nvt_gem_vm_ops,
	.gem_free_object_unlocked = nvt_gem_free_object,
	.prime_fd_to_handle	= drm_gem_prime_fd_to_handle,
	.prime_handle_to_fd = drm_gem_prime_handle_to_fd,
	.gem_prime_import_sg_table = nvt_prime_import_sg_table,
	.name			= DRIVER_NAME,
	.desc			= DRIVER_DESC,
	.date			= DRIVER_DATE,
	.major			= DRIVER_MAJOR,
	.minor			= DRIVER_MINOR,
};

static const struct drm_mode_config_funcs nvt_mode_funcs = {
	.fb_create = drm_gem_fb_create,
	.atomic_check = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

static const struct drm_mode_config_helper_funcs nvt_mode_config_helpers = {
	.atomic_commit_tail = nvt_atomic_commit_tail,
};

static int nvt_modeset_init(struct nvt_device *nvtdev)
{
	struct drm_device *dev = &nvtdev->drm;
	struct device *device = &nvtdev->platform->dev;
	struct device_node *np, *crtc_np;
	int ret;
	unsigned int value;

	ret = drmm_mode_config_init(dev);
	if (ret)
		return ret;

	/* Default setting from nvt-drm.h */
	dev->mode_config.min_width = XRES_MIN;
	dev->mode_config.min_height = YRES_MIN;
	dev->mode_config.max_width = XRES_MAX;
	dev->mode_config.max_height = YRES_MAX;
	dev->mode_config.cursor_width = CURSOR_WIDTH;
	dev->mode_config.cursor_height = CURSOR_HEIGHT;

	np = nvtdev->platform->dev.of_node;
	if (!np) {
		dev_info(device, "Device tree node not found, using default values\n");
	} else {
		/* Get crtc0 properties */
		crtc_np = of_parse_phandle(np, "crtcs", 0);
		if (!crtc_np) {
			dev_info(device, "CRTC node not found, using default values\n");
		} else {
			if (!of_property_read_u32(crtc_np, "xres_min", &value)) {
				dev->mode_config.min_width = value;
				dev_info(device, "min_width     = %d,   from device tree \n",
									dev->mode_config.min_width);
			}

			if (!of_property_read_u32(crtc_np, "yres_min", &value)) {
				dev->mode_config.min_height = value;
				dev_info(device, "min_height    = %d,   from device tree \n",
									dev->mode_config.min_height);
			}

			if (!of_property_read_u32(crtc_np, "xres_max", &value)) {
				dev->mode_config.max_width = value;
				dev_info(device, "max_width     = %d, from device tree \n",
									dev->mode_config.max_width);
			}

			if (!of_property_read_u32(crtc_np, "yres_max", &value)) {
				dev->mode_config.max_height = value;
				dev_info(device, "max_height    = %d, from device tree \n",
									dev->mode_config.max_height);
			}

			if (!of_property_read_u32(crtc_np, "hw_cursor_w", &value)) {
				dev->mode_config.cursor_width = value;
				dev_info(device, "cursor_width  = %d,  from device tree \n",
									dev->mode_config.cursor_width);
			}

			if (!of_property_read_u32(crtc_np, "hw_cursor_h", &value)) {
				dev->mode_config.cursor_height = value;
				dev_info(device, "cursor_height = %d,  from device tree \n",
									dev->mode_config.cursor_height);
			}
			of_node_put(crtc_np);
		}
	}

	dev->mode_config.funcs = &nvt_mode_funcs;
	/* FIXME: There's a confusion between bpp and depth between this and
	 * fbdev helpers. We have to go with 0, meaning "pick the default",
	 * which ix XRGB8888 in all cases. */
	dev->mode_config.preferred_depth = 0;
	dev->mode_config.helper_private = &nvt_mode_config_helpers;
#if (NVT_DRM_HDAL_HPD == 1)
	/* Initialize and enable output polling */
	drm_kms_helper_poll_init(dev);
#endif
	return 0;
}

static int nvt_drm_bind(struct device *dev)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct nvt_device *nvt_device;
	int ret;
	struct nvt_config *config;
	struct device_node *np, *crtc_np;
	unsigned int hw_cursor_en;
	unsigned int plane_num;
#if (NVT_DRM_HDAL_VSYNC == 1)
	int i = 0;
#endif

	config = kmalloc(sizeof(*config), GFP_KERNEL);
	if (!config)
		return -ENOMEM;

	if (default_config) {
		kfree(default_config);
	}
	default_config = config;

	config->cursor = enable_cursor;
	config->writeback = enable_writeback;
	config->overlay = enable_overlay;

	np = dev->of_node;
	if (!np) {
		dev_info(dev, "Device tree node not found, using default values\n");
	} else {
		/* Get crtc0 properties */
		crtc_np = of_parse_phandle(np, "crtcs", 0);
		if (!crtc_np) {
			dev_info(dev, "CRTC node not found, using default values\n");
		} else {
			if (!of_property_read_u32(crtc_np, "hw_cursor_en", &hw_cursor_en)) {
				config->cursor = hw_cursor_en;
				dev_info(dev, "hw_cursor_en  = %d,    from crtc@0 device tree \n",
							config->cursor);
			}
			if (!of_property_read_u32(np, "plane_num", &plane_num)) {
				config->overlay_plane_num = plane_num - 1;	/* the number of DRM_PLANE_TYPE_OVERLAY planes. */
			} else {
				config->overlay_plane_num = NUM_OVERLAY_PLANES;	/* the number of DRM_PLANE_TYPE_OVERLAY planes. */
			}
			of_node_put(crtc_np);
		}
	}

	nvt_device = devm_drm_dev_alloc(&pdev->dev, &nvt_driver,
					 struct nvt_device, drm);

	if (IS_ERR(nvt_device)) {
		ret = PTR_ERR(nvt_device);
		goto out_devres;
	}
	nvt_device->platform = pdev;
	nvt_device->config = config;
	config->dev = nvt_device;

	platform_set_drvdata(pdev, nvt_device->config->dev);

	ret = dma_coerce_mask_and_coherent(nvt_device->drm.dev,
										DMA_BIT_MASK(64));
	if (ret) {
		DRM_ERROR("Could not initialize DMA support\n");
		goto out_devres;
	}

	ret = nvt_modeset_init(nvt_device);
	if (ret)
		goto out_devres;

	/* Now try and bind all our sub-components */
	ret = component_bind_all(dev, &nvt_device->drm);
	if (ret)
		goto out_unregister;

	nvt_device->drm.irq_enabled = true;

	ret = drm_vblank_init(&nvt_device->drm, nvt_device->drm.mode_config.num_crtc);
	if (ret) {
		DRM_ERROR("Failed to vblank\n");
		goto out_devres;
	}

#if (NVT_DRM_HDAL_VSYNC == 1)
	for (i = 0; i < nvt_device->drm.mode_config.num_crtc; i++) {
		nvt_drm_workq[i].crtc_index = i;
		nvt_drm_workq[i].condition = 0;
		nvt_drm_workq[i].exit_flag = 0;
		nvt_drm_workq[i].crtc = NULL;
		nvt_drm_workq[i].crtc_state = NULL;
		init_waitqueue_head(&drm_wait_queue[i]);
		INIT_WORK(&nvt_drm_workq[i].drm_workq, drm_workqueue_handler);
		schedule_work(&nvt_drm_workq[i].drm_workq);
	}
	is_drm_wait_queue_initialized = 1;
	nvt_mode_config_num_crtc = nvt_device->drm.mode_config.num_crtc;
	DRM_INFO("Wait queue and work queue for each CRTC is ready! %d CRTCs in device tree\n",
				nvt_device->drm.mode_config.num_crtc);
#endif

	drm_mode_config_reset(&nvt_device->drm);

	ret = drm_dev_register(&nvt_device->drm, 0);
	if (ret)
		goto out_devres;

	return 0;

out_devres:
	devres_release_group(&pdev->dev, NULL);
out_unregister:
	platform_device_unregister(pdev);
	kfree(config);

	return ret;
}

static void nvt_drm_unbind(struct device *dev)
{
	struct drm_device *drm = dev_get_drvdata(dev);

	kfree(default_config);
	drm_atomic_helper_shutdown(drm);
#if (NVT_DRM_HDAL_HPD == 1)
	/* Disable output polling and clean it up */
	drm_kms_helper_poll_fini(drm);
#endif
	drm_dev_unplug(drm);
}

static const struct component_master_ops nvt_drm_ops = {
	.bind = nvt_drm_bind,
	.unbind = nvt_drm_unbind,
};

static int compare_dev(struct device *dev, void *data)
{
	return dev == (struct device *)data;
}

static void nvt_match_add_drivers(struct device *dev,
									struct component_match **match,
									struct platform_driver *const *drivers,
									int count)
{
	int i;

	for (i = 0; i < count; i++) {
		struct device_driver *drv = &drivers[i]->driver;
		struct device *p = NULL, *d;

		while ((d = platform_find_device_by_driver(p, drv))) {
			put_device(p);
			component_match_add(dev, match, compare_dev, d);
			p = d;
		}
		put_device(p);
	}
}


static struct platform_driver *const component_drivers[] = {
	&nvt_output_driver,
	&nvt_crtc_driver,
};

static int nvt_platform_drm_probe(struct platform_device *pdev)
{
	struct component_match *match = NULL;
	struct device *dev = &pdev->dev;
	struct resource res;
	struct device_node *np = dev->of_node;
	struct device_node *mem_np;
	int ret;

	if (of_reserved_mem_device_init(&pdev->dev)) {
		dev_info(&pdev->dev, "Use kernel memory instead of reserved memory region\n");
	}

	/* Parse drm memory-region */
	mem_np = of_parse_phandle(np, "memory-region", 0);
	if (!mem_np) {
		dev_err(dev, "Failed to get memory-region from DT!\n");
		return -EINVAL;
	}
	ret = of_address_to_resource(mem_np, 0, &res);
	if (ret) {
		dev_err(dev, "Failed to get resource!\n");
		of_node_put(mem_np);
		return ret;
	}
	dev_info(dev, "DRM memory-region (size@PA):0x%llx@%pa\n",
					resource_size(&res), &res.start);
	of_node_put(mem_np);

	nvt_match_add_drivers(dev, &match,
							component_drivers, ARRAY_SIZE(component_drivers));

	return component_master_add_with_match(dev, &nvt_drm_ops, match);
}

static int nvt_platform_drm_remove(struct platform_device *pdev)
{
	component_master_del(&pdev->dev, &nvt_drm_ops);
	return 0;
}


static const struct of_device_id nvt_of_match[] = {
	{ .compatible = "nvt,drm", },
	{},
};
MODULE_DEVICE_TABLE(of, nvt_of_match);

static struct platform_driver nvt_platform_driver = {
	.probe      = nvt_platform_drm_probe,
	.remove     = nvt_platform_drm_remove,
	.driver     = {
		.name	= "nvt_drm",
		.of_match_table = nvt_of_match,
	},
};

/**
 * nvt_drm_thread_fn - Kernel thread function to register DRM driver.
 * @data: Thread data (unused).
 *
 * Waits for kdrv and kflow before starting the DRM driver registration.
 *
 * Returns 0 on success or a negative error code on failure.
 */
static int nvt_drm_thread_fn(void *data) {
	int ret;

	/* Sleeping wait until kdrv, kflow probe ready */
	wait_event_interruptible(drm_probe_wait_queue,
					atomic_read(&kdvr_ready) && atomic_read(&kflow_ready));
	/* Reset kflow_ready and kdvr_ready to zero */
	atomic_set(&kflow_ready, 0);
	atomic_set(&kdvr_ready, 0);

	DRM_INFO("Start to register drm driver, kdvr_ready: %d, kflow_ready: %d\n",
					atomic_read(&kdvr_ready), atomic_read(&kflow_ready));
	ret = platform_register_drivers(component_drivers,
									ARRAY_SIZE(component_drivers));
	if (ret)
			return ret;

	ret = platform_driver_register(&nvt_platform_driver);
	if (ret)
			platform_unregister_drivers(component_drivers,
										ARRAY_SIZE(component_drivers));

	return ret;
}

static int __init nvt_init(void)
{
	int ret;

	ret = blocking_notifier_chain_register(&nvt_drm_notifier_chain, &drm_nb);
	if (ret) {
		DRM_ERROR("Failed to register notifier chain\n");
		return ret;
	}

	nvt_drm_task = kthread_run(nvt_drm_thread_fn, NULL, "nvt_drm_thread");
	if (IS_ERR(nvt_drm_task)) {
		DRM_ERROR("Failed to create kernel thread\n");
		blocking_notifier_chain_unregister(&nvt_drm_notifier_chain, &drm_nb);
		return PTR_ERR(nvt_drm_task);
	}

	return 0;
}

static void __exit nvt_exit(void)
{
	int ret;
#if (NVT_DRM_HDAL_VSYNC == 1)
	int i = 0;
#endif
	ret = blocking_notifier_chain_unregister(&nvt_drm_notifier_chain, &drm_nb);
	if (ret) {
		DRM_ERROR("Failed to register notifier chain\n");
	}

	if (nvt_drm_task) {
		kthread_stop(nvt_drm_task);
	}

#if (NVT_DRM_HDAL_VSYNC == 1)
	for (i = 0; i < nvt_mode_config_num_crtc; i++) {
		cancel_work_sync(&nvt_drm_workq[i].drm_workq);
		nvt_drm_workq[i].exit_flag = 1;
		wake_up(&drm_wait_queue[i]);
	}
#endif

	platform_unregister_drivers(component_drivers,
				ARRAY_SIZE(component_drivers));
	platform_driver_unregister(&nvt_platform_driver);
}

module_init(nvt_init);
module_exit(nvt_exit);

MODULE_AUTHOR("Novatek Corp.");
MODULE_VERSION(DRIVER_VERSION);
MODULE_DESCRIPTION(DRIVER_DESC);
MODULE_LICENSE("GPL");
