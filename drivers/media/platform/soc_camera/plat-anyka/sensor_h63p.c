/*
 * SOI JX-H63P (DVP, 1280x720 at up to 30 fps) on the ISP2 sensor framework.
 *
 * Written from published sources, not from a vendor binary:
 *  - chip ID, clock, gain, exposure and frame registers: Ingenic's GPL
 *    jxh63p.c (OpenIPC/openingenic, kernel/sensors/t23);
 *  - the callbacks, the gain unit and the pins: Anyka's SDK driver for the
 *    JX-H63 (sensor_h63.c).
 * The register init list comes with the ISP tuning, /etc/sensor/jxh63p.conf.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define H63P_I2C_ADDR		0x80	/* 8-bit form */
#define H63P_ID		0x0848
#define H63P_MCLK_MHZ		27
#define H63P_WIDTH		1280
#define H63P_HEIGHT		720

#define H63P_REG_GAIN		0x00	/* doublings in 6:4, 16ths in 3:0 */
#define H63P_REG_EXP_L		0x01
#define H63P_REG_EXP_H		0x02
#define H63P_REG_ID_H		0x0a
#define H63P_REG_ID_L		0x0b
#define H63P_REG_FRAME_L	0x22
#define H63P_REG_FRAME_H	0x23

/* The init list's frame: 750 lines of 1920 clocks at 43.2 MHz. */
#define H63P_LINES_PER_SEC	(750 * 30)
#define H63P_DELAY		0xffff	/* in the init list: wait, in ms */
#define H63P_LIST_FPS		30
#define H63P_EXP_MARGIN		4
#define H63P_MAX_FPS		30
#define H63P_MIN_FPS		5

#define H63P_GAIN_1X		256	/* the ISP's unit */
#define H63P_GAIN_MAX		(31 * H63P_GAIN_1X)

static int h63p_fps = H63P_LIST_FPS;	/* what the sensor runs at */
static int h63p_new_fps = H63P_LIST_FPS;	/* what was asked for */
static unsigned int h63p_exposure;		/* the ISP's, 0: none yet */

static int h63p_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = H63P_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int h63p_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = H63P_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 1,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int h63p_frame_lines(int fps)
{
	return H63P_LINES_PER_SEC / fps;
}

static void h63p_write_exposure(int fps)
{
	unsigned int max = h63p_frame_lines(fps) - H63P_EXP_MARGIN;
	unsigned int lines = clamp(h63p_exposure, 1U, max);

	h63p_write_reg(H63P_REG_EXP_H, lines >> 8);
	h63p_write_reg(H63P_REG_EXP_L, lines & 0xff);
}

static void h63p_write_frame(int lines)
{
	h63p_write_reg(H63P_REG_FRAME_H, lines >> 8);
	h63p_write_reg(H63P_REG_FRAME_L, lines & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void h63p_apply_fps(void)
{
	int fps = h63p_new_fps;

	if (fps == h63p_fps)
		return;

	if (h63p_exposure && fps > h63p_fps)
		h63p_write_exposure(fps);

	h63p_write_frame(h63p_frame_lines(fps));

	if (h63p_exposure && fps < h63p_fps)
		h63p_write_exposure(fps);

	h63p_fps = fps;
}

static int h63p_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++) {
		if (para->reg_info[i].reg_addr == H63P_DELAY)
			ak_sensor_mdelay(para->reg_info[i].value);
		else
			h63p_write_reg(para->reg_info[i].reg_addr,
				       para->reg_info[i].value);
	}

	h63p_fps = H63P_LIST_FPS;
	h63p_new_fps = H63P_LIST_FPS;
	h63p_exposure = 0;

	return 0;
}

static int h63p_read_id(void)
{
	return H63P_ID;
}

static int h63p_probe_id(void)
{
	int id = (h63p_read_reg(H63P_REG_ID_H) & 0xff) << 8;

	id |= h63p_read_reg(H63P_REG_ID_L) & 0xff;

	return id == H63P_ID ? H63P_ID : 0;
}

/* @a_gain: 256 is 1x. Doublings, and 16 steps to each. */
static int h63p_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, H63P_GAIN_1X,
				    H63P_GAIN_MAX);
	int level = 0;

	while (gain >> level >= 2 * H63P_GAIN_1X)
		level++;

	h63p_write_reg(H63P_REG_GAIN,
		      level << 4 | ((gain >> (4 + level)) & 0x0f));

	return 1;	/* as the SDK's H63 */
}

static int h63p_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the delay the ISP is told, 0 as in the SDK. */
static int h63p_update_exp_time(unsigned int exp_time)
{
	h63p_exposure = max(exp_time, 1U);
	h63p_write_exposure(h63p_fps);

	return 0;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int h63p_timer(void)
{
	h63p_apply_fps();

	return 0;
}

static int h63p_set_fps(const int fps)
{
	if (fps < H63P_MIN_FPS || fps > H63P_MAX_FPS)
		return -EINVAL;

	h63p_new_fps = fps;

	return 0;
}

static int h63p_get_fps(void)
{
	return h63p_fps;
}

static int h63p_get_mclk(void)
{
	return H63P_MCLK_MHZ;
}

static int h63p_get_resolution(int *width, int *height)
{
	*width = H63P_WIDTH;
	*height = H63P_HEIGHT;

	return 0;
}

static int h63p_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type h63p_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int h63p_get_parameter(int param, void *value)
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
		*out = h63p_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(H63P_HEIGHT * 1000, H63P_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active high, RESET active low. */
static int h63p_set_power_on(const int pwdn_pin, const int reset_pin)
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

static int h63p_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int h63p_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB h63p_callback = {
	.sensor_init_func		= h63p_init,
	.sensor_read_reg_func		= h63p_read_reg,
	.sensor_write_reg_func		= h63p_write_reg,
	.sensor_read_id_func		= h63p_read_id,
	.sensor_update_a_gain_func	= h63p_update_a_gain,
	.sensor_update_d_gain_func	= h63p_update_d_gain,
	.sensor_updata_exp_time_func	= h63p_update_exp_time,
	.sensor_timer_func		= h63p_timer,
	.sensor_probe_id_func		= h63p_probe_id,
	.sensor_get_resolution_func	= h63p_get_resolution,
	.sensor_get_mclk_func		= h63p_get_mclk,
	.sensor_get_fps_func		= h63p_get_fps,
	.sensor_get_valid_coordinate_func = h63p_get_valid_coordinate,
	.sensor_get_bus_type_func	= h63p_get_bus_type,
	.sensor_get_parameter_func	= h63p_get_parameter,
	.sensor_set_power_on_func	= h63p_set_power_on,
	.sensor_set_power_off_func	= h63p_set_power_off,
	.sensor_set_fps_func		= h63p_set_fps,
	.sensor_set_standby_in_func	= h63p_set_standby,
	.sensor_set_standby_out_func	= h63p_set_standby,
};

AK_SENSOR_MODULE_NAMED(h63p_callback, jxh63p)
