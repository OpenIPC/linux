/*
 * SmartSens SC1145 (DVP, 1280x720 at up to 30 fps) on the ISP2 sensor
 * framework.
 *
 * Written from published sources, not from a vendor binary:
 *  - chip ID, clock, pins, gain, exposure and frame registers: Anyka's SDK
 *    driver for its RTOS (AnyCloud39EV300, 1sensor_sc1145.c); Ingenic's GPL
 *    sc1145.c (OpenIPC/openingenic, kernel/sensors/t20) has the same registers,
 *    up to 15x;
 *  - the callbacks: Anyka's SDK driver for the SC1235 (sensor_sc1235.c).
 * The register init list comes with the ISP tuning, /etc/sensor/sc1145.conf.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define SC1145_I2C_ADDR		0x60	/* 8-bit form */
#define SC1145_ID		0x1145
#define SC1145_MCLK_MHZ		24
#define SC1145_WIDTH		1280
#define SC1145_HEIGHT		720

#define SC1145_REG_ID_H		0x3107
#define SC1145_REG_ID_L		0x3108
#define SC1145_REG_FRAME_H	0x320e
#define SC1145_REG_FRAME_L	0x320f
#define SC1145_REG_FRAME2_H	0x3336	/* the frame less 750 lines */
#define SC1145_REG_FRAME2_L	0x3337
#define SC1145_REG_FRAME3_H	0x3338	/* the frame again */
#define SC1145_REG_FRAME3_L	0x3339
#define SC1145_REG_GAIN_4X	0x3605
#define SC1145_REG_GAIN_2X	0x3610
#define SC1145_REG_BLACK	0x3911
#define SC1145_REG_EXP_H	0x3e01	/* bits 11:4 */
#define SC1145_REG_EXP_L	0x3e02	/* bits 3:0, in 7:4 */
#define SC1145_REG_GAIN		0x3e09	/* 0x00, 0x10, 0x30, 0x70: 1x to 8x */

/* The init list's frame: 900 lines of 1920 clocks at 43.2 MHz. */
#define SC1145_LINES_PER_SEC	(900 * 25)
#define SC1145_LIST_FPS		25
#define SC1145_EXP_MARGIN	4U
#define SC1145_EXP_MAX		0xfffU
#define SC1145_MAX_FPS		30
#define SC1145_MIN_FPS		5

#define SC1145_GAIN_1X		256	/* the ISP's unit */
#define SC1145_GAIN_MAX		(64 * SC1145_GAIN_1X - 1)

/*
 * Gain steps: 0 to 63, 16 to a doubling, each a 17th of the doubling's start.
 * The black level the sensor reports rises with its temperature, and the
 * highest step comes down with it, one at a time, until the level is back
 * under the limit.
 */
#define SC1145_STEP_MAX		63
#define SC1145_STEP_MIN		16	/* the ceiling's lowest */
#define SC1145_BLACK_HIGH	0x1c
#define SC1145_BLACK_LOW	0x19
#define SC1145_GAIN_PERIOD	(5 * HZ)	/* looks at the black level */

static int sc1145_fps = SC1145_LIST_FPS;	/* what the sensor runs at */
static int sc1145_new_fps = SC1145_LIST_FPS;	/* what was asked for */
static unsigned int sc1145_exposure;		/* the ISP's, 0: none yet */
static unsigned int sc1145_gain;		/* the ISP's, 0: none yet */
static int sc1145_ceiling = SC1145_STEP_MAX;	/* highest gain step allowed */
static int sc1145_stage = -1;			/* -1: not set since init */
static unsigned long sc1145_gain_time;		/* jiffies of the last update */

static int sc1145_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC1145_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int sc1145_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC1145_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int sc1145_frame_lines(int fps)
{
	return SC1145_LINES_PER_SEC / fps;
}

static void sc1145_write_exposure(int fps)
{
	unsigned int max = sc1145_frame_lines(fps) - SC1145_EXP_MARGIN;
	unsigned int lines = clamp(sc1145_exposure, 1U,
				   min(max, SC1145_EXP_MAX));

	sc1145_write_reg(SC1145_REG_EXP_H, lines >> 4);
	sc1145_write_reg(SC1145_REG_EXP_L, (lines & 0x0f) << 4);
}

static void sc1145_write_frame(int lines)
{
	sc1145_write_reg(SC1145_REG_FRAME_H, lines >> 8);
	sc1145_write_reg(SC1145_REG_FRAME_L, lines & 0xff);
	sc1145_write_reg(SC1145_REG_FRAME3_H, lines >> 8);
	sc1145_write_reg(SC1145_REG_FRAME3_L, lines & 0xff);
	sc1145_write_reg(SC1145_REG_FRAME2_H, (lines - 750) >> 8);
	sc1145_write_reg(SC1145_REG_FRAME2_L, (lines - 750) & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void sc1145_apply_fps(void)
{
	int fps = sc1145_new_fps;

	if (fps == sc1145_fps)
		return;

	if (sc1145_exposure && fps > sc1145_fps)
		sc1145_write_exposure(fps);

	sc1145_write_frame(sc1145_frame_lines(fps));

	if (sc1145_exposure && fps < sc1145_fps)
		sc1145_write_exposure(fps);

	sc1145_fps = fps;
}

static int sc1145_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++)
		sc1145_write_reg(para->reg_info[i].reg_addr,
			      para->reg_info[i].value);

	sc1145_fps = SC1145_LIST_FPS;
	sc1145_new_fps = SC1145_LIST_FPS;
	sc1145_exposure = 0;
	sc1145_gain = 0;
	sc1145_ceiling = SC1145_STEP_MAX;
	sc1145_stage = -1;

	return 0;
}

static int sc1145_read_id(void)
{
	return SC1145_ID;
}

static int sc1145_probe_id(void)
{
	int id = (sc1145_read_reg(SC1145_REG_ID_H) & 0xff) << 8;

	id |= sc1145_read_reg(SC1145_REG_ID_L) & 0xff;

	return id == SC1145_ID ? SC1145_ID : 0;
}

static int sc1145_limit_step(int step)
{
	int black = sc1145_read_reg(SC1145_REG_BLACK);

	if (black > SC1145_BLACK_HIGH && sc1145_ceiling > SC1145_STEP_MIN)
		sc1145_ceiling--;
	else if (black >= 0 && black < SC1145_BLACK_LOW &&
		 sc1145_ceiling < SC1145_STEP_MAX)
		sc1145_ceiling++;

	return min(step, sc1145_ceiling);
}

/* One more doubling from 16x, and a second from 32x. */
static int sc1145_apply_stage(int doublings)
{
	int stage = max(doublings - 3, 0);

	if (stage == sc1145_stage)
		return 0;

	sc1145_write_reg(SC1145_REG_GAIN_2X, stage > 0 ? 0x1b : 0x03);
	sc1145_write_reg(SC1145_REG_GAIN_4X, stage > 1 ? 0x3c : 0x0c);
	sc1145_stage = stage;

	return 2;
}

/* @a_gain: 256 is 1x. Returns the frames to skip. */
static int sc1145_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, SC1145_GAIN_1X,
				    SC1145_GAIN_MAX);
	int doublings = 0;
	int level, fine, step, skip;

	sc1145_gain = gain;
	sc1145_gain_time = jiffies;

	while (gain >> doublings >= 2 * SC1145_GAIN_1X)
		doublings++;

	/* Three doublings in the gain register, the rest in the stage's. */
	level = min(doublings, 3);
	fine = ((gain >> doublings) - SC1145_GAIN_1X) * 17 / SC1145_GAIN_1X;
	step = sc1145_limit_step(level * 16 + min(fine, 15));

	skip = sc1145_apply_stage(doublings);
	sc1145_write_reg(SC1145_REG_GAIN,
		      ((1 << (step / 16)) - 1) << 4 | step % 16);

	return skip;
}

static int sc1145_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the frames until it shows. */
static int sc1145_update_exp_time(unsigned int exp_time)
{
	sc1145_exposure = max(exp_time, 1U);
	sc1145_write_exposure(sc1145_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int sc1145_timer(void)
{
	sc1145_apply_fps();

	if (sc1145_gain &&
	    time_after(jiffies, sc1145_gain_time + SC1145_GAIN_PERIOD))
		sc1145_update_a_gain(sc1145_gain);

	return 0;
}

static int sc1145_set_fps(const int fps)
{
	if (fps < SC1145_MIN_FPS || fps > SC1145_MAX_FPS)
		return -EINVAL;

	sc1145_new_fps = fps;

	return 0;
}

static int sc1145_get_fps(void)
{
	return sc1145_fps;
}

static int sc1145_get_mclk(void)
{
	return SC1145_MCLK_MHZ;
}

static int sc1145_get_resolution(int *width, int *height)
{
	*width = SC1145_WIDTH;
	*height = SC1145_HEIGHT;

	return 0;
}

static int sc1145_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type sc1145_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int sc1145_get_parameter(int param, void *value)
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
		*out = sc1145_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(SC1145_HEIGHT * 1000, SC1145_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active high, RESET active low. */
static int sc1145_set_power_on(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_as_gpio(reset_pin);
	ak_sensor_set_pin_dir(reset_pin, 1);
	ak_sensor_set_pin_level(reset_pin, 0);
	ak_sensor_set_pin_as_gpio(pwdn_pin);
	ak_sensor_set_pin_dir(pwdn_pin, 1);
	ak_sensor_set_pin_level(pwdn_pin, 0);
	ak_sensor_mdelay(30);
	ak_sensor_set_pin_level(reset_pin, 1);
	ak_sensor_mdelay(20);

	return 0;
}

static int sc1145_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int sc1145_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB sc1145_callback = {
	.sensor_init_func		= sc1145_init,
	.sensor_read_reg_func		= sc1145_read_reg,
	.sensor_write_reg_func		= sc1145_write_reg,
	.sensor_read_id_func		= sc1145_read_id,
	.sensor_update_a_gain_func	= sc1145_update_a_gain,
	.sensor_update_d_gain_func	= sc1145_update_d_gain,
	.sensor_updata_exp_time_func	= sc1145_update_exp_time,
	.sensor_timer_func		= sc1145_timer,
	.sensor_probe_id_func		= sc1145_probe_id,
	.sensor_get_resolution_func	= sc1145_get_resolution,
	.sensor_get_mclk_func		= sc1145_get_mclk,
	.sensor_get_fps_func		= sc1145_get_fps,
	.sensor_get_valid_coordinate_func = sc1145_get_valid_coordinate,
	.sensor_get_bus_type_func	= sc1145_get_bus_type,
	.sensor_get_parameter_func	= sc1145_get_parameter,
	.sensor_set_power_on_func	= sc1145_set_power_on,
	.sensor_set_power_off_func	= sc1145_set_power_off,
	.sensor_set_fps_func		= sc1145_set_fps,
	.sensor_set_standby_in_func	= sc1145_set_standby,
	.sensor_set_standby_out_func	= sc1145_set_standby,
};

AK_SENSOR_MODULE_NAMED(sc1145_callback, sc1145)
