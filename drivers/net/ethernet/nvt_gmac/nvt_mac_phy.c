#include <linux/delay.h>
#include <linux/module.h>
#include <linux/mii.h>
#include <linux/ethtool.h>
#include <linux/phy.h>
#include <linux/mdio.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/phy.h>
#include <linux/clk.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/pm_runtime.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/of_mdio.h>
#include <linux/pinctrl/consumer.h>
#include "synopGMAC_network_interface.h"
#include "synopGMAC_Dev.h"
#include "m_internal_Phy.h"
#include "nvt_mac_phy.h"
#include "nvt_phy.h"
#include "synopGMAC_debug.h"

extern struct device *p_device;


struct nvt_mdio_data {
	//struct mdio_platform_data pdata;
	//struct davinci_mdio_regs __iomem *regs;
	spinlock_t	lock;
	struct clk	*clk;
	struct device	*dev;
	struct mii_bus	*bus;
	bool		suspended;
	unsigned long	access_time; /* jiffies */
	/* Indicates that driver shouldn't modify phy_mask in case
	 * if MDIO bus is registered from DT.
	 */
	bool		skip_scan;
};

extern struct synop_adapter_struct *synopGMACadapter;

static int nvt_synop_mdio_write(struct mii_bus *bus, int phy_id,
			      int phy_reg, u16 phy_data)
{
	struct net_device *netdev = synopGMACadapter->synopGMACnetdev;
	struct synop_adapter_struct *adapter;
	struct synop_device *gmacdev;
	struct device *dev;
	int retval = 0;

	adapter = (struct synop_adapter_struct *)netdev_priv(netdev);
	if (!adapter) {
		mac_err(dev, "%s OOPS adapter is null\n", __func__);
		return 0;
	}

	gmacdev = (struct synop_device *)adapter->synopGMACdev;
	if (!gmacdev) {
		mac_err(dev, "%s OOPS gmacdev is null\n", __func__);
		return 0;
	}

	dev = gmacdev->eth_device;

	retval = synopGMAC_write_phy_reg(
			(unsigned long *)gmacdev->MacBase,
			phy_id, phy_reg,
			(u16)phy_data);

	if (retval)
		mac_err(dev, "ERROR in MDIO write\n");

	mac_dbg(dev, "W-[phy_id %d][phy_reg 0x%x][data 0x%x]\n",
		phy_id, phy_reg, phy_data);

	return retval;
}

static int nvt_synop_mdio_read(struct mii_bus *bus, int phy_id, int phy_reg)
{	
	u16 data = 0xDEAD;
	s32 status = 0;
	struct net_device *netdev = synopGMACadapter->synopGMACnetdev;
	struct synop_adapter_struct *adapter;
	struct synop_device *gmacdev;

	adapter = (struct synop_adapter_struct *)netdev_priv(netdev);
	if (!adapter) {
		pr_crit("%s %s: OOPS adapter is null\n", IAMHERE_RED, __func__);
		return 0;
	}

	gmacdev = (struct synop_device *)adapter->synopGMACdev;
	if (!gmacdev) {
		pr_crit("%s %s: OOPS gmacdev is null\n", IAMHERE_RED, __func__);
		return 0;
	}

	status = synopGMAC_read_phy_reg((unsigned long *)gmacdev->MacBase,
				phy_id,
				phy_reg, &data);

	//pr_crit("\033[1;36mR-[phy_id %d][phy_reg 0x%x][data 0x%x]\033[0m\n",phy_id,phy_reg,data);
	return data;
}

static int nvt_synop_mdio_reset(struct mii_bus *bus){
	pr_crit("%s [%s] TBD\n", IAMHERE_RED, __FUNCTION__);
	return 0;
}

extern u32 inRESET;
extern u32 do_suspend;

static void nvt_link_up_op(struct net_device *ndev, struct synop_device *gmacdev)
{
	/* netif_carrier_on(netdev);*/

	pr_crit("%s %s: $$ LINK_UP $$\n", IAMHERE_BLUE, __func__);

	gmacdev->LinkState = 1;

	if (gmacdev->AutoNgFail)
		synopGMAC_restart_auto_nego(gmacdev);

	synopGMAC_check_phy_init_for_10_100M(gmacdev);

	if (ndev->flags & IFF_PROMISC)
		synopGMAC_mac_init(gmacdev, 1);
	else
		synopGMAC_mac_init(gmacdev, 0);

	if (do_suspend == 1) {
		synopGMAC_enable_interrupt(
		gmacdev, DmaIntEnable);
		synopGMAC_enable_dma_rx(gmacdev);
		synopGMAC_enable_dma_tx(gmacdev);
		do_suspend = 0;
	}
}

static void nvt_link_down_op(struct synop_device *gmacdev)
{
	/* netif_carrier_off(netdev); */

	pr_crit("%s %s: @@ LINK_DOWN @@\n", IAMHERE_BLUE, __func__);

#ifdef CONFIG_NVT_INTERNAL_PHY
	if (inRESET == 0) {
		/*WQ, sleep is allowed*/
		synopGMAC_eq_set_function();
		msleep(100);
		synopGMAC_eq_reset_function(1);
	}
#endif
	gmacdev->LinkState = 0;
	gmacdev->DuplexMode = 0;
	gmacdev->Speed = 0;
	gmacdev->LoopBackMode = 0;
}

static void nvt_link_check(struct net_device *dev){

	//struct net_device *netdev = synopGMACadapter->synopGMACnetdev;
	struct synop_adapter_struct *adapter;
	struct synop_device *gmacdev;
	struct phy_device *phydev;
	int new_status = 0;

	adapter = (struct synop_adapter_struct *)netdev_priv(dev);
	if (!adapter) {
		pr_crit("%s %s: OOPS adapter is null\n", IAMHERE_RED, __func__);
		return ;
	}

	gmacdev = (struct synop_device *)adapter->synopGMACdev;
	if (!gmacdev) {
		pr_crit("%s %s: OOPS gmacdev is null\n", IAMHERE_RED, __func__);
		return ;
	}

	phydev = adapter->phydev;

	if (phydev->link) { /* Link up, every HZ*/
		if (phydev->link != adapter->link_status) { /* change status, when Link up*/
			new_status = 1;
			adapter->link_status = 1;
			nvt_link_up_op(dev, gmacdev);
		}
	} else if(adapter->link_status) { /* change status, when Link down*/
		new_status = 1;
		adapter->link_status = 0;
		nvt_link_down_op(gmacdev);
	}
	
	if (new_status) {
		phy_print_status(phydev);
	}

	return;
}

int ndp_phy_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct nvt_mdio_data *data;
	struct phy_device *phy;
	int ret, i;

	struct net_device *netdev = synopGMACadapter->synopGMACnetdev;
	struct synop_adapter_struct *adapter;
	struct synop_device *gmacdev;

	adapter = (struct synop_adapter_struct *)netdev_priv(netdev);
	if (!adapter) {
		mac_err(gmacdev->eth_device, "%s: OOPS adapter is null\n", __func__);
		return -ENOMEM;
	}

	gmacdev = (struct synop_device *)adapter->synopGMACdev;
	if (!gmacdev) {
		mac_err(gmacdev->eth_device, "%s: OOPS gmacdev is null\n", __func__);
		return -ENOMEM;
	}	

	data = devm_kzalloc(dev, sizeof(*data), GFP_KERNEL);
	if (!data) {
		mac_err(gmacdev->eth_device, "%s: OOPS devm_kzalloc fail\n", __func__);
		return -ENOMEM;
	}

	data->bus = devm_mdiobus_alloc(dev);
	if (!data->bus) {
		mac_err(gmacdev->eth_device, "%s: OOPS mdiobus_alloc fail\n", __func__);
		return -ENOMEM;
	}

	snprintf(data->bus->id, MII_BUS_ID_SIZE, "%s", "nvtSynopMdioId");

	data->bus->name		= "nvt_Synop_Mdio";
	data->bus->read		= nvt_synop_mdio_read,	/* must*/
	data->bus->write		= nvt_synop_mdio_write,	/* must*/
	data->bus->reset		= nvt_synop_mdio_reset,	/* optional*/
	data->bus->parent	= dev;
	data->bus->priv		= data;

	for (i = 0; i < PHY_MAX_ADDR; i++)
		data->bus->irq[i] = PHY_POLL;

	spin_lock_init(&data->lock);

	/* register the mii bus
	 * Create PHYs from DT only in case if PHY child nodes are explicitly
	 * defined to support backward compatibility with DTs which assume that
	 * Davinci MDIO will always scan the bus for PHYs detection.
	 */
	ret = mdiobus_register(data->bus);
	if (ret) {
		mac_err(gmacdev->eth_device, "mdiobus_register fail\n");
		return -ENOMEM;
	}

	/* scan and dump the bus
	 * one is : phy_connect_direct
	 * the other is : phy_connect ---> find name to match
	 */

	/**
	 * find first PHY
	 * If no attach PHY, no eth0
	 */
	phy = phy_find_first(data->bus);
	if (!phy) {
		mac_err(gmacdev->eth_device, "Could not attach to PHY\n");
		mdiobus_unregister(data->bus);
		return -ENOMEM;
	}
	else {
#ifndef CONFIG_NVT_INTERNAL_PHY
		phy = phy_connect(netdev, phydev_name(phy),
			     &nvt_link_check, PHY_INTERFACE_MODE_RGMII);
#else
		phy = phy_connect(netdev, phydev_name(phy),
			     &nvt_link_check, PHY_INTERFACE_MODE_MII);
#endif
		if (IS_ERR(phy)) {
			mac_err(gmacdev->eth_device, "Could not connect to PHY\n");
			return -ENOMEM;
		} else {
			adapter->phydev = phy;
			adapter->link_status = (-1);

			/* mask with MAC supported features */
			/*phy->supported = PHY_BASIC_FEATURES;*/
			/*phy->advertising = PHY_BASIC_FEATURES;*/
			phy->autoneg = AUTONEG_ENABLE;

			mac_noticep(gmacdev->eth_device,
				"addr:%d; bus:%s; driver:%s, id:%d\n",
				 phy->mdio.addr, phydev_name(phy),
				 phy->drv ? phy->drv->name : "unknown",
				 phy->drv ? phy->drv->phy_id : 0x0);

			gmacdev->phydev = phy;
			gmacdev->PhyBase = phy->drv->phy_id;

			if(gmacdev->PhyBase != DEFAULT_PHY_BASE)
				mac_warn(gmacdev->eth_device, "phy base is not expected\n");

			phy_start(phy);
		}
	}

	return ret;
}

static int ndp_phy_driver_probe(struct phy_device *phydev)
{
	/*1. Info*/
	if((phydev->drv->phy_id_mask & 0xF) == 0) {
		pr_crit("%s%c probed.\n", phydev->drv->name, (phydev->phy_id&0xF)+'A'-1);
	} else {
		pr_crit("%s probed.\n", phydev->drv->name);
	}
	
	/*Initial*/
	#ifdef CONFIG_NVT_INTERNAL_PHY
	SysPlat_nvt_Init_Ethernet_Phy();
	#endif

	/*private space [To-Do]*/

	/*debug fs [To-Do]*/
	return 0;
}

static int ndp_phy_driver_config_init(struct phy_device *phydev)
{
	pr_crit("%s %s\n", IAMHERE_BLUE, __FUNCTION__);
	return genphy_config_init(phydev);
}

static int ndp_phy_driver_config_aneg(struct phy_device *phydev)
{
	pr_crit("%s %s\n", IAMHERE_BLUE, __FUNCTION__);
	return  genphy_config_aneg(phydev);
}

static int ndp_phy_driver_resume(struct phy_device *phydev)
{
	pr_crit("%s %s not implement.\n", IAMHERE_RED, __FUNCTION__);
	return 0;
}


static int ndp_phy_driver_suspend(struct phy_device *phydev)
{
	pr_crit("%s %s not implement.\n", IAMHERE_RED, __FUNCTION__);
	return 0;
}

/**
 * Study callback function
 * soft_reset
 *	When "phy_init_hw", reset phy by "genphy_soft_reset". (BMCR bit15) 
 *	
 */


static struct phy_driver ndp_phy_drivers[] = {
#if 1
	{/* NVT Internal PHY */
		.phy_id		= NVT_PHY_ID_MII_REG2_REG3,
		.name		= "nvt_phy",
		.phy_id_mask	= 0xffffffff,
		.features	= PHY_BASIC_FEATURES,
		.flags		= PHY_POLL,	/*NVT PHY have no interrupt*/
		.driver_data	= NULL,	/*TBD*/

		/**
		 * Called to initialize the PHY, including after a reset.
		 */
		.config_init	= ndp_phy_driver_config_init,

		/**
		 * Called during discovery.  Used to set
		 * up device-specific structures, if any
		 */
		.probe		= ndp_phy_driver_probe,

		/** (X)
		 * PHY Power Management
		 */
		.suspend		= ndp_phy_driver_suspend,
		.resume		= ndp_phy_driver_resume,

		/** (X)
		 * Configures the advertisement and resets
		 * autonegotiation if phydev->autoneg is on,
		 * forces the speed to the current settings in phydev
		 * if phydev->autoneg is off
		 */
		.config_aneg	= ndp_phy_driver_config_aneg,

		/** (X)
		 * Determines the negotiated speed and duplex
		 * Don't Print anything, too busy
		 */
		.read_status	= &genphy_read_status,

		/* Clears any pending interrupts */
		.ack_interrupt	= NULL,
		/* Enables or disables interrupts */
		.config_intr	= NULL,
		/*
		 * Checks if the PHY generated an interrupt.
		 * For multi-PHY devices with shared PHY interrupt pin
		 */
		.did_interrupt	= NULL,

		/* Clears up any memory if needed */
		.remove		= NULL,

		/*
		 * Match MDIO bus (mdio_bus_match) by follow function.
		 * If Null, use PHY_ID.
		 * Please keep in NULL
		 */
		.match_phy_device = NULL, /*Use PHY ID by default*/

		/*
		 * Every phy_state_machine will do 'link_change_notify'
		 * too busy. Don't print.
		 * Very strange.
		 */
		.link_change_notify = NULL,

		/*
		 * Default use genphy_aneg_done to check AN.
		 * Don't register, keep NULL.
		 */
		.aneg_done	= NULL,

		/** (O)
		 * Called to issue a PHY software reset.
		 * Default use genphy_soft_reset to software reset.
		 * Don't register, keep NULL.
		 * (by BMCR bit15)
		 */
		.soft_reset	= NULL,
	},
#else
	{
		.phy_id		= 0x001cc916,
		.name		= "nvt RTL8211F Gigabit Ethernet",
		.phy_id_mask	= 0x001fffff,
		.features	= PHY_GBIT_FEATURES,
		.flags		= PHY_POLL,
		.config_aneg	= &genphy_config_aneg,
		//.config_init	= &rtl8211f_config_init,
		.read_status	= &genphy_read_status,
		//.ack_interrupt	= &rtl8211f_ack_interrupt,
		//.config_intr	= &rtl8211f_config_intr,
		.suspend	= genphy_suspend,
		.resume		= genphy_resume,
	}
#endif
};

int ndp_phy_init(struct synop_device *gmacdev)
{
	int i;
	int ret = 0;
	struct device *dev = gmacdev->eth_device;

	for (i = 0; i < (int)ARRAY_SIZE(ndp_phy_drivers); i++)
	{
		ret = phy_driver_register(&ndp_phy_drivers[i], THIS_MODULE);
		if (ret < 0) {
			mac_err(dev, "phy (%d) driver register failed (%s)", i, ndp_phy_drivers[i].name);
			for(i = i-1; i >= 0; i--)
				phy_driver_unregister(&ndp_phy_drivers[i]);
			return ret;
		}
		else
			mac_dbg(dev, "phy (%d) (%s) register done\n", i, ndp_phy_drivers[i].name);
	}

	pr_crit("%s Registered ndp-phy drivers.ver %s\n", IAMHERE_BLUE, NDP_MAC_PHY_VER);

	return ret;
}


static void nvt_ethtool_drvinfo(struct net_device *dev,
			    struct ethtool_drvinfo *info)
{
	strcpy(info->driver, "NVT02951_Driver_JMS");
	strcpy(info->version, "v0.0.1");
	snprintf(info->fw_version, 10, "fw ver 0.0.0.0.%d", 2);
	sprintf(info->bus_info, "platform_JSM");
}

static const struct ethtool_ops nvt_ethtool_ops = {
	.get_link = ethtool_op_get_link,	/* eth#*/
	.get_drvinfo = nvt_ethtool_drvinfo, /* -i eth#*/
};

struct ethtool_ops *nvt_get_ethtool_ops(void)
{
	return (struct ethtool_ops *)&nvt_ethtool_ops;
}

void nvt_dump_phy(struct synop_device *gmacdev)
{
	int addr = 0;
	struct phy_device *phy = gmacdev->phydev;
	struct device *dev = gmacdev->eth_device;

	for (addr = 0; addr <= 0x1F; addr += 4) {
		mac_dbg(dev, "%02d:0x%04x %02d:0x%04x %02d:0x%04x %02d:0x%04x\n",
			addr + 0, phy_read(phy, addr + 0),
			addr + 1, phy_read(phy, addr + 1),
			addr + 2, phy_read(phy, addr + 2),
			addr + 3, phy_read(phy, addr + 3));
	}
}

void nvt_gmac_dump(struct synop_device *gmacdev)
{
	u32 data;
	struct device *dev = gmacdev->eth_device;

	/*GmacConfig*/
	data = synopGMACReadReg((unsigned long *)gmacdev->MacBase, GmacConfig);
	mac_dbg(dev, "0xFD160000 = 0x%08X\n", data);

	if (data & (u32)GmacSelectMii) {
		if (data & (u32)GmacFESpeed100)
			mac_dbg(dev, "[GMAC] speed 100\n");
		else
			mac_dbg(dev, "[GMAC] speed 10\n");
	} else {
		mac_dbg(dev, "[GMAC] speed 1,000\n");
	}

	if (data & (u32)GmacFullDuplex)
		mac_dbg(dev, "[GMAC] FULL\n");
	else
		mac_dbg(dev, "[GMAC] Half\n");
}

