/*
* gyro.h - Sigmastar
*
* Copyright (c) [2019~2020] SigmaStar Technology.
*
*
* This software is licensed under the terms of the GNU General Public
* License version 2, as published by the Free Software Foundation, and
* may be copied, distributed, and modified under those terms.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License version 2 for more details.
*
*/
#ifndef GYRO_H
#define GYRO_H

#include <asm-generic/ioctl.h>

#define FIFO_MAX_CNT (512)

enum gyro_fifo_type {
	GYROSENSOR_ALL_ACCEL_FIFO_EN = 0x08,
	GYROSENSOR_ZG_FIFO_EN        = 0x10,
	GYROSENSOR_YG_FIFO_EN        = 0x20,
	GYROSENSOR_XG_FIFO_EN        = 0x40,
	GYROSENSOR_TEMP_FIFO_EN      = 0x80,
	GYROSENSOR_FIFO_MAX_EN       = 0xFF,
};


enum gyro_gyro_range {
	GYROSENSOR_GYRO_RANGE_125    = 0x00,
	GYROSENSOR_GYRO_RANGE_250    = 0x08,
	GYROSENSOR_GYRO_RANGE_500    = 0x10,
	GYROSENSOR_GYRO_RANGE_MASK   = 0x18,
};

enum gyro_accel_range {
	GYROSENSOR_ACCEL_RANGE_2G    = 0x00,
	GYROSENSOR_ACCEL_RANGE_4G    = 0x08,
	GYROSENSOR_ACCEL_RANGE_8G    = 0x10,
	GYROSENSOR_ACCEL_RANGE_16G   = 0x18,
};

struct gyro_arg_sample_rate {
	unsigned char div;
};

struct gyro_arg_gyro_range {
	enum gyro_gyro_range range;
};

struct gyro_arg_accel_range {
	enum gyro_accel_range range;
};

struct gyro_arg_sensitivity {
	unsigned short den;
	unsigned short mol;
};

struct gyro_arg_gyro_xyz {
	short x;
	short y;
	short z;
};

struct gyro_arg_accel_xyz {
	short x;
	short y;
	short z;
};

struct gyro_arg_temp {
	short temp;
};

struct gyro_arg_enable_dev {
	char fifo_mode; /* 1 or 0 */
	unsigned char fifo_type;
};

struct gyro_arg_fifo_data {
	unsigned short fifo_cnt;
	unsigned char fifo_data[FIFO_MAX_CNT];
};

#define GYRO_MAGIC 'i'

#define GYRO_CMD_SET_SAMPLERATE_DIV      _IOW(GYRO_MAGIC, 0x00, sizeof(struct gyro_arg_sample_rate))

#define GYRO_CMD_SET_GYRO_RANGE          _IOW(GYRO_MAGIC, 0x01, sizeof(struct gyro_arg_gyro_range))
#define GYRO_CMD_SET_ACCEL_RANGE         _IOW(GYRO_MAGIC, 0x02, sizeof(struct gyro_arg_accel_range))

#define GYRO_CMD_GET_GYRO_RANGE          _IOR(GYRO_MAGIC, 0x03, sizeof(struct gyro_arg_gyro_range))
#define GYRO_CMD_GET_GYRO_SENSITIVITY    _IOR(GYRO_MAGIC, 0x04, sizeof(struct gyro_arg_sensitivity))
#define GYRO_CMD_GET_ACCEL_RANGE         _IOR(GYRO_MAGIC, 0x05, sizeof(struct gyro_arg_accel_range))
#define GYRO_CMD_GET_ACCEL_SENSITIVITY   _IOR(GYRO_MAGIC, 0x06, sizeof(struct gyro_arg_sensitivity))

#define GYRO_CMD_READ_FIFODATA           _IOR(GYRO_MAGIC, 0x07, sizeof(struct gyro_arg_fifo_data))

#define GYRO_CMD_READ_GYRO_XYZ           _IOR(GYRO_MAGIC, 0x08, sizeof(struct gyro_arg_gyro_xyz))
#define GYRO_CMD_READ_ACCEL_XYZ          _IOR(GYRO_MAGIC, 0x09, sizeof(struct gyro_arg_accel_xyz))
#define GYRO_CMD_READ_TEMP               _IOR(GYRO_MAGIC, 0x0a, sizeof(struct gyro_arg_temp))

#define GYRO_CMD_ENABLE_DEV              _IOW(GYRO_MAGIC, 0x0b, sizeof(struct gyro_arg_enable_dev))

#define GYRO_CMD_COUNT      0x0c

#endif /* ifndef GYRO_H */
