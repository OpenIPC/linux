#
# Makefile for the linux kernel.
#
obj-y					:= v2m.o
obj-$(CONFIG_SMP)			+= platsmp.o
obj-$(CONFIG_HOTPLUG_CPU)               += hotplug.o
obj-$(CONFIG_MACH_NVT_DDR_STR)			+= nvt_sleep.o
obj-$(CONFIG_MACH_NVT_DDR4_STR_ERRATA)	+= nvt_sleep_errata.o
obj-$(CONFIG_OF)			+= board-nvt-dt.o
