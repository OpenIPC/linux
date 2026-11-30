/**\file
 *  To distinguish different manufacture
 * \internal
 * ----------------------------REVISION HISTORY-----------------------------
 * NVT			15/Apr/2007			Created
 */

#include <linux/kernel.h>
#include <linux/module.h>
/*#include <mach/clk.h>*/

#include "synopGMAC_Host.h"
#include "synopGMAC_plat.h"
#include "synopGMAC_network_interface.h"
#include "synopGMAC_Dev.h"
#include "m_internal_Phy.h"
#include "nvt_trim.h"
#include "nvt_phy.h"

static void trim_work_fn(struct work_struct *work);
static DECLARE_WORK(trim_work, trim_work_fn);

struct timer_list NVT_Phy_InitTimer;
u32 NVT_Phy_Init_Done = 1;


u32 ioremap_read(u32 address)
{
	u32 *remap_address;
	u32 value;

	remap_address = ioremap(address, 0x4);

	if (remap_address == NULL)
		return -1;

	value = readl(remap_address);
	iounmap(remap_address);

	return value;
}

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

	data = 0;
	synopGMAC_write_phy_reg(
		(unsigned long *)gmacdev->MacBase,
		gmacdev->PhyBase,
		0x1a,
		data);
}

s32  synopGMAC_nvt_phy_disable_isolate(struct synop_device *gmacdev)
{
	u16 data;
	s32 status = -ESYNOPGMACNOERR;

	synopGMAC_read_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_CONTROL_REG, &data);

	data = data & (~(u16)0x0040);
	status = synopGMAC_write_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_CONTROL_REG, data);

	if (status)
		return status;
	else
		return -ESYNOPGMACNOERR;
}

s32  synopGMAC_nvt_phy_power_down(struct synop_device *gmacdev)
{
	u16 data;
	s32 status = -ESYNOPGMACNOERR;

	synopGMAC_read_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_CONTROL_REG, &data);

	data |= 0x0800;
	status = synopGMAC_write_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_CONTROL_REG, data);

	if (status)
		return status;
	else
		return -ESYNOPGMACNOERR;
}

s32  synopGMAC_nvt_phy_power_on(struct synop_device *gmacdev)
{
	u16 data;
	s32 status = -ESYNOPGMACNOERR;

	synopGMAC_read_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_CONTROL_REG, &data);

	data = data & (~(u16)0x0800);
	status = synopGMAC_write_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_CONTROL_REG, data);

	if (status)
		return status;
	else
		return -ESYNOPGMACNOERR;
}

void  synopGMAC_nvt_phy_reset_RX_statemach(struct synop_device *gmacdev)
{
	u16 data;

	synopGMAC_read_phy_reg((unsigned long *)gmacdev->MacBase,
		gmacdev->PhyBase, 0x10, &data);

	data |= 0x0008;

	synopGMAC_write_phy_reg((unsigned long *)gmacdev->MacBase,
		gmacdev->PhyBase, 0x10, data);

	data = data & (~(u16)0x0008);

	synopGMAC_write_phy_reg((unsigned long *)gmacdev->MacBase,
		gmacdev->PhyBase, 0x10, data);
}

u16  synopGMAC_get_nvt_phy_link_trigger_level(struct synop_device *gmacdev)
{
	u16 data;

	data = 0;
	synopGMAC_read_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_EXT_ADDR_CBL_DIAG, &data);
	return data;
}

void  synopGMAC_set_nvt_phy_link_trigger_level(struct synop_device *gmacdev)
{
	u16 data;

	data = 0;
	/* Fine-tune (trigger/zero crossing) level for link state detection. */
	synopGMAC_read_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_EXT_ADDR_CBL_DIAG, &data);
	data |= 0x0080;         /* trigger level */

	synopGMAC_write_phy_reg(
		(unsigned long *)gmacdev->MacBase, gmacdev->PhyBase,
		PHY_EXT_ADDR_CBL_DIAG, data);
}

void  nvt_internal_PHY_inverse_clock(struct synop_device *gmacdev)
{
	unsigned long flags;

#ifdef USE_DEVICE_TREE
	u32 value;
	/* Set MII clock enable */
	ioremap_AND_value(0xFD1300B0, (u32)(~(0x00000040)));

	/* MII TX(22) RX(23). */
	raw_spin_lock_irqsave(&clock_gen_lock, flags);

	value = readl(gmacdev->ClockCtrlReg);
	value |= 0x00C00000;
	writel(value, gmacdev->ClockCtrlReg);

	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);

#else
	u32 *clock_ctrl;
	/* Set MII clock enable. */
	ioremap_AND_value(0xFD1300B0, (u32)(~(0x00000040)));

	/* MII TX(22) RX(23). */
	clock_ctrl = ioremap(MAC_CLOCK_INVERSE_ADDR, 0x4);

	raw_spin_lock_irqsave(&clock_gen_lock, flags);
	*clock_ctrl |= 0x00C00000;
	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);

	iounmap(clock_ctrl);
#endif
}

void nvt_internal_PHY_iounmap_all(void)
{
	/* original code */
}

int nvt_internal_PHY_ioremap_all(void)
{
	return -ESYNOPGMACNOERR;
}

int nvt_nternal_PHY_display_status(struct synop_device *gmacdev)
{
	s32 status = ESYNOPGMACNOERR;
	u16 data;

	status = synopGMAC_read_phy_reg(
				(unsigned long *)gmacdev->MacBase,
				gmacdev->PhyBase,
				PHY_CONTROL_REG,
				&data);
	if (status)
		return status;

	pr_crit("[NTKETHMAC] Auto-nego result = 0x%04x\n", data);

	if (data & Mii_Speed_100) {
		gmacdev->Speed = SPEED100;
		pr_crit("[NTKETHMAC] PHY 100M\n");
	} else {
		gmacdev->Speed = SPEED10;
		pr_crit("\033[1;31m[NTKETHMAC_ERROR] PHY 10M\033[0m\n");
	}

	if (data & Mii_Duplex) {
		gmacdev->DuplexMode = FULLDUPLEX;
		pr_crit("[NTKETHMAC] PHY FULLDUPLEX\n");
	} else {
		gmacdev->DuplexMode = HALFDUPLEX;
		pr_crit(
			"\033[1;31m[NTKETHMAC_ERROR] PHY HALFDUPLEX\033[0m\n");
	}

	status = synopGMAC_read_phy_reg((unsigned long *)gmacdev->MacBase,
					gmacdev->PhyBase,
				0x4,
				&data);

	pr_crit("[NTKETHMAC] PHY reg 0x4 data = 0x%04x\n", data);
	status = synopGMAC_read_phy_reg((unsigned long *)gmacdev->MacBase,
					gmacdev->PhyBase,
				0x5,
				&data);

	pr_crit("[NTKETHMAC] PHY reg 0x5 data = 0x%04x\n", data);
	status = synopGMAC_read_phy_reg(
				(unsigned long *)gmacdev->MacBase,
				gmacdev->PhyBase,
				0x6,
				&data);

	pr_crit("[NTKETHMAC] PHY reg 0x6 data = 0x%04x\n", data);

	pr_crit("[NTKETHMAC] : Set PHY into rising edge output\n");

	return status;
}

/*	Comment:
 *	internal PHY reset
 */
void nvt_internal_PHY_reset(struct synop_device *gmacdev)
{
	nvt_phy_reset(gmacdev);
}

static void nvt_internal_PHY_reset_inner(struct synop_device *gmacdev)
{
	nvt_phy_reset(gmacdev);
}

static void trim_work_fn(struct work_struct *work)
{
	nvt_trim();
	NVT_Phy_Init_Done = 1;
	pr_crit("[NTKETHMAC]: Reset Digital Phy is ok.\n");
}

static void nvt_Phy_InitTimer_function(u32 notused)
{
	schedule_work(&trim_work);
}

void flush_trim_work(void)
{
	flush_work(&trim_work);
}

void SysPlat_Init_Ethernet_Phy(struct synop_device *gmacdev, int Init_boot)
{
#ifdef USE_DEVICE_TREE
	unsigned long value;
#else
	unsigned long *clock_ctrl;
#endif

	/*Set STBC Key.*/
	ioremap_write(MAC_STBC_KEY_ADDR,	 0x72682);
	ioremap_write(MAC_STBC_KEY_ADDR,	 0x28627);
	ioremap_write(MAC_STBC_KEY_SET_ADDR, 0x1);

	/*Switch MAC controlling to ARM.*/
	ioremap_OR_value(MAC_STBC_CTRL_SWITCH_ADDR, 0x00000100);

	/*Switch MAC clock from AHB.*/
	ioremap_OR_value(MAC_CLK_SRC_SWITCH_ADDR, 0x0000000C);

#ifdef USE_DEVICE_TREE

	#ifndef CONFIG_NVT_INTERNAL_PHY
	/*Select RMII mode.*/
	value = readl(gmacdev->RmiiModeCtrlReg);
	value |= 0x80000000;
	writel(value, gmacdev->RmiiModeCtrlReg);
	#endif

	/*Set GPIO Pin Mux.*/
	#ifdef MAC_RMII_CLK_PHY_TO_MAC
	value = readl(gmacdev->RxPadinReg);
	value &= (u32)(~(0x02000000));
	writel(value, gmacdev->RxPadinReg);

	value |= 0x74000000;
	writel(value, gmacdev->RxPadinReg);

	#else
	/**
	* RxPadinReg BF0[25] is both
	* gpio function select and rmii clock direction
	* If pad-in, should be 0 and use GPIO mode
	* If pad-out, should be 1 and use function mode
	*/
	value = readl(gmacdev->RxPadinReg);
	#ifndef CONFIG_NVT_INTERNAL_PHY
	value |= 0x72000000;
	#else
	value |= 0x70000000;
	#endif
	writel(value, gmacdev->RxPadinReg);
	#endif

	/* Clock inverse */
	#ifdef CONFIG_NVT_INTERNAL_PHY
	nvt_internal_PHY_inverse_clock(gmacdev);
	#else
	/*RMII - MAC to Phy.*/
	raw_spin_lock_irqsave(&clock_gen_lock, flags);
	value = readl(gmacdev->ClockCtrlReg);
	value |= 0x00002000;

	writel(value, gmacdev->ClockCtrlReg);

	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);
	#endif

#else	/*Not define USE_DEVICE_TREE.*/

	/*Set GPIO Pin Mux.*/
	#ifdef MAC_RMII_CLK_PHY_TO_MAC
	ioremap_AND_value(MAC_CLOCK_GPIO_ADDR, (u32)(~(0x02000000)));
	ioremap_OR_value(MAC_CLOCK_GPIO_ADDR, 0x74000000);
	#else
	ioremap_OR_value(MAC_CLOCK_GPIO_ADDR, 0x72000000);
	#endif

	/* Clock inverse */
	#ifdef CONFIG_NVT_INTERNAL_PHY
	nvt_internal_PHY_inverse_clock(gmacdev);
	#else
	/*RMII - MAC to Phy.*/
	clock_ctrl = ioremap(MAC_CLOCK_INVERSE_ADDR, 0x4);
	raw_spin_lock_irqsave(&clock_gen_lock, flags);
	*clock_ctrl |= 0x00002000;
	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);
	iounmap(clock_ctrl);

	#endif

#endif		/*USE_DEVICE_TREE.*/

	/* Release AXI and AHB RESET of MAC */
	ioremap_AND_value(MAC_AXI_CLK_RESET, (u32)(~(0x20000000)));
	mdelay(10);

	/* Set spread spectrum */
	ioremap_write(0xFD0200BC, 0x00000001);
	ioremap_write(0xFD6702A4, 0x0000004A);
	ioremap_write(0xFD6702B4, 0x00000096);
	ioremap_write(0xFD6702B8, 0x00000009);

	nvt_internal_PHY_reset_inner(gmacdev);

	if (Init_boot) {
		NVT_Phy_Init_Done = 0;

		/*call by Init.*/
		init_timer(&NVT_Phy_InitTimer);
		NVT_Phy_InitTimer.function = (void *)nvt_Phy_InitTimer_function;
		NVT_Phy_InitTimer.expires = jiffies + (HZ * 5 / 2);
		add_timer(&NVT_Phy_InitTimer);
	} else {
		/*call by resume (multi-thread environment).*/
		msleep(1200);
	}

	pr_crit("[NTKETHMAC]: NVT Internal Phy is Init.\n");
}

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

