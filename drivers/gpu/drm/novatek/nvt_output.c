/**
	NVT DRM module
	@file nvt_output.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include <linux/platform_device.h>
#include <linux/component.h>
#include <linux/of.h>
#include <linux/of_device.h>

#include <drm/drm_atomic_helper.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_simple_kms_helper.h>
#include <drm/nvt_drm.h>
#include "nvt_drv.h"
#include "nvt_pip.h"

#if (NVT_DRM_HDAL_HPD == 1)
/**
 * nvt_hdmi_connector_detect - Detect HDMI connector status.
 * @connector: The DRM connector to check.
 * @force: Force detection flag.
 *
 * If not implemented (.detect), the connector will be
 * considered as always being attached.
 */
static enum drm_connector_status nvt_hdmi_connector_detect(struct drm_connector *connector, bool force)
{
	u32 status = 0;

	/* Get HDMI status from kdrv */
	status = nvt_get_hdmi_status(connector);

	/*
	* Return DRM connector status based on kdrv HDMI status.
	* kdrv HDMI status: 1 = connected, 0 = disconnected.
	* DRM  HDMI status: 1 = connected, 2 = disconnected, 3 = unknown.
	*/
	if (status == 1) {
		return connector_status_connected;
	} else {
		return connector_status_disconnected;
	}
}
#endif
static const struct drm_connector_funcs nvt_connector_funcs = {
	.fill_modes = drm_helper_probe_single_connector_modes,
	.destroy = drm_connector_cleanup,
#if (NVT_DRM_HDAL_HPD == 1)
	.detect = nvt_hdmi_connector_detect,
#endif
	.reset = drm_atomic_helper_connector_reset,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_connector_destroy_state,
};

static const struct drm_encoder_funcs nvt_encoder_funcs = {
	.destroy = drm_encoder_cleanup,
};


static int nvt_conn_get_modes(struct drm_connector *connector)
{
#if (NVT_DRM_HDAL_EDID == 0) /* DRM flow without EDID (like FPGA) */

	int count;
	int XRES_DEF = 1920, YRES_DEF = 1080;
	int XRES_MAX = 1920, YRES_MAX = 1080;

	count = drm_add_modes_noedid(connector, XRES_MAX, YRES_MAX);
	drm_set_preferred_mode(connector, XRES_DEF, YRES_DEF);

	return count;

#elif (NVT_DRM_HDAL_EDID == 1) /* Built-in EDID */

	struct edid *edid;
	int ret = 0;
	unsigned char p_edid_data[256] = {	/* Built-in EDID */
		0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x5a, 0x63, 0x2c, 0x34, 0x01, 0x01, 0x01, 0x01,
		0x30, 0x16, 0x01, 0x03, 0x80, 0x33, 0x1d, 0x78, 0x2e, 0xe2, 0x95, 0xa2, 0x55, 0x4f, 0x9f, 0x26,
		0x11, 0x50, 0x54, 0xbf, 0xef, 0x80, 0xb3, 0x00, 0xa9, 0x40, 0x95, 0x00, 0x90, 0x40, 0x81, 0x80,
		0x81, 0x40, 0x71, 0x4f, 0x01, 0x01, 0x02, 0x3a, 0x80, 0x18, 0x71, 0x38, 0x2d, 0x40, 0x58, 0x2c,
		0x45, 0x00, 0xfd, 0x1e, 0x11, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0xff, 0x00, 0x54, 0x41, 0x39,
		0x31, 0x32, 0x34, 0x38, 0x30, 0x31, 0x39, 0x31, 0x34, 0x0a, 0x00, 0x00, 0x00, 0xfd, 0x00, 0x32,
		0x4c, 0x0f, 0x53, 0x12, 0x00, 0x0a, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0xfc,
		0x00, 0x56, 0x58, 0x32, 0x33, 0x37, 0x30, 0x20, 0x53, 0x45, 0x52, 0x49, 0x45, 0x53, 0x01, 0x7e,
		0x02, 0x03, 0x22, 0xf1, 0x4f, 0x90, 0x05, 0x04, 0x03, 0x02, 0x07, 0x06, 0x1f, 0x14, 0x13, 0x12,
		0x11, 0x16, 0x15, 0x01, 0x23, 0x09, 0x7f, 0x07, 0x83, 0x01, 0x00, 0x00, 0x65, 0x03, 0x0c, 0x00,
		0x10, 0x00, 0x02, 0x3a, 0x80, 0x18, 0x71, 0x38, 0x2d, 0x40, 0x58, 0x2c, 0x45, 0x00, 0xfd, 0x1e,
		0x11, 0x00, 0x00, 0x1e, 0x01, 0x1d, 0x80, 0x18, 0x71, 0x1c, 0x16, 0x20, 0x58, 0x2c, 0x25, 0x00,
		0xfd, 0x1e, 0x11, 0x00, 0x00, 0x9e, 0x01, 0x1d, 0x00, 0x72, 0x51, 0xd0, 0x1e, 0x20, 0x6e, 0x28,
		0x55, 0x00, 0xfd, 0x1e, 0x11, 0x00, 0x00, 0x1e, 0x8c, 0x0a, 0xd0, 0x8a, 0x20, 0xe0, 0x2d, 0x10,
		0x10, 0x3e, 0x96, 0x00, 0xfd, 0x1e, 0x11, 0x00, 0x00, 0x18, 0x02, 0x3a, 0x80, 0xd0, 0x72, 0x38,
		0x2d, 0x40, 0x10, 0x2c, 0x45, 0x80, 0xfd, 0x1e, 0x11, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x4f
	};

	DRM_INFO("Func: %s, Line: %d, Built-in EDID for test \n", __FUNCTION__, __LINE__);

	if ((edid = kmalloc(2 * sizeof(struct edid), GFP_KERNEL)) == NULL) {
		DRM_ERROR("Failed to allocate memory for EDID\n");
		return -1;
	}

	/* Fill Built-in EDID */
	memcpy(edid, p_edid_data, sizeof(p_edid_data));

	if (edid) {
		drm_connector_update_edid_property(connector, edid);
		ret = drm_add_edid_modes(connector, edid);
		kfree(edid);
	}

	return ret;

#else

	struct edid *edid;
	int ret = 0;
	int count;
	int XRES_DEF = 1920, YRES_DEF = 1080;
	int XRES_MAX = 1920, YRES_MAX = 1080;
	bool set_preferred_res_status = 0;

	/* To check if the resolution doesn't support */
	struct drm_display_mode *mode, *tmp;
	unsigned int video_id = VDDO_HDMI_1920X1080P60, connector_index = 0;

	if ((edid = kmalloc(2 * sizeof(struct edid), GFP_KERNEL)) == NULL) {
		DRM_ERROR("Failed to allocate memory for EDID\n");
		return -1;
	}

	/* Get EDID */
	ret = nvt_get_hdmi_edid(connector, edid);
	if (ret < 0) {
		kfree(edid);
		count = drm_add_modes_noedid(connector, XRES_MAX, YRES_MAX);
		drm_set_preferred_mode(connector, XRES_DEF, YRES_DEF);
		DRM_INFO("[CONNECTOR:%d=%s=index:%d] EDID invalid. Set preferred_mode[%dx%d]\n",
					connector->base.id, connector->name,
					drm_connector_index(connector), XRES_DEF, YRES_DEF);
		return count;
	}
	if (edid) {
		drm_connector_update_edid_property(connector, edid);
		ret = drm_add_edid_modes(connector, edid);
		kfree(edid);
		DRM_INFO("[CONNECTOR:%d=%s=index:%d] EDID get ok \n",
					connector->base.id, connector->name, drm_connector_index(connector));

		/* To check if the resolution doesn't support */
		list_for_each_entry_safe(mode, tmp, &connector->probed_modes, head) {
			connector_index = drm_connector_index(connector);
			ret = nvt_drm_disp_mode_to_kdrv_vddo_hdmi(mode, &video_id, connector_index);
			if (ret < 0) {
				DRM_INFO("[CONNECTOR:%d=%s=index:%d] Display mode does not support %dx%d@%d\n",
							connector->base.id, connector->name, drm_connector_index(connector),
							mode->hdisplay, mode->vdisplay, drm_mode_vrefresh(mode));
			} else {
				if(set_preferred_res_status == 0) {
					DRM_INFO("[CONNECTOR:%d=%s=index:%d] Set 1st mode as preferred mode %dx%d@%d \n",
							connector->base.id, connector->name, drm_connector_index(connector),
							mode->hdisplay, mode->vdisplay, drm_mode_vrefresh(mode));
					drm_set_preferred_mode(connector, mode->hdisplay, mode->vdisplay);
					set_preferred_res_status = 1;
				}
			}
		}
	}

	return ret;
#endif
}

static enum drm_mode_status nvt_connector_mode_valid(struct drm_connector *connector,
				 struct drm_display_mode *mode)
{
	unsigned int connector_index = drm_connector_index(connector);
	int hdisplay = mode->hdisplay;
	int vdisplay = mode->vdisplay;
	int vrefresh = drm_mode_vrefresh(mode);

	if (connector_index == VDDO_HDMI_1)
		return MODE_OK;

	if ((hdisplay == 3840 && vdisplay == 2160 && (vrefresh == 50 || vrefresh == 60)) ||
		(hdisplay == 4096 && vdisplay == 2160 && (vrefresh == 50 || vrefresh == 60)))
	{
		DRM_INFO("mode_valid: block %dx%d@%dHz (CONNECTOR[%d] not supported)", hdisplay, vdisplay, vrefresh, connector_index);
		return MODE_BAD;
	}
	return MODE_OK;
}

static const struct drm_connector_helper_funcs nvt_conn_helper_funcs = {
	.get_modes  = nvt_conn_get_modes,
	.mode_valid = nvt_connector_mode_valid,
};

static void nvt_show_connector_encoders_info(struct drm_device *drm, struct drm_connector *connector, unsigned int index)
{
	struct drm_encoder *iter_encoder;

	DRM_INFO("CONNECTOR[%d]: name(%s),ID(%d)\n",
			index, connector->name, connector->base.id);

	DRM_INFO("List all encoders that are currently in the encoder_list.\n");
	list_for_each_entry(iter_encoder, &drm->mode_config.encoder_list, head) {
		DRM_INFO("ENCODER[%d]: name(%s), ID(%d)", iter_encoder->index,
			iter_encoder->name ? iter_encoder->name : "unknown", iter_encoder->base.id);
	}
}

static int nvt_output_bind(struct device *dev, struct device *master, void *data)
{
	struct drm_device *drm = dev_get_drvdata(master);
	struct nvt_device *nvtdev = drm_device_to_nvt_device(drm);
	struct nvt_output *output;
	struct drm_connector *connector;
	struct drm_encoder *encoder;
	unsigned int index = 0; /* For outputs */
	struct device_node *np = dev->of_node;
	int ret;

	if (!of_property_read_u32(np, "index", &index)) {
		dev_info(dev, "Connector[%d]: index(%d) get from device tree\n", index, index);
	} else {
		dev_info(dev, "Failed to read Connector index from device tree\n");
	}

	if (index >= NUM_OUTPUTS) {
		dev_info(dev, "Connector index %d > supported %d CRTCs \n", index, NUM_OUTPUTS);
		return -EINVAL;
	}

	output = &nvtdev->output[index];
	connector = &output->connector;
	encoder = &output->encoder.base;

	DRM_INFO("HDMI-1 bound to crtc-0, HDMI-2 bound to crtc-1\n");
	output->encoder.crtc_index = index;

#if (NVT_DRM_HDAL_HPD == 1)
	connector->polled = (DRM_CONNECTOR_POLL_CONNECT | DRM_CONNECTOR_POLL_DISCONNECT);
#endif
	ret = drm_connector_init(drm, connector, &nvt_connector_funcs,
				 DRM_MODE_CONNECTOR_HDMIA);
	if (ret) {
		DRM_ERROR("Failed to init connector\n");
		return ret;
	}

	drm_connector_helper_add(connector, &nvt_conn_helper_funcs);

	ret = drm_encoder_init(drm, encoder, &nvt_encoder_funcs,
					DRM_MODE_ENCODER_TMDS, NULL);
	if (ret) {
		DRM_ERROR("Failed to init encoder\n");
		goto err_encoder;
	}

	ret = drm_connector_attach_encoder(connector, encoder);
	if (ret) {
		DRM_ERROR("Failed to attach connector to encoder\n");
		goto err_attach;
	}

	dev_set_drvdata(dev, output);

	/* Print Connector/Encoder index and name. */
	nvt_show_connector_encoders_info(drm, connector, index);

	return 0;

err_attach:
	drm_encoder_cleanup(encoder);
err_encoder:
	drm_connector_cleanup(connector);

	return ret;
}

static void nvt_output_unbind(struct device *dev, struct device *master, void *data)
{
	struct platform_device *pdev = to_platform_device(dev);

	platform_set_drvdata(pdev, NULL);
}

static const struct component_ops nvt_output_ops = {
	.bind   = nvt_output_bind,
	.unbind = nvt_output_unbind,
};

static int nvt_output_dev_probe(struct platform_device *pdev)
{
	return component_add(&pdev->dev, &nvt_output_ops);
}

static int nvt_output_dev_remove(struct platform_device *pdev)
{
	component_del(&pdev->dev, &nvt_output_ops);
	return 0;
}

static const struct of_device_id nvt_output_dt_match[] = {
	{ .compatible = "nvt,output" },
	{}
};

struct platform_driver nvt_output_driver = {
	.probe = nvt_output_dev_probe,
	.remove = nvt_output_dev_remove,
	.driver = {
			.name = "nvt_output",
			.of_match_table = nvt_output_dt_match,
	},
};
