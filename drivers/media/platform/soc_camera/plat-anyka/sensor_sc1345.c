/*
 * SmartSens SC1345 (chip ID 0xda23; DVP, 1280x720 at up to 30 fps) on the
 * ISP2 sensor framework.
 *
 * Written from published sources, not from a vendor binary:
 *  - chip ID, clock, gain, exposure and frame registers: the GPL driver in
 *    OpenIPC/openfullhan (libraries/sensor/fh8626v100, sc1345-ctl.h);
 *  - the analogue settings that go with the gain: JieLi's Apache-2.0 driver
 *    in its AC792N SDK (SC1345_mipi.c);
 *  - the callbacks and the pins: Anyka's SDK driver for the SC1235
 *    (sensor_sc1235.c).
 * The register init list comes with the ISP tuning, /etc/sensor/sc1345.conf,
 * and ends with streaming on.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define SC1345_I2C_ADDR		0x60	/* 8-bit form */
#define SC1345_ID		0x1345
#define SC1345_MCLK_MHZ		24
#define SC1345_WIDTH		1280
#define SC1345_HEIGHT		720

#define SC1345_CHIP_ID		0xda23
#define SC1345_REG_RESET	0x0103
#define SC1345_REG_ID_H		0x3107
#define SC1345_REG_ID_L		0x3108
#define SC1345_REG_FRAME_H	0x320e
#define SC1345_REG_FRAME_L	0x320f
#define SC1345_REG_ANALOG1	0x363a	/* these two go with the gain */
#define SC1345_REG_ANALOG2	0x3622
#define SC1345_REG_HOLD		0x3812	/* 0x00 holds, 0x30 releases */
#define SC1345_REG_EXP_H	0x3e00	/* half lines, bits 15:12 */
#define SC1345_REG_EXP_M	0x3e01	/* bits 11:4 */
#define SC1345_REG_EXP_L	0x3e02	/* bits 3:0, in 7:4 */
#define SC1345_REG_GAIN		0x3e08	/* 0x03, 0x07, 0x0f, 0x1f: 1x to 8x */
#define SC1345_REG_GAIN_FINE	0x3e09	/* 0x20 is 1x */

/* The init list's frame: 750 lines of 1680 clocks at 37.8 MHz. */
#define SC1345_LINES_PER_SEC	(750 * 30)
#define SC1345_LIST_FPS		30
#define SC1345_EXP_MARGIN	4
#define SC1345_MAX_FPS		30
#define SC1345_MIN_FPS		5

#define SC1345_GAIN_1X		256	/* the ISP's unit */
#define SC1345_GAIN_MAX		(16 * SC1345_GAIN_1X - 1)

static int sc1345_fps = SC1345_LIST_FPS;	/* what the sensor runs at */
static int sc1345_new_fps = SC1345_LIST_FPS;	/* what was asked for */
static unsigned int sc1345_exposure;		/* the ISP's, 0: none yet */
static int sc1345_level = -1;			/* -1: not set since init */

static int sc1345_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC1345_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int sc1345_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC1345_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int sc1345_frame_lines(int fps)
{
	return SC1345_LINES_PER_SEC / fps;
}

static void sc1345_write_exposure(int fps)
{
	unsigned int max = sc1345_frame_lines(fps) - SC1345_EXP_MARGIN;
	unsigned int lines = clamp(sc1345_exposure, 1U, max);

	sc1345_write_reg(SC1345_REG_EXP_H, lines >> 11);
	sc1345_write_reg(SC1345_REG_EXP_M, (lines >> 3) & 0xff);
	sc1345_write_reg(SC1345_REG_EXP_L, (lines << 5) & 0xff);
}

static void sc1345_write_frame(int lines)
{
	sc1345_write_reg(SC1345_REG_FRAME_H, lines >> 8);
	sc1345_write_reg(SC1345_REG_FRAME_L, lines & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void sc1345_apply_fps(void)
{
	int fps = sc1345_new_fps;

	if (fps == sc1345_fps)
		return;

	if (sc1345_exposure && fps > sc1345_fps)
		sc1345_write_exposure(fps);

	sc1345_write_frame(sc1345_frame_lines(fps));

	if (sc1345_exposure && fps < sc1345_fps)
		sc1345_write_exposure(fps);

	sc1345_fps = fps;
}

static int sc1345_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++) {
		sc1345_write_reg(para->reg_info[i].reg_addr,
				 para->reg_info[i].value);
		if (para->reg_info[i].reg_addr == SC1345_REG_RESET)
			ak_sensor_mdelay(2);
	}

	sc1345_fps = SC1345_LIST_FPS;
	sc1345_new_fps = SC1345_LIST_FPS;
	sc1345_exposure = 0;
	sc1345_level = -1;

	return 0;
}

static int sc1345_read_id(void)
{
	return SC1345_ID;
}

static int sc1345_probe_id(void)
{
	int id = (sc1345_read_reg(SC1345_REG_ID_H) & 0xff) << 8;

	id |= sc1345_read_reg(SC1345_REG_ID_L) & 0xff;

	return id == SC1345_CHIP_ID ? SC1345_ID : 0;
}

/* Sensor settings that go with the gain. */
static void sc1345_apply_level(int level)
{
	static const u8 regs[][2] = {
		{ 0x0c, 0xc6 }, { 0x16, 0xc6 }, { 0x16, 0xd6 }, { 0x1d, 0xd6 },
	};

	if (level == sc1345_level)
		return;

	sc1345_write_reg(SC1345_REG_HOLD, 0x00);
	sc1345_write_reg(SC1345_REG_ANALOG1, regs[level][0]);
	sc1345_write_reg(SC1345_REG_ANALOG2, regs[level][1]);
	sc1345_write_reg(SC1345_REG_HOLD, 0x30);
	sc1345_level = level;
}

/* @a_gain: 256 is 1x. Doublings, and 32 steps to each. */
static int sc1345_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, SC1345_GAIN_1X,
				    SC1345_GAIN_MAX);
	int level = 0;

	while (gain >> level >= 2 * SC1345_GAIN_1X)
		level++;

	sc1345_write_reg(SC1345_REG_GAIN_FINE, gain >> (3 + level));
	sc1345_write_reg(SC1345_REG_GAIN, (4 << level) - 1);
	sc1345_apply_level(level);

	return 0;
}

static int sc1345_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the frames until it shows. */
static int sc1345_update_exp_time(unsigned int exp_time)
{
	sc1345_exposure = max(exp_time, 1U);
	sc1345_write_exposure(sc1345_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int sc1345_timer(void)
{
	sc1345_apply_fps();

	return 0;
}

static int sc1345_set_fps(const int fps)
{
	if (fps < SC1345_MIN_FPS || fps > SC1345_MAX_FPS)
		return -EINVAL;

	sc1345_new_fps = fps;

	return 0;
}

static int sc1345_get_fps(void)
{
	return sc1345_fps;
}

static int sc1345_get_mclk(void)
{
	return SC1345_MCLK_MHZ;
}

static int sc1345_get_resolution(int *width, int *height)
{
	*width = SC1345_WIDTH;
	*height = SC1345_HEIGHT;

	return 0;
}

static int sc1345_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type sc1345_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int sc1345_get_parameter(int param, void *value)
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
		*out = sc1345_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(SC1345_HEIGHT * 1000, SC1345_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active low, RESET active low. */
static int sc1345_set_power_on(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_as_gpio(reset_pin);
	ak_sensor_set_pin_dir(reset_pin, 1);
	ak_sensor_set_pin_level(reset_pin, 0);
	ak_sensor_set_pin_as_gpio(pwdn_pin);
	ak_sensor_set_pin_dir(pwdn_pin, 1);
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_mdelay(30);
	ak_sensor_set_pin_level(reset_pin, 1);
	ak_sensor_mdelay(20);

	return 0;
}

static int sc1345_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 0);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int sc1345_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB sc1345_callback = {
	.sensor_init_func		= sc1345_init,
	.sensor_read_reg_func		= sc1345_read_reg,
	.sensor_write_reg_func		= sc1345_write_reg,
	.sensor_read_id_func		= sc1345_read_id,
	.sensor_update_a_gain_func	= sc1345_update_a_gain,
	.sensor_update_d_gain_func	= sc1345_update_d_gain,
	.sensor_updata_exp_time_func	= sc1345_update_exp_time,
	.sensor_timer_func		= sc1345_timer,
	.sensor_probe_id_func		= sc1345_probe_id,
	.sensor_get_resolution_func	= sc1345_get_resolution,
	.sensor_get_mclk_func		= sc1345_get_mclk,
	.sensor_get_fps_func		= sc1345_get_fps,
	.sensor_get_valid_coordinate_func = sc1345_get_valid_coordinate,
	.sensor_get_bus_type_func	= sc1345_get_bus_type,
	.sensor_get_parameter_func	= sc1345_get_parameter,
	.sensor_set_power_on_func	= sc1345_set_power_on,
	.sensor_set_power_off_func	= sc1345_set_power_off,
	.sensor_set_fps_func		= sc1345_set_fps,
	.sensor_set_standby_in_func	= sc1345_set_standby,
	.sensor_set_standby_out_func	= sc1345_set_standby,
};

AK_SENSOR_MODULE_NAMED(sc1345_callback, sc1345)
