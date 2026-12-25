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

obj-$(CONFIG_SGS_FLASH) += sgs_flash.o

obj-$(CONFIG_SGS_NAND) += sgs_spinand.o
obj-$(CONFIG_SGS_NOR) += sgs_spinor.o

# general options

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/flash
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/flash/nand
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/flash/nor
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/flash/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fsp_qspi
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/mtd
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/fcie

# specific options
EXTRA_CFLAGS      +=  -DMSOS_TYPE_LINUX
EXTRA_CFLAGS      +=  -DENABLE_NAND_ONEBIN

sgs_flash-objs := spi_flash_controller.o \
                   cis.o \
                   os/drv_flash_os_impl.o
ifdef CONFIG_SGS_NAND
sgs_flash-objs += nand/mdrv_spinand.o
endif
ifdef CONFIG_SGS_NOR
sgs_flash-objs += nor/mdrv_spinor.o
endif

ifdef CONFIG_SGS_WRITE_PROTECT
sgs_flash-objs += write_protect.o
endif

sgs_spinand-objs := nand/lnx_$(VERSION)/mtd_spinand.o

sgs_spinor-objs  := nor/lnx_$(VERSION)/mtd_spinor.o
