/*
 * GalaxyCore GC1024 (chip ID 0x1004; DVP, 1280x720 at up to 25 fps) on the
 * ISP2 sensor framework.
 *
 * Written from published GPL sources, not from a vendor binary:
 *  - chip ID, exposure, gain and blanking registers: Ingenic's gc1024.c
 *    (OpenIPC/openingenic, kernel/sensors/t20);
 *  - the callbacks, the gain unit and the pins: Anyka's SDK driver for the
 *    GC1054 (sensor_gc1054.c).
 * The register init list comes with the ISP tuning, /etc/sensor/gc1004.conf
 * (ipctool's name for this chip ID), and leaves the sensor on register page 0,
 * where all of the registers below are.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define GC1024_I2C_ADDR		0x78	/* 8-bit form */
#define GC1024_ID		0x1004
#define GC1024_MCLK_MHZ		24
#define GC1024_WIDTH		1280
#define GC1024_HEIGHT		720

#define GC1024_REG_EXP_H	0x03	/* bits 12:8 */
#define GC1024_REG_EXP_L	0x04
#define GC1024_REG_VB_H		0x07	/* bits 12:8 */
#define GC1024_REG_VB_L		0x08
#define GC1024_REG_FINE_H	0xb1	/* 4.6 fixed point */
#define GC1024_REG_FINE_L	0xb2
#define GC1024_REG_STAGE	0xb6
#define GC1024_REG_ID_H		0xf0
#define GC1024_REG_ID_L		0xf1

/*
 * A frame is the 728-line window of the init list, 16 lines and the vertical
 * blanking, 181 lines in the list. The pixel clock is 48 MHz and a line 2078
 * clocks, so that is 25 fps.
 */
#define GC1024_FRAME_FIXED	(728 + 16)
#define GC1024_LINES_PER_SEC	(925 * 25)
#define GC1024_LIST_FPS		25
#define GC1024_EXP_MARGIN	4
#define GC1024_MAX_FPS		25
#define GC1024_MIN_FPS		5

#define GC1024_GAIN_1X		256	/* the ISP's unit */
#define GC1024_FINE_1X		64
#define GC1024_FINE_MAX		0x3ff

/* Gain of each analogue stage, in hundredths. */
static const u16 gc1024_stages[] = {
	100, 165, 187, 308, 350, 582, 670, 1070, 1580
};

static int gc1024_fps = GC1024_LIST_FPS;	/* what the sensor runs at */
static int gc1024_new_fps = GC1024_LIST_FPS;	/* what was asked for */
static unsigned int gc1024_exposure;		/* the ISP's, 0: none yet */

static int gc1024_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = GC1024_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int gc1024_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = GC1024_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int gc1024_frame_lines(int fps)
{
	return GC1024_LINES_PER_SEC / fps;
}

static void gc1024_write_exposure(int fps)
{
	unsigned int max = gc1024_frame_lines(fps) - GC1024_EXP_MARGIN;
	unsigned int lines = clamp(gc1024_exposure, 1U, max);

	gc1024_write_reg(GC1024_REG_EXP_H, (lines >> 8) & 0x1f);
	gc1024_write_reg(GC1024_REG_EXP_L, lines & 0xff);
}

static void gc1024_write_frame(int lines)
{
	int blank = lines - GC1024_FRAME_FIXED;

	gc1024_write_reg(GC1024_REG_VB_H, (blank >> 8) & 0x1f);
	gc1024_write_reg(GC1024_REG_VB_L, blank & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void gc1024_apply_fps(void)
{
	int fps = gc1024_new_fps;

	if (fps == gc1024_fps)
		return;

	if (gc1024_exposure && fps > gc1024_fps)
		gc1024_write_exposure(fps);

	gc1024_write_frame(gc1024_frame_lines(fps));

	if (gc1024_exposure && fps < gc1024_fps)
		gc1024_write_exposure(fps);

	gc1024_fps = fps;
}

static int gc1024_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++)
		gc1024_write_reg(para->reg_info[i].reg_addr,
			      para->reg_info[i].value);

	gc1024_fps = GC1024_LIST_FPS;
	gc1024_new_fps = GC1024_LIST_FPS;
	gc1024_exposure = 0;

	return 0;
}

static int gc1024_read_id(void)
{
	return GC1024_ID;
}

static int gc1024_probe_id(void)
{
	int id = (gc1024_read_reg(GC1024_REG_ID_H) & 0xff) << 8;

	id |= gc1024_read_reg(GC1024_REG_ID_L) & 0xff;

	return id == GC1024_ID ? GC1024_ID : 0;
}

/* @a_gain: 256 is 1x. The coarsest stage below it, then a multiplier. */
static int gc1024_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, GC1024_GAIN_1X,
				    64 * GC1024_GAIN_1X);
	unsigned int hundredths = gain * 100 / GC1024_GAIN_1X;
	unsigned int fine;
	int stage = ARRAY_SIZE(gc1024_stages) - 1;

	while (stage > 0 && hundredths < gc1024_stages[stage])
		stage--;

	fine = gain * 100 * GC1024_FINE_1X /
	       (GC1024_GAIN_1X * gc1024_stages[stage]);
	fine = clamp_t(unsigned int, fine, GC1024_FINE_1X, GC1024_FINE_MAX);

	gc1024_write_reg(GC1024_REG_STAGE, stage);
	gc1024_write_reg(GC1024_REG_FINE_H, fine >> 6);
	gc1024_write_reg(GC1024_REG_FINE_L, (fine << 2) & 0xfc);

	return 0;
}

static int gc1024_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the frames until it shows. */
static int gc1024_update_exp_time(unsigned int exp_time)
{
	gc1024_exposure = max(exp_time, 1U);
	gc1024_write_exposure(gc1024_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int gc1024_timer(void)
{
	gc1024_apply_fps();

	return 0;
}

static int gc1024_set_fps(const int fps)
{
	if (fps < GC1024_MIN_FPS || fps > GC1024_MAX_FPS)
		return -EINVAL;

	gc1024_new_fps = fps;

	return 0;
}

static int gc1024_get_fps(void)
{
	return gc1024_fps;
}

static int gc1024_get_mclk(void)
{
	return GC1024_MCLK_MHZ;
}

static int gc1024_get_resolution(int *width, int *height)
{
	*width = GC1024_WIDTH;
	*height = GC1024_HEIGHT;

	return 0;
}

static int gc1024_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type gc1024_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int gc1024_get_parameter(int param, void *value)
{
	int *out = value;

	switch (param) {
	case GET_INTERFACE:
		*out = DVP_INTERFACE;
		return 0;
	case GET_SENSOR_IO_LEVEL:
		*out = SENSOR_IO_LEVEL_3V3;
		return 0;
	case GET_CUR_FPS:
		*out = gc1024_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(GC1024_HEIGHT * 1000, GC1024_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active high, RESET active low. */
static int gc1024_set_power_on(const int pwdn_pin, const int reset_pin)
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

static int gc1024_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int gc1024_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB gc1024_callback = {
	.sensor_init_func		= gc1024_init,
	.sensor_read_reg_func		= gc1024_read_reg,
	.sensor_write_reg_func		= gc1024_write_reg,
	.sensor_read_id_func		= gc1024_read_id,
	.sensor_update_a_gain_func	= gc1024_update_a_gain,
	.sensor_update_d_gain_func	= gc1024_update_d_gain,
	.sensor_updata_exp_time_func	= gc1024_update_exp_time,
	.sensor_timer_func		= gc1024_timer,
	.sensor_probe_id_func		= gc1024_probe_id,
	.sensor_get_resolution_func	= gc1024_get_resolution,
	.sensor_get_mclk_func		= gc1024_get_mclk,
	.sensor_get_fps_func		= gc1024_get_fps,
	.sensor_get_valid_coordinate_func = gc1024_get_valid_coordinate,
	.sensor_get_bus_type_func	= gc1024_get_bus_type,
	.sensor_get_parameter_func	= gc1024_get_parameter,
	.sensor_set_power_on_func	= gc1024_set_power_on,
	.sensor_set_power_off_func	= gc1024_set_power_off,
	.sensor_set_fps_func		= gc1024_set_fps,
	.sensor_set_standby_in_func	= gc1024_set_standby,
	.sensor_set_standby_out_func	= gc1024_set_standby,
};

AK_SENSOR_MODULE_NAMED(gc1024_callback, gc1004)
