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

#
# Makefile for SGS KEYPAD device drivers.
#

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
# general options
# EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/common
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/keypad
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/keypad/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/padmux/hal/$(CONFIG_SGS_CHIP_NAME)/pub

# specific options
EXTRA_CFLAGS      +=  -DTITANIA
EXTRA_CFLAGS      +=  -DMSOS_TYPE_LINUX

# files

obj-$(CONFIG_SGS_KEYPAD) += ms_keypad.o
ms_keypad-y             += drv_keypad.o  $(CONFIG_SGS_CHIP_NAME)/hal_keypad.o
