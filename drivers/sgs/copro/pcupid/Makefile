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

obj-$(CONFIG_SGS_RISCV) += sgs_riscv.o

sgs_riscv-y += drv_riscv.o
sgs_riscv-y += drv_riscv_virtio.o

EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs/dualos
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/bdma/hal
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/gpio/hal/$(CONFIG_SGS_CHIP_NAME)/pub
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/padmux/hal/$(CONFIG_SGS_CHIP_NAME)/pub
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include/platform/sgs
