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

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/voltage/drv/inc
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/voltage/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/voltage/hal/$(CONFIG_SGS_CHIP_NAME)/inc
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub

obj-$(CONFIG_SGS_VOLTAGE) += sgs_voltage.o

ifneq ($(CONFIG_SGS_VOLTAGE_DUALOS), )
sgs_voltage-objs := drv/src/drv_voltage_rpmsg_client.o
else
sgs_voltage-objs := drv/src/drv_voltage.o

ifneq ($(CONFIG_SGS_VOLTAGE_VID), )
sgs_voltage-objs += drv/src/drv_vid_lnx.o
endif

ifneq ($(CONFIG_SGS_VOLTAGE_IDAC), )
sgs_voltage-objs += drv/src/drv_idac_lnx.o
sgs_voltage-objs += hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_idac.o
endif

endif

