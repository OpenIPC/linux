/*
 * CVSENS CV2003 on MIPI, 1920x1080, RAW10, two lanes.
 *
 * The register meanings, the analogue gain law and the bounds of the shutter
 * start are those of OpenIPC/openhisilicon's driver for this sensor
 * (libraries/sensor/hi3516cv6xx/cvsens_cv2003, commit
 * 1e125adfad389af4209d40bb233ce687b9055a5f). As with every sensor of this
 * framework the init register list comes from the ISP tuning file,
 * /etc/sensor/cv2003.conf.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include "ak_sensor_common.h"

#define SENSOR_RESET_LEVEL	0
#define SENSOR_I2C_ADDR		0x6a	/* 8-bit: 0x35 on the bus */
#define SENSOR_ID		0xc52003	/* the ID the tuning files carry */
#define SENSOR_CHIP_ID		0x2003
#define SENSOR_MCLK		24
#define SENSOR_REGADDR_BYTE	2
#define SENSOR_DATA_BYTE	1
#define SENSOR_WIDTH		1920
#define SENSOR_HEIGHT		1080
#define MIPI_MBPS		465
#define MIPI_LANES		2
#define VSYNC_ACTIVE_MS		33

#define REG_CHIP_ID_HI		0x3011	/* 0x20 */
#define REG_CHIP_ID_LO		0x3138	/* 0x03 */
#define REG_VMAX		0x3020	/* frame length in lines, 20 bits LE */
#define REG_SHUTTER		0x3048	/* line the shutter opens at, 20 bits LE */
#define REG_AGAIN		0x3154	/* code c: gain = 256 / (256 - c) */

#define AGAIN_CODE_MAX		0xf8	/* 32x */
#define VMAX_30FPS		2400
#define MAX_FPS			30
#define MIN_FPS			2
#define SHUTTER_MIN		6
#define SHUTTER_MARGIN		2

static unsigned int cv2003_vmax = VMAX_30FPS;	/* what the sensor runs */
static unsigned int cv2003_vmax_next;		/* set_fps()'s, 0 if none */
static unsigned int cv2003_exposure = 1;	/* lines */

static int cv2003_read(const int reg)
{
	struct ak_sensor_i2c_data i2c = {
		.u8DevAddr		= SENSOR_I2C_ADDR,
		.u32RegAddr		= reg,
		.u32RegAddrByteNum	= SENSOR_REGADDR_BYTE,
		.u32DataByteNum		= SENSOR_DATA_BYTE,
	};

	return ak_sensor_read_register(&i2c);
}

static int cv2003_write(int reg, int data)
{
	struct ak_sensor_i2c_data i2c = {
		.u8DevAddr		= SENSOR_I2C_ADDR,
		.u32RegAddr		= reg,
		.u32RegAddrByteNum	= SENSOR_REGADDR_BYTE,
		.u32Data		= data,
		.u32DataByteNum		= SENSOR_DATA_BYTE,
	};

	return ak_sensor_write_register(&i2c);
}

static void cv2003_write20(int reg, unsigned int value)
{
	cv2003_write(reg + 2, (value >> 16) & 0x0f);
	cv2003_write(reg + 1, (value >> 8) & 0xff);
	cv2003_write(reg, value & 0xff);
}

static int cv2003_read_id(void)
{
	return SENSOR_ID;
}

static int cv2003_probe_id(void)
{
	int hi = cv2003_read(REG_CHIP_ID_HI);
	int lo = cv2003_read(REG_CHIP_ID_LO);

	if (hi < 0 || lo < 0 || ((hi << 8) | lo) != SENSOR_CHIP_ID)
		return -1;

	return SENSOR_ID;
}

static int cv2003_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	AK_ISP_SENSOR_REG_INFO *reg = para->reg_info;
	int lo, mid, hi, i, ret;

	for (i = 0; i < para->num; i++) {
		ret = cv2003_write(reg[i].reg_addr, reg[i].value & 0xff);
		if (ret != SENSOR_REGADDR_BYTE + SENSOR_DATA_BYTE)
			return ret < 0 ? ret : -EIO;
	}

	/* The tuning's list sets the frame length; take it from the sensor. */
	lo = cv2003_read(REG_VMAX);
	mid = cv2003_read(REG_VMAX + 1);
	hi = cv2003_read(REG_VMAX + 2);
	if (lo < 0 || mid < 0 || hi < 0)
		return -EIO;
	cv2003_vmax = ((hi & 0x0f) << 16) | (mid << 8) | lo;
	cv2003_vmax_next = 0;
	if (cv2003_vmax < SENSOR_HEIGHT)
		return -EINVAL;

	return 0;
}

static int cv2003_update_a_gain(const unsigned int a_gain)
{
	/* The ISP asks in 1/256 steps: the largest code not above the gain. */
	unsigned int code = a_gain > 256 ? 256 - DIV_ROUND_UP(65536, a_gain) : 0;

	cv2003_write(REG_AGAIN, min_t(unsigned int, code, AGAIN_CODE_MAX));

	return 0;
}

static int cv2003_update_d_gain(const unsigned int d_gain)
{
	return 0;
}

/*
 * The shutter register holds the line the shutter opens at, so the exposure
 * is the frame length minus it. A longer frame is written before it and a
 * shorter one after it, so that the start never lies beyond the frame's end.
 */
static void cv2003_apply(unsigned int vmax)
{
	unsigned int exposure = clamp_t(unsigned int, cv2003_exposure, 1,
					vmax - SHUTTER_MIN);
	unsigned int start = min_t(unsigned int, (vmax - exposure) & ~1U,
				   vmax - SHUTTER_MARGIN);

	if (vmax > cv2003_vmax)
		cv2003_write20(REG_VMAX, vmax);
	cv2003_write20(REG_SHUTTER, start);
	if (vmax < cv2003_vmax)
		cv2003_write20(REG_VMAX, vmax);
	cv2003_vmax = vmax;
}

static int cv2003_update_exp_time(unsigned int exp_time)
{
	cv2003_exposure = exp_time;
	cv2003_apply(cv2003_vmax);

	return 1;	/* frames until it is in the picture */
}

static int cv2003_set_fps(const int fps)
{
	if (fps < MIN_FPS || fps > MAX_FPS)
		return -EINVAL;
	cv2003_vmax_next = (VMAX_30FPS * MAX_FPS / fps) & ~1U;

	return 0;
}

static int cv2003_timer(void)
{
	if (cv2003_vmax_next) {
		cv2003_apply(cv2003_vmax_next);
		cv2003_vmax_next = 0;
	}

	return 0;
}

static int cv2003_get_fps(void)
{
	return VMAX_30FPS * MAX_FPS / cv2003_vmax;
}

static int cv2003_get_resolution(int *width, int *height)
{
	*width = SENSOR_WIDTH;
	*height = SENSOR_HEIGHT;

	return 0;
}

static int cv2003_get_mclk(void)
{
	return SENSOR_MCLK;
}

static int cv2003_get_valid_coordinate(int *x, int *y)
{
	*x = 0;
	*y = 0;

	return 0;
}

static enum sensor_bus_type cv2003_get_bus_type(void)
{
	return BUS_TYPE_RAW;
}

static int cv2003_get_parameter(int param, void *value)
{
	int *v = value;

	switch ((enum sensor_get_param)param) {
	case GET_MIPI_MHZ:
		*v = MIPI_MBPS;
		break;
	case GET_MIPI_LANE:
		*v = MIPI_LANES;
		break;
	case GET_INTERFACE:
		*v = MIPI_INTERFACE;
		break;
	case GET_SENSOR_IO_LEVEL:
		*v = SENSOR_IO_LEVEL_1V8;
		break;
	case GET_VSYNC_ACTIVE_MS:
		*v = VSYNC_ACTIVE_MS;
		break;
	case GET_CUR_FPS:
		*v = cv2003_get_fps();
		break;
	default:
		return -1;
	}

	return 0;
}

static int cv2003_set_power_on(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_as_gpio(reset_pin);
	ak_sensor_set_pin_dir(reset_pin, 1);
	ak_sensor_set_pin_level(reset_pin, !SENSOR_RESET_LEVEL);
	ak_sensor_mdelay(50);
	ak_sensor_set_pin_level(reset_pin, SENSOR_RESET_LEVEL);
	ak_sensor_mdelay(50);
	ak_sensor_set_pin_level(reset_pin, !SENSOR_RESET_LEVEL);
	ak_sensor_mdelay(100);

	return 0;
}

static int cv2003_set_power_off(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static int cv2003_set_standby(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static AK_ISP_SENSOR_CB cv2003_callback = {
	.sensor_init_func		= cv2003_init,
	.sensor_read_reg_func		= cv2003_read,
	.sensor_write_reg_func		= cv2003_write,
	.sensor_read_id_func		= cv2003_read_id,
	.sensor_update_a_gain_func	= cv2003_update_a_gain,
	.sensor_update_d_gain_func	= cv2003_update_d_gain,
	.sensor_updata_exp_time_func	= cv2003_update_exp_time,
	.sensor_timer_func		= cv2003_timer,

	.sensor_probe_id_func		= cv2003_probe_id,
	.sensor_get_resolution_func	= cv2003_get_resolution,
	.sensor_get_mclk_func		= cv2003_get_mclk,
	.sensor_get_fps_func		= cv2003_get_fps,
	.sensor_get_valid_coordinate_func = cv2003_get_valid_coordinate,
	.sensor_get_bus_type_func	= cv2003_get_bus_type,
	.sensor_get_parameter_func	= cv2003_get_parameter,

	.sensor_set_power_on_func	= cv2003_set_power_on,
	.sensor_set_power_off_func	= cv2003_set_power_off,
	.sensor_set_fps_func		= cv2003_set_fps,
	.sensor_set_standby_in_func	= cv2003_set_standby,
	.sensor_set_standby_out_func	= cv2003_set_standby,
};

AK_SENSOR_MODULE_NAMED(cv2003_callback, cv2003)
