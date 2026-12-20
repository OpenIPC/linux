/*
* gyro.c - Sigmastar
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
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/export.h>
#include <linux/of.h>
#include <linux/printk.h>
#include <linux/fs.h>
#include <linux/slab.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/irq.h>
#include <linux/of_irq.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/interrupt.h>
#include <linux/kthread.h>
#include <linux/sched.h>
#include <linux/wait.h>
#include <linux/mutex.h>
#include <asm/uaccess.h>

#include <asm/string.h>
#include "gyro.h"

#define GYRO_DEVICNAME "gyro"
#define GYRO_DEV_COUNT 1
#define GYRO_GPIO_INT_NAME "gyro_int"

#define GYROSENSOR_ICG20660_INT_LEVEL_L		0x80
#define GYROSENSOR_ICG20660_INT_LEVEL_H		0x00
#define GYROSENSOR_ICG20660_INT_OPEN_DRAIN	0x40
#define GYROSENSOR_ICG20660_INT_PUSH_PULL	0x00
#define GYROSENSOR_ICG20660_LATCH_INT_EN	0x20
#define GYROSENSOR_ICG20660_INT_READ_CLEA	0x10
#define GYROSENSOR_ICG20660_FSYNC_INT_LEVEL_L	0x08
#define GYROSENSOR_ICG20660_FSYNC_INT_LEVEL_H	0x00
#define GYROSENSOR_ICG20660_FSYNC_INT_MODEN	0x04

#define GYROSENSOR_ICG20660_INT_NONE		0x00
#define GYROSENSOR_ICG20660_INT_FIFO_FULL	0x10
#define GYROSENSOR_ICG20660_INT_DATA_READY	0x01

#define GYROSENSOR_ICG20660_FIFO_RD_EN		0x40
#define GYROSENSOR_ICG20660_SPI_INTERFACEN	0x10
#define GYROSENSOR_ICG20660_RESET_FIFO		0x04

enum {
	GSEN_ICG20660_SELF_TEST_X_GYRO	=	0x00,
	GSEN_ICG20660_SELF_TEST_Y_GYRO	=	0x01,
	GSEN_ICG20660_SELF_TEST_Z_GYRO	=	0x02,

	GSEN_ICG20660_XG_OFFS_TC_H	=	0x04,
	GSEN_ICG20660_XG_OFFS_TC_L	=	0x05,
	GSEN_ICG20660_YG_OFFS_TC_H	=	0x06,
	GSEN_ICG20660_YG_OFFS_TC_L	=	0x07,
	GSEN_ICG20660_ZG_OFFS_TC_H	=	0x08,
	GSEN_ICG20660_ZG_OFFS_TC_L	=	0x09,
	GSEN_ICG20660_XG_OFFS_USRH	=	0x13,
	GSEN_ICG20660_XG_OFFS_USRL	=	0x14,
	GSEN_ICG20660_YG_OFFS_USRH	=	0x15,
	GSEN_ICG20660_YG_OFFS_USRL	=	0x16,
	GSEN_ICG20660_ZG_OFFS_USRH	=	0x17,
	GSEN_ICG20660_ZG_OFFS_USRL	=	0x18,
	GSEN_ICG20660_SMPLRT_DIV	=	0x19,
	GSEN_ICG20660_CONFIG		=	0x1A,
	GSEN_ICG20660_GYRO_CONFIG	=	0x1B,

	GSEN_ICG20660_ACCEL_CONFIG	=	0x1C,
	GSEN_ICG20660_ACCEL_CONFIG2	=	0x1D,
	GSEN_ICG20660_FIFO_EN		=	0x23,

	GSEN_ICG20660_FSYNC_INT_STATUS	=	0x36,
	GSEN_ICG20660_INT_PIN_CFG	=	0x37,

	GSEN_ICG20660_INT_ENABLE	=	0x38,
	GSEN_ICG20660_INT_STATUS	=	0x3A,

	GSEN_ICG20660_ACCEL_XOUT_H	=	0x3B,
	GSEN_ICG20660_ACCEL_XOUT_L	=	0x3C,
	GSEN_ICG20660_ACCEL_YOUT_H	=	0x3D,
	GSEN_ICG20660_ACCEL_YOUT_L	=	0x3E,
	GSEN_ICG20660_ACCEL_ZOUT_H	=	0x3F,
	GSEN_ICG20660_ACCEL_ZOUT_L	=	0x40,
	GSEN_ICG20660_TEMP_OUT_H	=	0x41,
	GSEN_ICG20660_TEMP_OUT_L	=	0x42,
	GSEN_ICG20660_GYRO_XOUT_H	=	0x43,
	GSEN_ICG20660_GYRO_XOUT_L	=	0x44,
	GSEN_ICG20660_GYRO_YOUT_H	=	0x45,
	GSEN_ICG20660_GYRO_YOUT_L	=	0x46,
	GSEN_ICG20660_GYRO_ZOUT_H	=	0x47,
	GSEN_ICG20660_GYRO_ZOUT_L	=	0x48,
	GSEN_ICG20660_SIGNAL_PATH_RESET	=	0x68,
	GSEN_ICG20660_ACCEL_INTEL_CTRL	=	0x69,
	GSEN_ICG20660_USER_CTRL		=	0x6A,

	GSEN_ICG20660_PWR_MGMT_1	=	0x6B,
	GSEN_ICG20660_PWR_MGMT_2	=	0x6C,
	GSEN_ICG20660_FIFO_COUNTH	=	0x72,
	GSEN_ICG20660_FIFO_COUNTL	=	0x73,
	GSEN_ICG20660_FIFO_R_W		=	0x74,
	GSEN_ICG20660_WHO_AM_I		=	0x75,
	GSEN_ICG20660_XA_OFFSET_H	=	0x77,
	GSEN_ICG20660_XA_OFFSET_L	=	0x78,
	GSEN_ICG20660_YA_OFFSET_H	=	0x7A,
	GSEN_ICG20660_YA_OFFSET_L	=	0x7B,
	GSEN_ICG20660_ZA_OFFSET_H	=	0x7D,
	GSEN_ICG20660_ZA_OFFSET_L	=	0x7E
};

struct gyro_info {
	s16 gx;
	s16 gy;
	s16 gz;
	s16 ax;
	s16 ay;
	s16 az;
	s16 temp;
	u16 fifo_data[FIFO_MAX_CNT];
	u16 fifo_cnt;
	u8 fifo_type;
	bool en_fifo;
	u8 div;
};

struct gyro_dev {
	struct cdev cdev;
	struct gyro_info gyro_info;
	struct mutex mutex;
	wait_queue_head_t work_wait_queue;
	dev_t devid;
	struct class *class;
	struct device *device;
	struct task_struct *task_handle;
	struct gpio_desc *gpiod_int;
	void *private_data;
	int irq_number;
	u8 irs_flag;
};

static struct gyro_dev *gyro_cdev;

static int gyro_read_regs(struct gyro_dev *dev, u8 reg, void *val, int len)
{
	struct i2c_client *client = (struct i2c_client *)dev->private_data;
	struct i2c_msg msgs[2];
	int ret;

	msgs[0].addr = client->addr;
	msgs[0].flags = 0;
	msgs[0].buf = &reg;
	msgs[0].len = 1;

	msgs[1].addr = client->addr;
	msgs[1].flags = I2C_M_RD;
	msgs[1].buf = val;
	msgs[1].len = len;

	ret = i2c_transfer(client->adapter, msgs, 2);

	return ret < 0 ? ret : (ret != ARRAY_SIZE(msgs) ? -EIO : ret);
}

static int gyro_read_reg(struct gyro_dev *dev, u8 reg, u8 *val)
{
	return gyro_read_regs(dev, reg, val, 1);
}

static int gyro_write_reg(struct gyro_dev *dev, u8 reg, u8 val)
{
	struct i2c_client *client = (struct i2c_client *)dev->private_data;
	struct i2c_msg msg;
	int ret;

	u8 buf[2] = {0};
	buf[0] = reg;
	buf[1] = val;

	msg.addr = client->addr;
	msg.flags = 0;
	msg.buf = buf;
	msg.len = 2;
	ret = i2c_transfer(client->adapter, &msg, 1);

	return ret < 0 ? ret : (ret != 1 ? -EIO : ret);
}

static irqreturn_t gyro_fsync_interrupt_handle(int irq, void *dev_id)
{
	struct gyro_dev *dev = (struct gyro_dev *)dev_id;
	dev->irs_flag = 1;
	wake_up(&dev->work_wait_queue);
	return IRQ_RETVAL(IRQ_HANDLED);
}

static int gyro_enable_interrupt(struct gyro_dev *dev)
{
	int irq = -1;
	int ret;
	int gpio_int;

	gpio_int = desc_to_gpio(dev->gpiod_int);

	ret = gpio_request(gpio_int, GYRO_GPIO_INT_NAME);
	if (ret < 0) {
		printk("[gyro err] %s --> %d line\n", __FILE__, __LINE__);
		goto err_gpio_request;
	}

	irq = gpiod_to_irq(dev->gpiod_int);

	if (irq < 0) {
		printk("[gyro err] %s --> %d line\n", __FILE__, __LINE__);
		goto err_gpiod_to_irq;
	}

	ret = request_irq(irq, gyro_fsync_interrupt_handle,
			IRQF_SHARED | IRQF_ONESHOT, GYRO_GPIO_INT_NAME, dev);

	if (ret < 0) {
		printk("[gyro err] %s --> %d line\n", __FILE__, __LINE__);
		goto err_request_irq;
	}

	dev->irq_number = irq;

	return 0;

err_request_irq:
err_gpiod_to_irq:
	gpio_free(gpio_int);
err_gpio_request:
	return ret;
}

static void gyro_disable_interrupt(struct gyro_dev *dev)
{
	int gpio_int;
	gpio_int = desc_to_gpio(dev->gpiod_int);
	free_irq(dev->irq_number, dev);
	gpio_free(gpio_int);
	dev->irq_number = -1;
}

static int gyro_enable_fifo(struct gyro_dev *dev, struct gyro_arg_enable_dev data)
{
	int ret = 0;
	u8 val = 0;
	if (data.fifo_mode) {
		val |= data.fifo_type;
		ret = gyro_write_reg(dev, GSEN_ICG20660_FIFO_EN, val);
		ret = gyro_write_reg(dev, GSEN_ICG20660_USER_CTRL,
				GYROSENSOR_ICG20660_FIFO_RD_EN);
		mutex_lock(&dev->mutex);
		dev->gyro_info.en_fifo = true;
		mutex_unlock(&dev->mutex);
	} else {
		ret = gyro_write_reg(dev, GSEN_ICG20660_FIFO_EN, 0);
		mutex_lock(&dev->mutex);
		dev->gyro_info.en_fifo = false;
		mutex_unlock(&dev->mutex);
	}
	return ret;
}

static int gyro_work_thread(void *data)
{
	struct gyro_dev *dev = (struct gyro_dev *)data;
	u8 val_h, val_l;
	u8 irqstatus = 0;
	u16 fifo_cnt;

	while (!kthread_should_stop()) {
		wait_event_timeout(dev->work_wait_queue, dev->irs_flag, 1000);
		dev->irs_flag = 0;
		gyro_read_reg(dev, GSEN_ICG20660_INT_STATUS, &irqstatus);

		mutex_lock(&dev->mutex);

		if (irqstatus & GYROSENSOR_ICG20660_INT_FIFO_FULL &&
				dev->gyro_info.en_fifo == true) {
			gyro_read_reg(dev, GSEN_ICG20660_FIFO_COUNTH, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_FIFO_COUNTL, &val_l);
			fifo_cnt = val_h << 8 | val_l;

			if (fifo_cnt > FIFO_MAX_CNT) {
				fifo_cnt = FIFO_MAX_CNT;
			}

			gyro_read_regs(dev, GSEN_ICG20660_FIFO_R_W,
					dev->gyro_info.fifo_data, fifo_cnt);

			dev->gyro_info.fifo_cnt = fifo_cnt;
		}

		if (irqstatus & GYROSENSOR_ICG20660_INT_DATA_READY &&
				dev->gyro_info.en_fifo != true) {
			gyro_read_reg(dev, GSEN_ICG20660_GYRO_XOUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_GYRO_XOUT_L, &val_l);
			dev->gyro_info.gx = (val_h << 8) + val_l;

			gyro_read_reg(dev, GSEN_ICG20660_GYRO_YOUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_GYRO_YOUT_L, &val_l);
			dev->gyro_info.gy = (val_h << 8) + val_l;

			gyro_read_reg(dev, GSEN_ICG20660_GYRO_ZOUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_GYRO_ZOUT_L, &val_l);
			dev->gyro_info.gz = (val_h << 8) + val_l;

			gyro_read_reg(dev, GSEN_ICG20660_ACCEL_XOUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_ACCEL_XOUT_L, &val_l);
			dev->gyro_info.ax = (val_h << 8) + val_l;

			gyro_read_reg(dev, GSEN_ICG20660_ACCEL_YOUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_ACCEL_YOUT_L, &val_l);
			dev->gyro_info.ay = (val_h << 8) + val_l;

			gyro_read_reg(dev, GSEN_ICG20660_ACCEL_ZOUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_ACCEL_ZOUT_L, &val_l);
			dev->gyro_info.az = (val_h << 8) + val_l;

			gyro_read_reg(dev, GSEN_ICG20660_TEMP_OUT_H, &val_h);
			gyro_read_reg(dev, GSEN_ICG20660_TEMP_OUT_L, &val_l);
			dev->gyro_info.temp = (val_h << 8) + val_l;
		}

		mutex_unlock(&dev->mutex);
	}

	return 0;
}

static int gyro_ioctl_cmd_set_sample_rate_div(struct gyro_dev *dev, void *uarg)
{
	struct gyro_arg_sample_rate arg;
	if (copy_from_user(&arg, uarg, sizeof(arg))) {
		return -EFAULT;
	}

	dev->gyro_info.div = arg.div;

	/*
	 * SAMPLRATE = INTERNAL_SAMPLRATE / (1 + SMPLRT_DIV)
	 * Where INTERNAL_SAMPLRATE = 1kHz
	 */
	return gyro_write_reg(dev, GSEN_ICG20660_SMPLRT_DIV, arg.div);
}

static int gyro_ioctl_cmd_set_gyro_range(struct gyro_dev *dev, void *uarg)
{
	int ret = 0;

	struct gyro_arg_gyro_range arg;
	u8 val;

	if (copy_from_user(&arg, uarg, sizeof(arg))) {
		return -EFAULT;
	}

	ret = gyro_read_reg(dev, GSEN_ICG20660_GYRO_CONFIG, &val);
	if (ret < 0) {
		return ret;
	}
	val &= ~(GYROSENSOR_GYRO_RANGE_MASK);

	switch (arg.range) {
	case GYROSENSOR_GYRO_RANGE_125:
	case GYROSENSOR_GYRO_RANGE_250:
	case GYROSENSOR_GYRO_RANGE_500:
		val |= arg.range;
		break;

	default:
		val |= GYROSENSOR_GYRO_RANGE_125;
		break;
	}

	return gyro_write_reg(dev, GSEN_ICG20660_GYRO_CONFIG, val);
}

static int gyro_ioctl_cmd_set_accel_range(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_accel_range arg;
	u8 val;

	if (copy_from_user(&arg, uarg, sizeof(arg))) {
		return -EFAULT;
	}

	ret = gyro_read_reg(dev, GSEN_ICG20660_ACCEL_CONFIG, &val);
	if (ret) {
		return ret;
	}
	val &= ~(GYROSENSOR_ACCEL_RANGE_16G);

	switch (arg.range) {
	case GYROSENSOR_ACCEL_RANGE_2G:
	case GYROSENSOR_ACCEL_RANGE_4G:
	case GYROSENSOR_ACCEL_RANGE_8G:
	case GYROSENSOR_ACCEL_RANGE_16G:
		val |= arg.range;
		break;

	default:
		val |= GYROSENSOR_ACCEL_RANGE_2G;
		break;
	}

	ret = gyro_write_reg(dev, GSEN_ICG20660_ACCEL_CONFIG, val);

	return ret;
}

static int gyro_ioctl_cmd_get_gyro_range(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_gyro_range arg;
	u8 val;

	ret = gyro_read_reg(dev, GSEN_ICG20660_GYRO_CONFIG, &val);
	if (ret) {
		return ret;
	}
	arg.range = val & GYROSENSOR_GYRO_RANGE_MASK;

	switch (arg.range) {
	case GYROSENSOR_GYRO_RANGE_125:
	case GYROSENSOR_GYRO_RANGE_250:
	case GYROSENSOR_GYRO_RANGE_500:
		break;

	default:
		arg.range = GYROSENSOR_GYRO_RANGE_125;
		break;
	}

	ret = copy_to_user(uarg, &arg, sizeof(arg));

	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_get_gyro_sensitivity(struct gyro_dev *dev,
		void *uarg)
{
	int ret = 0;
	u8 val = 0;
	struct gyro_arg_sensitivity arg;
	enum gyro_gyro_range range = GYROSENSOR_GYRO_RANGE_MASK;

	ret = gyro_read_reg(dev, GSEN_ICG20660_GYRO_CONFIG, &val);
	if (ret) {
		return ret;
	}
	range &= val;

	switch (range) {
	case GYROSENSOR_GYRO_RANGE_125:
		arg.den = 262;
		arg.mol = 0;
		break;
	case GYROSENSOR_GYRO_RANGE_250:
		arg.den = 131;
		arg.mol = 0;
		break;
	case GYROSENSOR_GYRO_RANGE_500:
		arg.den = 65;
		arg.mol = 500;
		break;
	default:
		printk("[gyro] error gyro range %d\n", range);
		break;
	}

	ret = copy_to_user(uarg, &arg, sizeof(arg));
	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_get_accel_range(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_accel_range arg;
	u8 val;

	ret = gyro_read_reg(dev, GSEN_ICG20660_ACCEL_CONFIG, &val);
	if (ret < 0) {
		return ret;
	}
	arg.range = val & GYROSENSOR_ACCEL_RANGE_16G;

	switch (arg.range) {
	case GYROSENSOR_ACCEL_RANGE_2G:
	case GYROSENSOR_ACCEL_RANGE_4G:
	case GYROSENSOR_ACCEL_RANGE_8G:
	case GYROSENSOR_ACCEL_RANGE_16G:
		break;

	default:
		arg.range = GYROSENSOR_ACCEL_RANGE_2G;
		break;
	}

	ret = copy_to_user(uarg, &arg, sizeof(arg));

	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_get_accel_sensitivity(struct gyro_dev *dev,
		void *uarg) {
	int ret = 0;
	u8 val = 0;
	struct gyro_arg_sensitivity arg;
	enum gyro_accel_range range = GYROSENSOR_GYRO_RANGE_MASK;

	ret = gyro_read_reg(dev, GSEN_ICG20660_ACCEL_CONFIG, &val);
	if (ret < 0) {
		return ret;
	}
	range = val & GYROSENSOR_ACCEL_RANGE_16G;

	switch (range) {
	case GYROSENSOR_ACCEL_RANGE_2G:
		arg.den = 16384;
		arg.mol = 0;
		break;
	case GYROSENSOR_ACCEL_RANGE_4G:
		arg.den = 8192;
		arg.mol = 0;
		break;
	case GYROSENSOR_ACCEL_RANGE_8G:
		arg.den = 4096;
		arg.mol = 0;
		break;
	case GYROSENSOR_ACCEL_RANGE_16G:
		arg.den = 2048;
		arg.mol = 0;
		break;

	default:
		printk("[gyro] error accel range %d\n", range);
		break;
	}

	ret = copy_to_user(uarg, &arg, sizeof(arg));

	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_read_fifodata(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_fifo_data arg;

	mutex_lock(&dev->mutex);
	arg.fifo_cnt = dev->gyro_info.fifo_cnt;
	memcpy(arg.fifo_data, dev->gyro_info.fifo_data, FIFO_MAX_CNT);
	mutex_unlock(&dev->mutex);

	ret = copy_to_user(uarg, &arg, sizeof(arg));
	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_read_gyro_xyz(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_gyro_xyz arg;

	mutex_lock(&dev->mutex);
	arg.x = dev->gyro_info.gx;
	arg.y = dev->gyro_info.gy;
	arg.z = dev->gyro_info.gz;
	mutex_unlock(&dev->mutex);

	ret = copy_to_user(uarg, &arg, sizeof(arg));
	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_read_accel_xyz(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_accel_xyz arg;

	mutex_lock(&dev->mutex);
	arg.x = dev->gyro_info.ax;
	arg.y = dev->gyro_info.ay;
	arg.z = dev->gyro_info.az;
	mutex_unlock(&dev->mutex);

	ret = copy_to_user(uarg, &arg, sizeof(arg));
	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_read_temp(struct gyro_dev *dev, void *uarg) {
	int ret = 0;
	struct gyro_arg_temp arg;

	mutex_lock(&dev->mutex);
	arg.temp = dev->gyro_info.temp;
	mutex_unlock(&dev->mutex);
	ret = copy_to_user(uarg, &arg, sizeof(arg));
	return ret ? -EFAULT : 0;
}

static int gyro_ioctl_cmd_enable_dev(struct gyro_dev *dev, void *uarg) {
	struct gyro_arg_enable_dev arg;
	if (copy_from_user(&arg, uarg, sizeof(arg))) {
		return -EFAULT;
	}

	return gyro_enable_fifo(dev, arg);
}

static int gyro_open(struct inode *pinode, struct file *pfile)
{
	int ret = 0;
	pfile->private_data = gyro_cdev;

	/* init gyro */
	ret = gyro_write_reg(gyro_cdev, GSEN_ICG20660_PWR_MGMT_1, 0x80);
	if (ret < 0) {
		goto err_enable_int;
	}
	msleep(10);
	ret = gyro_write_reg(gyro_cdev, GSEN_ICG20660_PWR_MGMT_1, 0x01);
	if (ret < 0) {
		goto err_enable_int;
	}
	ret = gyro_write_reg(gyro_cdev, GSEN_ICG20660_INT_ENABLE,
			GYROSENSOR_ICG20660_INT_DATA_READY | GYROSENSOR_ICG20660_INT_FIFO_FULL);
	if (ret < 0) {
		goto err_enable_int;
	}

	/* Init wait queue */
	init_waitqueue_head(&gyro_cdev->work_wait_queue);

	/* Init metex */
	mutex_init(&gyro_cdev->mutex);

	/* Enable gyro gpio interrupt */
	ret = gyro_enable_interrupt(gyro_cdev);
	if (ret < 0) {
		goto err_enable_int;
	}
	gyro_cdev->irs_flag = 0;

	/* Init work thread */
	gyro_cdev->task_handle = kthread_create(gyro_work_thread, gyro_cdev, "gyro work");
	if (IS_ERR(gyro_cdev->task_handle)) {
		goto err_work_task_create;
	}
	wake_up_process(gyro_cdev->task_handle);

	return 0;

err_work_task_create:
	gyro_disable_interrupt(gyro_cdev);
err_enable_int:
	return ret;
}

static int gyro_release(struct inode *pinode, struct file *pfile)
{
	/* Stop work thread */
	kthread_stop(gyro_cdev->task_handle);
	gyro_cdev->task_handle = NULL;

	/* Disable gyro gpio interrupt */
	gyro_disable_interrupt(gyro_cdev);

	/* Reset */
	memset(&gyro_cdev->gyro_info, 0, sizeof(gyro_cdev->gyro_info));
	return 0;
}

static long gyro_ioctl(struct file *pfile, unsigned int cmd, unsigned long arg)
{
	struct gyro_dev *dev = (struct gyro_dev *)pfile->private_data;
	void *uarg = (void *)arg;
	u8 nr = 0;

	/* !!! Warnning, Don't change the order of the array @cmd_ops members!! */
	static int (*cmd_ops[GYRO_CMD_COUNT])(struct gyro_dev *, void *) = {
		gyro_ioctl_cmd_set_sample_rate_div,
		gyro_ioctl_cmd_set_gyro_range,
		gyro_ioctl_cmd_set_accel_range,
		gyro_ioctl_cmd_get_gyro_range,
		gyro_ioctl_cmd_get_gyro_sensitivity,
		gyro_ioctl_cmd_get_accel_range,
		gyro_ioctl_cmd_get_accel_sensitivity,
		gyro_ioctl_cmd_read_fifodata,
		gyro_ioctl_cmd_read_gyro_xyz,
		gyro_ioctl_cmd_read_accel_xyz,
		gyro_ioctl_cmd_read_temp,
		gyro_ioctl_cmd_enable_dev,
	};

	if (_IOC_TYPE(cmd) != GYRO_MAGIC) {
		printk("[gyro] error command type %x, need %x\n", _IOC_TYPE(cmd),
				GYRO_MAGIC);
		return -EINVAL;
	}

	nr = _IOC_NR(cmd);
	if ( nr >= GYRO_CMD_COUNT ) {
		printk("[gyro] error command nr %d, need %d ~ %d.\n", nr, 0, GYRO_CMD_COUNT-1);
		return -EINVAL;
	}

	return cmd_ops[nr](dev, uarg);
}

static struct file_operations gyro_ops = {
	.owner = THIS_MODULE,
	.open = gyro_open,
	.release = gyro_release,
	.unlocked_ioctl = gyro_ioctl,
};

int gyro_probe(struct i2c_client * client, const struct i2c_device_id * id)
{
	int ret;
	int gpio_int;

	/* 1. kzalloc gyro_cdev structure */
	gyro_cdev = kzalloc(sizeof(struct gyro_dev), GFP_KERNEL);
	if (NULL == gyro_cdev) {
		printk(KERN_ERR "[%s] gyro_cdev kzalloc failed.\n", GYRO_DEVICNAME);
		ret = -ENOMEM;
		goto err_gyro_cdev_alloc;
	}

	/* 2. alloc char device numbers */
	ret = alloc_chrdev_region(&gyro_cdev->devid, 0, GYRO_DEV_COUNT, GYRO_DEVICNAME);
	if (ret < 0) {
		printk(KERN_ERR "[%s] alloc devid failed\n", GYRO_DEVICNAME);
		goto err_alloc_chrdev;
	}

	/* 3. init cdev */
	cdev_init(&gyro_cdev->cdev, &gyro_ops);
	gyro_cdev->cdev.owner = THIS_MODULE;
	ret = cdev_add(&gyro_cdev->cdev, gyro_cdev->devid, GYRO_DEV_COUNT);
	if (ret < 0) {
		printk(KERN_ERR "[%s] cdev_add failed\n", GYRO_DEVICNAME);
		goto err_cdev_add;
	}

	/* 4. create device node */
	gyro_cdev->class = class_create(THIS_MODULE, GYRO_DEVICNAME);
	if (IS_ERR(gyro_cdev->class)) {
		printk(KERN_ERR "[%s] class create failed\n", GYRO_DEVICNAME);
		goto err_class_create;
	}
	gyro_cdev->device = device_create(gyro_cdev->class, NULL, gyro_cdev->devid, NULL, GYRO_DEVICNAME);
	if (IS_ERR(gyro_cdev->device)) {
		printk(KERN_ERR "[%s] device create failed\n", GYRO_DEVICNAME);
		goto err_device_create;
	}

	if (0 != of_property_read_u32(client->dev.of_node, GYRO_GPIO_INT_NAME, &gpio_int)) {
		goto err_get_gpio_int;
	}

	gyro_cdev->gpiod_int = gpio_to_desc(gpio_int);

	gyro_cdev->private_data = client;

	printk(KERN_ERR "Gyro sensor probe.\n");
	return 0;

err_get_gpio_int:
err_device_create:
	class_destroy(gyro_cdev->class);
err_class_create:
	cdev_del(&gyro_cdev->cdev);
err_cdev_add:
	unregister_chrdev_region(gyro_cdev->devid, 1);
err_alloc_chrdev:
	kfree(gyro_cdev);
err_gyro_cdev_alloc:
	return ret;
}

int gyro_remove(struct i2c_client * client)
{
	device_destroy(gyro_cdev->class, gyro_cdev->devid);
	class_destroy(gyro_cdev->class);
	cdev_del(&gyro_cdev->cdev);
	unregister_chrdev_region(gyro_cdev->devid, GYRO_DEV_COUNT);
	kfree(gyro_cdev);
	printk(KERN_ERR "Gyro sensor remove.\n");
	return 0;
}

static const struct i2c_device_id gyro_id[] = {
	{ "gyro", 0 },
	{  },
};
MODULE_DEVICE_TABLE(i2c, gyro_id);

static const struct of_device_id gyro_of_match[] = {
	{ .compatible = "sstar,gyro" },
	{  },
};
MODULE_DEVICE_TABLE(of, gyro_of_match);

static struct i2c_driver gyro_driver = {
	.probe = gyro_probe,
	.remove = gyro_remove,
	.driver = {
		.owner  =   THIS_MODULE,
		.name   =   "gyro",
		.of_match_table = of_match_ptr(gyro_of_match),
	},
	.id_table = gyro_id,
};

static int __init gyro_init(void)
{
	int ret = 0;
	ret = i2c_add_driver(&gyro_driver);
	if (0 != ret) {
		printk(KERN_ERR "Add i2c driver error.\n");
		goto err_i2c_add_driver;
	}

	printk("Gyro init.\n");
	return 0;

err_i2c_add_driver:
	return ret;
}

static void __exit gyro_exit(void)
{
	i2c_del_driver(&gyro_driver);
	printk("Gyro exit.\n");
}

module_init(gyro_init);
module_exit(gyro_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SSTAR");
MODULE_DESCRIPTION("Gyro sensor driver.");

