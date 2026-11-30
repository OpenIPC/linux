#ifndef NVT_MAC_PHY_H
#define NVT_MAC_PHY_H

/*USE_DEVICE_TREE*/
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/phy.h>
#include <linux/mdio.h>

/*
 * Debug Zone
 */
#define IAMHERE_BLUE "\033[1;34mNVT_PHY\033[0m"
#define IAMHERE_RED "\033[1;31mNVT_PHY\033[0m"
#define IAMHERE_YELLOW "\033[1;33mNVT_PHY\033[0m"


/*
 * Version Infomation.
 */
//#define NDP_MAC_PHY_VER		"001 - Initial"
#define NDP_MAC_PHY_VER		"002 - suit for 4.9"

/*	Comment
 *	SynopGMAC can support up to 32 phys
 */
enum GMACPhyBase {
	PHY0  = 0, /*The device can support 32 phys, but we use first phy only*/
	PHY1  = 1,
	PHY2  = 2,
	PHY3  = 3,
	PHY31 = 31,
};

/*	Comment
 *	Name and default base of PHY
 *	[ToDo] destory constant value / defination
 */
//#ifdef CONFIG_NVT_INTERNAL_PHY
#define DEFAULT_PHY_BASE 0x1		/*NVT Phy address*/
//#endif

/*
 * PHY Defineation
 */
#define NVT_PHY_ID_MII_REG2_REG3	(0x1)

int ndp_phy_probe(struct platform_device *pdev);
int ndp_phy_init(struct synop_device *gmacdev);
struct ethtool_ops *nvt_get_ethtool_ops(void);
void nvt_dump_phy(struct synop_device *gmacdev);
void nvt_gmac_dump(struct synop_device *gmacdev);

#endif
