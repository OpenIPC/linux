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
ifdef CONFIG_SGS_PROJECT_NAME
    CONFIG_SGS_PROJECT_NAME := $(subst ",,$(CONFIG_SGS_PROJECT_NAME))
endif

# general options
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/miu/drv/pub/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/miu/hal/$(CONFIG_SGS_CHIP_NAME)/pub/
EXTRA_CFLAGS      +=  -I$(srctree)/include/linux
# specific options
# EXTRA_CFLAGS      += -DCONFIG_MIU_HW_MMU

# files
obj-$(CONFIG_SGS_MIU)     := drv-miu.o
drv-miu-objs                := drv/src/drv_miu.o \
                               drv/src/drv_miu_test.o \
                               drv/src/drv_miu_sysfs.o \
                               hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_miu_if.o \
                               hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_miu.o \

