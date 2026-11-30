obj-$(CONFIG_NVT_GMAC) += ntkgmac.o

ntkgmac-objs := synopGMAC_Dev.o synopGMAC_network_interface.o
ntkgmac-objs += synopGMAC_nvt.o
ntkgmac-objs += nvt_mac_phy.o nvt_rgmii.o

ifdef NVT_INTERNAL_PHY
ntkgmac-objs += m_internal_Phy.o
ntkgmac-objs += phy_673.o trim_673.o
endif

