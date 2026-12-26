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

obj-$(CONFIG_RPMSG_LITE) +=  lib/virtio/virtqueue.o
obj-$(CONFIG_RPMSG_LITE) +=  lib/rpmsg_lite/rpmsg_ns.o
obj-$(CONFIG_RPMSG_LITE) +=  lib/rpmsg_lite/rpmsg_lite.o
obj-$(CONFIG_RPMSG_LITE) +=  lib/rpmsg_lite/rpmsg_stat.o
obj-$(CONFIG_RPMSG_LITE) +=  lib/rpmsg_lite/porting/environment/rpmsg_env_linux.o
obj-$(CONFIG_RPMSG_LITE) +=  lib/rpmsg_lite/porting/platform/sgs/rpmsg_platform.o
obj-$(CONFIG_RPMSG_LITE) +=  lib/common/llist.o

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include/platform/sgs
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/rpmsg_lite/lib/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -Iinclude/linux -D_LINUX_ -Wno-unused-function
