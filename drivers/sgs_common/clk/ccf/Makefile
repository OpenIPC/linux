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
CLK_COMMON_PATH = ../common/$(CONFIG_SGS_CHIP_NAME)

EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/clk/ccf/drv/inc
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/clk/common/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/include

obj-y += drv/src/drv_clk_common.o
obj-y += drv/src/drv_clk_composite.o
obj-y += drv/src/drv_clk_complex.o
obj-y += $(CLK_COMMON_PATH)/hal_clk_complex.o

obj-$(CONFIG_SGS_CLK_MEASURE) += $(CLK_COMMON_PATH)/hal_clk_measure.o
obj-$(CONFIG_SGS_CLK_OS_MANAGE) += drv/src/drv_clk_os_manage.o
