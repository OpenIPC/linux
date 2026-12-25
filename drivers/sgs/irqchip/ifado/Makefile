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

CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))

EXTRA_CFLAGS      +=  -Idrivers/sgs/include
EXTRA_CFLAGS      +=  -Idrivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -Idrivers/irqchip

obj-y += irqchip.o
obj-y += irq-gpi.o
obj-y += irq-pmsleep.o
