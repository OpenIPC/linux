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

# general options
subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))

EXTRA_CFLAGS += -I$(srctree)/include
EXTRA_CFLAGS += -I$(srctree)/include/linux
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/adc/os
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/adc/hal/$(CONFIG_SGS_CHIP_NAME)/inc
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/padmux/hal/$(CONFIG_SGS_CHIP_NAME)/pub

obj-$(CONFIG_SGS_ADCLP)         += sgs_adclp.o
sgs_adclp-$(CONFIG_SGS_ADCLP) += drv/src/drv_adclp_lnx.o hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_adclp.o

obj-$(CONFIG_SGS_ADCMP)         += sgs_adcmp.o
sgs_adcmp-$(CONFIG_SGS_ADCMP) += drv/src/drv_adcmp_lnx.o hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_adcmp.o
