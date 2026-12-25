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
CONFIG_SGS_CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))

obj-$(CONFIG_SGS_CRYPTO) += drv_crypto.o

ifeq ($(CONFIG_SGS_CHIP_NAME), mercury6p)
    EXTRA_CFLAGS += -DSUPPORT_PKA_RSA4096
endif

EXTRA_CFLAGS      +=  -I$(srctree)/include/configs/
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs/include
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/include
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/include/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/crypto/drv
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/crypto/os/lnx/alg
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/crypto/os/lnx
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/crypto/os/tee
EXTRA_CFLAGS    +=  -I$(srctree)/drivers/sgs_common/crypto/hal/$(CONFIG_SGS_CHIP_NAME)/inc

ifdef CONFIG_SGS_AESDMA_OPTEE
# must before compile drv_aesdma_lnx.o
drv_crypto-objs += os/tee/drv_aesdma_tee.o
endif

drv_crypto-objs += drv/drv_aesdma.o
drv_crypto-objs += drv/drv_security.o
drv_crypto-objs += drv/drv_aesdma_bignum.o
drv_crypto-objs += drv/drv_sm2_curve.o
drv_crypto-objs += os/lnx/drv_aesdma_lnx.o
drv_crypto-objs += os/lnx/akcipher_ioctl.o
drv_crypto-objs += os/lnx/alg/alg_skcipher.o
drv_crypto-objs += os/lnx/alg/alg_hash.o
drv_crypto-objs += os/lnx/alg/alg_rng.o

ifndef CONFIG_SGS_AESDMA_OPTEE
drv_crypto-objs += hal/$(CONFIG_SGS_CHIP_NAME)/src/hal_aesdma.o
endif

ifdef CONFIG_SGS_AESDMA_DEBUG
drv_crypto-objs += os/lnx/debug/drv_aesdma_debug.o
endif

ifdef CONFIG_HWIP_DEBUG
drv_crypto-objs += os/lnx/debug/drv_aesdma_debugsys.o
endif
