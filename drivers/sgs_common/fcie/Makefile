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

obj-$(CONFIG_SGS_FCIE) += sgs_fcie.o

sgs_fcie-objs += drv_fcie.o
sgs_fcie-objs += os/drv_fcie_os_impl.o
sgs_fcie-objs += hal/$(CONFIG_SGS_CHIP_NAME)/hal_fcie.o

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fcie/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fcie/hal
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fcie
