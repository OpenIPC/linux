CONFIG_SSTAR_CHIP_NAME := $(subst ",,$(CONFIG_SSTAR_CHIP_NAME))

EXTRA_CFLAGS += -Idrivers/sstar/include
EXTRA_CFLAGS += -Idrivers/sstar/rtc/$(CONFIG_SSTAR_CHIP_NAME)
EXTRA_CFLAGS +=  -Idrivers/sstar/include/$(CONFIG_SSTAR_CHIP_NAME)
# files
obj-$(CONFIG_RTC_INNER) += ms_rtc.o
#obj-$(CONFIG_RTCPWC_INNER) += ms_rtcpwc.o
obj-$(CONFIG_RTCPWC_INNER) += sstar_rtcpwc.o
sstar_rtcpwc-objs := drv_rtcpwc.o $(CONFIG_SSTAR_CHIP_NAME)/hal_rtcpwc.o