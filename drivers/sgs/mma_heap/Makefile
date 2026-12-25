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
# Makefile for SGS MMA HEAP  drivers.
#

# general options
subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/sys/common
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/mma_heap
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/miu
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/cpu/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs_common/include
# specific options
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/staging/android/ion

# files
obj-$(CONFIG_SGS_MMAHEAP)     += mdrv-mma_heap.o
mdrv-mma_heap-objs                       += mdrv_mma_heap.o
