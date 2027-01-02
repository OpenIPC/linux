// SPDX-License-Identifier: GPL-2.0-only
/*
 * Grain Media GM8126 image signal processor (ISP210): 1280x800 raw Bayer in, the
 * middle 1280x720 out as YCbCr 4:2:2, over an internal bus to the capture unit.
 *
 * Registers: GM8125/GM8126/GM8128 data sheet rev 0.4, chapters 4 (PMU) and 20.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/math.h>
#include <linux/math64.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>
#include <linux/sizes.h>
#include <linux/unaligned.h>
#include <media/v4l2-async.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fwnode.h>
#include <media/v4l2-subdev.h>

#define PMU_POWER		0x0c
#define PMU_ISP_OFF		BIT(12)
#define PMU_CLOCKS		0x28
#define PMU_CAPTURE_CLOCK	GENMASK(21, 20)	/* 0: the sensor's */
#define PMU_GATES		0x38
#define PMU_CAPTURE_CLOCK_OFF	BIT(25)
#define ISP_FUNCTION		0x000
#define ISP_CAPTURE		BIT(31)
#define ISP_GAMMA		BIT(5)
#define ISP_AEWB		BIT(16)	/* AE and AWB statistics */
#define ISP_RESET		0x008
#define ISP_SW_RESET		BIT(28)
#define ISP_RESET_DELAY		GENMASK(27, 24)
#define ISP_GAMMA_CONTROL	0x018
#define ISP_GAMMA_SINGLE_LUT	BIT(0)
#define ISP_PRECISION		0x050
#define ISP_BLACK_PRECISION	GENMASK(17, 16)
#define ISP_GAIN_RB		0x098
#define ISP_GAIN_G		0x09c
#define ISP_DMA_CONTROL		0x200
#define ISP_DMA_PINGPONG	BIT(22)
#define ISP_AE_BASE(bank)	(0x290 + (bank) * 4)
#define ISP_AWB_BASE(bank)	(0x298 + (bank) * 4)
#define ISP_READY		0x3e0
#define ISP_AE_READY(bank)	(0xf << ((bank) * 4))
#define ISP_STATUS		0x3e4
#define ISP_FRAME_END		BIT(18)
#define ISP_INTERRUPT		0x3e8
#define ISP_AE_INTERRUPT	BIT(0)
#define ISP_INTERRUPT_MASK	0x3ec
#define ISP_INPUT_SIZE		0x3d0
#define ISP_OUTPUT_SIZE		0x3d4
#define ISP_FRAME_COUNTER	0x3d8
#define ISP_INTERRUPTS		(GENMASK(31, 30) | GENMASK(27, 22) | \
				 GENMASK(20, 15) | BIT(12) | BIT(8) | \
				 BIT(4) | BIT(0))
#define ISP_SINK			0
#define ISP_SOURCE		1
#define ISP_WIDTH		1280
#define ISP_SENSOR_HEIGHT	800
#define ISP_HEIGHT		720
#define ISP_CROP_TOP		40
#define ISP_DIGITAL_UNITY	1024
/* what the ISP can write: 12292 and 98308 bytes, rounded up */
#define ISP_AE_BYTES		SZ_16K
#define ISP_AWB_BYTES		SZ_128K
/* 8x8 windows of 158x88 pixels, whose sums are 12 bytes apart */
#define ISP_AE_WINDOWS		64
#define ISP_AE_PIXELS		(158 * 88)
/* mean brightness before gamma, in 1/256 of 0-255 */
#define ISP_AE_TARGET		(70U * 256)
/* frames before a change is seen */
#define ISP_AE_DELAY		2
/* frames before trying again; the sensor reports its errors */
#define ISP_AE_RETRY		30
/* three frames at the sensor's longest frame length, 2.6 s */
#define ISP_INPUT_TIMEOUT_US	8000000

struct gm_isp210 {
	struct v4l2_subdev sd;
	struct media_pad pads[2];
	struct v4l2_async_notifier notifier;
	struct v4l2_subdev *sensor;
	unsigned int sensor_pad;
	struct regmap *regs;
	struct regmap *pmu;
	struct clk *clk;
	/* Serializes active pad state and stream transitions. */
	struct mutex lock;

	int irq;
	void *ae;
	dma_addr_t ae_dma;

	/* its lock, the sensor's, protects the rest */
	struct v4l2_ctrl_handler controls;
	struct {
		struct v4l2_ctrl *mode;
		struct v4l2_ctrl *lines;
	} exposure;
	struct {
		struct v4l2_ctrl *automatic;
		struct v4l2_ctrl *analogue;
		struct v4l2_ctrl *digital;
	} gain;
	struct v4l2_ctrl *mains;
	struct v4l2_ctrl *sensor_lines;
	struct v4l2_ctrl *sensor_gain;
	struct v4l2_ctrl *sensor_vblank;
	u32 line_rate;
	u32 digital_gain;
	/* gains that go with the exposure set last */
	u32 next_gain;
	u32 next_digital_gain;
	bool gains_pending;
	unsigned int skip;	/* frames */
	bool on_target;
	bool changed;		/* so work it out again */
};

static inline struct gm_isp210 *to_isp(struct v4l2_subdev *sd)
{
	return container_of(sd, struct gm_isp210, sd);
}

static void isp_set_digital_gain(struct gm_isp210 *isp, u32 digital)
{
	isp->digital_gain = digital;
	/* set again when streaming starts */
	if (pm_runtime_get_if_in_use(isp->sd.dev) <= 0)
		return;
	regmap_write(isp->regs, ISP_GAIN_RB, digital << 16 | digital);
	regmap_write(isp->regs, ISP_GAIN_G, digital);
	pm_runtime_put(isp->sd.dev);
}

/* The OV9710's gain in 1/16: each sixteen values double it. */
static u32 isp_sensor_gain(u32 value)
{
	return (16 + value % 16) << (value / 16);
}

/*
 * One step towards the target: a longer exposure first, then more gain in the
 * sensor, and the ISP's own gain for what is left.
 */
static void isp_ae_step(struct gm_isp210 *isp, u32 mean, bool auto_exposure,
			bool auto_gain)
{
	u32 lines = isp->sensor_lines->cur.val;
	u32 gain = isp->sensor_gain->cur.val;
	u32 max_lines = isp->sensor_lines->maximum;
	u32 max_gain = isp->sensor_gain->maximum;
	u32 digital = isp->digital_gain;
	u32 ratio, half_cycle, whole;
	u64 wanted;
	int ret;

	/* at least twice, or it can't get from one line to two */
	ratio = clamp(ISP_AE_TARGET * 1024 / max(mean, 1U), 512U, 2048U);
	wanted = div_u64((u64)lines * isp_sensor_gain(gain) * digital * ratio, 1024);

	if (auto_exposure) {
		u32 rest = auto_gain ? 16 * ISP_DIGITAL_UNITY : isp_sensor_gain(gain) * digital;

		lines = clamp_t(u64, div_u64(wanted, rest), 1, max_lines);
		/*
		 * Mains light flickers twice a cycle, so expose for whole
		 * half-cycles, or nearly, where gain can make up for it.
		 */
		half_cycle = isp->mains->cur.val == V4L2_CID_POWER_LINE_FREQUENCY_50HZ ?
			     isp->line_rate / 100 : isp->line_rate / 120;
		whole = rounddown(lines + half_cycle / 32, half_cycle);
		if (auto_gain && whole && whole < lines &&
		    isp->mains->cur.val != V4L2_CID_POWER_LINE_FREQUENCY_DISABLED &&
		    (u64)whole * isp_sensor_gain(max_gain) * 2 * ISP_DIGITAL_UNITY >= wanted)
			lines = whole;
	}
	if (auto_gain) {
		for (gain = max_gain; gain; gain--)
			if ((u64)lines * isp_sensor_gain(gain) * ISP_DIGITAL_UNITY <= wanted)
				break;
		digital = clamp_t(u64, div_u64(wanted, lines * isp_sensor_gain(gain)),
				  ISP_DIGITAL_UNITY, 2 * ISP_DIGITAL_UNITY);
	}
	if (lines == isp->sensor_lines->cur.val &&
	    gain == isp->sensor_gain->cur.val && digital == isp->digital_gain)
		return;

	/*
	 * The exposure takes a frame longer than the gains to show. Set them a
	 * frame later, or the picture flashes when one is traded for the other.
	 */
	ret = __v4l2_ctrl_s_ctrl(isp->sensor_lines, lines);
	isp->next_gain = gain;
	isp->next_digital_gain = digital;
	isp->gains_pending = !ret;
	isp->skip = ret ? ISP_AE_RETRY : ISP_AE_DELAY;
	isp->changed = ret;
}

static void isp_ae_set_gains(struct gm_isp210 *isp)
{
	isp->gains_pending = false;
	if (__v4l2_ctrl_s_ctrl(isp->sensor_gain, isp->next_gain)) {
		isp->skip = ISP_AE_RETRY;
		isp->changed = true;
	} else {
		isp_set_digital_gain(isp, isp->next_digital_gain);
	}
}

static void isp_ae_update(struct gm_isp210 *isp, const u8 *windows)
{
	bool auto_exposure, auto_gain;
	unsigned int i;
	u32 mean, error;
	u64 sum = 0;

	for (i = 0; i < ISP_AE_WINDOWS; i++)
		sum += get_unaligned_le24(windows + i * 12);
	mean = div_u64(sum * 256, ISP_AE_WINDOWS * ISP_AE_PIXELS);
	error = abs_diff(mean, ISP_AE_TARGET);

	mutex_lock(isp->controls.lock);
	auto_exposure = isp->exposure.mode->cur.val == V4L2_EXPOSURE_AUTO;
	auto_gain = isp->gain.automatic->cur.val;
	if (isp->gains_pending)
		isp_ae_set_gains(isp);
	if (isp->skip) {
		isp->skip--;
	} else if (auto_exposure || auto_gain) {
		/* once there, stay until it is off by more */
		isp->on_target = !isp->changed &&
				 error <= (isp->on_target ? 6 : 3) * 256;
		isp->changed = false;
		if (!isp->on_target)
			isp_ae_step(isp, mean, auto_exposure, auto_gain);
	}
	mutex_unlock(isp->controls.lock);
}

static irqreturn_t isp_ae_irq(int irq, void *data)
{
	struct gm_isp210 *isp = data;
	const u8 *newest = NULL;
	u32 value, done = 0;
	unsigned int i;

	regmap_read(isp->regs, ISP_INTERRUPT, &value);
	if (!(value & ISP_AE_INTERRUPT))
		return IRQ_NONE;
	regmap_write(isp->regs, ISP_INTERRUPT, ISP_AE_INTERRUPT);
	regmap_read(isp->regs, ISP_READY, &value);
	for (i = 0; i < 2; i++) {
		const u8 *bank = isp->ae + i * ISP_AE_BYTES;

		if ((value & ISP_AE_READY(i)) != ISP_AE_READY(i))
			continue;
		done |= ISP_AE_READY(i);
		/* both, when this runs late; they start with a frame number */
		if (!newest || (s16)(get_unaligned_le16(bank) -
				     get_unaligned_le16(newest)) > 0)
			newest = bank;
	}
	if (newest)
		isp_ae_update(isp, newest + 4);
	/* the ISP doesn't write to them before this */
	regmap_write(isp->regs, ISP_READY, done);
	return IRQ_HANDLED;
}

static int isp_reset(struct gm_isp210 *isp)
{
	unsigned int value;
	int ret;

	ret = regmap_write(isp->regs, ISP_RESET,
			   ISP_SW_RESET | FIELD_PREP(ISP_RESET_DELAY, 15));
	if (ret)
		return ret;
	return regmap_read_poll_timeout(isp->regs, ISP_RESET, value,
					!(value & ISP_SW_RESET), 10, 100000);
}

static int isp_ae_setup(struct gm_isp210 *isp)
{
	u32 ae = isp->ae_dma, awb = isp->ae_dma + 2 * ISP_AE_BYTES;
	const struct reg_sequence setup[] = {
		{ ISP_AE_BASE(0), ae >> 2 },
		{ ISP_AE_BASE(1), (ae + ISP_AE_BYTES) >> 2 },
		/* comes with AE, and isn't used */
		{ ISP_AWB_BASE(0), awb >> 2 },
		{ ISP_AWB_BASE(1), awb >> 2 },
		{ ISP_READY, 0xffff },
		{ ISP_INTERRUPT, ISP_AE_INTERRUPT },
	};
	int ret;

	ret = regmap_update_bits(isp->regs, ISP_DMA_CONTROL,
				 ISP_DMA_PINGPONG, ISP_DMA_PINGPONG);
	if (!ret)
		ret = regmap_multi_reg_write(isp->regs, setup, ARRAY_SIZE(setup));
	if (!ret)
		ret = regmap_update_bits(isp->regs, ISP_INTERRUPT_MASK,
					 ISP_AE_INTERRUPT, 0);
	if (ret)
		return ret;

	mutex_lock(isp->controls.lock);
	isp_set_digital_gain(isp, isp->digital_gain);
	isp->gains_pending = false;
	isp->skip = ISP_AE_DELAY;
	isp->changed = true;
	mutex_unlock(isp->controls.lock);
	return 0;
}

/* Needs the sensor's clock, to let the ISP finish writing to memory. */
static void isp_ae_stop(struct gm_isp210 *isp)
{
	unsigned int value;
	int ret;

	disable_irq(isp->irq);
	regmap_update_bits(isp->regs, ISP_FUNCTION, ISP_AEWB, 0);
	regmap_write(isp->regs, ISP_STATUS, ISP_FRAME_END);
	ret = regmap_read_poll_timeout(isp->regs, ISP_STATUS, value,
				       value & ISP_FRAME_END, 1000, 100000);
	/* no sensor, or a slow one */
	if (ret)
		ret = isp_reset(isp);
	if (ret)
		dev_err(isp->sd.dev, "reset failed: %d\n", ret);
}

static int isp_get_volatile_ctrl(struct v4l2_ctrl *ctrl)
{
	struct gm_isp210 *isp = container_of(ctrl->handler, struct gm_isp210, controls);

	if (ctrl->id == V4L2_CID_EXPOSURE_AUTO) {
		isp->exposure.lines->val = isp->sensor_lines->cur.val;
	} else {
		isp->gain.analogue->val = isp->sensor_gain->cur.val;
		isp->gain.digital->val = isp->digital_gain;
	}
	return 0;
}

static int isp_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct gm_isp210 *isp = container_of(ctrl->handler, struct gm_isp210, controls);
	int ret = 0;

	switch (ctrl->id) {
	case V4L2_CID_EXPOSURE_AUTO:
		if (ctrl->val == V4L2_EXPOSURE_AUTO)
			break;
		ret = __v4l2_ctrl_s_ctrl(isp->sensor_lines, isp->exposure.lines->val);
		break;
	case V4L2_CID_AUTOGAIN:
		if (ctrl->val)
			break;
		ret = __v4l2_ctrl_s_ctrl(isp->sensor_gain, isp->gain.analogue->val);
		if (!ret)
			isp_set_digital_gain(isp, isp->gain.digital->val);
		break;
	case V4L2_CID_VBLANK:
		ret = __v4l2_ctrl_s_ctrl(isp->sensor_vblank, ctrl->val);
		if (ret)
			break;
		/* the longest exposure depends on it */
		ret = __v4l2_ctrl_modify_range(isp->exposure.lines,
					       isp->sensor_lines->minimum,
					       isp->sensor_lines->maximum, 1,
					       isp->sensor_lines->default_value);
		break;
	case V4L2_CID_POWER_LINE_FREQUENCY:
		break;
	default:
		return -EINVAL;
	}
	isp->gains_pending = false;
	isp->skip = ISP_AE_DELAY;
	isp->changed = true;
	return ret;
}

static const struct v4l2_ctrl_ops isp_ctrl_ops = {
	.g_volatile_ctrl = isp_get_volatile_ctrl,
	.s_ctrl = isp_set_ctrl,
};

static int isp_init_controls(struct gm_isp210 *isp, struct v4l2_subdev *sensor)
{
	struct v4l2_ctrl_handler *handler = &isp->controls;
	struct v4l2_ctrl *hblank, *rate;

	isp->sensor_lines = v4l2_ctrl_find(sensor->ctrl_handler, V4L2_CID_EXPOSURE);
	isp->sensor_gain = v4l2_ctrl_find(sensor->ctrl_handler, V4L2_CID_ANALOGUE_GAIN);
	isp->sensor_vblank = v4l2_ctrl_find(sensor->ctrl_handler, V4L2_CID_VBLANK);
	hblank = v4l2_ctrl_find(sensor->ctrl_handler, V4L2_CID_HBLANK);
	rate = v4l2_ctrl_find(sensor->ctrl_handler, V4L2_CID_PIXEL_RATE);
	if (!isp->sensor_lines || !isp->sensor_gain || !isp->sensor_vblank ||
	    !hblank || !rate)
		return -EINVAL;
	isp->line_rate = div_u64(v4l2_ctrl_g_ctrl_int64(rate),
				 ISP_WIDTH + v4l2_ctrl_g_ctrl(hblank));
	isp->digital_gain = ISP_DIGITAL_UNITY;

	v4l2_ctrl_handler_init(handler, 16);
	isp->exposure.mode =
		v4l2_ctrl_new_std_menu(handler, &isp_ctrl_ops, V4L2_CID_EXPOSURE_AUTO,
				       V4L2_EXPOSURE_MANUAL, 0, V4L2_EXPOSURE_AUTO);
	isp->exposure.lines =
		v4l2_ctrl_new_std(handler, &isp_ctrl_ops, V4L2_CID_EXPOSURE,
				  isp->sensor_lines->minimum, isp->sensor_lines->maximum,
				  1, isp->sensor_lines->default_value);
	isp->gain.automatic =
		v4l2_ctrl_new_std(handler, &isp_ctrl_ops, V4L2_CID_AUTOGAIN, 0, 1, 1, 1);
	isp->gain.analogue =
		v4l2_ctrl_new_std(handler, &isp_ctrl_ops, V4L2_CID_ANALOGUE_GAIN,
				  isp->sensor_gain->minimum, isp->sensor_gain->maximum,
				  1, isp->sensor_gain->default_value);
	isp->gain.digital =
		v4l2_ctrl_new_std(handler, &isp_ctrl_ops, V4L2_CID_DIGITAL_GAIN,
				  ISP_DIGITAL_UNITY, 2 * ISP_DIGITAL_UNITY, 1,
				  ISP_DIGITAL_UNITY);
	isp->mains =
		v4l2_ctrl_new_std_menu(handler, &isp_ctrl_ops,
				       V4L2_CID_POWER_LINE_FREQUENCY,
				       V4L2_CID_POWER_LINE_FREQUENCY_60HZ, 0,
				       V4L2_CID_POWER_LINE_FREQUENCY_60HZ);
	v4l2_ctrl_new_std(handler, &isp_ctrl_ops, V4L2_CID_VBLANK,
			  isp->sensor_vblank->minimum, isp->sensor_vblank->maximum, 1,
			  v4l2_ctrl_g_ctrl(isp->sensor_vblank));
	/* the sensor's others */
	v4l2_ctrl_add_handler(handler, sensor->ctrl_handler, NULL, true);
	if (handler->error) {
		int ret = handler->error;

		v4l2_ctrl_handler_free(handler);
		return ret;
	}
	v4l2_ctrl_auto_cluster(2, &isp->exposure.mode, V4L2_EXPOSURE_MANUAL, true);
	v4l2_ctrl_auto_cluster(3, &isp->gain.automatic, 0, true);
	/* these set the sensor's, and AE sets both */
	handler->lock = sensor->ctrl_handler->lock;
	isp->sd.ctrl_handler = handler;
	return 0;
}

static int isp_ae_init(struct gm_isp210 *isp, struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	int ret;

	isp->ae = dmam_alloc_coherent(dev, 2 * ISP_AE_BYTES + ISP_AWB_BYTES,
				      &isp->ae_dma, GFP_KERNEL);
	if (!isp->ae)
		return -ENOMEM;
	isp->irq = platform_get_irq_byname(pdev, "statistics");
	if (isp->irq < 0)
		return isp->irq;
	ret = devm_request_threaded_irq(dev, isp->irq, NULL, isp_ae_irq,
					IRQF_ONESHOT | IRQF_NO_AUTOEN,
					dev_name(dev), isp);
	return ret ? dev_err_probe(dev, ret, "statistics interrupt failed\n") : 0;
}

/*
 * A TV-IP862IC's own settings in daylight. Everything else the ISP can do stays
 * off, but for the gamma below and the exposure statistics.
 */
static const struct reg_sequence isp_fixed_setup[] = {
	{ 0x00c, 0x00000000 },	/* continuous capture from the sensor */
	{ 0x014, 0x00000e21 },	/* 10-bit BGGR, HREF and VSYNC active high */
	{ 0x020, ISP_SENSOR_HEIGHT << 16 | ISP_WIDTH },	/* sensor size */
	{ 0x024, ISP_CROP_TOP << 16 },			/* window start */
	{ 0x028, ISP_HEIGHT << 16 | ISP_WIDTH },	/* window size */
	{ 0x02c, 0x000800a0 },				/* blanking */
	{ 0x030, ISP_HEIGHT << 16 | ISP_WIDTH },	/* scaled size */
	{ 0x034, 0x00000000 },				/* output crop start */
	{ 0x038, ISP_HEIGHT << 16 | ISP_WIDTH },	/* output crop size */
	{ 0x03c, 0x00000005 },	/* YCbCr 4:2:2, full range */
	{ 0x058, 0x03030303 },	/* black level: R, B, Gr, Gb */
	{ 0x090, 0x07d404a4 },	/* white balance, 1024 = 1: B, R */
	{ 0x094, 0x04000400 },	/* Gb, Gr */
	{ 0x0a0, 0x0f6a0526 },	/* colour correction matrix */
	{ 0x0a4, 0x00000f2b },
	{ 0x0a8, 0x051a0f48 },
	{ 0x0ac, 0x00000f7c },
	{ 0x0b0, 0x0cb30031 },
	{ 0x0b4, 0x000006ef },
	{ 0x0b8, 0x0e540200 },	/* RGB to YCbCr matrix */
	{ 0x0bc, 0x00000fad },
	{ 0x0c0, 0x02590132 },
	{ 0x0c4, 0x00000074 },
	{ 0x0c8, 0x0ead0f54 },
	{ 0x0cc, 0x00000200 },
	{ 0x0ec, 0x01000100 },
	{ 0x100, 0x00000510 },	/* AE from before gamma, keeping unread results */
	{ 0x110, 0x00080008 },	/* AE windows: start */
	{ 0x114, 88 << 16 | 158 },	/* size */
	{ 0x118, 0x00080008 },	/* number */
	{ 0x11c, 0x00000000 },	/* gaps */
	{ 0x120, 0xffff0000 },	/* counting limits, not used */
	{ 0x3f8, 0x00000000 },	/* no test pattern */
};

/*
 * sRGB OETF sampled at i / 256, rounded to 10 bits. Interpolation at 12-bit
 * input precision differs from the analytic curve by at most two output LSB.
 */
static const u16 isp_srgb[] = {
	0, 51, 87, 113, 135, 153, 170, 185, 198, 211, 223, 235,
	245, 256, 265, 275, 284, 292, 301, 309, 317, 324, 332, 339,
	346, 353, 360, 366, 373, 379, 385, 392, 398, 403, 409, 415,
	420, 426, 431, 436, 442, 447, 452, 457, 462, 467, 472, 476,
	481, 486, 490, 495, 499, 504, 508, 512, 517, 521, 525, 529,
	533, 537, 541, 545, 549, 553, 557, 561, 565, 569, 572, 576,
	580, 584, 587, 591, 594, 598, 601, 605, 608, 612, 615, 619,
	622, 625, 629, 632, 635, 639, 642, 645, 648, 652, 655, 658,
	661, 664, 667, 670, 673, 676, 679, 682, 685, 688, 691, 694,
	697, 700, 703, 706, 709, 711, 714, 717, 720, 723, 725, 728,
	731, 734, 736, 739, 742, 744, 747, 750, 752, 755, 758, 760,
	763, 765, 768, 770, 773, 775, 778, 781, 783, 786, 788, 790,
	793, 795, 798, 800, 803, 805, 808, 810, 812, 815, 817, 819,
	822, 824, 826, 829, 831, 833, 836, 838, 840, 843, 845, 847,
	849, 852, 854, 856, 858, 860, 863, 865, 867, 869, 871, 874,
	876, 878, 880, 882, 884, 886, 889, 891, 893, 895, 897, 899,
	901, 903, 905, 907, 909, 911, 913, 915, 918, 920, 922, 924,
	926, 928, 930, 932, 934, 936, 938, 939, 941, 943, 945, 947,
	949, 951, 953, 955, 957, 959, 961, 963, 965, 966, 968, 970,
	972, 974, 976, 978, 980, 981, 983, 985, 987, 989, 991, 993,
	994, 996, 998, 1000, 1002, 1003, 1005, 1007, 1009, 1011, 1012, 1014,
	1016, 1018, 1019, 1021, 1023,
};

static u32 isp_gamma_value(unsigned int input)
{
	unsigned int index = input / 16;
	unsigned int fraction = input % 16;

	return DIV_ROUND_CLOSEST(isp_srgb[index] * (16 - fraction) +
				 isp_srgb[index + 1] * fraction, 16);
}

static int isp_load_gamma(struct gm_isp210 *isp)
{
	unsigned int bank, input, step, offset;
	int ret;

	for (bank = 0x1000; bank <= 0x5000; bank += 0x2000) {
		for (input = 0, offset = 0; input < 4096; input += 2 * step) {
			/* Two 10-bit entries per word; upper segments repeat entries. */
			step = input < 2048 ? 1 : input < 3072 ? 2 : 4;
			ret = regmap_write(isp->regs, bank + offset,
					   isp_gamma_value(input) |
					    isp_gamma_value(input + step) << 10);
			if (ret)
				return ret;
			offset += 4;
		}
	}
	return regmap_update_bits(isp->regs, ISP_GAMMA_CONTROL,
				  ISP_GAMMA_SINGLE_LUT, 0);
}

static void isp_fill_format(struct v4l2_mbus_framefmt *format, u32 pad)
{
	*format = (struct v4l2_mbus_framefmt) {
		.width = ISP_WIDTH,
		.height = pad == ISP_SINK ? ISP_SENSOR_HEIGHT : ISP_HEIGHT,
		.code = pad == ISP_SINK ? MEDIA_BUS_FMT_SBGGR10_1X10 :
					 MEDIA_BUS_FMT_UYVY8_2X8,
		.field = V4L2_FIELD_NONE,
		.colorspace = pad == ISP_SINK ? V4L2_COLORSPACE_RAW :
					       V4L2_COLORSPACE_SRGB,
		.ycbcr_enc = V4L2_YCBCR_ENC_601,
		.quantization = V4L2_QUANTIZATION_FULL_RANGE,
		.xfer_func = pad == ISP_SINK ? V4L2_XFER_FUNC_NONE :
					      V4L2_XFER_FUNC_SRGB,
	};
}

static int isp_init_state(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *state)
{
	isp_fill_format(v4l2_subdev_state_get_format(state, ISP_SINK), ISP_SINK);
	isp_fill_format(v4l2_subdev_state_get_format(state, ISP_SOURCE), ISP_SOURCE);
	return 0;
}

static int isp_set_format(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *state,
			  struct v4l2_subdev_format *format)
{
	isp_fill_format(&format->format, format->pad);
	*v4l2_subdev_state_get_format(state, format->pad) = format->format;
	return 0;
}

static int isp_enum_code(struct v4l2_subdev *sd,
			 struct v4l2_subdev_state *state,
			 struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index)
		return -EINVAL;
	code->code = code->pad == ISP_SINK ? MEDIA_BUS_FMT_SBGGR10_1X10 :
					    MEDIA_BUS_FMT_UYVY8_2X8;
	return 0;
}

static int isp_enum_size(struct v4l2_subdev *sd,
			 struct v4l2_subdev_state *state,
			 struct v4l2_subdev_frame_size_enum *size)
{
	struct v4l2_mbus_framefmt format;

	isp_fill_format(&format, size->pad);
	if (size->index || size->code != format.code)
		return -EINVAL;
	size->min_width = format.width;
	size->max_width = format.width;
	size->min_height = format.height;
	size->max_height = format.height;
	return 0;
}

static int isp_get_selection(struct v4l2_subdev *sd,
			     struct v4l2_subdev_state *state,
			     struct v4l2_subdev_selection *selection)
{
	if (selection->pad != ISP_SINK)
		return -EINVAL;

	switch (selection->target) {
	case V4L2_SEL_TGT_CROP:
	case V4L2_SEL_TGT_CROP_DEFAULT:
		selection->r = (struct v4l2_rect) {
			.top = ISP_CROP_TOP,
			.width = ISP_WIDTH,
			.height = ISP_HEIGHT,
		};
		break;
	case V4L2_SEL_TGT_CROP_BOUNDS:
		selection->r = (struct v4l2_rect) {
			.width = ISP_WIDTH,
			.height = ISP_SENSOR_HEIGHT,
		};
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

/*
 * On the sensor's pixel clock, capture hangs the bus while that clock doesn't
 * run. Two frame starts show that it does, and that a whole frame was measured.
 */
static int isp_wait_input(struct gm_isp210 *isp)
{
	unsigned int first, count, input, output;
	int ret;

	ret = regmap_read(isp->regs, ISP_FRAME_COUNTER, &first);
	if (ret)
		return ret;
	ret = regmap_read_poll_timeout(isp->regs, ISP_FRAME_COUNTER, count,
				       ((count - first) & 0xffff) >= 2,
				       5000, ISP_INPUT_TIMEOUT_US);
	if (ret) {
		dev_err(isp->sd.dev, "no frames from the sensor\n");
		return ret;
	}
	ret = regmap_read(isp->regs, ISP_INPUT_SIZE, &input);
	if (ret)
		return ret;
	ret = regmap_read(isp->regs, ISP_OUTPUT_SIZE, &output);
	if (ret)
		return ret;
	if (input != ((ISP_HEIGHT - 1) << 16 | (ISP_WIDTH - 1)) ||
	    output != (ISP_HEIGHT << 16 | ISP_WIDTH)) {
		dev_err(isp->sd.dev, "unexpected frame size: input %08x, output %08x\n",
			input, output);
		return -EPIPE;
	}
	return 0;
}

/*
 * The capture unit takes the picture on the sensor's clock, and can only have it
 * once that runs. A switch while the ISP sends a frame can leave the ISP unable
 * to finish one in time until its next reset, so make it between two frames.
 */
static int isp_switch_capture_clock(struct gm_isp210 *isp)
{
	unsigned int value;
	int ret;

	ret = regmap_write(isp->regs, ISP_STATUS, ISP_FRAME_END);
	if (!ret)
		ret = regmap_read_poll_timeout(isp->regs, ISP_STATUS, value,
					       value & ISP_FRAME_END, 200,
					       ISP_INPUT_TIMEOUT_US);
	if (ret)
		return ret;
	regmap_write(isp->regs, ISP_FUNCTION, ISP_GAMMA | ISP_AEWB);
	/* the last lines are still on their way */
	usleep_range(2000, 3000);
	regmap_set_bits(isp->pmu, PMU_GATES, PMU_CAPTURE_CLOCK_OFF);
	regmap_update_bits(isp->pmu, PMU_CLOCKS, PMU_CAPTURE_CLOCK, 0);
	regmap_clear_bits(isp->pmu, PMU_GATES, PMU_CAPTURE_CLOCK_OFF);
	regmap_write(isp->regs, ISP_FUNCTION,
		     ISP_CAPTURE | ISP_GAMMA | ISP_AEWB);
	return 0;
}

static int isp_enable_streams(struct v4l2_subdev *sd,
			      struct v4l2_subdev_state *state,
			      u32 pad, u64 streams_mask)
{
	struct gm_isp210 *isp = to_isp(sd);
	struct v4l2_subdev_format format = {
		.which = V4L2_SUBDEV_FORMAT_ACTIVE,
		.pad = isp->sensor_pad,
	};
	int ret, stop_ret;

	if (!isp->sensor)
		return -ENOLINK;
	ret = v4l2_subdev_call_state_active(isp->sensor, pad, get_fmt, &format);
	if (ret)
		return ret;
	if (format.format.width != ISP_WIDTH ||
	    format.format.height != ISP_SENSOR_HEIGHT ||
	    format.format.code != MEDIA_BUS_FMT_SBGGR10_1X10) {
		dev_err(sd->dev, "unsupported sensor format\n");
		return -EINVAL;
	}

	ret = pm_runtime_resume_and_get(sd->dev);
	if (ret < 0)
		return ret;
	ret = isp_reset(isp);
	if (ret)
		goto suspend;
	ret = regmap_update_bits(isp->regs, ISP_INTERRUPT_MASK,
				 ISP_INTERRUPTS, ISP_INTERRUPTS);
	if (ret)
		goto suspend;
	ret = regmap_write(isp->regs, ISP_FUNCTION, 0);
	if (ret)
		goto suspend;
	ret = regmap_multi_reg_write(isp->regs, isp_fixed_setup,
				     ARRAY_SIZE(isp_fixed_setup));
	if (ret)
		goto suspend;
	ret = regmap_update_bits(isp->regs, ISP_PRECISION, ISP_BLACK_PRECISION,
				 FIELD_PREP(ISP_BLACK_PRECISION, 2));
	if (ret)
		goto suspend;
	ret = isp_load_gamma(isp);
	if (ret)
		goto suspend;
	ret = isp_ae_setup(isp);
	if (ret)
		goto suspend;
	ret = v4l2_subdev_enable_streams(isp->sensor, isp->sensor_pad, BIT_ULL(0));
	if (ret)
		goto suspend;
	ret = regmap_write(isp->regs, ISP_FUNCTION,
			   ISP_CAPTURE | ISP_GAMMA | ISP_AEWB);
	enable_irq(isp->irq);
	if (!ret)
		ret = isp_wait_input(isp);
	if (!ret)
		ret = isp_switch_capture_clock(isp);
	if (ret) {
		isp_ae_stop(isp);
		stop_ret = regmap_write(isp->regs, ISP_FUNCTION, 0);
		if (stop_ret)
			dev_err(sd->dev, "ISP startup cleanup failed: %d\n", stop_ret);
		stop_ret = v4l2_subdev_disable_streams(isp->sensor, isp->sensor_pad,
						       BIT_ULL(0));
		if (stop_ret)
			dev_err(sd->dev, "sensor startup cleanup failed: %d\n",
				stop_ret);
		goto suspend;
	}
	return 0;

suspend:
	dev_err(sd->dev, "stream startup failed: %d\n", ret);
	pm_runtime_put_sync_suspend(sd->dev);
	return ret;
}

static int isp_disable_streams(struct v4l2_subdev *sd,
			       struct v4l2_subdev_state *state,
			       u32 pad, u64 streams_mask)
{
	struct gm_isp210 *isp = to_isp(sd);
	int ret, sensor_ret, pm_ret;

	isp_ae_stop(isp);
	ret = regmap_write(isp->regs, ISP_FUNCTION, 0);
	sensor_ret = v4l2_subdev_disable_streams(isp->sensor, isp->sensor_pad,
						 BIT_ULL(0));
	if (sensor_ret)
		dev_err(sd->dev, "sensor stop failed: %d\n", sensor_ret);
	pm_ret = pm_runtime_put_sync_suspend(sd->dev);
	if (!ret)
		ret = sensor_ret;
	if (!ret && pm_ret < 0)
		ret = pm_ret;
	if (ret)
		dev_err(sd->dev, "stream stop failed: %d\n", ret);

	/* An error would keep the stream marked as enabled and block a restart. */
	return 0;
}

static const struct v4l2_subdev_video_ops isp_video_ops = {
	.s_stream = v4l2_subdev_s_stream_helper,
};

static const struct v4l2_subdev_pad_ops isp_pad_ops = {
	.enum_mbus_code = isp_enum_code,
	.enum_frame_size = isp_enum_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = isp_set_format,
	.get_selection = isp_get_selection,
	.enable_streams = isp_enable_streams,
	.disable_streams = isp_disable_streams,
};

static const struct v4l2_subdev_ops isp_ops = {
	.video = &isp_video_ops,
	.pad = &isp_pad_ops,
};

static const struct v4l2_subdev_internal_ops isp_internal_ops = {
	.init_state = isp_init_state,
};

static const struct media_entity_operations isp_entity_ops = {
	.link_validate = v4l2_subdev_link_validate,
};

static int isp_bound(struct v4l2_async_notifier *notifier,
		     struct v4l2_subdev *sensor,
		      struct v4l2_async_connection *connection)
{
	struct gm_isp210 *isp = container_of(notifier, struct gm_isp210, notifier);
	int pad, ret;

	pad = media_entity_get_fwnode_pad(&sensor->entity,
					  connection->match.fwnode,
					 MEDIA_PAD_FL_SOURCE);
	if (pad < 0)
		return dev_err_probe(isp->sd.dev, pad, "missing sensor source pad\n");
	ret = media_create_pad_link(&sensor->entity, pad, &isp->sd.entity,
				    ISP_SINK, MEDIA_LNK_FL_ENABLED |
				    MEDIA_LNK_FL_IMMUTABLE);
	if (ret)
		return dev_err_probe(isp->sd.dev, ret, "sensor link failed\n");
	ret = isp_init_controls(isp, sensor);
	if (ret)
		return dev_err_probe(isp->sd.dev, ret, "sensor controls failed\n");
	isp->sensor_pad = pad;
	isp->sensor = sensor;
	return 0;
}

static void isp_unbind(struct v4l2_async_notifier *notifier,
		       struct v4l2_subdev *sensor,
			struct v4l2_async_connection *connection)
{
	struct gm_isp210 *isp = container_of(notifier, struct gm_isp210, notifier);
	struct v4l2_subdev_state *state;
	const struct v4l2_event event = { .type = V4L2_EVENT_EOS };

	/* capture has to stop before the sensor's clock does */
	v4l2_subdev_notify(&isp->sd, V4L2_DEVICE_NOTIFY_EVENT, (void *)&event);
	state = v4l2_subdev_lock_and_get_active_state(&isp->sd);
	isp->sensor = NULL;
	isp->sd.ctrl_handler = NULL;
	v4l2_subdev_unlock_state(state);
	/* capture was their only user, and has let go of them */
	v4l2_ctrl_handler_free(&isp->controls);
}

static const struct v4l2_async_notifier_operations isp_async_ops = {
	.bound = isp_bound,
	.unbind = isp_unbind,
};

static int isp_resume(struct device *dev)
{
	struct gm_isp210 *isp = to_isp(dev_get_drvdata(dev));
	int ret, power_ret;

	ret = regmap_update_bits(isp->pmu, PMU_POWER, PMU_ISP_OFF, 0);
	if (ret)
		return ret;
	ret = clk_prepare_enable(isp->clk);
	if (!ret)
		return 0;
	power_ret = regmap_update_bits(isp->pmu, PMU_POWER,
				       PMU_ISP_OFF, PMU_ISP_OFF);
	if (power_ret)
		dev_err(dev, "power cleanup failed: %d\n", power_ret);
	return ret;
}

static int isp_suspend(struct device *dev)
{
	struct gm_isp210 *isp = to_isp(dev_get_drvdata(dev));
	int ret;

	ret = regmap_update_bits(isp->pmu, PMU_POWER, PMU_ISP_OFF, PMU_ISP_OFF);
	if (ret)
		return ret;
	clk_disable_unprepare(isp->clk);
	return 0;
}

static int isp_probe(struct platform_device *pdev)
{
	static const struct regmap_config regmap_config = {
		.reg_bits = 32,
		.val_bits = 32,
		.reg_stride = 4,
		.max_register = 0x7ffc,
	};
	struct device *dev = &pdev->dev;
	struct v4l2_async_connection *connection;
	struct fwnode_handle *endpoint;
	struct gm_isp210 *isp;
	void __iomem *base;
	int ret;

	isp = devm_kzalloc(dev, sizeof(*isp), GFP_KERNEL);
	if (!isp)
		return -ENOMEM;
	base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(base))
		return PTR_ERR(base);
	isp->regs = devm_regmap_init_mmio(dev, base, &regmap_config);
	if (IS_ERR(isp->regs))
		return dev_err_probe(dev, PTR_ERR(isp->regs), "register map failed\n");
	isp->pmu = syscon_regmap_lookup_by_phandle(dev->of_node, "grainmedia,pmu");
	if (IS_ERR(isp->pmu))
		return dev_err_probe(dev, PTR_ERR(isp->pmu), "missing PMU\n");
	isp->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(isp->clk))
		return dev_err_probe(dev, PTR_ERR(isp->clk), "missing ISP clock\n");

	ret = isp_ae_init(isp, pdev);
	if (ret)
		return ret;

	v4l2_subdev_init(&isp->sd, &isp_ops);
	isp->sd.internal_ops = &isp_internal_ops;
	isp->sd.dev = dev;
	isp->sd.owner = THIS_MODULE;
	strscpy(isp->sd.name, "gm-isp210", sizeof(isp->sd.name));
	isp->sd.entity.function = MEDIA_ENT_F_PROC_VIDEO_ISP;
	isp->sd.entity.ops = &isp_entity_ops;
	isp->pads[ISP_SINK].flags = MEDIA_PAD_FL_SINK;
	isp->pads[ISP_SOURCE].flags = MEDIA_PAD_FL_SOURCE;
	ret = media_entity_pads_init(&isp->sd.entity, ARRAY_SIZE(isp->pads),
				     isp->pads);
	if (ret)
		return ret;
	mutex_init(&isp->lock);
	isp->sd.state_lock = &isp->lock;
	ret = v4l2_subdev_init_finalize(&isp->sd);
	if (ret)
		goto cleanup_entity;
	platform_set_drvdata(pdev, &isp->sd);
	pm_runtime_enable(dev);

	v4l2_async_subdev_nf_init(&isp->notifier, &isp->sd);
	isp->notifier.ops = &isp_async_ops;
	endpoint = fwnode_graph_get_endpoint_by_id(dev_fwnode(dev), ISP_SINK, 0, 0);
	if (!endpoint) {
		ret = dev_err_probe(dev, -EINVAL, "missing sensor endpoint\n");
		goto cleanup_notifier;
	}
	connection = v4l2_async_nf_add_fwnode_remote(&isp->notifier, endpoint,
						     struct v4l2_async_connection);
	fwnode_handle_put(endpoint);
	if (IS_ERR(connection)) {
		ret = dev_err_probe(dev, PTR_ERR(connection), "sensor match failed\n");
		goto cleanup_notifier;
	}
	ret = v4l2_async_nf_register(&isp->notifier);
	if (ret)
		goto cleanup_notifier;
	ret = v4l2_async_register_subdev(&isp->sd);
	if (!ret)
		return 0;
	v4l2_async_nf_unregister(&isp->notifier);
cleanup_notifier:
	v4l2_async_nf_cleanup(&isp->notifier);
	pm_runtime_disable(dev);
	v4l2_subdev_cleanup(&isp->sd);
cleanup_entity:
	mutex_destroy(&isp->lock);
	media_entity_cleanup(&isp->sd.entity);
	return ret;
}

static void isp_remove(struct platform_device *pdev)
{
	struct v4l2_subdev *sd = platform_get_drvdata(pdev);
	struct gm_isp210 *isp = to_isp(sd);

	/* capture lets go of the ISP here, and stops it if it was streaming */
	v4l2_async_unregister_subdev(sd);
	v4l2_async_nf_unregister(&isp->notifier);
	v4l2_async_nf_cleanup(&isp->notifier);
	pm_runtime_disable(sd->dev);
	v4l2_subdev_cleanup(sd);
	media_entity_cleanup(&sd->entity);
	mutex_destroy(&isp->lock);
}

static const struct dev_pm_ops isp_pm_ops = {
	RUNTIME_PM_OPS(isp_suspend, isp_resume, NULL)
};

static const struct of_device_id isp_of_match[] = {
	{ .compatible = "grainmedia,gm8126-isp210" },
	{ }
};
MODULE_DEVICE_TABLE(of, isp_of_match);

static struct platform_driver isp_driver = {
	.probe = isp_probe,
	.remove = isp_remove,
	.driver = {
		.name = "gm-isp210",
		.of_match_table = isp_of_match,
		.pm = pm_ptr(&isp_pm_ops),
	},
};
module_platform_driver(isp_driver);

MODULE_DESCRIPTION("Grain Media GM8126 ISP210");
MODULE_LICENSE("GPL");
