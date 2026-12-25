#
# Copyright (c) [2019~2020] SigmaStar Technology.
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

# general options
CONFIG_SSTAR_CHIP_NAME := $(subst ",,$(CONFIG_SSTAR_CHIP_NAME))

EXTRA_CFLAGS      +=  -I$(srctree)/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sstar/sar
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sstar/sar/os
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sstar/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sstar/sar/$(CONFIG_SSTAR_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sstar/include/$(CONFIG_SSTAR_CHIP_NAME)

obj-$(CONFIG_SSTAR_ADCLP)         += sstar_adclp.o
sstar_adclp-$(CONFIG_SSTAR_ADCLP) += drv_adclp.o $(CONFIG_SSTAR_CHIP_NAME)/hal_adclp.o

obj-$(CONFIG_SSTAR_ADCMP)         += sstar_adcmp.o
sstar_adcmp-$(CONFIG_SSTAR_ADCMP) += drv_adcmp.o $(CONFIG_SSTAR_CHIP_NAME)/hal_adcmp.o