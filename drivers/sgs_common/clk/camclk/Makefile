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

#
# Makefile for Camdriver dip device drivers.

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
CLK_COMMON_PATH = ../common/$(CONFIG_SGS_CHIP_NAME)

#----------------------- drv -----------------------
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs_common/clk/camclk
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs_common/clk/camclk/drv/inc
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs_common/clk/camclk/drv/pub
#----------------------- hal -----------------------
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs_common/clk/camclk/hal/$(CONFIG_SGS_CHIP_NAME)/inc
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs_common/clk/camclk/hal/$(CONFIG_SGS_CHIP_NAME)/pub

# general options
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)/
EXTRA_CFLAGS                +=  -I$(srctree)/drivers/sgs_common/include
# specific options
EXTRA_CFLAGS                +=

ifdef CONFIG_CAM_CLK_SYSFS
ccflags-y		+= -DCAM_CLK_SYSFS
endif

#--------------------- sources ---------------------
obj-$(CONFIG_CAM_CLK) += camclk.o
camclk-y              := drv/src/linux/drv_camclk_module.o \
                         drv/src/drv_camclk.o      \
                         drv/src/drv_camclk_complex.o \
                         drv/src/drv_camclk_impl.o \
                         drv/src/drv_camclk_debug.o \
                         hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_camclk_tbl.o      \
                         $(CLK_COMMON_PATH)/hal_clk_complex.o \
                         drv/src/linux/drv_camclk_os.o\
                         drv/src/linux/drv_camclk_sysfs.o\

