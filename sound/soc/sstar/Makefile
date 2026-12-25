#
# Copyright (c) [2019~2022] SigmaStar Technology.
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

CONFIG_SSTAR_CHIP_NAME := $(subst ",,$(CONFIG_SSTAR_CHIP_NAME))

EXTRA_CFLAGS += -I$(srctree)/drivers/sstar/include
EXTRA_CFLAGS += -I$(srctree)/drivers/sstar/warp/drv/inc
EXTRA_CFLAGS += -I$(srctree)/sound/core
EXTRA_CFLAGS += -I$(srctree)/sound/soc/sstar/$(CONFIG_SSTAR_CHIP_NAME)/aio/drv/pub

# Audio input/output driver
ifneq ($(CONFIG_SND_SOC_SSTAR),)
obj-$(CONFIG_SND_SOC_SSTAR) +=  $(CONFIG_SSTAR_CHIP_NAME)/aio/
endif


# Platform drivers
snd-soc-sstar-bach-objs := $(CONFIG_SSTAR_CHIP_NAME)/sstar_bach.o \
                           $(CONFIG_SSTAR_CHIP_NAME)/sstar_pcm.o
snd-soc-sstar-bach2-objs := $(CONFIG_SSTAR_CHIP_NAME)/sstar_bach2.o \
                             $(CONFIG_SSTAR_CHIP_NAME)/sstar_pcm.o

obj-$(CONFIG_SND_SOC_SSTAR) += snd-soc-sstar-bach.o
obj-$(CONFIG_SND_SOC_SSTAR) += snd-soc-sstar-bach2.o


# Machine drivers
snd-soc-sstar-asoc-card-objs :=  $(CONFIG_SSTAR_CHIP_NAME)/sstar_asoc_card.o
snd-soc-sstar-asoc2-card-objs :=  $(CONFIG_SSTAR_CHIP_NAME)/sstar_asoc2_card.o

obj-$(CONFIG_SND_SOC_SSTAR) += snd-soc-sstar-asoc-card.o
obj-$(CONFIG_SND_SOC_SSTAR) += snd-soc-sstar-asoc2-card.o
