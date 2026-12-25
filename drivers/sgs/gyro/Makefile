#
# Copyright (c) [2019~2025] Sgs Technology Ltd.
#
#
# This software is licensed under the terms of the GNU General Public
# License version 2, as published by the Free Software Foundation, and
# may be copied, distributed, and modified under those terms.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License version 2 for more details.
#

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
obj-$(CONFIG_SGS_GYRO) += gyro.o
# interface
gyro-y := gyro_core.o gyro_manager.o
gyro-$(CONFIG_SGS_GYRO_SYSFS) += gyro_sysfs.o
gyro-$(CONFIG_SGS_GYRO_IOCTL) += gyro_ioctl.o

# transfer
gyro-$(CONFIG_SGS_GYRO_TRANSFER_I2C) += gyro_i2c.o
gyro-$(CONFIG_SGS_GYRO_TRANSFER_SPI) += gyro_spi.o

# sensor
gyro-$(CONFIG_SGS_GYRO_CHIP_ICG20660) += gyro_sensor_icg20660.o
gyro-$(CONFIG_SGS_GYRO_CHIP_ICM40607) += gyro_sensor_icm40607.o

ccflags-$(CONFIG_SGS_GYRO_DEBUG_ON) := -DSGS_GYRO_DEBUG_ON
ccflags-$(CONFIG_SGS_GYRO_SYSFS) += -DSGS_GYRO_SYSFS
ccflags-$(CONFIG_SGS_GYRO_IOCTL) += -DSGS_GYRO_IOCTL

gyro-y += gyro_module.o

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include

