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

# Linux header directory
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
# cross-os header directory
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/timer/drv/pub
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/timer/hal/$(CONFIG_SGS_CHIP_NAME)/inc

obj-$(CONFIG_SGS_TIMER) += sgs_timer.o
# Linux source file path
sgs_timer-objs := drv/src/drv_timer_lnx.o
# cross-os source file path
sgs_timer-objs += hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_timer.o
