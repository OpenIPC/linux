/**\file
 *  To distinguish different manufacture
 * \internal
 * ----------------------------REVISION HISTORY-----------------------------
 * NVT			15/Apr/2007			Created
 */

#include <linux/kernel.h>
#include <linux/module.h>
/*#include <mach/clk.h>*/

#include "synopGMAC_network_interface.h"
#include "synopGMAC_Dev.h"
#include "m_internal_Phy.h"
#include "nvt_trim.h"
#include "nvt_phy.h"
#include "synopGMAC_debug.h"

#ifdef CONFIG_NVT_INTERNAL_PHY
void synopGMAC_eq_reset_function(u32 notused)
{
	u32 value;

	value = ioremap_read(0xFD130018);
	value &= (u32)(~(0x00000002));
	ioremap_write(0xFD130018, value);
}

void synopGMAC_eq_set_function(void)
{
	u32 value;

	value =  ioremap_read(0xFD130018);
	value |= 0x00000002;
	ioremap_write(0xFD130018, value);
}

void  synopGMAC_set_nvt_phy_mii(struct synop_device *gmacdev)
{
	u16 data;
	int ret;

	data = 0;	/* CHECK: value 0x0 is suitable?!*/
	ret = phy_write(gmacdev->phydev, PHY_EXT_PHY_SPC_CTRL2, data);
	if (ret)
		mac_err(gmacdev->eth_device, "phy RW error %s\n", __FUNCTION__);
}

void  synopGMAC_set_nvt_phy_link_trigger_level(struct synop_device *gmacdev)
{
	u16 data;
	int ret;

	/* Fine-tune (trigger/zero crossing) level for link state detection. */
	data = phy_read(gmacdev->phydev, PHY_EXT_ADDR_CBL_DIAG);
	data |= 0x0080;         /* trigger level */
	ret = phy_write(gmacdev->phydev, PHY_EXT_ADDR_CBL_DIAG, data);
	if (ret)
		mac_err(gmacdev->eth_device, "phy RW error %s\n", __FUNCTION__);

	return;
}

void  nvt_internal_PHY_inverse_clock(struct synop_device *gmacdev)
{
	unsigned long flags;
	u32 value;

	/* Set MII clock enable */
	//after 673, useless
	//ioremap_AND_value(0xFD1300B0, (u32)(~(0x00000040)));

	/* MII TX(22) RX(23). */
	raw_spin_lock_irqsave(&clock_gen_lock, flags);

	/**
	 * [22]: MAC TX CLK inverse
	 *	0: disable
	 *	1: enable
	 * [23]: MAC RX CLK inverse
	 *	0: disable
	 *	1: enable
	 */

	value = readl(gmacdev->ClockCtrlReg);
	value |= 0x00C00000;
	writel(value, gmacdev->ClockCtrlReg);

	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);
}

void nvt_nternal_PHY_display_status(struct synop_device *gmacdev)
{
	u16 data;
	struct phy_device *phy = gmacdev->phydev;

	data = (u16)phy_read(phy, PHY_CONTROL_REG);

	pr_crit("[NTKETHMAC] BMCR = 0x%04x\n", data);

	/*nvt phy doesn't support 1000Mbps*/
	if (data & Mii_Speed_100) {
		gmacdev->Speed = SPEED100;
		pr_crit("[NTKETHMAC] PHY 100M\n");
	} else {
		gmacdev->Speed = SPEED10;
		mac_warn(gmacdev->eth_device, "Link in 10Mbps\n");
	}

	if (data & Mii_Duplex) {
		gmacdev->DuplexMode = FULLDUPLEX;
		pr_crit("[NTKETHMAC] PHY FULLDUPLEX\n");
	} else {
		gmacdev->DuplexMode = HALFDUPLEX;
		mac_warn(gmacdev->eth_device, "Link in Half\n");
	}

	return;
}

/*	Comment:
 *	internal PHY reset
 */
static void nvt_internal_PHY_reset_inner(void)
{
	nvt_phy_reset();
}


void SysPlat_nvt_Init_Ethernet_Phy(void)
{
	/* Clock inverse */
	//nvt_internal_PHY_inverse_clock(gmacdev);

	nvt_internal_PHY_reset_inner();
	nvt_trim();

	pr_crit("[NTKETHMAC]: NVT Internal Phy is Init.\n");
}
#endif

#ifdef CONFIG_NVT_ETH_PHY_POWER_DOWN
void nvt_internal_PHY_power_down(void)
{
	nvt_phy_power_down();
}

s32 nvt_internal_PHY_check_power_status(void){

	u32 value = 0;

	/*
		How to check phy power is ready?
		Now we use PHY register 0xFD130000, bit[1:0] should be 0
	*/
	value = ioremap_read(0xFD130000);
	if(value & 0x3)
		return 1;
	else
		return 0;
}
#endif

