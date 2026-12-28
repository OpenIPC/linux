obj-y = base.o device.o platform.o
obj-$(CONFIG_OF_DYNAMIC) += dynamic.o
obj-$(CONFIG_OF_FLATTREE) += fdt.o
obj-$(CONFIG_OF_EARLY_FLATTREE) += fdt_address.o
obj-$(CONFIG_OF_PROMTREE) += pdt.o
obj-$(CONFIG_OF_ADDRESS)  += address.o
obj-$(CONFIG_OF_IRQ)    += irq.o
obj-$(CONFIG_OF_NET)	+= of_net.o
obj-$(CONFIG_OF_SELFTEST) += of_selftest.o
of_selftest-objs := selftest.o testcase-data/testcases.dtb.o
obj-$(CONFIG_OF_MDIO)	+= of_mdio.o
obj-$(CONFIG_OF_PCI)	+= of_pci.o
obj-$(CONFIG_OF_PCI_IRQ)  += of_pci_irq.o
obj-$(CONFIG_OF_MTD)	+= of_mtd.o
obj-$(CONFIG_OF_RESERVED_MEM) += of_reserved_mem.o
obj-$(CONFIG_OF_RESOLVE)  += resolver.o

CFLAGS_fdt.o = -I$(src)/../../scripts/dtc/libfdt
CFLAGS_fdt_address.o = -I$(src)/../../scripts/dtc/libfdt
CFLAGS_of_reserved_mem.o = -I$(src)/../../scripts/dtc/libfdt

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
      cmd_dtoverlay_blobs = $(CONFIG_SHELL) $(srctree)/scripts/dtoverlay-blobs.sh "$(DTOVERLAY_DTC) $(DTC_FLAGS)" "$(CPP) -nostdinc -I$(srctree)/include -I$(srctree)/arch/$(SRCARCH)/boot/dts -I$(srctree)/arch/$(SRCARCH)/boot/dts/include -undef -D__DTS__ -x assembler-with-cpp" $@ $(dtoverlay-dts)
$(obj)/dtoverlay-blobs.c: $(dtoverlay-dts) $(srctree)/scripts/dtoverlay-blobs.sh FORCE
	$(call if_changed,dtoverlay_blobs)
-include $(obj)/.dtoverlay-blobs.c.d
