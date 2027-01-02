/*
 * SmartSens SC1135 (DVP, 1280x960 at up to 30 fps) on the ISP2 sensor
 * framework.
 *
 * Written from published sources, not from a vendor binary:
 *  - the check for the sensor, clock, pins, gain, exposure and frame registers:
 *    Anyka's SDK driver for its RTOS (AnyCloud39EV300, sensor_sc1135.c);
 *    Ingenic's GPL sc1135.c (OpenIPC/openingenic, kernel/sensors/t20) has the
 *    same gain, exposure and frame registers;
 *  - the callbacks: Anyka's SDK driver for the SC1235 (sensor_sc1235.c).
 * The register init list comes with the ISP tuning, /etc/sensor/sc1135.conf.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define SC1135_I2C_ADDR		0x60	/* 8-bit form */
#define SC1135_ID		0x1135
#define SC1135_MCLK_MHZ		27
#define SC1135_WIDTH		1280
#define SC1135_HEIGHT		960

#define SC1135_REG_FRAME_H	0x320e
#define SC1135_REG_FRAME_L	0x320f
#define SC1135_REG_FRAME2_H	0x3336	/* the frame less 744 lines */
#define SC1135_REG_FRAME2_L	0x3337
#define SC1135_REG_FRAME3_H	0x3338	/* the frame again */
#define SC1135_REG_FRAME3_L	0x3339
#define SC1135_REG_ANALOG1	0x3630	/* these three go with the gain */
#define SC1135_REG_ANALOG2	0x3631
#define SC1135_REG_GAIN_2X	0x3635
#define SC1135_REG_BLACK	0x3911
#define SC1135_REG_EXP_H	0x3e01	/* bits 11:4 */
#define SC1135_REG_EXP_L	0x3e02	/* bits 3:0, in 7:4 */
#define SC1135_REG_GAIN		0x3e09	/* 0x00, 0x10, 0x30, 0x70: 1x to 8x */

/* The init list's frame: 1200 lines of 1800 clocks at 54 MHz. */
#define SC1135_LINES_PER_SEC	(1200 * 25)
#define SC1135_LIST_FPS		25
#define SC1135_EXP_MARGIN	4U
#define SC1135_EXP_MAX		0xfffU
#define SC1135_MAX_FPS		30
#define SC1135_MIN_FPS		5

#define SC1135_GAIN_1X		256	/* the ISP's unit */
#define SC1135_GAIN_MAX		(32 * SC1135_GAIN_1X - 1)

/*
 * Gain steps: 0 to 63, 16 to a doubling, each a 17th of the doubling's start.
 * The black level the sensor reports rises with its temperature, and the
 * highest step comes down with it, one at a time, until the level is back
 * under the limit.
 */
#define SC1135_STEP_MAX		63
#define SC1135_STEP_MIN		0	/* the ceiling's lowest */
#define SC1135_BLACK_HIGH	0x58
#define SC1135_BLACK_LOW	0x45
#define SC1135_GAIN_PERIOD	(5 * HZ)	/* looks at the black level */

static int sc1135_fps = SC1135_LIST_FPS;	/* what the sensor runs at */
static int sc1135_new_fps = SC1135_LIST_FPS;	/* what was asked for */
static unsigned int sc1135_exposure;		/* the ISP's, 0: none yet */
static unsigned int sc1135_gain;		/* the ISP's, 0: none yet */
static int sc1135_ceiling = SC1135_STEP_MAX;	/* highest gain step allowed */
static int sc1135_stage = -1;			/* -1: not set since init */
static unsigned long sc1135_gain_time;		/* jiffies of the last update */

static int sc1135_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC1135_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int sc1135_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC1135_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int sc1135_frame_lines(int fps)
{
	return SC1135_LINES_PER_SEC / fps;
}

static void sc1135_write_exposure(int fps)
{
	unsigned int max = sc1135_frame_lines(fps) - SC1135_EXP_MARGIN;
	unsigned int lines = clamp(sc1135_exposure, 1U,
				   min(max, SC1135_EXP_MAX));

	sc1135_write_reg(SC1135_REG_EXP_H, lines >> 4);
	sc1135_write_reg(SC1135_REG_EXP_L, (lines & 0x0f) << 4);
}

static void sc1135_write_frame(int lines)
{
	sc1135_write_reg(SC1135_REG_FRAME_H, lines >> 8);
	sc1135_write_reg(SC1135_REG_FRAME_L, lines & 0xff);
	sc1135_write_reg(SC1135_REG_FRAME2_H, (lines - 744) >> 8);
	sc1135_write_reg(SC1135_REG_FRAME2_L, (lines - 744) & 0xff);
	sc1135_write_reg(SC1135_REG_FRAME3_H, lines >> 8);
	sc1135_write_reg(SC1135_REG_FRAME3_L, lines & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void sc1135_apply_fps(void)
{
	int fps = sc1135_new_fps;

	if (fps == sc1135_fps)
		return;

	if (sc1135_exposure && fps > sc1135_fps)
		sc1135_write_exposure(fps);

	sc1135_write_frame(sc1135_frame_lines(fps));

	if (sc1135_exposure && fps < sc1135_fps)
		sc1135_write_exposure(fps);

	sc1135_fps = fps;
}

static int sc1135_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++)
		sc1135_write_reg(para->reg_info[i].reg_addr,
			      para->reg_info[i].value);

	sc1135_fps = SC1135_LIST_FPS;
	sc1135_new_fps = SC1135_LIST_FPS;
	sc1135_exposure = 0;
	sc1135_gain = 0;
	sc1135_ceiling = SC1135_STEP_MAX;
	sc1135_stage = -1;

	return 0;
}

static int sc1135_read_id(void)
{
	return SC1135_ID;
}

/*
 * There is no chip ID. These registers read zero on an SC1135, and a read that
 * fails is negative. Other sensors can pass this too, so the Makefile links
 * this driver after every one that checks an ID.
 */
static int sc1135_probe_id(void)
{
	static const u16 zero[] = { 0x3107, 0x3108, 0x3109, 0x3c05, 0x580b };
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(zero); i++)
		if (sc1135_read_reg(zero[i]))
			return 0;

	return SC1135_ID;
}

static int sc1135_limit_step(int step)
{
	int black = sc1135_read_reg(SC1135_REG_BLACK);

	if (black > SC1135_BLACK_HIGH && sc1135_ceiling > SC1135_STEP_MIN)
		sc1135_ceiling--;
	else if (black >= 0 && black < SC1135_BLACK_LOW &&
		 sc1135_ceiling < SC1135_STEP_MAX)
		sc1135_ceiling++;

	return min(step, sc1135_ceiling);
}

/* The settings below 2x, from 2x, and from 16x, which the last one doubles. */
static int sc1135_apply_stage(int doublings)
{
	static const u8 regs[][3] = {
		{ 0xb8, 0x82, 0x00 },
		{ 0x70, 0x8e, 0x00 },
		{ 0x70, 0x8c, 0x0c },
	};
	int stage = doublings > 3 ? 2 : doublings > 0;
	int skip = (stage == 2) != (sc1135_stage == 2) ? 2 : 0;

	if (stage == sc1135_stage)
		return 0;

	sc1135_write_reg(SC1135_REG_GAIN_2X, regs[stage][2]);
	sc1135_write_reg(SC1135_REG_ANALOG1, regs[stage][0]);
	sc1135_write_reg(SC1135_REG_ANALOG2, regs[stage][1]);
	sc1135_stage = stage;

	return skip;
}

/* @a_gain: 256 is 1x. Returns the frames to skip. */
static int sc1135_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, SC1135_GAIN_1X,
				    SC1135_GAIN_MAX);
	int doublings = 0;
	int level, fine, step, skip;

	sc1135_gain = gain;
	sc1135_gain_time = jiffies;

	while (gain >> doublings >= 2 * SC1135_GAIN_1X)
		doublings++;

	/* Three doublings in the gain register, the rest in the stage's. */
	level = min(doublings, 3);
	fine = ((gain >> doublings) - SC1135_GAIN_1X) * 17 / SC1135_GAIN_1X;
	step = sc1135_limit_step(level * 16 + min(fine, 15));

	skip = sc1135_apply_stage(doublings);
	sc1135_write_reg(SC1135_REG_GAIN,
		      ((1 << (step / 16)) - 1) << 4 | step % 16);

	return skip;
}

static int sc1135_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the frames until it shows. */
static int sc1135_update_exp_time(unsigned int exp_time)
{
	sc1135_exposure = max(exp_time, 1U);
	sc1135_write_exposure(sc1135_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int sc1135_timer(void)
{
	sc1135_apply_fps();

	if (sc1135_gain &&
	    time_after(jiffies, sc1135_gain_time + SC1135_GAIN_PERIOD))
		sc1135_update_a_gain(sc1135_gain);

	return 0;
}

static int sc1135_set_fps(const int fps)
{
	if (fps < SC1135_MIN_FPS || fps > SC1135_MAX_FPS)
		return -EINVAL;

	sc1135_new_fps = fps;

	return 0;
}

static int sc1135_get_fps(void)
{
	return sc1135_fps;
}

static int sc1135_get_mclk(void)
{
	return SC1135_MCLK_MHZ;
}

static int sc1135_get_resolution(int *width, int *height)
{
	*width = SC1135_WIDTH;
	*height = SC1135_HEIGHT;

	return 0;
}

static int sc1135_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type sc1135_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int sc1135_get_parameter(int param, void *value)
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
		*out = sc1135_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(SC1135_HEIGHT * 1000, SC1135_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active high, RESET active low. */
static int sc1135_set_power_on(const int pwdn_pin, const int reset_pin)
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

static int sc1135_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int sc1135_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB sc1135_callback = {
	.sensor_init_func		= sc1135_init,
	.sensor_read_reg_func		= sc1135_read_reg,
	.sensor_write_reg_func		= sc1135_write_reg,
	.sensor_read_id_func		= sc1135_read_id,
	.sensor_update_a_gain_func	= sc1135_update_a_gain,
	.sensor_update_d_gain_func	= sc1135_update_d_gain,
	.sensor_updata_exp_time_func	= sc1135_update_exp_time,
	.sensor_timer_func		= sc1135_timer,
	.sensor_probe_id_func		= sc1135_probe_id,
	.sensor_get_resolution_func	= sc1135_get_resolution,
	.sensor_get_mclk_func		= sc1135_get_mclk,
	.sensor_get_fps_func		= sc1135_get_fps,
	.sensor_get_valid_coordinate_func = sc1135_get_valid_coordinate,
	.sensor_get_bus_type_func	= sc1135_get_bus_type,
	.sensor_get_parameter_func	= sc1135_get_parameter,
	.sensor_set_power_on_func	= sc1135_set_power_on,
	.sensor_set_power_off_func	= sc1135_set_power_off,
	.sensor_set_fps_func		= sc1135_set_fps,
	.sensor_set_standby_in_func	= sc1135_set_standby,
	.sensor_set_standby_out_func	= sc1135_set_standby,
};

AK_SENSOR_MODULE_NAMED(sc1135_callback, sc1135)
