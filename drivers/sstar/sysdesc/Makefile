#
# Makefile for SigmaStar SYSDESC device drivers.
#
CONFIG_SSTAR_CHIP_NAME := $(subst ",,$(CONFIG_SSTAR_CHIP_NAME))
# general options
EXTRA_CFLAGS      +=  -Idrivers/sstar/include
EXTRA_CFLAGS      +=  -Idrivers/sstar/sysdesc
EXTRA_CFLAGS      +=  -Idrivers/sstar/sysdesc/$(CONFIG_SSTAR_CHIP_NAME)
EXTRA_CFLAGS      +=  -Idrivers/sstar/include/$(CONFIG_SSTAR_CHIP_NAME)

# files
obj-$(CONFIG_SYSDESC) += drv_sysdesc.o drv_sysdesc_module.o
obj-$(CONFIG_SYSDESC) += $(CONFIG_SSTAR_CHIP_NAME)/