/*
 * GalaxyCore GC1034 (DVP, 1280x720 at up to 25 fps) on the ISP2 sensor
 * framework.
 *
 * Written from published GPL sources, not from a vendor binary:
 *  - chip ID, exposure, gain and blanking registers: Ingenic's gc1034.c
 *    (OpenIPC/openingenic, kernel/sensors/t20) and Allwinner's gc1034_mipi.c;
 *  - the callbacks and the gain unit: Anyka's SDK driver for the GC1054
 *    (sensor_gc1054.c).
 * The register init list comes with the ISP tuning, /etc/sensor/gc1034.conf,
 * and leaves the sensor on register page 0.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define GC1034_I2C_ADDR		0x42	/* 8-bit form */
#define GC1034_ID		0x1034
/*
 * The init list's PLL makes 11 times the input clock: 297 MHz from 27 MHz, for
 * 1980 clocks a line at 25 fps. The GPL drivers' lists are for 24 MHz, with 13.
 */
#define GC1034_MCLK_MHZ		27
#define GC1034_WIDTH		1280
#define GC1034_HEIGHT		720

#define GC1034_REG_EXP_H	0x03	/* page 0, bits 12:8 */
#define GC1034_REG_EXP_L	0x04
#define GC1034_REG_VB_H		0x07	/* page 0, bits 12:8 */
#define GC1034_REG_VB_L		0x08
#define GC1034_REG_ID_H		0xf0
#define GC1034_REG_ID_L		0xf1
#define GC1034_REG_PAGE		0xfe
#define GC1034_REG_FINE_H	0xb1	/* page 1, 4.6 fixed point */
#define GC1034_REG_FINE_L	0xb2
#define GC1034_REG_STAGE	0xb6	/* page 1 */

/*
 * A frame is the 724-line window of the init list, 16 lines and the vertical
 * blanking. The tuning counts 750 lines at 25 fps, and 187 in a 10 ms flicker
 * period, which is the same line rate.
 */
#define GC1034_FRAME_FIXED	(724 + 16)
#define GC1034_LINES_PER_SEC	(750 * 25)
#define GC1034_MAX_FPS		25
#define GC1034_MIN_FPS		5
#define GC1034_EXP_MARGIN	4

#define GC1034_GAIN_1X		256	/* the ISP's unit */
#define GC1034_FINE_1X		64
#define GC1034_FINE_MAX		0x3ff

/* Gain of each analogue stage, in hundredths. */
static const u16 gc1034_stages[] = {
	100, 142, 199, 285, 403, 577, 806, 1153, 1612
};

static int gc1034_fps = GC1034_MAX_FPS;		/* what the sensor runs at */
static int gc1034_new_fps = GC1034_MAX_FPS;	/* what was asked for */
static unsigned int gc1034_exposure;		/* the ISP's, 0: none yet */

static int gc1034_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = GC1034_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int gc1034_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = GC1034_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int gc1034_frame_lines(int fps)
{
	return GC1034_LINES_PER_SEC / fps;
}

static void gc1034_write_exposure(int fps)
{
	unsigned int max = gc1034_frame_lines(fps) - GC1034_EXP_MARGIN;
	unsigned int lines = clamp(gc1034_exposure, 1U, max);

	gc1034_write_reg(GC1034_REG_EXP_H, (lines >> 8) & 0x1f);
	gc1034_write_reg(GC1034_REG_EXP_L, lines & 0xff);
}

/*
 * Called with the frame rate asked for in gc1034_new_fps. An exposure longer
 * than the frame would stretch it, so the exposure shrinks before the frame
 * does and grows after it.
 */
static void gc1034_apply_fps(void)
{
	int fps = gc1034_new_fps;
	int blank;

	if (fps == gc1034_fps)
		return;

	if (gc1034_exposure && fps > gc1034_fps)
		gc1034_write_exposure(fps);

	blank = gc1034_frame_lines(fps) - GC1034_FRAME_FIXED;
	gc1034_write_reg(GC1034_REG_VB_H, (blank >> 8) & 0x1f);
	gc1034_write_reg(GC1034_REG_VB_L, blank & 0xff);

	if (gc1034_exposure && fps < gc1034_fps)
		gc1034_write_exposure(fps);

	gc1034_fps = fps;
}

static int gc1034_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++)
		gc1034_write_reg(para->reg_info[i].reg_addr,
				 para->reg_info[i].value);

	/* The list sets the frame for the highest rate. */
	gc1034_fps = GC1034_MAX_FPS;
	gc1034_new_fps = GC1034_MAX_FPS;
	gc1034_exposure = 0;

	return 0;
}

static int gc1034_read_id(void)
{
	return GC1034_ID;
}

static int gc1034_probe_id(void)
{
	int id = (gc1034_read_reg(GC1034_REG_ID_H) & 0xff) << 8;

	id |= gc1034_read_reg(GC1034_REG_ID_L) & 0xff;

	return id == GC1034_ID ? GC1034_ID : 0;
}

/* @a_gain: 256 is 1x. The coarsest stage below it, then a multiplier. */
static int gc1034_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, GC1034_GAIN_1X,
				    64 * GC1034_GAIN_1X);
	unsigned int hundredths = gain * 100 / GC1034_GAIN_1X;
	unsigned int fine;
	int stage = ARRAY_SIZE(gc1034_stages) - 1;

	while (stage > 0 && hundredths < gc1034_stages[stage])
		stage--;

	fine = gain * 100 * GC1034_FINE_1X /
	       (GC1034_GAIN_1X * gc1034_stages[stage]);
	fine = clamp_t(unsigned int, fine, GC1034_FINE_1X, GC1034_FINE_MAX);

	gc1034_write_reg(GC1034_REG_PAGE, 1);
	gc1034_write_reg(GC1034_REG_STAGE, stage);
	gc1034_write_reg(GC1034_REG_FINE_H, fine >> 6);
	gc1034_write_reg(GC1034_REG_FINE_L, (fine << 2) & 0xfc);
	gc1034_write_reg(GC1034_REG_PAGE, 0);

	return 0;
}

static int gc1034_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* Returns the frames until the new exposure shows. */
static int gc1034_update_exp_time(unsigned int exp_time)
{
	gc1034_exposure = max(exp_time, 1U);
	gc1034_write_exposure(gc1034_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int gc1034_timer(void)
{
	gc1034_apply_fps();

	return 0;
}

static int gc1034_set_fps(const int fps)
{
	if (fps < GC1034_MIN_FPS || fps > GC1034_MAX_FPS)
		return -EINVAL;

	gc1034_new_fps = fps;

	return 0;
}

static int gc1034_get_fps(void)
{
	return gc1034_fps;
}

static int gc1034_get_mclk(void)
{
	return GC1034_MCLK_MHZ;
}

static int gc1034_get_resolution(int *width, int *height)
{
	*width = GC1034_WIDTH;
	*height = GC1034_HEIGHT;

	return 0;
}

static int gc1034_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type gc1034_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int gc1034_get_parameter(int param, void *value)
{
	int *out = value;

	switch (param) {
	case GET_INTERFACE:
		*out = DVP_INTERFACE;
		return 0;
	case GET_SENSOR_IO_LEVEL:
		/* As the GC1054. The EV200 has no pad voltage to set. */
		*out = SENSOR_IO_LEVEL_3V3;
		return 0;
	case GET_CUR_FPS:
		*out = gc1034_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(GC1034_HEIGHT * 1000, GC1034_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active high, RESET active low. */
static int gc1034_set_power_on(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_as_gpio(reset_pin);
	ak_sensor_set_pin_dir(reset_pin, 1);
	ak_sensor_set_pin_level(reset_pin, 0);
	ak_sensor_set_pin_as_gpio(pwdn_pin);
	ak_sensor_set_pin_dir(pwdn_pin, 1);
	ak_sensor_set_pin_level(pwdn_pin, 0);
	ak_sensor_mdelay(10);
	ak_sensor_set_pin_level(reset_pin, 1);
	ak_sensor_mdelay(20);

	return 0;
}

static int gc1034_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int gc1034_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB gc1034_callback = {
	.sensor_init_func		= gc1034_init,
	.sensor_read_reg_func		= gc1034_read_reg,
	.sensor_write_reg_func		= gc1034_write_reg,
	.sensor_read_id_func		= gc1034_read_id,
	.sensor_update_a_gain_func	= gc1034_update_a_gain,
	.sensor_update_d_gain_func	= gc1034_update_d_gain,
	.sensor_updata_exp_time_func	= gc1034_update_exp_time,
	.sensor_timer_func		= gc1034_timer,
	.sensor_probe_id_func		= gc1034_probe_id,
	.sensor_get_resolution_func	= gc1034_get_resolution,
	.sensor_get_mclk_func		= gc1034_get_mclk,
	.sensor_get_fps_func		= gc1034_get_fps,
	.sensor_get_valid_coordinate_func = gc1034_get_valid_coordinate,
	.sensor_get_bus_type_func	= gc1034_get_bus_type,
	.sensor_get_parameter_func	= gc1034_get_parameter,
	.sensor_set_power_on_func	= gc1034_set_power_on,
	.sensor_set_power_off_func	= gc1034_set_power_off,
	.sensor_set_fps_func		= gc1034_set_fps,
	.sensor_set_standby_in_func	= gc1034_set_standby,
	.sensor_set_standby_out_func	= gc1034_set_standby,
};

AK_SENSOR_MODULE_NAMED(gc1034_callback, gc1034)
