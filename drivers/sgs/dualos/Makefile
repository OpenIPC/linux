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

EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS += -I$(srctree)/include/linux -D_LINUX_ -Wno-unused-function
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include/platform/sgs
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include

obj-y += drv_dualos.o
obj-y += rsq.o
obj-y += sw_sem.o
