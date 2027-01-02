/*
 * GalaxyCore GC1084 (DVP, 1280x720 at up to 30 fps) on the ISP2 sensor
 * framework.
 *
 * Written from published sources, not from a vendor binary:
 *  - registers, gain steps and pins: Anyka's SDK driver for the AK3918AV130
 *    (gc1084.c, GPL version 2), which runs the sensor over MIPI; Ingenic's GPL
 *    gc1084.c (OpenIPC/openingenic, kernel/sensors/t23, t31) has the same
 *    registers;
 *  - the clock and the frame over DVP: the register list in JieLi's Apache-2.0
 *    driver in its AC792N SDK (GC1084_DVP.c);
 *  - the callbacks and the gain unit: Anyka's SDK driver for the GC1054
 *    (sensor_gc1054.c).
 * The register init list comes with the ISP tuning, /etc/sensor/gc1084.conf.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/errno.h>
#include <linux/kernel.h>

#include "ak_sensor_common.h"

#define GC1084_I2C_ADDR		0x6e	/* 8-bit form */
#define GC1084_ID		0x1084
#define GC1084_MCLK_MHZ		27
#define GC1084_WIDTH		1280
#define GC1084_HEIGHT		720

#define GC1084_REG_ID_H		0x03f0
#define GC1084_REG_ID_L		0x03f1
#define GC1084_REG_EXP_H	0x0d03
#define GC1084_REG_EXP_L	0x0d04
#define GC1084_REG_FRAME_H	0x0d41
#define GC1084_REG_FRAME_L	0x0d42
#define GC1084_REG_DGAIN_H	0x00b1	/* 4.6 fixed point */
#define GC1084_REG_DGAIN_L	0x00b2
#define GC1084_REG_UNLOCK	0x031d	/* around a write of 0x0dc1 */
#define GC1084_DELAY		0xffff	/* in the init list: wait, in ms */

#define GC1084_LINES_PER_SEC	(750 * 30)
#define GC1084_LIST_FPS		30
#define GC1084_EXP_MARGIN	16U
#define GC1084_EXP_MAX		8191U
#define GC1084_MAX_FPS		30
#define GC1084_MIN_FPS		5

#define GC1084_GAIN_1X		256	/* the ISP's unit */
#define GC1084_GAIN_MAX		(64 * GC1084_GAIN_1X)

/* An analogue gain, in 64ths, and the registers that make it. */
static const struct {
	u16 gain;
	u8 r00d1, r00d0, r0dc1, r0155, r00b8, r00b9;
} gc1084_gains[] = {
	{   64, 0x00, 0x00, 0x00, 0x80, 0x01, 0x00 },
	{   76, 0x0a, 0x00, 0x00, 0x80, 0x01, 0x0b },
	{   90, 0x00, 0x01, 0x00, 0x80, 0x01, 0x19 },
	{  106, 0x0a, 0x01, 0x00, 0x80, 0x01, 0x2a },
	{  128, 0x00, 0x02, 0x00, 0x80, 0x02, 0x00 },
	{  152, 0x0a, 0x02, 0x00, 0x80, 0x02, 0x17 },
	{  179, 0x00, 0x03, 0x00, 0x80, 0x02, 0x33 },
	{  212, 0x0a, 0x03, 0x00, 0x80, 0x03, 0x14 },
	{  256, 0x00, 0x04, 0x00, 0x90, 0x04, 0x00 },
	{  303, 0x0a, 0x04, 0x00, 0x90, 0x04, 0x2f },
	{  358, 0x00, 0x05, 0x00, 0x90, 0x05, 0x26 },
	{  425, 0x0a, 0x05, 0x00, 0x90, 0x06, 0x28 },
	{  512, 0x00, 0x06, 0x00, 0xa0, 0x08, 0x00 },
	{  607, 0x0a, 0x06, 0x00, 0xa0, 0x09, 0x1e },
	{  716, 0x12, 0x46, 0x00, 0xa0, 0x0b, 0x0c },
	{  848, 0x19, 0x66, 0x00, 0xa0, 0x0d, 0x10 },
	{ 1024, 0x00, 0x04, 0x01, 0xa0, 0x10, 0x00 },
	{ 1214, 0x0a, 0x04, 0x01, 0xa0, 0x12, 0x3d },
	{ 1434, 0x00, 0x05, 0x01, 0xb0, 0x16, 0x19 },
	{ 1699, 0x0a, 0x05, 0x01, 0xc0, 0x1a, 0x23 },
	{ 2048, 0x00, 0x06, 0x01, 0xc0, 0x20, 0x00 },
	{ 2427, 0x0a, 0x06, 0x01, 0xc0, 0x25, 0x3b },
	{ 2865, 0x12, 0x46, 0x01, 0xc0, 0x2c, 0x30 },
	{ 3393, 0x19, 0x66, 0x01, 0xd0, 0x35, 0x01 },
	{ 4096, 0x20, 0x06, 0x01, 0xe0, 0x3f, 0x3f },
};

static int gc1084_fps = GC1084_LIST_FPS;	/* what the sensor runs at */
static int gc1084_new_fps = GC1084_LIST_FPS;	/* what was asked for */
static unsigned int gc1084_exposure;		/* the ISP's, 0: none yet */

static int gc1084_read_reg(int reg)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = GC1084_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32DataByteNum = 1,
	};

	return ak_sensor_read_register(&data);
}

static int gc1084_write_reg(int reg, int value)
{
	struct ak_sensor_i2c_data data = {
		.u8DevAddr = GC1084_I2C_ADDR,
		.u32RegAddr = reg,
		.u32RegAddrByteNum = 2,
		.u32Data = value,
		.u32DataByteNum = 1,
	};

	return ak_sensor_write_register(&data);
}

static int gc1084_frame_lines(int fps)
{
	return GC1084_LINES_PER_SEC / fps;
}

static void gc1084_write_exposure(int fps)
{
	unsigned int max = gc1084_frame_lines(fps) - GC1084_EXP_MARGIN;
	unsigned int lines = clamp(gc1084_exposure, 1U,
				   min(max, GC1084_EXP_MAX));

	gc1084_write_reg(GC1084_REG_EXP_H, lines >> 8);
	gc1084_write_reg(GC1084_REG_EXP_L, lines & 0xff);
}

static void gc1084_write_frame(int lines)
{
	gc1084_write_reg(GC1084_REG_FRAME_H, lines >> 8);
	gc1084_write_reg(GC1084_REG_FRAME_L, lines & 0xff);
}

/*
 * An exposure must fit its frame, so it shrinks before the frame does and
 * grows after it.
 */
static void gc1084_apply_fps(void)
{
	int fps = gc1084_new_fps;

	if (fps == gc1084_fps)
		return;

	if (gc1084_exposure && fps > gc1084_fps)
		gc1084_write_exposure(fps);

	gc1084_write_frame(gc1084_frame_lines(fps));

	if (gc1084_exposure && fps < gc1084_fps)
		gc1084_write_exposure(fps);

	gc1084_fps = fps;
}

static int gc1084_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	int i;

	for (i = 0; i < para->num; i++) {
		if (para->reg_info[i].reg_addr == GC1084_DELAY)
			ak_sensor_mdelay(para->reg_info[i].value);
		else
			gc1084_write_reg(para->reg_info[i].reg_addr,
					 para->reg_info[i].value);
	}

	gc1084_fps = GC1084_LIST_FPS;
	gc1084_new_fps = GC1084_LIST_FPS;
	gc1084_exposure = 0;

	return 0;
}

static int gc1084_read_id(void)
{
	return GC1084_ID;
}

static int gc1084_probe_id(void)
{
	int id = (gc1084_read_reg(GC1084_REG_ID_H) & 0xff) << 8;

	id |= gc1084_read_reg(GC1084_REG_ID_L) & 0xff;

	return id == GC1084_ID ? GC1084_ID : 0;
}

/* @a_gain: 256 is 1x. The step at or below it, then digital gain. */
static int gc1084_update_a_gain(const unsigned int a_gain)
{
	unsigned int gain = clamp_t(unsigned int, a_gain, GC1084_GAIN_1X,
				    GC1084_GAIN_MAX) / 4;
	unsigned int fine;
	int i = ARRAY_SIZE(gc1084_gains) - 1;

	while (i > 0 && gain < gc1084_gains[i].gain)
		i--;

	fine = gain * 64 / gc1084_gains[i].gain;

	gc1084_write_reg(0x00d1, gc1084_gains[i].r00d1);
	gc1084_write_reg(0x00d0, gc1084_gains[i].r00d0);
	gc1084_write_reg(GC1084_REG_UNLOCK, 0x2e);
	gc1084_write_reg(0x0dc1, gc1084_gains[i].r0dc1);
	gc1084_write_reg(GC1084_REG_UNLOCK, 0x28);
	gc1084_write_reg(0x0155, gc1084_gains[i].r0155);
	gc1084_write_reg(0x00b8, gc1084_gains[i].r00b8);
	gc1084_write_reg(0x00b9, gc1084_gains[i].r00b9);
	gc1084_write_reg(GC1084_REG_DGAIN_H, fine >> 6);
	gc1084_write_reg(GC1084_REG_DGAIN_L, (fine & 0x3f) << 2);

	return 0;
}

static int gc1084_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/* @exp_time in lines. Returns the frames until it shows. */
static int gc1084_update_exp_time(unsigned int exp_time)
{
	gc1084_exposure = max(exp_time, 1U);
	gc1084_write_exposure(gc1084_fps);

	return 1;
}

/* Every frame, from the same work as the gain and exposure updates. */
static int gc1084_timer(void)
{
	gc1084_apply_fps();

	return 0;
}

static int gc1084_set_fps(const int fps)
{
	if (fps < GC1084_MIN_FPS || fps > GC1084_MAX_FPS)
		return -EINVAL;

	gc1084_new_fps = fps;

	return 0;
}

static int gc1084_get_fps(void)
{
	return gc1084_fps;
}

static int gc1084_get_mclk(void)
{
	return GC1084_MCLK_MHZ;
}

static int gc1084_get_resolution(int *width, int *height)
{
	*width = GC1084_WIDTH;
	*height = GC1084_HEIGHT;

	return 0;
}

static int gc1084_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type gc1084_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int gc1084_get_parameter(int param, void *value)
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
		*out = gc1084_fps;
		return 0;
	case GET_VSYNC_ACTIVE_MS:
		*out = DIV_ROUND_UP(GC1084_HEIGHT * 1000, GC1084_LINES_PER_SEC);
		return 0;
	default:
		return -1;
	}
}

/* PWDN is active low, RESET active low. */
static int gc1084_set_power_on(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_as_gpio(reset_pin);
	ak_sensor_set_pin_dir(reset_pin, 1);
	ak_sensor_set_pin_level(reset_pin, 0);
	ak_sensor_set_pin_as_gpio(pwdn_pin);
	ak_sensor_set_pin_dir(pwdn_pin, 1);
	ak_sensor_set_pin_level(pwdn_pin, 1);
	ak_sensor_mdelay(10);
	ak_sensor_set_pin_level(reset_pin, 1);
	ak_sensor_mdelay(20);

	return 0;
}

static int gc1084_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, 0);
	ak_sensor_set_pin_dir(reset_pin, 0);

	return 0;
}

static int gc1084_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB gc1084_callback = {
	.sensor_init_func		= gc1084_init,
	.sensor_read_reg_func		= gc1084_read_reg,
	.sensor_write_reg_func		= gc1084_write_reg,
	.sensor_read_id_func		= gc1084_read_id,
	.sensor_update_a_gain_func	= gc1084_update_a_gain,
	.sensor_update_d_gain_func	= gc1084_update_d_gain,
	.sensor_updata_exp_time_func	= gc1084_update_exp_time,
	.sensor_timer_func		= gc1084_timer,
	.sensor_probe_id_func		= gc1084_probe_id,
	.sensor_get_resolution_func	= gc1084_get_resolution,
	.sensor_get_mclk_func		= gc1084_get_mclk,
	.sensor_get_fps_func		= gc1084_get_fps,
	.sensor_get_valid_coordinate_func = gc1084_get_valid_coordinate,
	.sensor_get_bus_type_func	= gc1084_get_bus_type,
	.sensor_get_parameter_func	= gc1084_get_parameter,
	.sensor_set_power_on_func	= gc1084_set_power_on,
	.sensor_set_power_off_func	= gc1084_set_power_off,
	.sensor_set_fps_func		= gc1084_set_fps,
	.sensor_set_standby_in_func	= gc1084_set_standby,
	.sensor_set_standby_out_func	= gc1084_set_standby,
};

AK_SENSOR_MODULE_NAMED(gc1084_callback, gc1084)
