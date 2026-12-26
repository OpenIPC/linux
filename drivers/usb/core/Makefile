#
# Makefile for USB Core files and filesystem
#

# sgs_porting_plat >>>
EXTRA_CFLAGS      += -Idrivers/sgs/usb/host
EXTRA_CFLAGS      += -Idrivers/sgs/usb/host/$(CONFIG_SGS_CHIP_NAME)
EXTRA_CFLAGS      += -Idrivers/sgs/include
EXTRA_CFLAGS      += -Idrivers/sgs/include/$(CONFIG_SGS_CHIP_NAME)
# necessary if defined(DYNAMIC_MIU_SIZE_MAPPING)
#EXTRA_CFLAGS      += -Idrivers/sgs2/include/sys/common
#EXTRA_CFLAGS      += -Idrivers/sgs2/include
#EXTRA_CFLAGS      += -Idrivers/sgs2/drv/miu
# sgs_porting_plat <<<
usbcore-y := usb.o hub.o hcd.o urb.o message.o driver.o
usbcore-y += config.o file.o buffer.o sysfs.o endpoint.o
usbcore-y += devio.o notify.o generic.o quirks.o devices.o
usbcore-y += port.o
# sgs_porting_plat >>>
# usbcore-$(CONFIG_ARCH_SGS) += ../../sgs/usb/host/bc-sgs.o
# sgs_porting_plat <<<

usbcore-$(CONFIG_OF)		+= of.o
usbcore-$(CONFIG_PCI)		+= hcd-pci.o
usbcore-$(CONFIG_ACPI)		+= usb-acpi.o

obj-$(CONFIG_USB)		+= usbcore.o

obj-$(CONFIG_USB_LEDS_TRIGGER_USBPORT)	+= ledtrig-usbport.o
