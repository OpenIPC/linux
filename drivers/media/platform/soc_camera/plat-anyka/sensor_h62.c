/*
 * SOI JX-H62 (DVP, 1280x720 at up to 30 fps) on the ISP2 sensor framework.
 *
 * Written from published sources, not from a vendor binary:
 *  - chip ID, clock, pins, gain, exposure and frame registers: Anyka's SDK
 *    driver for its RTOS (AnyCloud39EV300, sensor_h62.c);
 *  - the longest exposure and the highest gain: Ingenic's GPL jxh62.c
 *    (OpenIPC/openingenic, kernel/sensors/t20).
 * The register init list comes with the ISP tuning, /etc/sensor/jxh62.conf.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define H62_I2C_ADDR		0x60	/* 8-bit form */
#define H62_ID		0xa062
#define H62_MCLK_MHZ		27
#define H62_WIDTH		1280
#define H62_HEIGHT		720

#define H62_REG_GAIN		0x00	/* doublings in 6:4, 16ths in 3:0 */
#define H62_REG_EXP_L		0x01
#define H62_REG_EXP_H		0x02
#define H62_REG_ID_H		0x0a
#define H62_REG_ID_L		0x0b
#define H62_REG_FRAME_L	0x22
#define H62_REG_FRAME_H	0x23

/* The init list's frame: 750 lines of 2400 clocks at 54 MHz. */
#define H62_LINES_PER_SEC	(750 * 30)
#define H62_LIST_FPS		30
#define H62_EXP_MARGIN		1
#define H62_MAX_FPS		30
#define H62_MIN_FPS		5

#define H62_GAIN_1X		256	/* the ISP's unit */
#define H62_GAIN_MAX		(31 * H62_GAIN_1X)

static int h62_fps = H62_LIST_FPS;	/* what the sensor runs at */
static int h62_new_fps = H62_LIST_FPS;	/* what was asked for */
static unsigned int h62_exposure;		/* the ISP's, 0: none yet */

static int h62_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = H62_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int h62_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = H62_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int h62_frame_lines(int fps)
{
	return H62_LINES_PER_SEC / fps;
}

static void h62_write_exposure(int fps)
{
	unsigned int max = h62_frame_lines(fps) - H62_EXP_MARGIN;
	unsigned int lines = clamp(h62_exposure, 1U, max);

	h62_write_reg(H62_REG_EXP_H, lines >> 8);
	h62_write_reg(H62_REG_EXP_L, lines & 0xff);
}

static void h62_write_frame(int lines)
{
	h62_write_reg(H62_REG_FRAME_H, lines >> 8);
	h62_write_reg(H62_REG_FRAME_L, lines & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void h62_apply_fps(void)
{
	int fps = h62_new_fps;

	if (fps == h62_fps)
		return;

	if (h62_exposure && fps > h62_fps)
		h62_write_exposure(fps);

	h62_write_frame(h62_frame_lines(fps));

	if (h62_exposure && fps < h62_fps)
		h62_write_exposure(fps);

	h62_fps = fps;
}

static int h62_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++)
		h62_write_reg(para->reg_info[i].reg_addr,
			      para->reg_info[i].value);

	h62_fps = H62_LIST_FPS;
	h62_new_fps = H62_LIST_FPS;
	h62_exposure = 0;

	return 0;
}

static int h62_read_id(void)
{
	return H62_ID;
}

static int h62_probe_id(void)
{
	int id = (h62_read_reg(H62_REG_ID_H) & 0xff) << 8;

	id |= h62_read_reg(H62_REG_ID_L) & 0xff;

	return id == H62_ID ? H62_ID : 0;
}

/* @a_gain: 256 is 1x. Doublings, and 16 steps to each. */
static int h62_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, H62_GAIN_1X,
				    H62_GAIN_MAX);
	int level = 0;

	while (gain >> level >= 2 * H62_GAIN_1X)
		level++;

	h62_write_reg(H62_REG_GAIN,
		      level << 4 | ((gain >> (4 + level)) & 0x0f));

	return 0;
}

static int h62_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the delay the ISP is told, 0 as in the SDK. */
static int h62_update_exp_time(unsigned int exp_time)
{
	h62_exposure = max(exp_time, 1U);
	h62_write_exposure(h62_fps);

	return 0;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int h62_timer(void)
{
	h62_apply_fps();

	return 0;
}

static int h62_set_fps(const int fps)
{
	if (fps < H62_MIN_FPS || fps > H62_MAX_FPS)
		return -EINVAL;

	h62_new_fps = fps;

	return 0;
}

static int h62_get_fps(void)
{
	return h62_fps;
}

static int h62_get_mclk(void)
{
	return H62_MCLK_MHZ;
}

static int h62_get_resolution(int *width, int *height)
{
	*width = H62_WIDTH;
	*height = H62_HEIGHT;

	return 0;
}

static int h62_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type h62_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int h62_get_parameter(int param, void *value)
{
	int *out = value;

	switch (param) {
	case GET_INTERFACE:
		*out = DVP_INTERFACE;
		return 0;
	case GET_SENSOR_IO_LEVEL:
		*out = SENSOR_IO_LEVEL_1V8;
		return 0;
	case GET_CUR_FPS:
		*out = h62_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(H62_HEIGHT * 1000, H62_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active high, RESET active low. */
static int h62_set_power_on(const int pwdn_pin, const int reset_pin)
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

static int h62_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int h62_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB h62_callback = {
	.sensor_init_func		= h62_init,
	.sensor_read_reg_func		= h62_read_reg,
	.sensor_write_reg_func		= h62_write_reg,
	.sensor_read_id_func		= h62_read_id,
	.sensor_update_a_gain_func	= h62_update_a_gain,
	.sensor_update_d_gain_func	= h62_update_d_gain,
	.sensor_updata_exp_time_func	= h62_update_exp_time,
	.sensor_timer_func		= h62_timer,
	.sensor_probe_id_func		= h62_probe_id,
	.sensor_get_resolution_func	= h62_get_resolution,
	.sensor_get_mclk_func		= h62_get_mclk,
	.sensor_get_fps_func		= h62_get_fps,
	.sensor_get_valid_coordinate_func = h62_get_valid_coordinate,
	.sensor_get_bus_type_func	= h62_get_bus_type,
	.sensor_get_parameter_func	= h62_get_parameter,
	.sensor_set_power_on_func	= h62_set_power_on,
	.sensor_set_power_off_func	= h62_set_power_off,
	.sensor_set_fps_func		= h62_set_fps,
	.sensor_set_standby_in_func	= h62_set_standby,
	.sensor_set_standby_out_func	= h62_set_standby,
};

AK_SENSOR_MODULE_NAMED(h62_callback, jxh62)
