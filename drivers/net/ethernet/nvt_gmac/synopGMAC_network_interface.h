/** \file
 * Header file for the nework dependent functionality.
 * The function prototype listed here are linux dependent.
 *
 * \internal
 * ---------------------------REVISION HISTORY-------------------
 * Synopsys	01/Aug/2007		Created
 */

#ifndef SYNOP_GMAC_NETWORK_INTERFACE_H
#define SYNOP_GMAC_NETWORK_INTERFACE_H 1

#include <linux/netdevice.h>
#include <linux/etherdevice.h>
/*USE_DEVICE_TREE*/
#include <linux/of_platform.h>
#include <linux/platform_device.h>


#define NET_IF_TIMEOUT (10 * HZ)
#define IPC_OFFLOAD

extern struct synop_device	          *synopGMACdev;
extern struct semaphore	sem_phy_rw; /*If using kernel api (phy_read/phy_write), then no need anymore*/

/****************************************************/
struct synop_adapter_struct {
	/*Device Dependent Data structur*/
	struct synop_device *synopGMACdev;
	/*Os/Platform Dependent Data Structures*/
	struct net_device *synopGMACnetdev;
	struct net_device_stats synop_stats;
	struct phy_device * phydev;
	int link_status;
};



/***************************************************/


s32   synopGMAC_init_network_interface(void);
void  synopGMAC_exit_network_interface(void);

s32 synopGMAC_linux_open(struct net_device *);
s32 synopGMAC_linux_close(struct net_device *);
s32 synopGMAC_linux_xmit_frames(struct sk_buff *, struct net_device *);
struct net_device_stats *synopGMAC_linux_get_stats(struct net_device *);
void synopGMAC_linux_set_multicast_list(struct net_device *);
s32 synopGMAC_linux_set_mac_address(struct net_device *, void *);
s32 synopGMAC_linux_change_mtu(struct net_device *, s32);
s32 synopGMAC_linux_do_ioctl(struct net_device *, struct ifreq *, s32);
void synopGMAC_linux_tx_timeout(struct net_device *);
void synopGMAC_linux_change_rx_flags(struct net_device *, int flags);

/*System Platform dependent functions*/
/*int SysPlat_AHB_Get(void);*/
void SysPlat_Init_Mac_Addr(void);
void *sys_plat_alloc_memory(unsigned long size, dma_addr_t *phy_addr);
void sys_plat_free_memory(unsigned long *addr, dma_addr_t phy_addr, size_t len);

s32 nvt_gmac_probe(struct platform_device *pdev);
int synopGMAC_remove (struct platform_device *pDev);
int __init SynopGMAC_Host_Interface_init(void);
void __exit SynopGMAC_Host_Interface_exit(void);

#endif /* End of file */
