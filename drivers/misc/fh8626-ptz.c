// SPDX-License-Identifier: GPL-2.0
/*
 * Fullhan FH8626 GPIO pan/tilt stepper motor driver
 *
 * Drives the pan and tilt stepper motors from an hrtimer through V4L2
 * controls; the sysfs attributes are for debugging. There is no position
 * feedback: positions are software estimates in four-phase cycles over
 * [0, range], made trustworthy by a reference (homing) sequence against a
 * mechanical stop that userspace requests with the RESET controls. Probe
 * never moves the mechanism; it only drives every phase low.
 *
 * The motion logic is in fh8626-ptz-core.h.
 *
 * Copyright (C) 2026 Difan Zhang
 */

#include <linux/bitops.h>
#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/hrtimer.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/fh8626-ptz.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-subdev.h>

#include "fh8626-ptz-core.h"

#define PTZ_NUM_COILS		4
#define PTZ_DEFAULT_MAX_PPS	500
#define PTZ_MIN_PPS		20
#define PTZ_DEFAULT_H_RANGE	496
#define PTZ_DEFAULT_V_RANGE	169
#define PTZ_MAX_RANGE		4096
#define PTZ_MAX_RAMP_CYCLES	64

struct fh8626_ptz {
	struct hrtimer		timer;
	ktime_t			timer_interval;
	spinlock_t		lock;
	struct ptz_core		core;
	struct gpio_desc	*coils[PTZ_CORE_AXES][PTZ_NUM_COILS];
	int			range_limit[PTZ_CORE_AXES];
	bool			timer_running;
	bool			shutting_down;
	bool			suspended;

	struct v4l2_device	v4l2_dev;
	struct v4l2_subdev	sd;
	struct v4l2_ctrl_handler ctrls;
	struct mutex		ctrl_lock;
	struct v4l2_ctrl	*ctrl_abs[PTZ_CORE_AXES];
	struct v4l2_ctrl	*ctrl_rel[PTZ_CORE_AXES];
};

static const char * const ptz_axis_name[PTZ_CORE_AXES] = { "h", "v" };

static const char * const ptz_ref_menu[] = {
	"Unknown",
	"Homing",
	"Trusted",
	"Fault",
	NULL,
};

/* Core callback, called with ptz->lock held */
static void ptz_set_coils(void *ctx, int ax, u8 pattern)
{
	struct fh8626_ptz *ptz = ctx;
	struct gpio_desc **coils = ptz->coils[ax];
	int i;

	/* Drop outgoing phases before energizing incoming ones */
	for (i = 0; i < PTZ_NUM_COILS; i++)
		if (!(pattern & BIT(i)))
			gpiod_set_value(coils[i], 0);
	for (i = 0; i < PTZ_NUM_COILS; i++)
		if (pattern & BIT(i))
			gpiod_set_value(coils[i], 1);
}

static enum hrtimer_restart fh8626_ptz_timer_func(struct hrtimer *timer)
{
	struct fh8626_ptz *ptz = container_of(timer, struct fh8626_ptz, timer);
	unsigned long flags;

	spin_lock_irqsave(&ptz->lock, flags);
	if (ptz_core_tick(&ptz->core)) {
		hrtimer_forward_now(timer, ptz->timer_interval);
		spin_unlock_irqrestore(&ptz->lock, flags);
		return HRTIMER_RESTART;
	}
	ptz->timer_running = false;
	spin_unlock_irqrestore(&ptz->lock, flags);
	return HRTIMER_NORESTART;
}

static void ptz_kick_locked(struct fh8626_ptz *ptz)
{
	if (!ptz->timer_running && ptz_core_any_active(&ptz->core)) {
		ptz->timer_running = true;
		hrtimer_start(&ptz->timer, ptz->timer_interval,
			      HRTIMER_MODE_REL);
	}
}

/* Takes ptz->lock unless the device is going away or suspended */
static int ptz_lock_usable(struct fh8626_ptz *ptz, unsigned long *flags)
{
	spin_lock_irqsave(&ptz->lock, *flags);
	if (ptz->shutting_down || ptz->suspended) {
		spin_unlock_irqrestore(&ptz->lock, *flags);
		return -ENODEV;
	}
	return 0;
}

static void ptz_stop_all_locked(struct fh8626_ptz *ptz)
{
	ptz_core_stop(&ptz->core, PTZ_AXIS_H);
	ptz_core_stop(&ptz->core, PTZ_AXIS_V);
}

static ssize_t position_show(struct device *dev,
			     struct device_attribute *attr, char *buf)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int h_pos, v_pos;

	spin_lock_irqsave(&ptz->lock, flags);
	h_pos = ptz->core.axis[PTZ_AXIS_H].position;
	v_pos = ptz->core.axis[PTZ_AXIS_V].position;
	spin_unlock_irqrestore(&ptz->lock, flags);

	return scnprintf(buf, PAGE_SIZE, "H:%d V:%d\n", h_pos, v_pos);
}

static ssize_t position_store(struct device *dev,
			      struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int h, v, ret;

	if (sscanf(buf, "%d %d", &h, &v) != 2)
		return -EINVAL;

	ret = ptz_lock_usable(ptz, &flags);
	if (ret)
		return ret;
	ret = ptz_core_absolute(&ptz->core, PTZ_AXIS_H, h);
	if (!ret)
		ret = ptz_core_absolute(&ptz->core, PTZ_AXIS_V, v);
	ptz_kick_locked(ptz);
	spin_unlock_irqrestore(&ptz->lock, flags);

	return ret ? ret : count;
}
static DEVICE_ATTR_RW(position);

static ssize_t relative_store(struct device *dev,
			      struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int dh, dv, ret;

	if (sscanf(buf, "%d %d", &dh, &dv) != 2)
		return -EINVAL;

	ret = ptz_lock_usable(ptz, &flags);
	if (ret)
		return ret;
	ret = ptz_core_relative(&ptz->core, PTZ_AXIS_H, dh);
	if (!ret)
		ret = ptz_core_relative(&ptz->core, PTZ_AXIS_V, dv);
	ptz_kick_locked(ptz);
	spin_unlock_irqrestore(&ptz->lock, flags);

	return ret ? ret : count;
}
static DEVICE_ATTR_WO(relative);

static ssize_t position_rate_show(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	u32 rate, min_pps, max_pps;

	spin_lock_irqsave(&ptz->lock, flags);
	rate = ptz->core.position_rate;
	min_pps = ptz->core.min_pps;
	max_pps = ptz->core.max_pps;
	spin_unlock_irqrestore(&ptz->lock, flags);

	return scnprintf(buf, PAGE_SIZE, "pps:%u min_pps:%u max_pps:%u\n",
			 rate, min_pps, max_pps);
}

static ssize_t position_rate_store(struct device *dev,
				   struct device_attribute *attr,
				   const char *buf, size_t count)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	unsigned int pps;

	if (kstrtouint(buf, 0, &pps))
		return -EINVAL;
	if (pps < ptz->core.min_pps || pps > ptz->core.max_pps)
		return -EINVAL;

	spin_lock_irqsave(&ptz->lock, flags);
	ptz->core.position_rate = pps;
	spin_unlock_irqrestore(&ptz->lock, flags);

	return count;
}
static DEVICE_ATTR_RW(position_rate);

static ssize_t limits_show(struct device *dev,
			   struct device_attribute *attr, char *buf)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int h_range, v_range;

	spin_lock_irqsave(&ptz->lock, flags);
	h_range = ptz->core.axis[PTZ_AXIS_H].cfg.range;
	v_range = ptz->core.axis[PTZ_AXIS_V].cfg.range;
	spin_unlock_irqrestore(&ptz->lock, flags);

	return scnprintf(buf, PAGE_SIZE, "H_max:%d V_max:%d\n",
			 h_range, v_range);
}

static void ptz_update_ranges(struct fh8626_ptz *ptz, int ax, int range)
{
	struct v4l2_ctrl *abs = ptz->ctrl_abs[ax];

	if (abs)
		v4l2_ctrl_modify_range(abs, 0, range, 1,
				       min_t(s64, abs->default_value, range));
	if (ptz->ctrl_rel[ax])
		v4l2_ctrl_modify_range(ptz->ctrl_rel[ax], -range, range, 1, 0);
}

static ssize_t limits_store(struct device *dev,
			    struct device_attribute *attr,
			    const char *buf, size_t count)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int range[PTZ_CORE_AXES], ax, ret;

	if (sscanf(buf, "%d %d", &range[PTZ_AXIS_H], &range[PTZ_AXIS_V]) != 2)
		return -EINVAL;
	for (ax = 0; ax < PTZ_CORE_AXES; ax++)
		if (range[ax] <= 0 || range[ax] > ptz->range_limit[ax])
			return -EINVAL;

	/* New limits stop travel and invalidate the reference */
	ret = ptz_lock_usable(ptz, &flags);
	if (ret)
		return ret;
	for (ax = 0; ax < PTZ_CORE_AXES; ax++)
		ptz_core_set_range(&ptz->core, ax, range[ax]);
	spin_unlock_irqrestore(&ptz->lock, flags);

	for (ax = 0; ax < PTZ_CORE_AXES; ax++)
		ptz_update_ranges(ptz, ax, range[ax]);

	return count;
}
static DEVICE_ATTR_RW(limits);

static ssize_t stop_store(struct device *dev,
			  struct device_attribute *attr,
			  const char *buf, size_t count)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int ret;

	ret = ptz_lock_usable(ptz, &flags);
	if (ret)
		return ret;
	ptz_stop_all_locked(ptz);
	spin_unlock_irqrestore(&ptz->lock, flags);

	/*
	 * The timer callback retires itself under ptz->lock. Cancelling the
	 * timer here could strand a following command.
	 */
	return count;
}
static DEVICE_ATTR_WO(stop);

static ssize_t status_show(struct device *dev,
			   struct device_attribute *attr, char *buf)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	struct ptz_axis h, v;
	unsigned long flags;
	bool running;

	spin_lock_irqsave(&ptz->lock, flags);
	h = ptz->core.axis[PTZ_AXIS_H];
	v = ptz->core.axis[PTZ_AXIS_V];
	running = ptz->timer_running;
	spin_unlock_irqrestore(&ptz->lock, flags);

	return scnprintf(buf, PAGE_SIZE,
			 "H_mode:%d H_pos:%d H_ref:%s V_mode:%d V_pos:%d V_ref:%s running:%d\n",
			 h.mode, h.position, ptz_ref_menu[h.ref],
			 v.mode, v.position, ptz_ref_menu[v.ref],
			 running ? 1 : 0);
}
static DEVICE_ATTR_RO(status);

static ssize_t calibrate_store(struct device *dev,
			       struct device_attribute *attr,
			       const char *buf, size_t count)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;
	int ret;

	/* Only rebases the estimate to 0; nothing moves, nothing is trusted */
	ret = ptz_lock_usable(ptz, &flags);
	if (ret)
		return ret;
	ptz_core_calibrate(&ptz->core, PTZ_AXIS_H);
	ptz_core_calibrate(&ptz->core, PTZ_AXIS_V);
	spin_unlock_irqrestore(&ptz->lock, flags);

	return count;
}
static DEVICE_ATTR_WO(calibrate);

static struct attribute *fh8626_ptz_attrs[] = {
	&dev_attr_position.attr,
	&dev_attr_relative.attr,
	&dev_attr_position_rate.attr,
	&dev_attr_limits.attr,
	&dev_attr_stop.attr,
	&dev_attr_status.attr,
	&dev_attr_calibrate.attr,
	NULL,
};
ATTRIBUTE_GROUPS(fh8626_ptz);

static int fh8626_ptz_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct fh8626_ptz *ptz = container_of(ctrl->handler,
					      struct fh8626_ptz, ctrls);
	struct ptz_core *c = &ptz->core;
	unsigned long flags;
	int ret;

	ret = ptz_lock_usable(ptz, &flags);
	if (ret)
		return ret;

	switch (ctrl->id) {
	case V4L2_CID_PAN_ABSOLUTE:
		ret = ptz_core_absolute(c, PTZ_AXIS_H, ctrl->val);
		break;
	case V4L2_CID_TILT_ABSOLUTE:
		ret = ptz_core_absolute(c, PTZ_AXIS_V, ctrl->val);
		break;
	case V4L2_CID_PAN_RELATIVE:
		ret = ptz_core_relative(c, PTZ_AXIS_H, ctrl->val);
		break;
	case V4L2_CID_TILT_RELATIVE:
		ret = ptz_core_relative(c, PTZ_AXIS_V, ctrl->val);
		break;
	case V4L2_CID_PAN_SPEED:
		ret = ptz_core_velocity(c, PTZ_AXIS_H, ctrl->val);
		break;
	case V4L2_CID_TILT_SPEED:
		ret = ptz_core_velocity(c, PTZ_AXIS_V, ctrl->val);
		break;
	case V4L2_CID_PAN_RESET:
		ptz_core_home(c, PTZ_AXIS_H);
		break;
	case V4L2_CID_TILT_RESET:
		ptz_core_home(c, PTZ_AXIS_V);
		break;
	case V4L2_CID_FH8626_PTZ_POSITION_RATE:
		c->position_rate = ctrl->val;
		break;
	default:
		ret = -EINVAL;
		break;
	}

	ptz_kick_locked(ptz);
	spin_unlock_irqrestore(&ptz->lock, flags);
	return ret;
}

static int fh8626_ptz_g_volatile_ctrl(struct v4l2_ctrl *ctrl)
{
	struct fh8626_ptz *ptz = container_of(ctrl->handler,
					      struct fh8626_ptz, ctrls);
	struct ptz_core *c = &ptz->core;
	unsigned long flags;
	int ret = 0;

	spin_lock_irqsave(&ptz->lock, flags);
	switch (ctrl->id) {
	case V4L2_CID_PAN_ABSOLUTE:
		ctrl->val = c->axis[PTZ_AXIS_H].position;
		break;
	case V4L2_CID_TILT_ABSOLUTE:
		ctrl->val = c->axis[PTZ_AXIS_V].position;
		break;
	case V4L2_CID_PAN_SPEED:
		ctrl->val = ptz_core_get_velocity(c, PTZ_AXIS_H);
		break;
	case V4L2_CID_TILT_SPEED:
		ctrl->val = ptz_core_get_velocity(c, PTZ_AXIS_V);
		break;
	case V4L2_CID_FH8626_PTZ_PAN_REFERENCE:
		ctrl->val = c->axis[PTZ_AXIS_H].ref;
		break;
	case V4L2_CID_FH8626_PTZ_TILT_REFERENCE:
		ctrl->val = c->axis[PTZ_AXIS_V].ref;
		break;
	case V4L2_CID_FH8626_PTZ_MOVING:
		ctrl->val = ptz_core_moving(c);
		break;
	case V4L2_CID_FH8626_PTZ_PAN_SOFT_MIN:
		ctrl->val = c->axis[PTZ_AXIS_H].cfg.soft_min;
		break;
	case V4L2_CID_FH8626_PTZ_TILT_SOFT_MIN:
		ctrl->val = c->axis[PTZ_AXIS_V].cfg.soft_min;
		break;
	default:
		ret = -EINVAL;
		break;
	}
	spin_unlock_irqrestore(&ptz->lock, flags);
	return ret;
}

static const struct v4l2_ctrl_ops fh8626_ptz_ctrl_ops = {
	.s_ctrl = fh8626_ptz_s_ctrl,
	.g_volatile_ctrl = fh8626_ptz_g_volatile_ctrl,
};

#define PTZ_RO_VOLATILE	(V4L2_CTRL_FLAG_READ_ONLY | V4L2_CTRL_FLAG_VOLATILE)

static const struct v4l2_ctrl_config ptz_ctrl_ref[PTZ_CORE_AXES] = {
	{
		.ops = &fh8626_ptz_ctrl_ops,
		.id = V4L2_CID_FH8626_PTZ_PAN_REFERENCE,
		.name = "Pan Reference",
		.type = V4L2_CTRL_TYPE_MENU,
		.max = V4L2_FH8626_PTZ_REF_FAULT,
		.qmenu = ptz_ref_menu,
		.flags = PTZ_RO_VOLATILE,
	}, {
		.ops = &fh8626_ptz_ctrl_ops,
		.id = V4L2_CID_FH8626_PTZ_TILT_REFERENCE,
		.name = "Tilt Reference",
		.type = V4L2_CTRL_TYPE_MENU,
		.max = V4L2_FH8626_PTZ_REF_FAULT,
		.qmenu = ptz_ref_menu,
		.flags = PTZ_RO_VOLATILE,
	},
};

static const struct v4l2_ctrl_config ptz_ctrl_moving = {
	.ops = &fh8626_ptz_ctrl_ops,
	.id = V4L2_CID_FH8626_PTZ_MOVING,
	.name = "Pan/Tilt Moving",
	.type = V4L2_CTRL_TYPE_BITMASK,
	.max = V4L2_FH8626_PTZ_MOVING_PAN | V4L2_FH8626_PTZ_MOVING_TILT,
	.flags = PTZ_RO_VOLATILE,
};

static const struct v4l2_subdev_core_ops fh8626_ptz_core_ops = {
	.log_status = v4l2_ctrl_subdev_log_status,
	.subscribe_event = v4l2_ctrl_subdev_subscribe_event,
	.unsubscribe_event = v4l2_event_subdev_unsubscribe,
};

static const struct v4l2_subdev_ops fh8626_ptz_subdev_ops = {
	.core = &fh8626_ptz_core_ops,
};

/* Reads "<axis>-<prop>"; returns 1 if present, 0 if absent, or an error */
static int ptz_read_prop(struct device *dev, const char *axis,
			 const char *prop, u32 max, u32 *val)
{
	char name[32];
	int ret;

	snprintf(name, sizeof(name), "%s-%s", axis, prop);
	ret = of_property_read_u32(dev->of_node, name, val);
	if (ret == -EINVAL)
		return 0;
	if (ret)
		return ret;
	if (*val > max) {
		dev_err(dev, "%s %u out of range (max %u)\n", name, *val, max);
		return -EINVAL;
	}
	return 1;
}

static bool ptz_read_bool(struct device *dev, const char *axis,
			  const char *prop)
{
	char name[32];

	snprintf(name, sizeof(name), "%s-%s", axis, prop);
	return of_property_read_bool(dev->of_node, name);
}

static int fh8626_ptz_probe_axis(struct device *dev, struct fh8626_ptz *ptz,
				 int ax, int default_range)
{
	const char *con_id = ptz_axis_name[ax];
	struct ptz_axis_cfg *cfg = &ptz->core.axis[ax].cfg;
	u32 val;
	int i, ret;

	if (gpiod_count(dev, con_id) != PTZ_NUM_COILS)
		return -EINVAL;

	/* Requested low: every phase is off from here on */
	for (i = 0; i < PTZ_NUM_COILS; i++) {
		ptz->coils[ax][i] = devm_gpiod_get_index(dev, con_id, i,
							 GPIOD_OUT_LOW);
		if (IS_ERR(ptz->coils[ax][i])) {
			dev_err(dev, "failed to get coil GPIO %s[%d]: %ld\n",
				con_id, i, PTR_ERR(ptz->coils[ax][i]));
			return PTR_ERR(ptz->coils[ax][i]);
		}
		/* The coils are driven from the timer callback */
		if (gpiod_cansleep(ptz->coils[ax][i])) {
			dev_err(dev, "coil GPIO %s[%d] must not sleep\n",
				con_id, i);
			return -EINVAL;
		}
	}

	cfg->range = default_range;
	ret = ptz_read_prop(dev, con_id, "upbound", PTZ_MAX_RANGE, &val);
	if (ret < 0)
		return ret;
	if (ret) {
		if (!val)
			return -EINVAL;
		cfg->range = val;
	}
	ptz->range_limit[ax] = cfg->range;

	cfg->invert_dir = ptz_read_bool(dev, con_id, "invert-dir");
	cfg->home_to_upbound = ptz_read_bool(dev, con_id, "home-to-upbound");

	ret = ptz_read_prop(dev, con_id, "home-pre-cycles", cfg->range, &val);
	if (ret < 0)
		return ret;
	cfg->home_pre_cycles = ret ? val : 0;

	ret = ptz_read_prop(dev, con_id, "soft-min", cfg->range, &val);
	if (ret < 0)
		return ret;
	cfg->soft_min = ret ? val : 0;

	return 0;
}

static int fh8626_ptz_parse_dt(struct device *dev, struct fh8626_ptz *ptz,
			       u32 *def_pos)
{
	struct device_node *np = dev->of_node;
	struct ptz_core *c = &ptz->core;
	u32 max_pps = PTZ_DEFAULT_MAX_PPS, min_pps = PTZ_MIN_PPS, val;
	bool seq, ilv;
	int ret;

	if (!of_property_read_u32(np, "max-pps", &val)) {
		if (val < PTZ_MIN_PPS || val > PTZ_DEFAULT_MAX_PPS)
			return -EINVAL;
		max_pps = val;
	}
	if (!of_property_read_u32(np, "min-pps", &val)) {
		if (val < PTZ_MIN_PPS || val > max_pps)
			return -EINVAL;
		min_pps = val;
	}
	ptz_core_init(c, max_pps, min_pps);

	if (!of_property_read_u32(np, "positioning-pps", &val)) {
		if (val < min_pps || val > max_pps)
			return -EINVAL;
		c->position_rate = val;
	}
	if (!of_property_read_u32(np, "ramp-cycles", &val)) {
		if (val > PTZ_MAX_RAMP_CYCLES)
			return -EINVAL;
		c->ramp_cycles = val;
	}

	seq = of_property_read_bool(np, "sequential-axes");
	ilv = of_property_read_bool(np, "interleave-axes");
	if (seq && ilv) {
		dev_err(dev, "sequential-axes and interleave-axes conflict\n");
		return -EINVAL;
	}
	c->policy = ilv ? PTZ_AXES_INTERLEAVED :
		    seq ? PTZ_AXES_SEQUENTIAL : PTZ_AXES_SIMULTANEOUS;
	c->require_homing = of_property_read_bool(np, "require-homing");

	ret = fh8626_ptz_probe_axis(dev, ptz, PTZ_AXIS_H, PTZ_DEFAULT_H_RANGE);
	if (ret)
		return ret;
	ret = fh8626_ptz_probe_axis(dev, ptz, PTZ_AXIS_V, PTZ_DEFAULT_V_RANGE);
	if (ret)
		return ret;

	/* The position userspace returns to after a reference; no motion */
	def_pos[PTZ_AXIS_H] = 0;
	def_pos[PTZ_AXIS_V] = 0;
	ret = of_property_read_u32_array(np, "default-position", def_pos,
					 PTZ_CORE_AXES);
	if (ret && ret != -EINVAL)
		return ret;
	if (def_pos[PTZ_AXIS_H] > c->axis[PTZ_AXIS_H].cfg.range ||
	    def_pos[PTZ_AXIS_V] > c->axis[PTZ_AXIS_V].cfg.range)
		return -EINVAL;

	c->set_coils = ptz_set_coils;
	c->ctx = ptz;
	return 0;
}

static int fh8626_ptz_init_ctrls(struct device *dev, struct fh8626_ptz *ptz,
				 const u32 *def_pos)
{
	static const u32 abs_id[] = { V4L2_CID_PAN_ABSOLUTE,
				      V4L2_CID_TILT_ABSOLUTE };
	static const u32 rel_id[] = { V4L2_CID_PAN_RELATIVE,
				      V4L2_CID_TILT_RELATIVE };
	static const u32 speed_id[] = { V4L2_CID_PAN_SPEED,
					V4L2_CID_TILT_SPEED };
	static const u32 reset_id[] = { V4L2_CID_PAN_RESET,
					V4L2_CID_TILT_RESET };
	static const char * const soft_min_name[] = { "Pan Soft Minimum",
						      "Tilt Soft Minimum" };
	static const u32 soft_min_id[] = { V4L2_CID_FH8626_PTZ_PAN_SOFT_MIN,
					   V4L2_CID_FH8626_PTZ_TILT_SOFT_MIN };
	struct v4l2_ctrl_handler *hdl = &ptz->ctrls;
	const struct v4l2_ctrl_ops *ops = &fh8626_ptz_ctrl_ops;
	struct ptz_core *c = &ptz->core;
	struct v4l2_ctrl_config soft_min = {
		.ops = ops,
		.type = V4L2_CTRL_TYPE_INTEGER,
		.step = 1,
		.flags = PTZ_RO_VOLATILE,
	};
	struct v4l2_ctrl_config rate = {
		.ops = ops,
		.id = V4L2_CID_FH8626_PTZ_POSITION_RATE,
		.name = "Pan/Tilt Position Rate",
		.type = V4L2_CTRL_TYPE_INTEGER,
		.min = c->min_pps,
		.max = c->max_pps,
		.step = 1,
		.def = c->position_rate,
	};
	struct v4l2_ctrl *ctrl;
	int ax, ret;

	mutex_init(&ptz->ctrl_lock);
	ret = v4l2_ctrl_handler_init(hdl, 16);
	if (ret) {
		mutex_destroy(&ptz->ctrl_lock);
		return ret;
	}
	hdl->lock = &ptz->ctrl_lock;

	for (ax = 0; ax < PTZ_CORE_AXES; ax++) {
		int range = c->axis[ax].cfg.range;

		/*
		 * Volatile reads report the live estimate. Without
		 * EXECUTE_ON_WRITE the framework drops a write equal to the
		 * cached value, so a move would silently not start.
		 */
		ctrl = v4l2_ctrl_new_std(hdl, ops, abs_id[ax], 0, range, 1,
					 def_pos[ax]);
		if (ctrl)
			ctrl->flags |= V4L2_CTRL_FLAG_VOLATILE |
				       V4L2_CTRL_FLAG_EXECUTE_ON_WRITE;
		ptz->ctrl_abs[ax] = ctrl;

		ptz->ctrl_rel[ax] = v4l2_ctrl_new_std(hdl, ops, rel_id[ax],
						      -range, range, 1, 0);

		/* Signed rate in transitions per second; 0 stops the axis */
		ctrl = v4l2_ctrl_new_std(hdl, ops, speed_id[ax],
					 -(s32)c->max_pps, c->max_pps, 1, 0);
		if (ctrl)
			ctrl->flags |= V4L2_CTRL_FLAG_VOLATILE |
				       V4L2_CTRL_FLAG_EXECUTE_ON_WRITE;

		v4l2_ctrl_new_std(hdl, ops, reset_id[ax], 0, 0, 0, 0);

		v4l2_ctrl_new_custom(hdl, &ptz_ctrl_ref[ax], NULL);

		soft_min.id = soft_min_id[ax];
		soft_min.name = soft_min_name[ax];
		soft_min.max = ptz->range_limit[ax];
		soft_min.def = c->axis[ax].cfg.soft_min;
		v4l2_ctrl_new_custom(hdl, &soft_min, NULL);
	}
	v4l2_ctrl_new_custom(hdl, &ptz_ctrl_moving, NULL);
	v4l2_ctrl_new_custom(hdl, &rate, NULL);

	if (hdl->error) {
		ret = hdl->error;
		dev_err(dev, "failed to create V4L2 controls: %d\n", ret);
		v4l2_ctrl_handler_free(hdl);
		mutex_destroy(&ptz->ctrl_lock);
		return ret;
	}
	return 0;
}

static void fh8626_ptz_shutdown(struct platform_device *pdev);

static int fh8626_ptz_probe(struct platform_device *pdev)
{
	static const char * const policy_name[] = {
		"simultaneous", "sequential", "interleaved"
	};
	struct device *dev = &pdev->dev;
	struct fh8626_ptz *ptz;
	u32 def_pos[PTZ_CORE_AXES];
	int ret;

	if (!dev->of_node)
		return -ENODEV;

	ptz = devm_kzalloc(dev, sizeof(*ptz), GFP_KERNEL);
	if (!ptz)
		return -ENOMEM;

	spin_lock_init(&ptz->lock);

	ret = fh8626_ptz_parse_dt(dev, ptz, def_pos);
	if (ret)
		return ret;
	ptz->timer_interval = ktime_set(0, NSEC_PER_SEC / ptz->core.tick_hz);

	hrtimer_init(&ptz->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	ptz->timer.function = fh8626_ptz_timer_func;

	platform_set_drvdata(pdev, ptz);
	ret = sysfs_create_groups(&dev->kobj, fh8626_ptz_groups);
	if (ret) {
		dev_err(dev, "failed to create sysfs attributes: %d\n", ret);
		/* A partly created group may already have taken a command */
		fh8626_ptz_shutdown(pdev);
		return ret;
	}

	ret = v4l2_device_register(dev, &ptz->v4l2_dev);
	if (ret) {
		dev_err(dev, "failed to register V4L2 device: %d\n", ret);
		goto err_sysfs;
	}

	ret = fh8626_ptz_init_ctrls(dev, ptz, def_pos);
	if (ret)
		goto err_v4l2_dev;

	v4l2_subdev_init(&ptz->sd, &fh8626_ptz_subdev_ops);
	ptz->sd.owner = THIS_MODULE;
	ptz->sd.dev = dev;
	strlcpy(ptz->sd.name, "fh8626-ptz", sizeof(ptz->sd.name));
	ptz->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE | V4L2_SUBDEV_FL_HAS_EVENTS;
	ptz->sd.ctrl_handler = &ptz->ctrls;

	ptz->sd.entity.function = MEDIA_ENT_F_LENS;
	ret = media_entity_pads_init(&ptz->sd.entity, 0, NULL);
	if (ret) {
		dev_err(dev, "failed to init media entity: %d\n", ret);
		goto err_ctrls;
	}

	ret = v4l2_device_register_subdev(&ptz->v4l2_dev, &ptz->sd);
	if (ret) {
		dev_err(dev, "failed to register V4L2 subdev: %d\n", ret);
		goto err_entity;
	}

	ret = v4l2_device_register_subdev_nodes(&ptz->v4l2_dev);
	if (ret) {
		dev_err(dev, "failed to register subdev devnodes: %d\n", ret);
		goto err_subdev;
	}

	dev_info(dev, "pan %d, tilt %d cycles, %u..%u pps, %s axes%s\n",
		 ptz->core.axis[PTZ_AXIS_H].cfg.range,
		 ptz->core.axis[PTZ_AXIS_V].cfg.range,
		 ptz->core.min_pps, ptz->core.max_pps,
		 policy_name[ptz->core.policy],
		 ptz->core.require_homing ? ", homing required" : "");
	return 0;

err_subdev:
	v4l2_device_unregister_subdev(&ptz->sd);
err_entity:
	media_entity_cleanup(&ptz->sd.entity);
err_ctrls:
	v4l2_ctrl_handler_free(&ptz->ctrls);
	mutex_destroy(&ptz->ctrl_lock);
err_v4l2_dev:
	v4l2_device_unregister(&ptz->v4l2_dev);
err_sysfs:
	sysfs_remove_groups(&dev->kobj, fh8626_ptz_groups);
	fh8626_ptz_shutdown(pdev);
	return ret;
}

/* Stop both axes, coils off, and keep new commands out via *flag */
static void ptz_halt(struct fh8626_ptz *ptz, bool *flag)
{
	unsigned long flags;

	spin_lock_irqsave(&ptz->lock, flags);
	*flag = true;
	ptz_stop_all_locked(ptz);
	spin_unlock_irqrestore(&ptz->lock, flags);
	hrtimer_cancel(&ptz->timer);
	spin_lock_irqsave(&ptz->lock, flags);
	ptz->timer_running = false;
	spin_unlock_irqrestore(&ptz->lock, flags);
}

static void fh8626_ptz_shutdown(struct platform_device *pdev)
{
	struct fh8626_ptz *ptz = platform_get_drvdata(pdev);

	ptz_halt(ptz, &ptz->shutting_down);
}

static int fh8626_ptz_remove(struct platform_device *pdev)
{
	struct fh8626_ptz *ptz = platform_get_drvdata(pdev);

	sysfs_remove_groups(&pdev->dev.kobj, fh8626_ptz_groups);
	fh8626_ptz_shutdown(pdev);
	v4l2_device_unregister_subdev(&ptz->sd);
	media_entity_cleanup(&ptz->sd.entity);
	v4l2_ctrl_handler_free(&ptz->ctrls);
	mutex_destroy(&ptz->ctrl_lock);
	v4l2_device_unregister(&ptz->v4l2_dev);
	return 0;
}

static int fh8626_ptz_suspend(struct device *dev)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);

	/* A reference sequence cut short here ends in FAULT */
	ptz_halt(ptz, &ptz->suspended);
	return 0;
}

static int fh8626_ptz_resume(struct device *dev)
{
	struct fh8626_ptz *ptz = dev_get_drvdata(dev);
	unsigned long flags;

	spin_lock_irqsave(&ptz->lock, flags);
	/* Travel after suspend requires a new command. */
	ptz->suspended = false;
	spin_unlock_irqrestore(&ptz->lock, flags);
	return 0;
}

static const struct dev_pm_ops fh8626_ptz_pm_ops = {
	.suspend = fh8626_ptz_suspend,
	.resume = fh8626_ptz_resume,
	.freeze = fh8626_ptz_suspend,
	.thaw = fh8626_ptz_resume,
	.poweroff = fh8626_ptz_suspend,
	.restore = fh8626_ptz_resume,
};

static const struct of_device_id fh8626_ptz_of_match[] = {
	{ .compatible = "fullhan,fh8626-ptz" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, fh8626_ptz_of_match);

static struct platform_driver fh8626_ptz_driver = {
	.probe		= fh8626_ptz_probe,
	.remove		= fh8626_ptz_remove,
	.shutdown	= fh8626_ptz_shutdown,
	.driver		= {
		.name		= "fh8626-ptz",
		.of_match_table	= fh8626_ptz_of_match,
		.pm		= &fh8626_ptz_pm_ops,
	},
};

module_platform_driver(fh8626_ptz_driver);

MODULE_AUTHOR("Difan Zhang");
MODULE_DESCRIPTION("Fullhan FH8626 GPIO pan/tilt stepper motor driver");
MODULE_LICENSE("GPL v2");
