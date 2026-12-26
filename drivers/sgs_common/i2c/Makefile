#
# Copyright (c) [2019~2025] Sgs Technology Ltd.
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
#
#

#
# Makefile for SGS I2C device drivers.
#
subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
COMMON_PATH = ../../sgs_common

# general options
# EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/common
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/padmux/hal/$(CONFIG_SGS_CHIP_NAME)/pub
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/i2c/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/i2c/hal/$(CONFIG_SGS_CHIP_NAME)/inc
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/i2c/hal/$(CONFIG_SGS_CHIP_NAME)/pub

# specific options
EXTRA_CFLAGS      +=  -DTITANIA
EXTRA_CFLAGS      +=  -DMSOS_TYPE_LINUX

# files
obj-$(CONFIG_SGS_I2C) += sgs_i2c.o
sgs_i2c-$(CONFIG_SGS_I2C) += drv/src/drv_iic_lnx.o
sgs_i2c-$(CONFIG_SGS_I2C) += hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_iic.o

