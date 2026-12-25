// SPDX-License-Identifier: GPL-2.0-only
/*
 * OmniVision OV9710: 1280x800 10-bit raw Bayer on a parallel bus, 30 fps from
 * a 24 MHz clock.
 *
 * The mode is the one a TRENDnet TV-IP862IC's own firmware sets. Registers
 * without a name here are written as it writes them.
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>

#include <media/v4l2-cci.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fwnode.h>

#define OV9710_REG_GAIN			CCI_REG8(0x00)
#define OV9710_REG_COM2			CCI_REG8(0x09)
#define OV9710_COM2_SLEEP		BIT(4)
#define OV9710_REG_PID			CCI_REG8(0x0a)
#define OV9710_REG_VER			CCI_REG8(0x0b)
#define OV9710_CHIP_ID			0x9711
#define OV9710_REG_EXPOSURE_LOW		CCI_REG8(0x10)
#define OV9710_REG_CLKRC			CCI_REG8(0x11)
#define OV9710_REG_COM7			CCI_REG8(0x12)
#define OV9710_COM7_RESET		BIT(7)
#define OV9710_REG_COM8			CCI_REG8(0x13)
#define OV9710_REG_COM9			CCI_REG8(0x14)
#define OV9710_REG_EXPOSURE_HIGH		CCI_REG8(0x16)
#define OV9710_REG_HTS_LOW		CCI_REG8(0x2a)
#define OV9710_REG_HTS_HIGH		CCI_REG8(0x2b)
#define OV9710_REG_DUMMY_LOW		CCI_REG8(0x2d)
#define OV9710_REG_DUMMY_HIGH		CCI_REG8(0x2e)
#define OV9710_REG_VTS_LOW		CCI_REG8(0x3d)
#define OV9710_REG_VTS_HIGH		CCI_REG8(0x3e)

#define OV9710_WIDTH			1280
#define OV9710_HEIGHT			800
#define OV9710_HTS			1690
#define OV9710_VTS			828
#define OV9710_VTS_MAX			65535
#define OV9710_EXPOSURE_MARGIN		4
#define OV9710_EXPOSURE_DEFAULT		821
#define OV9710_PIXEL_RATE		42000000
#define OV9710_XCLK			24000000

struct ov9710 {
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_ctrl *exposure;
	struct regmap *regmap;
	struct clk *xclk;
	bool streaming;
};

static const struct cci_reg_sequence ov9710_1280x800_regs[] = {
	{ CCI_REG8(0x1e), 0x07 },
	{ CCI_REG8(0x5f), 0x18 },
	{ CCI_REG8(0x69), 0x04 },
	{ CCI_REG8(0x65), 0x2a },
	{ CCI_REG8(0x68), 0x0a },
	{ CCI_REG8(0x39), 0x28 },
	{ CCI_REG8(0x4d), 0x90 },
	{ CCI_REG8(0xc1), 0x80 },
	{ CCI_REG8(0x38), 0x00 },
	{ CCI_REG8(0x96), 0xe1 },
	{ OV9710_REG_COM7, 0x00 },
	{ CCI_REG8(0x3b), 0x00 },
	{ CCI_REG8(0x97), 0x80 },
	{ CCI_REG8(0x17), 0x25 },
	{ CCI_REG8(0x18), 0xa2 },
	{ CCI_REG8(0x19), 0x01 },
	{ CCI_REG8(0x1a), 0xc8 },
	{ CCI_REG8(0x03), 0x0a },
	{ CCI_REG8(0x32), 0x07 },
	{ CCI_REG8(0x98), 0x00 },
	{ CCI_REG8(0x99), 0x00 },
	{ CCI_REG8(0x9a), 0x00 },
	{ CCI_REG8(0x57), 0x00 },
	{ CCI_REG8(0x58), 0xc8 },
	{ CCI_REG8(0x59), 0xa0 },
	{ CCI_REG8(0x4c), 0x13 },
	{ CCI_REG8(0x4b), 0x36 },
	{ OV9710_REG_VTS_LOW, OV9710_VTS & 0xff },
	{ OV9710_REG_VTS_HIGH, OV9710_VTS >> 8 },
	{ CCI_REG8(0x04), 0x08 },
	{ OV9710_REG_HTS_LOW, 0x98 },
	{ OV9710_REG_HTS_HIGH, 0x06 },
	{ OV9710_REG_DUMMY_LOW, 0x00 },
	{ OV9710_REG_DUMMY_HIGH, 0x00 },
	{ OV9710_REG_COM8, 0x00 },
	{ OV9710_REG_COM9, 0x40 },
	{ CCI_REG8(0x5c), 0x59 },
	{ CCI_REG8(0x5d), 0x20 },
	{ OV9710_REG_CLKRC, 0x00 },
	{ CCI_REG8(0x0c), 0x30 },
	{ CCI_REG8(0x6d), 0x02 },
	{ CCI_REG8(0x24), 0x60 },
	{ CCI_REG8(0x25), 0x50 },
	{ CCI_REG8(0x26), 0xd2 },
	{ CCI_REG8(0xb6), 0x08 },
	{ OV9710_REG_HTS_HIGH, OV9710_HTS >> 8 },
	{ OV9710_REG_HTS_LOW, OV9710_HTS & 0xff },
	{ CCI_REG8(0x5d), 0x00 },
	{ CCI_REG8(0x63), 0x04 },
	{ CCI_REG8(0x96), 0x41 },
};

static inline struct ov9710 *to_ov9710(struct v4l2_subdev *sd)
{
	return container_of(sd, struct ov9710, sd);
}

static int ov9710_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ov9710 *sensor = container_of(ctrl->handler, struct ov9710, ctrls);
	struct device *dev = sensor->sd.dev;
	unsigned int gain;
	int ret = 0;

	if (ctrl->id == V4L2_CID_VBLANK) {
		ret = __v4l2_ctrl_modify_range(sensor->exposure, 1,
					       OV9710_HEIGHT + ctrl->val -
					       OV9710_EXPOSURE_MARGIN, 1,
					       OV9710_EXPOSURE_DEFAULT);
		if (ret)
			return ret;
	}

	ret = pm_runtime_get_if_in_use(dev);
	if (ret <= 0)
		return ret;

	ret = 0;
	switch (ctrl->id) {
	case V4L2_CID_EXPOSURE:
		cci_write(sensor->regmap, OV9710_REG_EXPOSURE_LOW,
			  ctrl->val & 0xff, &ret);
		cci_write(sensor->regmap, OV9710_REG_EXPOSURE_HIGH,
			  ctrl->val >> 8, &ret);
		break;
	case V4L2_CID_ANALOGUE_GAIN:
		/* Four doubling stages, each with sixteen fine-gain steps. */
		gain = ((BIT(ctrl->val / 16) - 1) << 4) | (ctrl->val & 0x0f);
		cci_write(sensor->regmap, OV9710_REG_GAIN, gain, &ret);
		break;
	case V4L2_CID_VBLANK:
		cci_write(sensor->regmap, OV9710_REG_VTS_LOW,
			  (ctrl->val + OV9710_HEIGHT) & 0xff, &ret);
		cci_write(sensor->regmap, OV9710_REG_VTS_HIGH,
			  (ctrl->val + OV9710_HEIGHT) >> 8,
			  &ret);
		break;
	default:
		dev_err(dev, "unhandled control %#x\n", ctrl->id);
		ret = -EINVAL;
		break;
	}

	if (ret)
		dev_err(dev, "control %#x failed: %d\n", ctrl->id, ret);
	pm_runtime_put(dev);

	return ret;
}

static const struct v4l2_ctrl_ops ov9710_ctrl_ops = {
	.s_ctrl = ov9710_set_ctrl,
};

static int ov9710_init_controls(struct ov9710 *sensor)
{
	struct v4l2_ctrl_handler *handler = &sensor->ctrls;
	struct v4l2_ctrl *ctrl;
	int hblank = OV9710_HTS - OV9710_WIDTH;
	int vblank = OV9710_VTS - OV9710_HEIGHT;

	v4l2_ctrl_handler_init(handler, 5);
	sensor->exposure = v4l2_ctrl_new_std(handler, &ov9710_ctrl_ops,
					     V4L2_CID_EXPOSURE, 1,
					     OV9710_VTS - OV9710_EXPOSURE_MARGIN, 1,
					     OV9710_EXPOSURE_DEFAULT);
	v4l2_ctrl_new_std(handler, &ov9710_ctrl_ops, V4L2_CID_ANALOGUE_GAIN,
			  0, 63, 1, 9);
	v4l2_ctrl_new_std(handler, &ov9710_ctrl_ops, V4L2_CID_VBLANK,
			  vblank, OV9710_VTS_MAX - OV9710_HEIGHT, 1, vblank);
	ctrl = v4l2_ctrl_new_std(handler, NULL, V4L2_CID_HBLANK,
				 hblank, hblank, 1, hblank);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;
	v4l2_ctrl_new_std(handler, NULL, V4L2_CID_PIXEL_RATE,
			  OV9710_PIXEL_RATE, OV9710_PIXEL_RATE, 1,
			  OV9710_PIXEL_RATE);
	sensor->sd.ctrl_handler = handler;

	return handler->error;
}

static void ov9710_fill_format(struct v4l2_mbus_framefmt *format)
{
	*format = (struct v4l2_mbus_framefmt) {
		.width = OV9710_WIDTH,
		.height = OV9710_HEIGHT,
		.code = MEDIA_BUS_FMT_SBGGR10_1X10,
		.field = V4L2_FIELD_NONE,
		.colorspace = V4L2_COLORSPACE_RAW,
		.ycbcr_enc = V4L2_YCBCR_ENC_601,
		.quantization = V4L2_QUANTIZATION_FULL_RANGE,
		.xfer_func = V4L2_XFER_FUNC_NONE,
	};
}

static int ov9710_init_state(struct v4l2_subdev *sd,
			     struct v4l2_subdev_state *state)
{
	ov9710_fill_format(v4l2_subdev_state_get_format(state, 0));

	return 0;
}

static int ov9710_set_format(struct v4l2_subdev *sd,
			     struct v4l2_subdev_state *state,
			     struct v4l2_subdev_format *format)
{
	ov9710_fill_format(&format->format);
	*v4l2_subdev_state_get_format(state, format->pad) = format->format;

	return 0;
}

static int ov9710_enum_mbus_code(struct v4l2_subdev *sd,
				 struct v4l2_subdev_state *state,
				 struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index)
		return -EINVAL;

	code->code = MEDIA_BUS_FMT_SBGGR10_1X10;

	return 0;
}

static int ov9710_enum_frame_size(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  struct v4l2_subdev_frame_size_enum *size)
{
	if (size->index || size->code != MEDIA_BUS_FMT_SBGGR10_1X10)
		return -EINVAL;

	size->min_width = OV9710_WIDTH;
	size->max_width = OV9710_WIDTH;
	size->min_height = OV9710_HEIGHT;
	size->max_height = OV9710_HEIGHT;

	return 0;
}

static int ov9710_enable_streams(struct v4l2_subdev *sd,
				 struct v4l2_subdev_state *state,
				 u32 pad, u64 streams_mask)
{
	struct ov9710 *sensor = to_ov9710(sd);
	int ret, stop_ret;

	ret = pm_runtime_resume_and_get(sd->dev);
	if (ret < 0)
		return ret;

	ret = cci_write(sensor->regmap, OV9710_REG_COM7,
			OV9710_COM7_RESET, NULL);
	if (ret)
		goto stop;

	usleep_range(5000, 6000);
	ret = cci_update_bits(sensor->regmap, OV9710_REG_COM2,
			      OV9710_COM2_SLEEP, OV9710_COM2_SLEEP, NULL);
	if (ret)
		goto stop;

	ret = cci_multi_reg_write(sensor->regmap, ov9710_1280x800_regs,
				  ARRAY_SIZE(ov9710_1280x800_regs), NULL);
	if (ret)
		goto stop;

	ret = __v4l2_ctrl_handler_setup(&sensor->ctrls);
	if (ret)
		goto stop;

	ret = cci_update_bits(sensor->regmap, OV9710_REG_COM2,
			      OV9710_COM2_SLEEP, 0, NULL);
	if (ret)
		goto stop;

	sensor->streaming = true;
	return 0;

stop:
	stop_ret = cci_update_bits(sensor->regmap, OV9710_REG_COM2,
				   OV9710_COM2_SLEEP, OV9710_COM2_SLEEP, NULL);
	if (stop_ret)
		dev_err(sd->dev, "failed to enter standby: %d\n", stop_ret);
	dev_err(sd->dev, "failed to start streaming: %d\n", ret);
	pm_runtime_put_sync_suspend(sd->dev);

	return ret;
}

static int ov9710_disable_streams(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *state,
				  u32 pad, u64 streams_mask)
{
	struct ov9710 *sensor = to_ov9710(sd);
	int ret;

	if (!sensor->streaming)
		return 0;

	ret = cci_update_bits(sensor->regmap, OV9710_REG_COM2,
			      OV9710_COM2_SLEEP, OV9710_COM2_SLEEP, NULL);
	if (ret)
		dev_err(sd->dev, "failed to enter standby: %d\n", ret);

	sensor->streaming = false;
	pm_runtime_put_autosuspend(sd->dev);

	/*
	 * An error would leave the stream marked as enabled, and the next start
	 * would fail with -EALREADY. That start resets the sensor anyway.
	 */
	return 0;
}

static const struct v4l2_subdev_internal_ops ov9710_internal_ops = {
	.init_state = ov9710_init_state,
};

static const struct v4l2_subdev_video_ops ov9710_video_ops = {
	.s_stream = v4l2_subdev_s_stream_helper,
};

static const struct v4l2_subdev_pad_ops ov9710_pad_ops = {
	.enum_mbus_code = ov9710_enum_mbus_code,
	.enum_frame_size = ov9710_enum_frame_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = ov9710_set_format,
	.enable_streams = ov9710_enable_streams,
	.disable_streams = ov9710_disable_streams,
};

static const struct v4l2_subdev_ops ov9710_subdev_ops = {
	.video = &ov9710_video_ops,
	.pad = &ov9710_pad_ops,
};

static const struct media_entity_operations ov9710_entity_ops = {
	.link_validate = v4l2_subdev_link_validate,
};

static int ov9710_power_on(struct device *dev)
{
	struct ov9710 *sensor = to_ov9710(dev_get_drvdata(dev));
	int ret;

	ret = clk_prepare_enable(sensor->xclk);
	if (ret)
		return dev_err_probe(dev, ret, "failed to enable XCLK\n");

	usleep_range(1000, 2000);
	return 0;
}

static int ov9710_power_off(struct device *dev)
{
	struct ov9710 *sensor = to_ov9710(dev_get_drvdata(dev));

	clk_disable_unprepare(sensor->xclk);

	return 0;
}

static int ov9710_check_endpoint(struct device *dev)
{
	struct v4l2_fwnode_endpoint endpoint = {
		.bus_type = V4L2_MBUS_PARALLEL,
	};
	struct fwnode_handle *ep;
	int ret;

	ep = fwnode_graph_get_next_endpoint(dev_fwnode(dev), NULL);
	if (!ep)
		return dev_err_probe(dev, -EINVAL, "missing output endpoint\n");

	ret = v4l2_fwnode_endpoint_parse(ep, &endpoint);
	fwnode_handle_put(ep);
	if (ret)
		return dev_err_probe(dev, ret, "invalid output endpoint\n");

	if (endpoint.bus.parallel.bus_width != 10 ||
	    endpoint.bus.parallel.data_shift)
		return dev_err_probe(dev, -EINVAL, "expected 10-bit parallel bus\n");

	return 0;
}

static int ov9710_identify(struct ov9710 *sensor)
{
	u64 pid, ver;
	int ret;

	ret = cci_read(sensor->regmap, OV9710_REG_PID, &pid, NULL);
	cci_read(sensor->regmap, OV9710_REG_VER, &ver, &ret);
	if (ret)
		return dev_err_probe(sensor->sd.dev, ret, "failed to read chip ID\n");

	if ((pid << 8 | ver) != OV9710_CHIP_ID)
		return dev_err_probe(sensor->sd.dev, -ENODEV,
				     "unexpected chip ID %#04llx %#04llx\n",
				     pid, ver);

	dev_info(sensor->sd.dev, "OV9710 chip ID %#04llx %#04llx\n", pid, ver);

	return 0;
}

static int ov9710_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct ov9710 *sensor;
	unsigned long rate;
	int ret;

	ret = ov9710_check_endpoint(dev);
	if (ret)
		return ret;

	sensor = devm_kzalloc(dev, sizeof(*sensor), GFP_KERNEL);
	if (!sensor)
		return -ENOMEM;

	sensor->xclk = devm_v4l2_sensor_clk_get(dev, NULL);
	if (IS_ERR(sensor->xclk))
		return dev_err_probe(dev, PTR_ERR(sensor->xclk), "missing XCLK\n");

	rate = clk_get_rate(sensor->xclk);
	if (rate != OV9710_XCLK)
		return dev_err_probe(dev, -EINVAL, "unsupported XCLK %lu Hz\n", rate);

	sensor->regmap = devm_cci_regmap_init_i2c(client, 8);
	if (IS_ERR(sensor->regmap))
		return dev_err_probe(dev, PTR_ERR(sensor->regmap),
				     "failed to create register map\n");

	v4l2_i2c_subdev_init(&sensor->sd, client, &ov9710_subdev_ops);
	sensor->sd.internal_ops = &ov9710_internal_ops;
	sensor->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	sensor->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;
	sensor->sd.entity.ops = &ov9710_entity_ops;

	ret = ov9710_power_on(dev);
	if (ret)
		return ret;

	ret = ov9710_identify(sensor);
	if (ret)
		goto power_off;

	ret = cci_update_bits(sensor->regmap, OV9710_REG_COM2,
			      OV9710_COM2_SLEEP, OV9710_COM2_SLEEP, NULL);
	if (ret)
		goto power_off;

	ret = ov9710_init_controls(sensor);
	if (ret)
		goto free_controls;

	sensor->pad.flags = MEDIA_PAD_FL_SOURCE;
	ret = media_entity_pads_init(&sensor->sd.entity, 1, &sensor->pad);
	if (ret)
		goto free_controls;

	sensor->sd.state_lock = sensor->ctrls.lock;
	ret = v4l2_subdev_init_finalize(&sensor->sd);
	if (ret)
		goto cleanup_entity;

	ret = pm_runtime_set_active(dev);
	if (ret)
		goto cleanup_subdev;

	pm_runtime_get_noresume(dev);
	pm_runtime_set_autosuspend_delay(dev, 1000);
	pm_runtime_use_autosuspend(dev);
	pm_runtime_enable(dev);

	ret = v4l2_async_register_subdev_sensor(&sensor->sd);
	if (ret)
		goto disable_pm;

	pm_runtime_put_autosuspend(dev);

	return 0;

disable_pm:
	pm_runtime_disable(dev);
	pm_runtime_dont_use_autosuspend(dev);
	pm_runtime_put_noidle(dev);
	pm_runtime_set_suspended(dev);
cleanup_subdev:
	v4l2_subdev_cleanup(&sensor->sd);
cleanup_entity:
	media_entity_cleanup(&sensor->sd.entity);
free_controls:
	v4l2_ctrl_handler_free(&sensor->ctrls);
power_off:
	ov9710_power_off(dev);

	return dev_err_probe(dev, ret, "probe failed\n");
}

static void ov9710_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct ov9710 *sensor = to_ov9710(sd);
	int ret;

	v4l2_async_unregister_subdev(sd);
	if (sensor->streaming) {
		ret = cci_update_bits(sensor->regmap, OV9710_REG_COM2,
				      OV9710_COM2_SLEEP, OV9710_COM2_SLEEP, NULL);
		if (ret)
			dev_err(&client->dev, "failed to enter standby: %d\n", ret);
		sensor->streaming = false;
		pm_runtime_put_noidle(&client->dev);
	}
	pm_runtime_disable(&client->dev);
	pm_runtime_dont_use_autosuspend(&client->dev);
	if (!pm_runtime_status_suspended(&client->dev))
		ov9710_power_off(&client->dev);
	pm_runtime_set_suspended(&client->dev);
	v4l2_subdev_cleanup(sd);
	media_entity_cleanup(&sd->entity);
	v4l2_ctrl_handler_free(sd->ctrl_handler);
}

static DEFINE_RUNTIME_DEV_PM_OPS(ov9710_pm_ops, ov9710_power_off,
				 ov9710_power_on, NULL);

static const struct of_device_id ov9710_of_match[] = {
	{ .compatible = "ovti,ov9710" },
	{ }
};
MODULE_DEVICE_TABLE(of, ov9710_of_match);

static struct i2c_driver ov9710_driver = {
	.driver = {
		.name = "ov9710",
		.of_match_table = ov9710_of_match,
		.pm = pm_ptr(&ov9710_pm_ops),
	},
	.probe = ov9710_probe,
	.remove = ov9710_remove,
};
module_i2c_driver(ov9710_driver);

MODULE_DESCRIPTION("OmniVision OV9710 parallel camera sensor");
MODULE_LICENSE("GPL");
