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
obj-y +=  ss_rpmsg.o
obj-y +=  rpmsg_lite_dev.o
obj-$(CONFIG_SGS_CA7_VIRTIO) +=  sgs_ca7_virtio.o
obj-$(CONFIG_SGS_LH_RTOS_VIRTIO) +=  sgs_lh_rtos_virtio.o

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -Iinclude/linux -D_LINUX_ -Wno-unused-function
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include/platform/sgs
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include
