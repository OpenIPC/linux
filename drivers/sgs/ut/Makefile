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
# Makefile for SGS UT device drivers.
#

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
# CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))
# general options
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/include/linux
# specific options
EXTRA_CFLAGS      +=

# files
obj-$(CONFIG_SGS_UT) += sgs_ut.o

ifneq ($(CONFIG_MIU_SUPPORT_SYNOPSYS), n)
obj-m                  += sgs_ut_demo.o
endif

libsgs_ut.so:sgs_ut.c
	${CROSS_COMPILE}gcc -shared -fPIC sgs_ut.c -o libsgs_ut.so $(EXTRA_CFLAGS)

clean:
	rm -fr libsgs_ut.so
