/*
 * SmartSens SC2232 (chip ID 0x2232; DVP, 1920x1080 at up to 15 fps) on the
 * ISP2 sensor framework. Not the SC2232H (ID 0xcb07), which
 * sensor_sc2232h_sc2135e.c handles.
 *
 * Written from published GPL sources, not from a vendor binary:
 *  - chip ID, exposure, analogue gain and the settings that follow them:
 *    Ingenic's sc2232.c (OpenIPC/openingenic, kernel/sensors/t20, t21 and t30);
 *  - the input clock and the line rate: Allwinner's sc2232_mipi.c;
 *  - the callbacks, the gain unit and the pins: Anyka's SDK driver for the
 *    SC2235 (sensor_sc2235.c).
 * The register init list comes with the ISP tuning, /etc/sensor/sc2235p.conf
 * (ipctool's name for this chip ID), and ends with streaming on.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define SC2232_I2C_ADDR		0x60	/* 8-bit form */
#define SC2232_ID		0x2232
#define SC2232_MCLK_MHZ		27
#define SC2232_WIDTH		1920
#define SC2232_HEIGHT		1080

#define SC2232_REG_ID_H		0x3107
#define SC2232_REG_ID_L		0x3108
#define SC2232_REG_VTS_H	0x320e
#define SC2232_REG_VTS_L	0x320f
#define SC2232_REG_TIMING	0x3301	/* depends on the gain */
#define SC2232_REG_SHORT_EXP	0x3314	/* bit 4: short exposure */
#define SC2232_REG_HOLD		0x3812	/* 0x00 holds, 0x30 releases */
#define SC2232_REG_EXP_H	0x3e00	/* bits 15:12 */
#define SC2232_REG_EXP_M	0x3e01	/* bits 11:4 */
#define SC2232_REG_EXP_L	0x3e02	/* bits 3:0, in 7:4 */
#define SC2232_REG_AGAIN	0x3e08	/* coarse in 4:2, 1:0 set */
#define SC2232_REG_AGAIN_FINE	0x3e09	/* 0x10 is 1x */
#define SC2232_REG_DPC		0x5781	/* defect correction */
#define SC2232_REG_DPC2		0x5785

/*
 * The init list has the PLL settings of Allwinner's 1080p20 mode, which make
 * 49.5 MHz from 27 MHz, and its line of 2200 clocks: 22500 lines a second. The
 * list's frame is 1500 lines, the 15 fps the tuning gives.
 */
#define SC2232_LINES_PER_SEC	(1500 * 15)
#define SC2232_MAX_FPS		15
#define SC2232_MIN_FPS		5
#define SC2232_EXP_MIN		4	/* half lines, as the margin */
#define SC2232_EXP_MARGIN	4

/* The short exposure setting goes on below the first, off above the second. */
#define SC2232_SHORT_ON		160
#define SC2232_SHORT_OFF	320
#define SC2232_SHORT_BIT	0x10

#define SC2232_GAIN_1X		256	/* the ISP's unit */
#define SC2232_DPC_GAIN		(10 * SC2232_GAIN_1X)	/* as the SC2235 */
#define SC2232_AGAIN_MAX	(15 * SC2232_GAIN_1X)	/* above it, flicker */

static int sc2232_fps = SC2232_MAX_FPS;		/* what the sensor runs at */
static int sc2232_new_fps = SC2232_MAX_FPS;	/* what was asked for */
static unsigned int sc2232_exposure;		/* the ISP's, 0: none yet */
static int sc2232_short = -1;			/* -1: not set since init */
static int sc2232_level = -1;			/* -1: not set since init */
static int sc2232_dpc = -1;			/* -1: not set since init */
static int sc2232_init_timing;			/* the init list's values */
static int sc2232_init_short_exp;

static int sc2232_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC2232_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int sc2232_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = SC2232_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int sc2232_frame_lines(int fps)
{
	return SC2232_LINES_PER_SEC / fps;
}

static void sc2232_write_exposure(int fps)
{
	unsigned int max = 2 * sc2232_frame_lines(fps) - SC2232_EXP_MARGIN;
	unsigned int exp = clamp_t(unsigned int, sc2232_exposure,
				   SC2232_EXP_MIN, max);
	int is_short = sc2232_short;

	sc2232_write_reg(SC2232_REG_EXP_H, (exp >> 12) & 0x0f);
	sc2232_write_reg(SC2232_REG_EXP_M, (exp >> 4) & 0xff);
	sc2232_write_reg(SC2232_REG_EXP_L, (exp & 0x0f) << 4);

	if (exp < SC2232_SHORT_ON)
		is_short = 1;
	else if (exp > SC2232_SHORT_OFF)
		is_short = 0;
	if (is_short == sc2232_short)
		return;

	sc2232_write_reg(SC2232_REG_SHORT_EXP, is_short ?
			 sc2232_init_short_exp | SC2232_SHORT_BIT :
			 sc2232_init_short_exp & ~SC2232_SHORT_BIT);
	sc2232_short = is_short;
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void sc2232_apply_fps(void)
{
	int fps = sc2232_new_fps;
	int lines;

	if (fps == sc2232_fps)
		return;

	if (sc2232_exposure && fps > sc2232_fps)
		sc2232_write_exposure(fps);

	lines = sc2232_frame_lines(fps);
	sc2232_write_reg(SC2232_REG_VTS_H, lines >> 8);
	sc2232_write_reg(SC2232_REG_VTS_L, lines & 0xff);

	if (sc2232_exposure && fps < sc2232_fps)
		sc2232_write_exposure(fps);

	sc2232_fps = fps;
}

static int sc2232_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++)
		sc2232_write_reg(para->reg_info[i].reg_addr,
				 para->reg_info[i].value);

	/* Both depend on the line timing, which is the list's. */
	sc2232_init_timing = sc2232_read_reg(SC2232_REG_TIMING) & 0xff;
	sc2232_init_short_exp = sc2232_read_reg(SC2232_REG_SHORT_EXP) & 0xff;

	/* The list sets the frame for the highest rate. */
	sc2232_fps = SC2232_MAX_FPS;
	sc2232_new_fps = SC2232_MAX_FPS;
	sc2232_exposure = 0;
	sc2232_short = -1;
	sc2232_level = -1;
	sc2232_dpc = -1;

	return 0;
}

static int sc2232_read_id(void)
{
	return SC2232_ID;
}

static int sc2232_probe_id(void)
{
	int id = (sc2232_read_reg(SC2232_REG_ID_H) & 0xff) << 8;

	id |= sc2232_read_reg(SC2232_REG_ID_L) & 0xff;

	return id == SC2232_ID ? SC2232_ID : 0;
}

/* Doublings of 1x in @gain, 0 to 3. */
static int sc2232_gain_level(unsigned int gain)
{
	int level = 0;

	while (level < 3 && gain >= (2U * SC2232_GAIN_1X) << level)
		level++;

	return level;
}

/* Sensor settings that go with the analogue gain. */
static void sc2232_apply_level(int level)
{
	static const u8 timing[] = { 0, 0x14, 0x18, 0x15 };

	if (level == sc2232_level)
		return;

	sc2232_write_reg(SC2232_REG_HOLD, 0x00);
	sc2232_write_reg(SC2232_REG_TIMING,
			 level ? timing[level] : sc2232_init_timing);
	sc2232_write_reg(SC2232_REG_HOLD, 0x30);
	sc2232_level = level;
}

/* Stronger defect correction from 10x up. */
static void sc2232_apply_dpc(int high)
{
	if (high == sc2232_dpc)
		return;

	sc2232_write_reg(SC2232_REG_DPC, high ? 0x02 : 0x04);
	sc2232_write_reg(SC2232_REG_DPC2, high ? 0x08 : 0x18);
	sc2232_dpc = high;
}

/* @a_gain: 256 is 1x. Coarse 1x, 2x, 4x or 8x, then sixteenths. */
static int sc2232_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, SC2232_GAIN_1X,
				    SC2232_AGAIN_MAX);
	int level = sc2232_gain_level(gain);

	sc2232_write_reg(SC2232_REG_AGAIN_FINE, gain >> (4 + level));
	sc2232_write_reg(SC2232_REG_AGAIN, (((1 << level) - 1) << 2) | 0x03);
	sc2232_apply_level(level);
	sc2232_apply_dpc(gain >= SC2232_DPC_GAIN);

	return 0;
}

/*
 * Left at the init list's 1x, as the SDK's SC2235 driver does. The tuning
 * asks for up to 2x, and with it the AE makes up for an exposure limit.
 */
static int sc2232_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in half lines. Returns the frames until it shows. */
static int sc2232_update_exp_time(unsigned int exp_time)
{
	sc2232_exposure = max(exp_time, 1U);
	sc2232_write_exposure(sc2232_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int sc2232_timer(void)
{
	sc2232_apply_fps();

	return 0;
}

static int sc2232_set_fps(const int fps)
{
	if (fps < SC2232_MIN_FPS || fps > SC2232_MAX_FPS)
		return -EINVAL;

	sc2232_new_fps = fps;

	return 0;
}

static int sc2232_get_fps(void)
{
	return sc2232_fps;
}

static int sc2232_get_mclk(void)
{
	return SC2232_MCLK_MHZ;
}

static int sc2232_get_resolution(int *width, int *height)
{
	*width = SC2232_WIDTH;
	*height = SC2232_HEIGHT;

	return 0;
}

static int sc2232_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type sc2232_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int sc2232_get_parameter(int param, void *value)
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
		*out = sc2232_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(SC2232_HEIGHT * 1000, SC2232_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN and RESET are both active low. */
static int sc2232_set_power_on(const int pwdn_pin, const int reset_pin)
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

static int sc2232_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 0);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int sc2232_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB sc2232_callback = {
	.sensor_init_func		= sc2232_init,
	.sensor_read_reg_func		= sc2232_read_reg,
	.sensor_write_reg_func		= sc2232_write_reg,
	.sensor_read_id_func		= sc2232_read_id,
	.sensor_update_a_gain_func	= sc2232_update_a_gain,
	.sensor_update_d_gain_func	= sc2232_update_d_gain,
	.sensor_updata_exp_time_func	= sc2232_update_exp_time,
	.sensor_timer_func		= sc2232_timer,
	.sensor_probe_id_func		= sc2232_probe_id,
	.sensor_get_resolution_func	= sc2232_get_resolution,
	.sensor_get_mclk_func		= sc2232_get_mclk,
	.sensor_get_fps_func		= sc2232_get_fps,
	.sensor_get_valid_coordinate_func = sc2232_get_valid_coordinate,
	.sensor_get_bus_type_func	= sc2232_get_bus_type,
	.sensor_get_parameter_func	= sc2232_get_parameter,
	.sensor_set_power_on_func	= sc2232_set_power_on,
	.sensor_set_power_off_func	= sc2232_set_power_off,
	.sensor_set_fps_func		= sc2232_set_fps,
	.sensor_set_standby_in_func	= sc2232_set_standby,
	.sensor_set_standby_out_func	= sc2232_set_standby,
};

AK_SENSOR_MODULE_NAMED(sc2232_callback, sc2235p)
