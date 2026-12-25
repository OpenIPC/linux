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

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZER
PWD ?= $(shell pwd)

KDIR = $(PWD)/../../../
EXTRA_CFLAGS      +=  -I$(KDIR)/include
EXTRA_CFLAGS      +=  -I$(KDIR)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(KDIR)/drivers/sgs_common/include
EXTRA_CFLAGS      +=  -I$(KDIR)/drivers/sgs/camdriver/common
EXTRA_CFLAGS      +=   -Wno-pointer-to-int-cast -Wno-unused-variable -Wno-unused-function -Wno-return-type

obj-m := chk_otp.o
chk_otp-objs :=  chkotp.o chkotp_data.o
all:
	@echo EXTRA_CFLAGS=$(EXTRA_CFLAGS)
	@echo KERNEL_DIR = $(KDIR)
	make modules -C $(KDIR)  M=$(PWD)

clean:
	rm -rf *.ko module* Module* *.mod* *.o

