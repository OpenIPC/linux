ifneq ($(CONFIG_SND_SOC_NVT),)
ifneq ($(CONFIG_NVT_IVOT_PLAT_NS02201),)

snd-soc-nvt-ext-objs	:= ns02201/ns02201_soc_ext.o ns02201/eac.o
snd-soc-nvt-ext1-objs	:= ns02201/ns02201_soc_ext1.o
snd-soc-nvt-ext2-objs	:= ns02201/ns02201_soc_ext2.o
snd-soc-nvt-ext3-objs	:= ns02201/ns02201_soc_ext3.o
snd-soc-nvt-plat-objs	:= ns02201/ns02201_soc_plat.o ns02201/dai.o ns02201/eac.o
snd-soc-nvt-plat-ext1-objs	:= ns02201/ns02201_soc_plat_ext1.o ns02201/dai.o
snd-soc-nvt-plat-ext2-objs	:= ns02201/ns02201_soc_plat_ext2.o ns02201/dai_multi.o
snd-soc-nvt-plat-ext3-objs	:= ns02201/ns02201_soc_plat_ext3.o ns02201/dai_multi.o
snd-soc-nvt-objs    := ns02201/nvt_soc_machine.o

obj-$(CONFIG_SND_SOC_NVT) += snd-soc-nvt.o \
							 snd-soc-nvt-plat.o \
							 snd-soc-nvt-plat-ext1.o \
							 snd-soc-nvt-plat-ext2.o \
							 snd-soc-nvt-plat-ext3.o \
							 snd-soc-nvt-ext.o \
							 snd-soc-nvt-ext1.o \
							 snd-soc-nvt-ext2.o \
							 snd-soc-nvt-ext3.o
else ifneq ($(CONFIG_NVT_IVOT_PLAT_NS02302),)

snd-soc-nvt-embd-objs	:= ns02302/ns02302_soc_embd.o ns02302/eac.o
snd-soc-nvt-plat-objs	:= ns02302/ns02302_soc_plat.o ns02302/dai.o ns02302/eac.o
snd-soc-nvt-objs    := ns02302/nvt_soc_machine.o

obj-$(CONFIG_SND_SOC_NVT) += snd-soc-nvt.o \
							 snd-soc-nvt-plat.o \
							 snd-soc-nvt-embd.o
else ifneq ($(CONFIG_NVT_IVOT_PLAT_NS02301),)

snd-soc-nvt-embd-objs	:= ns02301/ns02301_soc_embd.o ns02301/eac.o
snd-soc-nvt-plat-objs	:= ns02301/ns02301_soc_plat.o ns02301/dai.o ns02301/eac.o
snd-soc-nvt-objs    := ns02301/nvt_soc_machine.o

obj-$(CONFIG_SND_SOC_NVT) += snd-soc-nvt.o \
							 snd-soc-nvt-plat.o \
							 snd-soc-nvt-embd.o
endif
endif

