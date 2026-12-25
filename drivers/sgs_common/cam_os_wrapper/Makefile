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
#
# Makefile for SGS cam_os_wrapper driver.
#

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE=1
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
# general options
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
ifdef CONFIG_ARM64
EXTRA_CFLAGS      +=  -mno-outline-atomics
endif
ifndef CONFIG_CC_IS_CLANG
EXTRA_CFLAGS      +=  -Wno-sync-nand
endif
EXTRA_CFLAGS      +=  -Wno-sync-fetch-and-nand-semantics-changed

# specific options

# files
obj-y += src/cam_os_wrapper.o src/cam_os_export.o src/cam_os_informal_idr.o src/cam_os_string.o src/cam_os_condition.o

# os ut
obj-$(CONFIG_OS_UNIT_TEST_SUPPORT) += os_ut/

# export header files
EXPORT_H_FILES    += cam_os_wrapper.h
