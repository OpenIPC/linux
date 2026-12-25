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

EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/usb/host/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/usb/dwc3
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/usb/dwc3
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/usb/host/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/usb/core/
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/usb/phy/include

obj-$(CONFIG_SGS_USB_DWC3_OF_SIMPLE) += sgs-dwc3-of-simple.o
sgs-dwc3-of-simple-y += sgs_dwc3_of_simple.o sgs-dwc3-debugfs.o
