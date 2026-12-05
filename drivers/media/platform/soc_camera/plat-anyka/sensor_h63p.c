/*
 * SOI JX-H63P (DVP, 1280x720) on the ISP2 sensor framework.
 *
 * Adapted from sensor_h62.c with behaviour matching the vendor Linux 3.4.35
 * module sensor_h63p.ko shipped on AK3918EV200 cameras (LookCam V3089-V2,
 * OpenIPC report r-4ndj4hfr): chip ID 0x0848 at I2C 0x80 (7-bit 0x40),
 * DVP interface, 27 MHz MCLK, 22500 lines/s timing, ordered VTS/exposure
 * updates and gain conversion. The register init list comes from the ISP
 * tuning file (/etc/sensor/jxh63p.conf), as for the other sensors here.
 *
 * Registers are 8-bit addressed with 8-bit data.
 */
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/log2.h>
#include "ak_sensor_common.h"

#define SENSOR_PWDN_LEVEL	1
#define SENSOR_RESET_LEVEL	0
#define SENSOR_I2C_ADDR		0x80
#define SENSOR_ID		0x0848	/* registers 0x0a:0x0b */
#define SENSOR_MCLK		27
#define SENSOR_REGADDR_BYTE	1
#define SENSOR_DATA_BYTE	1
#define SENSOR_OUTPUT_WIDTH	1280
#define SENSOR_OUTPUT_HEIGHT	720
#define SENSOR_VALID_OFFSET_X	0
#define SENSOR_VALID_OFFSET_Y	0
#define SENSOR_BUS_TYPE		BUS_TYPE_RAW
#define SENSOR_IO_LEVEL		SENSOR_IO_LEVEL_1V8

#define SENSOR_MAX_FPS		30
#define SENSOR_LINES_PER_SEC	22500
#define VSYNC_ACTIVE_MS		32
#define DELAY_FLAG		0xffff
#define A_GAIN_EFFECT_FRAMES	1

static struct {
	int cur_vts;
	int target_vts;
	int target_exp;
	int fps;
} h63p;

static int h63p_sensor_read_register(int reg)
{
	struct ak_sensor_i2c_data i2cdata;

	i2cdata.u8DevAddr		= SENSOR_I2C_ADDR;
	i2cdata.u32RegAddr		= reg;
	i2cdata.u32RegAddrByteNum	= SENSOR_REGADDR_BYTE;
	i2cdata.u32Data			= 0;
	i2cdata.u32DataByteNum		= SENSOR_DATA_BYTE;

	return ak_sensor_read_register(&i2cdata);
}

static int h63p_sensor_write_register(int reg, int data)
{
	struct ak_sensor_i2c_data i2cdata;

	i2cdata.u8DevAddr		= SENSOR_I2C_ADDR;
	i2cdata.u32RegAddr		= reg;
	i2cdata.u32RegAddrByteNum	= SENSOR_REGADDR_BYTE;
	i2cdata.u32Data			= data;
	i2cdata.u32DataByteNum		= SENSOR_DATA_BYTE;

	return ak_sensor_write_register(&i2cdata);
}

static int h63p_get_vts(void)
{
	int hi, lo;

	if (h63p.cur_vts)
		return h63p.cur_vts;

	hi = h63p_sensor_read_register(0x23);
	lo = h63p_sensor_read_register(0x22);
	if (hi < 0 || lo < 0)
		return 0;
	h63p.cur_vts = ((hi & 0xff) << 8) | (lo & 0xff);
	return h63p.cur_vts;
}

static void h63p_set_vts(int vts)
{
	h63p.cur_vts = vts;
	h63p_sensor_write_register(0x23, (vts >> 8) & 0xff);
	h63p_sensor_write_register(0x22, vts & 0xff);
}

static void h63p_set_exp(int exp)
{
	h63p_sensor_write_register(0x02, (exp >> 8) & 0xff);
	h63p_sensor_write_register(0x01, exp & 0xff);
}

static void h63p_update_vts_and_exp(void)
{
	int cur_vts = h63p_get_vts();
	int vts = h63p.target_vts;
	int exp = min(h63p.target_exp, max(vts - 8, 1));

	if (vts >= cur_vts) {
		h63p_set_vts(vts);
		h63p_set_exp(exp);
	} else {
		h63p_set_exp(exp);
		h63p_set_vts(vts);
	}
}

static int h63p_init(const AK_ISP_SENSOR_INIT_PARA *para)
{
	AK_ISP_SENSOR_REG_INFO *preg_info = para->reg_info;
	int hi, lo, ret;
	int i;

	for (i = 0; i < para->num; i++, preg_info++) {
		if (preg_info->reg_addr == DELAY_FLAG) {
			ak_sensor_mdelay(preg_info->value);
		} else {
			ret = h63p_sensor_write_register(preg_info->reg_addr,
							 preg_info->value);
			if (ret < 0)
				return ret;
		}
	}

	h63p.cur_vts = 0;
	h63p.target_vts = h63p_get_vts();
	hi = h63p_sensor_read_register(0x02);
	lo = h63p_sensor_read_register(0x01);
	h63p.target_exp = (hi >= 0 && lo >= 0) ?
			  (((hi & 0xff) << 8) | (lo & 0xff)) : 0;

	h63p.fps = h63p.target_vts ? SENSOR_LINES_PER_SEC / h63p.target_vts : 0;
	if (h63p.fps <= 0 || h63p.fps > SENSOR_MAX_FPS)
		h63p.fps = SENSOR_MAX_FPS;

	return 0;
}

static int h63p_read_id(void)
{
	return SENSOR_ID;
}

static int h63p_probe_id(void)
{
	int hi = h63p_sensor_read_register(0x0a);
	int lo = h63p_sensor_read_register(0x0b);

	if (hi < 0 || lo < 0)
		return 0;

	return ((((hi & 0xff) << 8) | (lo & 0xff)) == SENSOR_ID) ?
	       SENSOR_ID : 0;
}

static int h63p_get_resolution(int *width, int *height)
{
	*width = SENSOR_OUTPUT_WIDTH;
	*height = SENSOR_OUTPUT_HEIGHT;
	return 0;
}

static int h63p_get_mclk(void)
{
	return SENSOR_MCLK;
}

static int h63p_get_fps(void)
{
	return h63p.fps;
}

static int h63p_get_valid_coordinate(int *x, int *y)
{
	*x = SENSOR_VALID_OFFSET_X;
	*y = SENSOR_VALID_OFFSET_Y;
	return 0;
}

static enum sensor_bus_type h63p_get_bus_type(void)
{
	return SENSOR_BUS_TYPE;
}

static int h63p_get_parameter(int param, void *value)
{
	switch ((enum sensor_get_param)param) {
	case GET_VSYNC_ACTIVE_MS:
		*(int *)value = VSYNC_ACTIVE_MS;
		return 0;
	case GET_CUR_FPS:
		*(int *)value = h63p_get_fps();
		return 0;
	case GET_INTERFACE:
		*(int *)value = DVP_INTERFACE;
		return 0;
	case GET_SENSOR_IO_LEVEL:
		*(int *)value = SENSOR_IO_LEVEL;
		return 0;
	default:
		return -1;
	}
}

static int h63p_set_power_on(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_as_gpio(pwdn_pin);
	ak_sensor_set_pin_dir(pwdn_pin, 1);
	ak_sensor_set_pin_level(pwdn_pin, !SENSOR_PWDN_LEVEL);
	ak_sensor_mdelay(10);

	ak_sensor_set_pin_as_gpio(reset_pin);
	ak_sensor_set_pin_dir(reset_pin, 1);
	ak_sensor_set_pin_level(reset_pin, SENSOR_RESET_LEVEL);
	ak_sensor_mdelay(10);
	ak_sensor_set_pin_level(reset_pin, !SENSOR_RESET_LEVEL);
	ak_sensor_mdelay(20);

	h63p.cur_vts = 0;
	h63p.target_exp = 0;
	h63p.fps = SENSOR_MAX_FPS;
	h63p.target_vts = SENSOR_LINES_PER_SEC / SENSOR_MAX_FPS;
	return 0;
}

static int h63p_set_power_off(const int pwdn_pin, const int reset_pin)
{
	ak_sensor_set_pin_level(pwdn_pin, SENSOR_PWDN_LEVEL);
	ak_sensor_set_pin_dir(reset_pin, 0);
	return 0;
}

static int h63p_set_fps(const int fps)
{
	if (fps <= 0 || fps > SENSOR_MAX_FPS)
		return -EINVAL;

	h63p.target_vts = SENSOR_LINES_PER_SEC / fps;
	h63p.fps = fps;
	h63p_update_vts_and_exp();
	return 0;
}

static int h63p_set_standby_in(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static int h63p_set_standby_out(const int pwdn_pin, const int reset_pin)
{
	return 0;
}

static int h63p_cmos_updata_d_gain(const unsigned int d_gain)
{
	return 0;
}

static unsigned int h63p_gain_step(unsigned int n)
{
	return n >= 64 ? 64 : rounddown_pow_of_two(n);
}

static int h63p_cmos_updata_a_gain(const unsigned int a_gain)
{
	unsigned int gain = max(a_gain, 256U);
	unsigned int g16 = gain >> 4;
	unsigned int step = h63p_gain_step(gain >> 8);
	unsigned int fine = min(g16 / step - 16, 15U);

	if ((fine + 16) * step < g16) {
		if (fine < 15) {
			fine++;
		} else if (step < 64) {
			step <<= 1;
			fine = 0;
		}
	}

	h63p_sensor_write_register(0x00, (ilog2(step) << 4) | fine);
	return A_GAIN_EFFECT_FRAMES;
}

static int h63p_cmos_updata_exp_time(unsigned int exp_time)
{
	h63p.target_exp = exp_time;
	h63p_update_vts_and_exp();
	return 0;
}

static int h63p_timer(void)
{
	return 0;
}

static AK_ISP_SENSOR_CB h63p_callback = {
	.sensor_init_func			= h63p_init,
	.sensor_read_reg_func			= h63p_sensor_read_register,
	.sensor_write_reg_func			= h63p_sensor_write_register,
	.sensor_read_id_func			= h63p_read_id,
	.sensor_update_a_gain_func		= h63p_cmos_updata_a_gain,
	.sensor_update_d_gain_func		= h63p_cmos_updata_d_gain,
	.sensor_updata_exp_time_func		= h63p_cmos_updata_exp_time,
	.sensor_timer_func			= h63p_timer,
	.sensor_probe_id_func			= h63p_probe_id,
	.sensor_get_resolution_func		= h63p_get_resolution,
	.sensor_get_mclk_func			= h63p_get_mclk,
	.sensor_get_fps_func			= h63p_get_fps,
	.sensor_get_valid_coordinate_func	= h63p_get_valid_coordinate,
	.sensor_get_bus_type_func		= h63p_get_bus_type,
	.sensor_get_parameter_func		= h63p_get_parameter,
	.sensor_set_power_on_func		= h63p_set_power_on,
	.sensor_set_power_off_func		= h63p_set_power_off,
	.sensor_set_fps_func			= h63p_set_fps,
	.sensor_set_standby_in_func		= h63p_set_standby_in,
	.sensor_set_standby_out_func		= h63p_set_standby_out,
};

AK_SENSOR_MODULE_NAMED(h63p_callback, jxh63p)
