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

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
# general options
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/pad_init
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub

# specific options
EXTRA_CFLAGS      +=  -DMSOS_TYPE_LINUX

# files
obj-$(CONFIG_SGS_PAD_INIT) += drv_pad_init.o
