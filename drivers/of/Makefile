# SPDX-License-Identifier: GPL-2.0
obj-y = base.o device.o platform.o property.o
obj-$(CONFIG_OF_KOBJ) += kobj.o
obj-$(CONFIG_OF_DYNAMIC) += dynamic.o
obj-$(CONFIG_OF_FLATTREE) += fdt.o
obj-$(CONFIG_OF_EARLY_FLATTREE) += fdt_address.o
obj-$(CONFIG_OF_PROMTREE) += pdt.o
obj-$(CONFIG_OF_ADDRESS)  += address.o
obj-$(CONFIG_OF_IRQ)    += irq.o
obj-$(CONFIG_OF_NET)	+= of_net.o
obj-$(CONFIG_OF_UNITTEST) += unittest.o
obj-$(CONFIG_OF_RESERVED_MEM) += of_reserved_mem.o
obj-$(CONFIG_OF_RESOLVE)  += resolver.o
obj-$(CONFIG_OF_OVERLAY) += overlay.o
obj-$(CONFIG_OF_NUMA) += of_numa.o

obj-$(CONFIG_OF_UNITTEST) += unittest-data/

obj-$(CONFIG_OF_DTOVERLAY) += dtoverlay.o dtoverlay-init.o dtoverlay-blobs.o
CFLAGS_dtoverlay.o := -I$(srctree)/$(src)/dtoverlay
CFLAGS_dtoverlay-libfdt.o := -I$(srctree)/$(src)/dtoverlay
CFLAGS_dtoverlay-blobs.o := -I$(srctree)/$(src)
targets += dtoverlay-libfdt.o dtoverlay-blobs.c
quiet_cmd_dtoverlay_init = OBJCOPY $@
      cmd_dtoverlay_init = $(CONFIG_SHELL) $(srctree)/scripts/dtoverlay-init.sh "$(OBJCOPY)" "$(OBJDUMP)" $< $@
$(obj)/dtoverlay-init.o: $(obj)/dtoverlay-libfdt.o $(srctree)/scripts/dtoverlay-init.sh FORCE
	$(call if_changed,dtoverlay_init)
dtoverlay-dts := $(sort $(wildcard $(addprefix $(srctree)/arch/$(SRCARCH)/boot/dts/openipc-overlays/*.,dtso dts)))
DTOVERLAY_DTC ?= $(objtree)/scripts/dtc/dtc
quiet_cmd_dtoverlay_blobs = GEN     $@
      cmd_dtoverlay_blobs = $(CONFIG_SHELL) $(srctree)/scripts/dtoverlay-blobs.sh "$(DTOVERLAY_DTC) $(DTC_FLAGS)" "$(CPP) -nostdinc -I$(srctree)/include -I$(objtree)/include -I$(srctree)/arch/$(SRCARCH)/boot/dts -I$(srctree)/lotus/machine/$(patsubst "%",%,$(CONFIG_LOTUS_SOC_NAME))/dts -undef -D__DTS__ -x assembler-with-cpp" $@ $(dtoverlay-dts)
$(obj)/dtoverlay-blobs.c: $(dtoverlay-dts) $(srctree)/scripts/dtoverlay-blobs.sh FORCE
	$(call if_changed,dtoverlay_blobs)
-include $(obj)/.dtoverlay-blobs.c.d
