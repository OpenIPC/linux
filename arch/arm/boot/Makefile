#
# arch/arm/boot/Makefile
#
# This file is included by the global makefile so that you can add your own
# architecture-specific flags and dependencies.
#
# This file is subject to the terms and conditions of the GNU General Public
# License.  See the file "COPYING" in the main directory of this archive
# for more details.
#
# Copyright (C) 1995-2002 Russell King
#

OBJCOPYFLAGS	:=-O binary -R .comment -S

ifneq ($(CONFIG_ARM_PATCH_PHYS_VIRT),)
LD_ADDR = 0x20008000
else
LD_ADDR = $(shell /bin/bash -c 'printf "0x%08x" $$[$(CONFIG_PHYS_OFFSET) + 0x8000]')
endif


ifneq ($(wildcard $(srctree)/arch/arm/boot/dts/$(subst ",,$(CONFIG_SGS_DTB_NAME)).dts),)
SGS_DTB_NAME=arch/arm/boot/dts/$(subst ",,$(CONFIG_SGS_DTB_NAME)).dtb
endif

CHIP_NAME := $(subst ",,$(CONFIG_SGS_CHIP_NAME))

ifeq ($(findstring fpga, $(SGS_DTB_NAME)), fpga)
MS_EXTRA_DTBS = $(SGS_DTB_NAME)
else
MS_EXTRA_DTBS = arch/arm/boot/dts/$(CHIP_NAME)-fpga.dtb
endif

ifneq ($(MACHINE),)
include $(MACHINE)/Makefile.boot
endif

# Note: the following conditions must always be true:
#   ZRELADDR == virt_to_phys(PAGE_OFFSET + TEXT_OFFSET)
#   PARAMS_PHYS must be within 4MB of ZRELADDR
#   INITRD_PHYS must be in RAM
ZRELADDR    := $(zreladdr-y)
PARAMS_PHYS := $(params_phys-y)
INITRD_PHYS := $(initrd_phys-y)

export ZRELADDR INITRD_PHYS PARAMS_PHYS

targets := Image zImage xipImage bootpImage uImage

ifeq ($(CONFIG_XIP_KERNEL),y)

$(obj)/xipImage: vmlinux FORCE
	$(call if_changed,objcopy)
	@$(kecho) '  Physical Address of xipImage: $(CONFIG_XIP_PHYS_ADDR)'

$(obj)/Image $(obj)/zImage: FORCE
	@echo 'Kernel configured for XIP (CONFIG_XIP_KERNEL=y)'
	@echo 'Only the xipImage target is available in this case'
	@false

else

$(obj)/xipImage: FORCE
	@echo 'Kernel not configured for XIP (CONFIG_XIP_KERNEL!=y)'
	@false

$(obj)/Image: vmlinux FORCE
	$(call if_changed,objcopy)

$(obj)/compressed/vmlinux: $(obj)/Image FORCE  $(SGS_DTB_NAME) $(MS_EXTRA_DTBS)
	$(Q)$(MAKE) $(build)=$(obj)/compressed $@

$(obj)/zImage:	$(obj)/compressed/vmlinux FORCE
	$(call if_changed,objcopy)
ifneq ($(CONFIG_ARCH_SGS),)
ifeq ($(CONFIG_SGS_BUILTIN_DTB), y)
		#update builtin DTB
		@test "${SGS_DTB_NAME}" = "" || \
		if [ -e ${SGS_DTB_NAME} ]; then \
			echo "  IMAGE   $(obj)/Image"; \
			echo "  BNDTB ${SGS_DTB_NAME}"; \
			python3 $(srctree)/scripts/ms_builtin_dtb_update.py $(obj)/Image ${SGS_DTB_NAME}; \
			echo; \
		fi;
		#update Image-fpga DTB
		@if [ -e "arch/arm/boot/dts/$(CHIP_NAME)-fpga.dtb" ]; then \
			echo "  IMAGE   $(obj)/Image-fpga"; \
			cp -f $(obj)/Image $(obj)/Image-fpga; \
			echo "  BNDTB   $(CHIP_NAME)-fpga.dtb"; \
			python3 $(srctree)/scripts/ms_builtin_dtb_update.py $(obj)/Image-fpga "arch/arm/boot/dts/$(CHIP_NAME)-fpga.dtb"; \
			echo; \
		fi;
endif

ifeq ($(CONFIG_SGS_BUILTIN_UNFDT), y)
		#update builtin UNFDT
		@test "${SGS_DTB_NAME}" = "" || \
		if [ -e ${SGS_DTB_NAME} ]; then \
			echo "  BNDTB ${SGS_DTB_NAME}"; \
			$(srctree)/scripts/dtc/dtb2unfdt/dtb2unfdt ${SGS_DTB_NAME}  $(obj)/unfdt.bin; \
			python3 $(srctree)/scripts/ms_builtin_unfdt_update.py $(obj)/Image $(obj)/unfdt.bin; \
			echo; \
		fi;
endif

#padmux conflict check
ifneq ($(wildcard scripts/padmux_check.py),)
ifneq ($(wildcard drivers/sgs_common/gpio/hal/$(CHIP_NAME)/src/hal_pinmux.c),)
	@$(CC) $(srctree)/drivers/sgs_common/gpio/hal/$(CHIP_NAME)/src/hal_pinmux.c -E -o $(srctree)/pinmux.i -I$(srctree)/drivers/sgs_common/gpio/os/ \
		-I$(srctree)/drivers/sgs_common/gpio/hal/$(CHIP_NAME)/inc/ -I$(srctree)/drivers/sgs_common/gpio/hal/$(CHIP_NAME)/pub/ -I$(srctree)/include/
endif
	@python3 $(srctree)/scripts/get_dts_padmux.py -m dtb -d ${SGS_DTB_NAME} -n $(CHIP_NAME)
	@python3 $(srctree)/scripts/padmux_check.py -i $(srctree)/pinmux.i -t $(srctree)/padmux_from_dts.txt
	@rm -rf $(srctree)/padmux_from_dts.txt
endif

    #update the image size into Image
	@python3 $(srctree)/scripts/ms_bin_option_update_int.py  $(obj)/Image '#IMG_SZ#' $$(stat -c %s $(obj)/Image)
	#build uImage
	@xz -z -k -f $(obj)/Image
	@$(CONFIG_SHELL) $(MKIMAGE) -A arm -O linux -T kernel -C lzma -a ${LD_ADDR} -e ${LD_ADDR} -n 'Linux-$(KERNELRELEASE)' -d $(obj)/Image.xz $(obj)/uImage
endif
endif

ifneq ($(LOADADDR),)
  UIMAGE_LOADADDR=$(LOADADDR)
else
  ifeq ($(CONFIG_ZBOOT_ROM),y)
    UIMAGE_LOADADDR=$(CONFIG_ZBOOT_ROM_TEXT)
  else
    UIMAGE_LOADADDR=$(ZRELADDR)
  endif
endif

check_for_multiple_loadaddr = \
if [ $(words $(UIMAGE_LOADADDR)) -ne 1 ]; then \
	echo 'multiple (or no) load addresses: $(UIMAGE_LOADADDR)'; \
	echo 'This is incompatible with uImages'; \
	echo 'Specify LOADADDR on the commandline to build an uImage'; \
	false; \
fi

$(obj)/uImage:	$(obj)/zImage FORCE
ifeq ($(CONFIG_ARCH_SGS),)
	@$(check_for_multiple_loadaddr)
	$(call if_changed,uimage)
endif

$(obj)/bootp/bootp: $(obj)/zImage initrd FORCE
	$(Q)$(MAKE) $(build)=$(obj)/bootp $@

$(obj)/bootpImage: $(obj)/bootp/bootp FORCE
	$(call if_changed,objcopy)

PHONY += initrd install zinstall uinstall
initrd:
	@test "$(INITRD_PHYS)" != "" || \
	(echo This machine does not support INITRD; exit -1)
	@test "$(INITRD)" != "" || \
	(echo You must specify INITRD; exit -1)

install:
	$(CONFIG_SHELL) $(srctree)/$(src)/install.sh "$(KERNELRELEASE)" \
	$(obj)/Image System.map "$(INSTALL_PATH)"

zinstall:
	$(CONFIG_SHELL) $(srctree)/$(src)/install.sh "$(KERNELRELEASE)" \
	$(obj)/zImage System.map "$(INSTALL_PATH)"

uinstall:
	$(CONFIG_SHELL) $(srctree)/$(src)/install.sh "$(KERNELRELEASE)" \
	$(obj)/uImage System.map "$(INSTALL_PATH)"

subdir-	    := bootp compressed dts
