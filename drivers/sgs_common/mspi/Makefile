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
# Makefile for kernel SPI drivers.
#
subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/mspi/hal/$(CONFIG_SGS_CHIP_NAME)/inc
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/mspi/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/padmux/hal/$(CONFIG_SGS_CHIP_NAME)/pub

# SPI master controller drivers (bus)
obj-$(CONFIG_SGS_MSPI) += sgs_mspi.o
obj-$(CONFIG_SGS_MSPIDEV) += drv/src/drv_mspidev_lnx.o
sgs_mspi-objs := drv/src/drv_mspi_lnx.o hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_mspi.o

