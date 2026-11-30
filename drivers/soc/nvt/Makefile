#
# Makefile for the linux kernel.
#


ifeq ($(CONFIG_ARCH_NVT_V7), y)
ccflags-y += -I$(srctree)/drivers/soc/nvt/include
obj-y		:= clk.o ndp_hwmem.o nvt_common.o nvt_mem_prot.o
obj-y 		+= nvt_reset.o nvt_stbc.o nvt_stbc_rtc_drv.o
obj-y 		+= nvt_debugger/
obj-$(CONFIG_NVT_STBC_IPC_DRV_BUILD_IN) += nvt_stbc_ipc_drv.o
obj-$(CONFIG_NVT_SUSPEND_32)	+= nvt_pm.o
obj-$(CONFIG_NVT_BOOT_LOGO)	+= ntklogo.o
ntklogo-objs = ntklogo_dev.o logo_utils.o
endif

obj-$(CONFIG_NVT_PRINTK) 		+= nvt_printk.o
obj-$(CONFIG_NVT_PRINTK_TEST) 		+= nvt_printk_test/nvt_printk_test.o
obj-$(CONFIG_NVT_PRINTK_TEST) 		+= nvt_printk_test/nvt_printk_test1.o
obj-$(CONFIG_NVT_PRINTK_TEST) 		+= nvt_printk_test/nvt_printk_test2.o
obj-$(CONFIG_NVT_PRINTK_TEST_MOD) 	+= nvt_printk_mod.o
obj-$(CONFIG_NVT_PROFILER) 		+= nvt_profiler.o
obj-$(CONFIG_NVT_DEVICE)		+= nvt_device.o
obj-$(CONFIG_NVT_DEVICE_TEST)		+= nvt_device_test.o

ifeq ($(CONFIG_NVT_HDAL_BUILD_IN), y)
obj-y		+= nvt_hdal/
endif

obj-$(CONFIG_NVT_OTP_SUPPORT) 	+= otp/

ifeq ($(CONFIG_NVT_PERF_MEASURE), y)
obj-y += nvt_perf/
endif