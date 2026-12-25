#
# Copyright (c) [2019~2025] Sgs Technology Ltd.
#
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

#subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZE_MODULE

obj-y += irqchip/
obj-y += clocksource/
obj-y += uart/
obj-$(CONFIG_XOR_DMA) += xor_dma/
obj-y += msys/
obj-$(CONFIG_SGS_CPU_PROFILER) += cpu_profiler/
#nor-flash bootup bringup
obj-y += cam_device_wrapper/
#obj-y += cam_drv_buffer/
obj-y += cam_sysfs/
obj-y += cam_clkgen/
obj-$(CONFIG_USB_SUPPORT) += usb/host/
obj-$(CONFIG_SGS_NETPHY) += netphy/
obj-$(CONFIG_SGS_EMAC) += emac/
#obj-$(CONFIG_SGS_GPIO) += gpio/
obj-$(CONFIG_MS_SARKEY) += sar_key/
obj-$(CONFIG_CRYPTODEV) += cryptodev/
obj-$(CONFIG_SGS_CPU_FREQ) += cpufreq/
obj-$(CONFIG_SGS_DEVFREQ) += devfreq/
obj-$(CONFIG_MS_WARP) += warp/
obj-$(CONFIG_MS_NOTIFY) += notify/
obj-$(CONFIG_CAM_DRIVERS) += camdriver/
obj-$(CONFIG_DLA_DRIVER) += cambricon/
obj-$(CONFIG_SGS_MMAHEAP) += mma_heap/
obj-y += sata_host/phy/
obj-$(CONFIG_SGS_SATA_HOST) += sata_host/
obj-$(CONFIG_SGS_PROXYFS) += proxyfs/
obj-$(CONFIG_MS_IOPOWER) += iopower/
obj-y += cpu/
obj-$(CONFIG_USB_GADGET) += usb/gadget/
obj-$(CONFIG_SGS_GYRO) += gyro/
obj-$(CONFIG_SGS_KEYPAD) += keypad/
#obj-y += copro/
obj-$(CONFIG_SGS_RPMSG) += rpmsg/
obj-$(CONFIG_SGS_DUALOS) += dualos/
obj-y += remote_os_ctrl/
obj-$(CONFIG_SGS_LIGHTNING_BOOT_TEST_SUPPORT) += remote_os_ctrl/test/
obj-$(CONFIG_SGS_ADAPTOR) += adaptor/
obj-$(CONFIG_SGS_DUMMY_BATTERY) += power/
obj-y += usb/phy/
obj-y += usb/dwc3/
obj-y += usb/typec/
obj-$(CONFIG_SGS_MCU) += mcu/
obj-$(CONFIG_SGS_UT) += ut/
obj-y += riu/
obj-$(CONFIG_SGS_SEM) += sem/
obj-$(CONFIG_SGS_MBX) += mbx/
obj-$(CONFIG_SGS_SWLA) += swla/
obj-$(CONFIG_SGS_PMIC) += pmic/
obj-$(CONFIG_OS_TEST_SUPPORT) += os_unit_test/
