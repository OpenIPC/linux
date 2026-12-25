// SPDX-License-Identifier: GPL-2.0
/*
 * MS41929 camera lens motor driver (MBK-IP4510A / BS-F 015).
 *
 * The MS41929 is a two-channel stepper motor driver used for the focus
 * (and, on some modules, zoom) motor of the IMX335 lens module. On this
 * board it is wired to GPIO1_C0/C1 (VD_FZ / EN) and GPIO1_C4..C7
 * (SPI1_M1: MOSI, MISO, SCLK, CS).  The vendor driver bit-bangs a 24-bit
 * LSB-first frame with an active-high chip select; the same transport is
 * implemented here with gpiolib, while motion is generated in process
 * context instead of the vendor hrtimer callback.
 *
 * The driver exposes a V4L2 lens subdev (MEDIA_ENT_F_LENS) to the Rockchip
 * rkaiq stack.  rkaiq finds it by the "m01" entity name prefix and drives
 * V4L2_CID_FOCUS_ABSOLUTE / RK_VIDIOC_FOCUS_SET_POSITION.
 *
 * The init sequence, register map, 2 us bit-bang/VD timing and per-tick
 * speed formula are taken from the vendor lens_drv.ko for this module; the
 * vendor driver bit-bangs the same pins and has no usable register read
 * path, so the control loop does not read the chip.
 */

#include <linux/compiler.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/rk-camera-module.h>
#include <linux/rk_vcm_head.h>
#include <linux/time.h>
#include <linux/workqueue.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>

#define DRIVER_NAME "ms41929"

#define MS41929_REG_CONFIG	0x0b
#define MS41929_REG_ZOOM	0x24
#define MS41929_REG_FOCUS	0x29
#define MS41929_REG_ZOOM_SPEED	0x25
#define MS41929_REG_FOCUS_SPEED	0x2a

#define MS41929_PSUM_BASE	0x1c00
#define MS41929_PSUM_DIR	0x0100
#define MS41929_PSUM_BRAKE	0x0200

#define MS41929_STEP_PER_TICK	4
#define MS41929_TICK_US		8000
#define MS41929_SPEED_MAX	8

#define MS41929_FOCUS_MIN	1020
#define MS41929_FOCUS_MAX	3991
#define MS41929_HOME_STEPS	3011
#define MS41929_HOME_BACKOFF	50
#define MS41929_HOME_SETTLE	50
#define MS41929_HOME_MARGIN	20

#define MS41929_HOME_TIMEOUT	(20 * HZ)

struct ms41929 {
	struct v4l2_subdev sd;
	struct v4l2_ctrl_handler ctrl_handler;
	struct v4l2_ctrl *focus_ctrl;
	struct device *dev;

	struct gpio_desc *vd_gpio;
	struct gpio_desc *en_gpio;
	struct gpio_desc *mosi_gpio;
	struct gpio_desc *sclk_gpio;
	struct gpio_desc *cs_gpio;

	struct mutex lock;
	struct completion ready;
	struct work_struct home_work;

	u32 module_index;
	const char *module_facing;

	int focus_pos;
	u32 backlash;
	bool removing;
	bool homing;
	struct timeval tim_start;
	struct timeval tim_end;
	struct rk_cam_vcm_cfg vcm_cfg;
};

static inline struct ms41929 *to_ms41929(struct v4l2_subdev *sd)
{
	return v4l2_get_subdevdata(sd);
}

static void ms41929_spi_write(struct ms41929 *priv, u8 reg, u16 val)
{
	int b;

	udelay(2);
	gpiod_set_value_cansleep(priv->cs_gpio, 1);
	udelay(2);

	/* 6-bit register address, LSB first, then R/W=0 and a zero bit. */
	for (b = 0; b < 8; b++) {
		int bit = b < 6 ? ((reg >> b) & 1) : 0;

		gpiod_set_value_cansleep(priv->sclk_gpio, 0);
		gpiod_set_value_cansleep(priv->mosi_gpio, bit);
		udelay(2);
		gpiod_set_value_cansleep(priv->sclk_gpio, 1);
		udelay(2);
	}

	for (b = 0; b < 16; b++) {
		gpiod_set_value_cansleep(priv->sclk_gpio, 0);
		gpiod_set_value_cansleep(priv->mosi_gpio, (val >> b) & 1);
		udelay(2);
		gpiod_set_value_cansleep(priv->sclk_gpio, 1);
		udelay(2);
	}

	gpiod_set_value_cansleep(priv->cs_gpio, 0);
	udelay(2);
}

/* The vendor driver strobes VD for 2 us (high) after every PSUM write. */
static void ms41929_vd_pulse(struct ms41929 *priv)
{
	gpiod_set_value_cansleep(priv->vd_gpio, 1);
	udelay(2);
	gpiod_set_value_cansleep(priv->vd_gpio, 0);
	udelay(2);
}

static void ms41929_set_speed(struct ms41929 *priv, u8 reg, int steps,
			      int speed)
{
	unsigned int num;
	u16 val;

	if (steps <= 0)
		return;

	num = speed > 3 ? 27000 * (speed - 1) : 27000;
	val = (u16)(num / (24 * steps));
	ms41929_spi_write(priv, reg, val);
}

static void ms41929_focus_raw(struct ms41929 *priv, int dir, int steps)
{
	int remaining = steps;
	u16 psum_dir = dir > 0 ? MS41929_PSUM_DIR : 0;

	do_gettimeofday(&priv->tim_start);

	while (remaining > 0) {
		int count = min(remaining, MS41929_STEP_PER_TICK);
		int psum_count = count << 3;
		u16 psum = MS41929_PSUM_BASE | psum_dir | psum_count;

		ms41929_spi_write(priv, MS41929_REG_FOCUS, psum);
		ms41929_set_speed(priv, MS41929_REG_FOCUS_SPEED,
				  psum_count, MS41929_SPEED_MAX);
		ms41929_spi_write(priv, MS41929_REG_ZOOM,
				  MS41929_PSUM_BASE);
		ms41929_vd_pulse(priv);

		remaining -= count;
		usleep_range(MS41929_TICK_US, MS41929_TICK_US + 500);
	}

	/* Stop and brake the focus channel after the last batch completed. */
	ms41929_spi_write(priv, MS41929_REG_FOCUS,
			  MS41929_PSUM_BASE | psum_dir | MS41929_PSUM_BRAKE);
	ms41929_vd_pulse(priv);
	do_gettimeofday(&priv->tim_end);
}

static int ms41929_chip_init(struct ms41929 *priv)
{
	static const struct {
		u8 reg;
		u16 val;
	} init_seq[] = {
		{ 0x0b, 0x0080 },
		{ 0x20, 0x1c01 },
		{ 0x21, 0x0085 },
		{ 0x22, 0x0001 },
		{ 0x23, 0xc8c8 },
		{ 0x24, 0x1c00 },
		{ 0x27, 0x0001 },
		{ 0x28, 0xc8c8 },
		{ 0x29, 0x1c00 },
		{ 0x2c, 0x0004 },
	};
	int i;

	/* EN/INIT strobe: low, short delay, then high for good. */
	gpiod_set_value_cansleep(priv->en_gpio, 0);
	udelay(2);
	gpiod_set_value_cansleep(priv->en_gpio, 1);
	udelay(2);

	for (i = 0; i < ARRAY_SIZE(init_seq); i++)
		ms41929_spi_write(priv, init_seq[i].reg, init_seq[i].val);

	return 0;
}

/* Move focus to its near stop and settle at the minimum control position. */
static void ms41929_home_locked(struct ms41929 *priv)
{
	priv->homing = true;
	ms41929_focus_raw(priv, -1, MS41929_HOME_STEPS);
	ms41929_focus_raw(priv, 1, MS41929_HOME_BACKOFF);
	ms41929_focus_raw(priv, -1, MS41929_HOME_SETTLE);
	ms41929_focus_raw(priv, 1, MS41929_HOME_MARGIN);
	priv->focus_pos = MS41929_FOCUS_MIN;
	priv->homing = false;
}

static void ms41929_home_work(struct work_struct *work)
{
	struct ms41929 *priv = container_of(work, struct ms41929, home_work);

	mutex_lock(&priv->lock);
	if (!READ_ONCE(priv->removing))
		ms41929_home_locked(priv);
	mutex_unlock(&priv->lock);
	complete_all(&priv->ready);
}

static int ms41929_wait_ready(struct ms41929 *priv)
{
	long ret;

	if (READ_ONCE(priv->removing))
		return -ENODEV;
	if (completion_done(&priv->ready))
		return 0;

	ret = wait_for_completion_interruptible_timeout(&priv->ready,
						       MS41929_HOME_TIMEOUT);
	if (READ_ONCE(priv->removing))
		return -ENODEV;
	if (ret > 0)
		return 0;
	if (ret == 0)
		return -ETIMEDOUT;
	return -ERESTARTSYS;
}

static int ms41929_focus_set_locked(struct ms41929 *priv, int target,
				    bool reback)
{
	int dir, delta;

	target = clamp(target, MS41929_FOCUS_MIN, MS41929_FOCUS_MAX);
	if (target == priv->focus_pos)
		return 0;

	dir = target > priv->focus_pos ? 1 : -1;
	delta = abs(target - priv->focus_pos);
	if (reback && priv->backlash) {
		ms41929_focus_raw(priv, dir, delta + priv->backlash);
		ms41929_focus_raw(priv, -dir, priv->backlash);
	} else {
		ms41929_focus_raw(priv, dir, delta);
	}
	priv->focus_pos = target;

	return 0;
}

static int ms41929_focus_set(struct ms41929 *priv, int target, bool reback)
{
	int ret;

	ret = ms41929_wait_ready(priv);
	if (ret)
		return ret;

	mutex_lock(&priv->lock);
	if (READ_ONCE(priv->removing))
		ret = -ENODEV;
	else
		ret = ms41929_focus_set_locked(priv, target, reback);
	mutex_unlock(&priv->lock);

	return ret;
}

static int ms41929_g_volatile_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ms41929 *priv = container_of(ctrl->handler,
					    struct ms41929, ctrl_handler);

	if (ctrl->id == V4L2_CID_FOCUS_ABSOLUTE)
		ctrl->val = priv->focus_pos;

	return 0;
}

static int ms41929_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ms41929 *priv = container_of(ctrl->handler,
					    struct ms41929, ctrl_handler);

	if (ctrl->id != V4L2_CID_FOCUS_ABSOLUTE)
		return -EINVAL;

	return ms41929_focus_set(priv, ctrl->val, false);
}

static const struct v4l2_ctrl_ops ms41929_ctrl_ops = {
	.g_volatile_ctrl = ms41929_g_volatile_ctrl,
	.s_ctrl = ms41929_s_ctrl,
};

static long ms41929_ioctl(struct v4l2_subdev *sd, unsigned int cmd, void *arg)
{
	struct ms41929 *priv = to_ms41929(sd);
	struct rk_cam_vcm_tim tim;
	struct rk_cam_set_focus set_focus;
	struct rk_cam_modify_pos modify_pos;
	u32 backlash;
	int ret;

	if (READ_ONCE(priv->removing))
		return -ENODEV;

	switch (cmd) {
	case RK_VIDIOC_GET_VCM_CFG:
		mutex_lock(&priv->lock);
		memcpy(arg, &priv->vcm_cfg, sizeof(priv->vcm_cfg));
		mutex_unlock(&priv->lock);
		return 0;
	case RK_VIDIOC_SET_VCM_CFG:
		/* Current and step mode are fixed by the board. */
		return -EOPNOTSUPP;
	case RK_VIDIOC_VCM_TIMEINFO:
		ret = ms41929_wait_ready(priv);
		if (ret)
			return ret;
		mutex_lock(&priv->lock);
		tim.vcm_start_t = priv->tim_start;
		tim.vcm_end_t = priv->tim_end;
		mutex_unlock(&priv->lock);
		memcpy(arg, &tim, sizeof(tim));
		return 0;
	case RK_VIDIOC_FOCUS_SET_POSITION:
		memcpy(&set_focus, arg, sizeof(set_focus));
		return ms41929_focus_set(priv, set_focus.focus_pos,
					 set_focus.is_need_reback);
	case RK_VIDIOC_FOCUS_CORRECTION:
		ret = ms41929_wait_ready(priv);
		if (ret)
			return ret;
		mutex_lock(&priv->lock);
		if (READ_ONCE(priv->removing)) {
			mutex_unlock(&priv->lock);
			return -ENODEV;
		}
		ms41929_home_locked(priv);
		mutex_unlock(&priv->lock);
		if (arg)
			*(unsigned int *)arg = 0;
		return 0;
	case RK_VIDIOC_FOCUS_SET_BACKLASH:
		if (!arg)
			return -EINVAL;
		memcpy(&backlash, arg, sizeof(backlash));
		mutex_lock(&priv->lock);
		priv->backlash = backlash;
		mutex_unlock(&priv->lock);
		return 0;
	case RK_VIDIOC_MODIFY_POSITION:
		/* State-only: move the lens through S_CTRL or SET_POSITION. */
		memcpy(&modify_pos, arg, sizeof(modify_pos));
		mutex_lock(&priv->lock);
		priv->focus_pos = clamp(modify_pos.focus_pos,
					MS41929_FOCUS_MIN, MS41929_FOCUS_MAX);
		mutex_unlock(&priv->lock);
		return 0;
	default:
		return -ENOTTY;
	}
}

static const struct v4l2_subdev_core_ops ms41929_core_ops = {
	.ioctl = ms41929_ioctl,
};

static const struct v4l2_subdev_ops ms41929_subdev_ops = {
	.core = &ms41929_core_ops,
};

static int ms41929_get_gpio(struct ms41929 *priv,
			    struct gpio_desc **desc, const char *name,
			    enum gpiod_flags flags)
{
	int ret;

	*desc = devm_gpiod_get(priv->dev, name, flags);
	if (IS_ERR(*desc)) {
		ret = PTR_ERR(*desc);
		if (ret != -EPROBE_DEFER)
			dev_err(priv->dev, "failed to get %s gpio: %d\n",
				name, ret);
		return ret;
	}

	return 0;
}

static int ms41929_parse_dt(struct ms41929 *priv)
{
	struct device_node *node = priv->dev->of_node;
	int ret;

	ret = ms41929_get_gpio(priv, &priv->vd_gpio, "vd", GPIOD_OUT_LOW);
	if (ret)
		return ret;
	ret = ms41929_get_gpio(priv, &priv->en_gpio, "en", GPIOD_OUT_LOW);
	if (ret)
		return ret;
	ret = ms41929_get_gpio(priv, &priv->mosi_gpio, "mosi", GPIOD_OUT_LOW);
	if (ret)
		return ret;
	ret = ms41929_get_gpio(priv, &priv->sclk_gpio, "sclk",
			       GPIOD_OUT_HIGH);
	if (ret)
		return ret;
	ret = ms41929_get_gpio(priv, &priv->cs_gpio, "cs", GPIOD_OUT_LOW);
	if (ret)
		return ret;

	ret = of_property_read_u32(node, RKMODULE_CAMERA_MODULE_INDEX,
				   &priv->module_index);
	ret |= of_property_read_string(node, RKMODULE_CAMERA_MODULE_FACING,
				       &priv->module_facing);
	if (ret) {
		dev_err(priv->dev, "could not get module information\n");
		return -EINVAL;
	}

	return 0;
}

static int ms41929_probe(struct platform_device *pdev)
{
	struct ms41929 *priv;
	struct v4l2_subdev *sd;
	char facing[2];
	int ret;

	priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
	priv->dev = &pdev->dev;
	platform_set_drvdata(pdev, priv);

	mutex_init(&priv->lock);
	init_completion(&priv->ready);
	INIT_WORK(&priv->home_work, ms41929_home_work);
	priv->focus_pos = MS41929_FOCUS_MIN;
	priv->backlash = 20;
	priv->vcm_cfg.start_ma = -1;
	priv->vcm_cfg.rated_ma = -1;
	priv->vcm_cfg.step_mode = -1;

	ret = ms41929_parse_dt(priv);
	if (ret)
		return ret;

	ret = ms41929_chip_init(priv);
	if (ret)
		return ret;

	ret = v4l2_ctrl_handler_init(&priv->ctrl_handler, 1);
	if (ret) {
		dev_err(priv->dev, "failed to init control handler: %d\n", ret);
		return ret;
	}

	priv->focus_ctrl = v4l2_ctrl_new_std(&priv->ctrl_handler,
					     &ms41929_ctrl_ops,
					     V4L2_CID_FOCUS_ABSOLUTE,
					     MS41929_FOCUS_MIN,
					     MS41929_FOCUS_MAX,
					     1, MS41929_FOCUS_MIN);
	if (!priv->focus_ctrl || priv->ctrl_handler.error) {
		ret = priv->ctrl_handler.error ? : -ENOMEM;
		dev_err(priv->dev, "failed to init controls: %d\n", ret);
		goto err_ctrl;
	}
	priv->focus_ctrl->flags |= V4L2_CTRL_FLAG_EXECUTE_ON_WRITE |
				   V4L2_CTRL_FLAG_VOLATILE;

	sd = &priv->sd;
	v4l2_subdev_init(sd, &ms41929_subdev_ops);
	sd->owner = THIS_MODULE;
	sd->flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	sd->dev = priv->dev;
	sd->ctrl_handler = &priv->ctrl_handler;
	v4l2_set_subdevdata(sd, priv);

	ret = media_entity_pads_init(&sd->entity, 0, NULL);
	if (ret < 0)
		goto err_ctrl;

	sd->entity.function = MEDIA_ENT_F_LENS;
	sd->entity.flags = 0;

	memset(facing, 0, sizeof(facing));
	if (strcmp(priv->module_facing, "back") == 0)
		facing[0] = 'b';
	else
		facing[0] = 'f';

	snprintf(sd->name, sizeof(sd->name), "m%02d_%s_%s",
		 priv->module_index, facing, DRIVER_NAME);

	ret = v4l2_async_register_subdev(sd);
	if (ret) {
		dev_err(priv->dev, "v4l2 async register subdev failed\n");
		goto err_media;
	}

	schedule_work(&priv->home_work);
	dev_info(priv->dev, "MS41929 lens driver probed\n");

	return 0;

err_media:
	media_entity_cleanup(&sd->entity);
err_ctrl:
	v4l2_ctrl_handler_free(&priv->ctrl_handler);
	return ret;
}

static int ms41929_remove(struct platform_device *pdev)
{
	struct ms41929 *priv = platform_get_drvdata(pdev);
	struct v4l2_subdev *sd = &priv->sd;

	WRITE_ONCE(priv->removing, true);
	complete_all(&priv->ready);
	cancel_work_sync(&priv->home_work);
	v4l2_async_unregister_subdev(sd);
	mutex_lock(&priv->lock);
	mutex_unlock(&priv->lock);
	v4l2_ctrl_handler_free(&priv->ctrl_handler);
	media_entity_cleanup(&sd->entity);

	return 0;
}

static const struct of_device_id ms41929_of_match[] = {
	{ .compatible = "longse,ms41929" },
	{ }
};
MODULE_DEVICE_TABLE(of, ms41929_of_match);

static struct platform_driver ms41929_driver = {
	.driver = {
		.name = DRIVER_NAME,
		.of_match_table = ms41929_of_match,
	},
	.probe = ms41929_probe,
	.remove = ms41929_remove,
};

module_platform_driver(ms41929_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("OpenIPC");
MODULE_DESCRIPTION("MS41929 lens motor driver");
