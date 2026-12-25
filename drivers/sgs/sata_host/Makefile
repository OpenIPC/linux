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
# Makefile for SGS Sata Host device drivers.
#
subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
ifdef CONFIG_SGS_PROJECT_NAME
    CONFIG_SGS_PROJECT_NAME := $(subst ",,$(CONFIG_SGS_PROJECT_NAME))
endif

# general options
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/ata
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/sata_host
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/sata_host/phy
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/sata_host/phy/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/include/linux

# specific options
EXTRA_CFLAGS      +=

# files
obj-$(CONFIG_ATA)         += mdrv_sata_common.o

# sata0 files
obj-$(CONFIG_SATA_HOST_0)   += mdrv-sata-host.o
mdrv-sata-host-objs     := mdr_sata_host_ahci_platform.o

# sata1 files
obj-$(CONFIG_SATA_HOST_1)   += mdrv-sata-host1.o
mdrv-sata-host1-objs     := mdr_sata_host_ahci_platform1.o


obj-$(CONFIG_SS_SATA_BENCH_TEST) += bench_test/

obj-$(CONFIG_SS_SATA_BRING_UP)   += bringup_script/sata_ut.o
