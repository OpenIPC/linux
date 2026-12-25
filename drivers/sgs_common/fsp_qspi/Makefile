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

obj-$(CONFIG_SGS_FSP_QSPI) += sgs_fsp_qspi.o

sgs_fsp_qspi-objs += drv_fsp_qspi.o
sgs_fsp_qspi-objs += os/drv_fsp_qspi_os_impl.o
sgs_fsp_qspi-objs += hal/$(CONFIG_SGS_CHIP_NAME)/hal_fsp_qspi.o


EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fsp_qspi
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fsp_qspi/hal
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fsp_qspi/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/flash
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub
