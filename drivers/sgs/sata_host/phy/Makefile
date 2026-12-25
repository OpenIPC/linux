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

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
ifdef CONFIG_SGS_PROJECT_NAME
    CONFIG_SGS_PROJECT_NAME := $(subst ",,$(CONFIG_SGS_PROJECT_NAME))
endif

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/ata
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/sata_host
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/sata_host/phy
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/sata_host/phy/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/include/linux


obj-$(CONFIG_SGS_SATA_PHY) += mdrv-sata-phy.o
mdrv-sata-phy-objs		+= mdrv_sata_phy.o
mdrv-sata-phy-objs		+= $(CONFIG_SGS_CHIP_NAME)/mhal_sata_host_ahci.o
mdrv-sata-phy-objs		+= $(CONFIG_SGS_CHIP_NAME)/mhal_sata_host.o

obj-$(CONFIG_SGS_SATA1_PHY) += mdrv-sata1-phy.o
mdrv-sata1-phy-objs		+= mdrv_sata1_phy.o
mdrv-sata1-phy-objs     += $(CONFIG_SGS_CHIP_NAME)/mhal_sata_host_ahci.o
mdrv-sata1-phy-objs     += $(CONFIG_SGS_CHIP_NAME)/mhal_sata_host.o



