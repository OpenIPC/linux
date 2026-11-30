ifeq ($(CONFIG_FDT_OVERLAY_DTC),y)
DTC := arch/arm64/boot/dts/novatek/dtc
DTC_FLAGS       := -@ -p 8192
endif
DTC_FLAGS       ?= -p 8192
dtb-$(CONFIG_MACH_NVT_TK_A64_72671) += nvtca53-72671-aarch64.dtb
dtb-$(CONFIG_MACH_NVT_TK_A64_72673) += nvtca53-72673-aarch64.dtb
dtb-$(CONFIG_MACH_NVT_TK_ANDROID_O_A64_72673) += nvtca53-72673-aarch64-android-o.dtb
dtb-$(CONFIG_MACH_NVT_TK_ANDROID_O_A64_72671A) += nvtca53-72673-aarch64-android-o.dtb
dtb-$(CONFIG_MACH_NVT_TK_ANDROID_P_A64_72671A) += \
  nvtca53-72671a-aarch64-android-p.dtb \
  nvtca53-72671b-aarch64-android-p.dtb \
  nvtca53-72671a-2G-aarch64-android-p.dtb \
  nvtca53-72671b-2G-aarch64-android-p.dtb

dtb-$(CONFIG_MACH_NVT_TK_ANDROID_P_A64_72671) += \
  nvtca53-72671a-aarch64-android-p.dtb \
  nvtca53-72671b-aarch64-android-p.dtb \
  nvtca53-72671a-2G-aarch64-android-p.dtb \
  nvtca53-72671b-2G-aarch64-android-p.dtb

dtb-$(CONFIG_MACH_NVT_N69004_ANDROID_O_A64_72673) += \
  n69004_673_android_a64.dtb \
  n69004_673_android_a64_3g.dtb
dtb-$(CONFIG_MACH_NVT_N69006_ANDROID_O_A64_72671) += \
  n69006/n69006_671a_64.dtb \
  n69006/n69006_671b_64.dtb
dtb-$(CONFIG_MACH_NVT_N62002_ANDROID_O_A64_72673) += n62002_673_android_a64.dtb

dtb-$(CONFIG_MACH_NVT_N62007_ANDROID_P_A64_72671) += \
  n62007/n62007_671_android_a64.dtb

dtb-$(CONFIG_MACH_NVT_72675_FPGA) += \
	nvtca53ca73-72675-aarch64-fpga.dtb

always		:= $(dtb-y)
subdir-y	:= $(dts-dirs)
clean-files	:= *.dtb *.dtb.img
clean-files	+= n69006/*.dtb n69006/*.dtb.img
