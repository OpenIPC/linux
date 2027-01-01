# SPDX-License-Identifier: GPL-2.0
obj-y = base.o cpu.o device.o module.o platform.o property.o
obj-$(CONFIG_OF_KOBJ) += kobj.o
obj-$(CONFIG_OF_DYNAMIC) += dynamic.o
obj-$(CONFIG_OF_FLATTREE) += fdt.o empty_root.dtb.o
obj-$(CONFIG_OF_EARLY_FLATTREE) += fdt_address.o
obj-$(CONFIG_OF_PROMTREE) += pdt.o
obj-$(CONFIG_OF_ADDRESS)  += address.o
obj-$(CONFIG_OF_IRQ)    += irq.o
obj-$(CONFIG_OF_UNITTEST) += unittest.o
obj-$(CONFIG_OF_RESERVED_MEM) += of_reserved_mem.o
obj-$(CONFIG_OF_RESOLVE)  += resolver.o
obj-$(CONFIG_OF_OVERLAY) += overlay.o
obj-$(CONFIG_OF_NUMA) += of_numa.o

ifdef CONFIG_KEXEC_FILE
ifdef CONFIG_OF_FLATTREE
obj-y	+= kexec.o
endif
endif

obj-$(CONFIG_KUNIT) += of_kunit_helpers.o
obj-$(CONFIG_OF_KUNIT_TEST) += of_test.o
obj-$(CONFIG_OF_OVERLAY_KUNIT_TEST) += overlay-test.o
overlay-test-y := overlay_test.o kunit_overlay_test.dtbo.o

obj-$(CONFIG_OF_UNITTEST) += unittest-data/

obj-$(CONFIG_OF_DTOVERLAY) += dtoverlay.o dtoverlay-init.o dtoverlay-blobs.o
CFLAGS_dtoverlay.o := -I$(src)/dtoverlay
CFLAGS_dtoverlay-libfdt.o := -I$(src)/dtoverlay
CFLAGS_dtoverlay-blobs.o := -I$(src)
targets += dtoverlay-libfdt.o dtoverlay-blobs.c
quiet_cmd_dtoverlay_init = OBJCOPY $@
      cmd_dtoverlay_init = $(CONFIG_SHELL) $(srctree)/scripts/dtoverlay-init.sh "$(OBJCOPY)" "$(OBJDUMP)" $< $@
$(obj)/dtoverlay-init.o: $(obj)/dtoverlay-libfdt.o $(srctree)/scripts/dtoverlay-init.sh FORCE
	$(call if_changed,dtoverlay_init)
dtoverlay-dts := $(sort $(wildcard $(addprefix $(srctree)/arch/$(SRCARCH)/boot/dts/openipc-overlays/*.,dtso dts)))
DTOVERLAY_DTC ?= $(objtree)/scripts/dtc/dtc
quiet_cmd_dtoverlay_blobs = GEN     $@
      cmd_dtoverlay_blobs = $(CONFIG_SHELL) $(srctree)/scripts/dtoverlay-blobs.sh "$(DTOVERLAY_DTC) $(DTC_FLAGS)" "$(CPP) -nostdinc -I$(srctree)/include -I$(srctree)/arch/$(SRCARCH)/boot/dts -undef -D__DTS__ -x assembler-with-cpp" $@ $(dtoverlay-dts)
$(obj)/dtoverlay-blobs.c: $(dtoverlay-dts) $(srctree)/scripts/dtoverlay-blobs.sh FORCE
	$(call if_changed,dtoverlay_blobs)
-include $(obj)/.dtoverlay-blobs.c.d
