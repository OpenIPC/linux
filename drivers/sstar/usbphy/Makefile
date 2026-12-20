CONFIG_SSTAR_CHIP_NAME := $(subst ",,$(CONFIG_SSTAR_CHIP_NAME))

EXTRA_CFLAGS      +=  -Idrivers/sstar/include
EXTRA_CFLAGS      +=  -Idrivers/sstar/usbphy/$(CONFIG_SSTAR_CHIP_NAME)
EXTRA_CFLAGS      +=  -Idrivers/sstar/include/$(CONFIG_SSTAR_CHIP_NAME)

obj-$(CONFIG_SS_USB3_PHY) += usb3_phy.o

usb3_phy-y := sstar_usb_phy.o
usb3_phy-y += $(CONFIG_SSTAR_CHIP_NAME)/usb_phy.o

