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

# SPDX-License-Identifier: GPL-2.0
#
# USB gadget drivers
#

ccflags-y			:= -I$(srctree)/drivers/usb/gadget/
ccflags-y			+= -I$(srctree)/drivers/usb/gadget/udc/
ccflags-y			+= -I$(srctree)/drivers/sgs/usb/gadget/function/
ccflags-y			+= -I$(srctree)/drivers/usb/gadget/function/

# add for GKI build, uapi should not leak CONFIG_XXX
ifeq ($(CONFIG_ARCH_SGS),y)
ccflags-y			+= -DARCH_SGS
endif
ifeq ($(CONFIG_WINDOWS_HELLO_SUPPORT),y)
ccflags-y			+= -DWINDOWS_HELLO_SUPPORT
endif
ifeq ($(CONFIG_UVC_VER150_SUPPORT),y)
ccflags-y			+= -DUVC_VER150_SUPPORT
endif

g_sgs_gadget-y		:= sgs_gadget.o

ifeq ($(CONFIG_USB_SGS_UVC),y)
g_sgs_gadget-y		+= bind_uvc.o
endif

ifeq ($(CONFIG_USB_SGS_UAC1),y)
g_sgs_gadget-y		+= bind_uac1.o
endif

ifeq ($(CONFIG_USB_SGS_RNDIS),y)
g_sgs_gadget-y		+= bind_rndis.o
endif

ifeq ($(CONFIG_USB_SGS_DFU),y)
g_sgs_gadget-y		+= bind_dfu.o
endif

obj-$(CONFIG_USB_G_SGS_GADGET)		+= g_sgs_gadget.o

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE
