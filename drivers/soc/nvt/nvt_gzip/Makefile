obj-$(CONFIG_NVT_GZIP_SUPPORT) += nvt_gzip.o

ifdef CONFIG_FUNCTION_TRACER
ORIG_CFLAGS := $(KBUILD_CFLAGS)
KBUILD_CFLAGS = $(subst $(CC_FLAGS_FTRACE),,$(ORIG_CFLAGS))
endif

ifeq ($(CONFIG_NVT_IVOT_PLAT_NS02501), y)
nvt_gzip-objs := gzip_drv.o gzip_main.o gzip_platform.o gzip_proc.o
endif

