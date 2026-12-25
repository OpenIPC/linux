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

EXTRA_CFLAGS      +=  -I$(srctree)/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/usb/phy/include
EXTRA_CFLAGS      +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)

obj-$(CONFIG_SGS_USB3_PHY) += sgs-usb3-phy.o
obj-$(CONFIG_SGS_USB2_PHY) += sgs-usb2-phy.o

sgs-usb3-phy-y += sgs_usb3_phy_u3phy.o sgs_usb3_phy_utmi.o sgs_usb3_phy_pipe.o sgs_usb3_phy_port.o sgs_usb3_phy_pipe_debugfs.o sgs_usb3_phy_utmi_debugfs.o
sgs-usb2-phy-y += sgs_usb2_phy.o sgs_usb2_phy_debugfs.o

obj-$(CONFIG_SGS_USB_RESET_CONTROL) += reset-usb.o

