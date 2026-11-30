/**\file
 *  To distinguish different manufacture
 * \internal
 * ----------------------------REVISION HISTORY-----------------------------
 * NVT			15/Apr/2007			Created
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/cpe.h>
#include <linux/cpe_trim.h>
/* #include <mach/clk.h> */

#include "synopGMAC_Host.h"
#include "synopGMAC_plat.h"
#include "synopGMAC_network_interface.h"
#include "synopGMAC_Dev.h"
#include "m_internal_Phy.h"
extern raw_spinlock_t clock_gen_lock;
struct timer_list NVT_Phy_InitTimer, NVT_Phy_InitTimer2;

u32 NVT_Phy_Init_Done = 1;
u32 NVT_Phy_Init_STR  = 1;


u32 ioremap_read(u32 address)
{
	u32 *remap_address;
	u32 value;

	remap_address = ioremap(address, 0x4);

	if(remap_address == NULL){
		return -1;
	}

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
	value = ioremap_read(0xFD130018);
	value |= 0x00000002;
	ioremap_write(0xFD130018, value);
}

void  synopGMAC_set_nvt_phy_mii(synopGMACdevice * gmacdev)
{
	u16 data;

	data = 0;
	synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase, 0x1a, data);
	return;
}

s32  synopGMAC_nvt_phy_disable_isolate(synopGMACdevice * gmacdev)
{
	u16 data;
	s32 status = -ESYNOPGMACNOERR;

	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase, PHY_CONTROL_REG, &data);

	data = data & (~(u16)0x0040);
	status = synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_CONTROL_REG, data);

	if (status)
		return status;
	else
		return -ESYNOPGMACNOERR;
}

s32  synopGMAC_nvt_phy_power_down(synopGMACdevice * gmacdev)
{
	u16 data;
	s32 status = -ESYNOPGMACNOERR;

	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase, PHY_CONTROL_REG, &data);

	data |= 0x0800;
	status = synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_CONTROL_REG, data);

	if (status)
		return status;
	else
		return -ESYNOPGMACNOERR;
}

s32  synopGMAC_nvt_phy_power_on(synopGMACdevice * gmacdev)
{
	u16 data;
	s32 status = -ESYNOPGMACNOERR;

	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase, PHY_CONTROL_REG, &data);

	data = data & (~(u16)0x0800);
	status = synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_CONTROL_REG, data);

	if (status)
		return status;
	else
		return -ESYNOPGMACNOERR;
}

void  synopGMAC_nvt_phy_reset_RX_statemach(synopGMACdevice * gmacdev)
{
	u16 data;
	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase, 0x10, &data);
	data |= 0x0008;
	synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,0x10, data);
	data = data & (~(u16)0x0008);
	synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,0x10, data);
}

u16  synopGMAC_get_nvt_phy_link_trigger_level(synopGMACdevice * gmacdev)
{	u16 data;
	data = 0;

	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_EXT_ADDR_CBL_DIAG, &data);
	return data;
}

void  synopGMAC_set_nvt_phy_link_trigger_level(synopGMACdevice * gmacdev)
{
	u16 data;

	data = 0;
	//+++ HCK, Fine-tune (trigger/zero crossing) level for link state detection.
	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_EXT_ADDR_CBL_DIAG, &data);
	data |= 0x0080;
	synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_EXT_ADDR_CBL_DIAG, data);
}


void  nvt_internal_PHY_inverse_clock(synopGMACdevice * gmacdev){

#ifdef USE_DEVICE_TREE

#if defined(CONFIG_ARCH_NVT72563)
	/* Set MII clock enable. */
	ioremap_AND_value(0xFD1300B0, (u32)(~(0x00000040)));

#else
	u32 value;
	unsigned long flags;

	// Set MII clock enable
	ioremap_AND_value(0xFD1300B0, (u32)(~(0x00000040)));

	// MII TX(22) RX(23).
	raw_spin_lock_irqsave(&clock_gen_lock, flags);

	value = readl(gmacdev->clock_ctrl_reg);
	value |= 0x00C00000;
	writel(value, gmacdev->clock_ctrl_reg);

	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);
#endif

#else
	u32 *clock_ctrl;
	unsigned long flags;

	// Set MII clock enable.
	ioremap_AND_value(0xFD1300B0, (u32)(~(0x00000040)));

	// MII TX(22) RX(23).
	clock_ctrl = ioremap(MAC_CLOCK_INVERSE_ADDR, 0x4);

	raw_spin_lock_irqsave(&clock_gen_lock, flags);
	*clock_ctrl |= 0x00C00000;
	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);

	iounmap(clock_ctrl);
#endif

}


void nvt_internal_PHY_iounmap_all(void){

	//original code
}

int nvt_internal_PHY_ioremap_all(void){

	return ESYNOPGMACNOERR;
}


int nvt_nternal_PHY_display_status(synopGMACdevice * gmacdev){
	s32 status = ESYNOPGMACNOERR;
	u16 data;

	status = synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,PHY_CONTROL_REG, &data);
	if(status)	
		return status;
	printk(KERN_CRIT "[NTKETHMAC] Auto-nego result = 0x%04x\n",data);
	if ( data & Mii_Speed_100 ){
		gmacdev->Speed = SPEED100;
		printk(KERN_CRIT "[NTKETHMAC] PHY 100M\n");
	}else{
		gmacdev->Speed = SPEED10;
		printk(KERN_CRIT "\033[1;31m[NTKETHMAC_ERROR] PHY 10M\033[0m\n");
	}

	if ( data & Mii_Duplex ){
		gmacdev->DuplexMode = FULLDUPLEX;
		printk(KERN_CRIT "[NTKETHMAC] PHY FULLDUPLEX\n");
	}else{
		gmacdev->DuplexMode = HALFDUPLEX;
		printk(KERN_CRIT "\033[1;31m[NTKETHMAC_ERROR] PHY HALFDUPLEX\033[0m\n");
	}

	status = synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,0x4, &data);
	printk(KERN_CRIT "[NTKETHMAC] PHY reg 0x4 data = 0x%04x\n",data);
	status = synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,0x5, &data);
	printk(KERN_CRIT "[NTKETHMAC] PHY reg 0x5 data = 0x%04x\n",data);
	status = synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,gmacdev->PhyBase,0x6, &data);
	printk(KERN_CRIT "[NTKETHMAC] PHY reg 0x6 data = 0x%04x\n",data);

	printk(KERN_CRIT "[NTKETHMAC] : Set PHY into rising edge output\n");		

	return status;
}

/*
 *	internal PHY reset
 */
void nvt_internal_PHY_reset(synopGMACdevice * gmacdev){
	u16 data;
	u32 value;

	/* Global Reset Digital Phy (EQ reset included). */
	value = ioremap_read(0xFD130000);
	value |= 0x2;
	ioremap_write(0xFD130000, value);

	//+++ Setting of Analog Phy.
	ioremap_OR_value(0xFD13009C, 0x00000001);	// Power down - ADC.
	mdelay(10);

	ioremap_OR_value(0xFD1302E0, 0x00000010);	// Power down - DAC.
	ioremap_OR_value(0xFD1302C0, 0x00000003);	// Power down - LDRV (Line driver) 1/0.
	mdelay(10);

	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,  gmacdev->PhyBase, PHY_CONTROL_REG, &data);
	data |= Mii_reset;
	synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase, gmacdev->PhyBase, PHY_CONTROL_REG, data);

	/* Power on RX ATT Power */
	ioremap_OR_value(0xFD1300CC, 0x00000001);
	ioremap_AND_value(0xFD13008C, (u32)(~(0x00000001)));

	/* Power on 100M Base RX Power (PGA) */
	ioremap_OR_value(0xFD1300D8, 0x00000001);
	ioremap_AND_value(0xFD130098, (u32)(~(0x00000001)));

	/* Power on 10M Base RX Power */
	ioremap_OR_value(0xFD1300D0, 0x00000001);
	ioremap_AND_value(0xFD130090, (u32)(~(0x00000001)));

	/* Set 2.5V LDO */
	ioremap_write(0xFD1300C4, 0xF);
	ioremap_OR_value(0xFD130084, 0x0000000C);

	/* Power on ADC Power */
	ioremap_OR_value(0xFD1300DC, 0x00000001);
	ioremap_AND_value(0xFD13009C, (u32)(~(0x00000001)));
	mdelay(10);

	/* Power on DAC and LDRV (Line driver) 1/0. */
	ioremap_OR_value(0xFD1302E8, 0x00000007);
	ioremap_AND_value(0xFD1302E0, (u32)(~(0x00000010)));
	ioremap_AND_value(0xFD1302C0, (u32)(~(0x00000003)));
	//--- Setting of Analog Phy.

	ioremap_write(0xFD130000, 0x0);

	mdelay(1200);

	synopGMAC_set_nvt_phy_mii(gmacdev);
	synopGMAC_set_nvt_phy_link_trigger_level(gmacdev);
}

static void nvt_Phy_InitTimer_function(u32 notused)
{
	NVT_Phy_Init_Done = 1;
	printk(KERN_CRIT "[NTKETHMAC]: Reset Digital Phy is ok.\n");
}

static void nvt_Phy_Resume_function(u32 notused)
{
	NVT_Phy_Init_STR = 1;
	pr_crit("[NTKETHMAC]: Phy_Reset after Resume is ok.\n");
}

void SysPlat_Init_Ethernet_Phy(synopGMACdevice * gmacdev, int Init_boot)
{
	u16 data;
	u32 recal;
	s32 trim, chip_id;

#ifdef USE_DEVICE_TREE
	u32 value;
#else
	u32 *clock_ctrl;
#endif

	u32 k = 0, match = 0;
	u32 accept_resistance_num;
	u32 accept_resistance[] = {
		0x1, 0x3, 0x7, 0xf, 0x1f, 0x3f, 0x7f, 0xff };

	chip_id = ioremap_read(0xFD020100) & 0x0FFF;

	pr_crit("[NTKETHMAC]: Init Phy [Start].\n");

	// Set STBC Key.
	ioremap_write(MAC_STBC_KEY_ADDR,	 0x72682);
	ioremap_write(MAC_STBC_KEY_ADDR,	 0x28627);
	ioremap_write(MAC_STBC_KEY_SET_ADDR, 0x1);

	/* Disable CP_CLK (MPLL) 50MHz. */
	ioremap_AND_value(0xFC040904, (u32)(~(0x00020000)));

	// Switch MAC controlling to ARM.
	ioremap_OR_value(MAC_STBC_CTRL_SWITCH_ADDR, 0x00000100);

	// Switch MAC clock from AHB.
	ioremap_OR_value(MAC_CLK_SRC_SWITCH_ADDR, 0x0000000C);


#ifdef USE_DEVICE_TREE

	#ifndef CONFIG_NVT_INTERNAL_PHY
	// Select RMII mode.
	value = readl(gmacdev->RmiiModeCtrlReg);
	value |= 0x80000000;
	writel(value, gmacdev->RmiiModeCtrlReg);
	#endif

	// Set GPIO Pin Mux.
	#ifdef MAC_RMII_CLK_PHY_TO_MAC
	value = readl(gmacdev->rx_padin_reg);
	value &= (u32)(~(0x02000000));
	writel(value, gmacdev->rx_padin_reg);

	value |= 0x74000000;
	writel(value, gmacdev->rx_padin_reg);

	#else
	value = readl(gmacdev->rx_padin_reg);
	value |= 0x62000000;
	writel(value, gmacdev->rx_padin_reg);
	#endif


	/* Clock inverse */
	#ifdef CONFIG_NVT_INTERNAL_PHY
	nvt_internal_PHY_inverse_clock(gmacdev);
	#else
	// RMII - MAC to Phy.
	raw_spin_lock_irqsave(&clock_gen_lock, flags);
	value = readl(gmacdev->clock_ctrl_reg);
	value |= 0x00002000;

	writel(value, gmacdev->clock_ctrl_reg);

	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);
	#endif

#else	// Not define USE_DEVICE_TREE.

	#ifdef CONFIG_MACH_NT14M
	ioremap_OR_value(MAC_STBC_RMII_GPIO_SEL_ADDR, 0x00000003);
	ioremap_AND_value(MAC_STBC_RMII_GPIO_CTRL_ADDR_1, (u32)(~(0x0480D000)));
	ioremap_AND_value(MAC_STBC_RMII_GPIO_CTRL_ADDR_2, (u32)(~(0x00003C00)));
	#endif

	// Set GPIO Pin Mux.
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
	// RMII - MAC to Phy.
	clock_ctrl = ioremap(MAC_CLOCK_INVERSE_ADDR, 0x4);
	raw_spin_lock_irqsave(&clock_gen_lock, flags);
	*clock_ctrl |= 0x00002000;
	raw_spin_unlock_irqrestore(&clock_gen_lock, flags);
	iounmap(clock_ctrl);

	#endif

#endif		// USE_DEVICE_TREE.


	/* Release AXI and AHB RESET of MAC */
	ioremap_AND_value(MAC_AXI_CLK_RESET, (u32)(~(0x20000000)));
	mdelay(10);

	/* Set spread spectrum */
	ioremap_write(0xFD0200BC, 0x00000001);
	ioremap_write(0xFD6702A4, 0x0000004A);
	ioremap_write(0xFD6702B4, 0x00000096);
	ioremap_write(0xFD6702B8, 0x00000009);

	/* Global Reset Digital Phy (EQ reset included). */
	value = ioremap_read(0xFD130000);
	value |= 0x2;
	ioremap_write(0xFD130000, value);

	//+++ Setting of Analog Phy.
	ioremap_OR_value(0xFD13009C, 0x00000001);	// Power down - ADC.
	msleep(10);

	ioremap_OR_value(0xFD1302E0, 0x00000010);	// Power down - DAC.
	ioremap_OR_value(0xFD1302C0, 0x00000003);	// Power down - LDRV (Line driver) 1/0.
	msleep(10);

	synopGMAC_read_phy_reg((u32 *)gmacdev->MacBase,  gmacdev->PhyBase, PHY_CONTROL_REG, &data);
	data |= Mii_reset;
	synopGMAC_write_phy_reg((u32 *)gmacdev->MacBase, gmacdev->PhyBase, PHY_CONTROL_REG, data);

	/*Power up PHY because STR may turn-off PHY power*/
	ioremap_OR_value(0xFD1300F8, 0x000000E0);	// Power on - LDO
	msleep(10);

	ioremap_OR_value(0xFD1300C8, 0x00000001);	// Power on - PLL0
	ioremap_OR_value(0xFD130088, 0x00000001);
	msleep(1);

	ioremap_OR_value(0xFD1300C4, 0x00000010);	// Power on - PLL1
	ioremap_OR_value(0xFD130084, 0x00000010);
	msleep(1);

	/* Power on RX ATT Power */
	ioremap_OR_value(0xFD1300CC, 0x00000001);
	ioremap_AND_value(0xFD13008C, (u32)(~(0x00000001)));

	/* Power on 100M Base RX Power (PGA) */
	ioremap_OR_value(0xFD1300D8, 0x00000001);
	ioremap_AND_value(0xFD130098, (u32)(~(0x00000001)));

	/* Power on 10M Base RX Power */
	ioremap_OR_value(0xFD1300D0, 0x00000001);
	ioremap_AND_value(0xFD130090, (u32)(~(0x00000001)));

	/* Set 2.5V LDO */
	ioremap_write(0xFD1300C4, 0xF);
	if (chip_id == 0x670 || chip_id == 0x563 ||
	    chip_id == 0x171 || chip_id == 0x172)
		ioremap_OR_value(0xFD130084, 0x00000008);
	else
		ioremap_OR_value(0xFD130084, 0x0000000C);

	/* Power on ADC Power */
	ioremap_OR_value(0xFD1300DC, 0x00000001);
	ioremap_AND_value(0xFD13009C, (u32)(~(0x00000001)));
	msleep(10);

	/* ADC common mode Voltage setting. */
	ioremap_write(0xFD130104, 0xEC);

	/* Power on DAC and LDRV (Line driver) 1/0. */
	ioremap_OR_value(0xFD1302E8, 0x00000007);
	ioremap_AND_value(0xFD1302E0, (u32)(~(0x00000010)));
	ioremap_AND_value(0xFD1302C0, (u32)(~(0x00000003)));
	//--- Setting of Analog Phy.

	if (chip_id == 0x171 || chip_id == 0x172) {
		/* Auto-MDIX */
		ioremap_write(0xFD130288, 0x01);
		ioremap_write(0xFD130284, 0xDB);
	}

	ioremap_write(0xFD130000, 0x0);

	trim = ntcpe_read_trimdata(EN_CPE_TRIMDATA_TYPE_ETH_RESISTANCE);

	accept_resistance_num = sizeof(accept_resistance) / sizeof(u32);
	for (k = 0; k < accept_resistance_num; k++) {
		if (trim == accept_resistance[k]) {
			match = 1;
			break;
		}
	}

	if (!match) {
		pr_crit("[NTKETHMAC]: Trim_R Fail, value= 0x%X\n", trim);
	}

	if (trim > 0) {
		ioremap_write(0xFD1302C0, 0x4);

		ioremap_write(0xFD1302CC, (u32)trim);
		ioremap_write(0xFD1302D0, (u32)(trim >> 1));

		pr_crit("[NTKETHMAC]: Trim resistance - 02CC[%x] - 02D0[%x]\n",
				ioremap_read(0xFD1302CC),
				ioremap_read(0xFD1302D0));
	} else {
		ioremap_write(0xFD1302C0, 0x0);

		/* Re-Cal process. */
		ioremap_write(0xFD1302E4, 0x1);

		for (recal = 0; recal < 10; recal++)
		{
			udelay(3);

			if (ioremap_read(0xFD1302E4) != 0x0) {
				/* Re-Calibrate fail. */
				ioremap_write(0xFD1302E4, 0x0);
				ioremap_write(0xFD1302E4, 0x1);
				pr_crit("[NTKETHMAC]: Re-Cal = %d\n", recal);
			} else {
				break;
			}
		}

		usleep_range(1 * 1000, 2 * 1000);
		pr_crit("[NTKETHMAC]: Re-Cal 02CC[%x] - 02D0[%x]\n",
				ioremap_read(0xFD1302CC),
				ioremap_read(0xFD1302D0));
	}


	ioremap_write(0xFD130080, 0x68);	// increase current (global)
	ioremap_write(0xFD1302D4, 0x27);	// TX swing

	/* Tx/Rx line driver current. */
	if (chip_id == 0x171) {
		ioremap_write(0xFD1302C4, 0xFF);
		ioremap_write(0xFD1302C8, 0xFF);
	} else if (chip_id == 0x563) {
		ioremap_write(0xFD1302C4, 0x00);
		ioremap_write(0xFD1302C8, 0x00);
	} else {
		ioremap_write(0xFD1302C4, 0x88);
		ioremap_write(0xFD1302C8, 0x88);
	}

	if (chip_id == 0x563 || chip_id == 0x171 || chip_id == 0x172) {
		/* Idle-pulse level enable[7] and DAC_LEVEL[5:0] */
		ioremap_write(0xFD1302FC, 0xB8);
	}

	// Trimming Tx swing.
	trim = ntcpe_read_trimdata(EN_CPE_TRIMDATA_TYPE_ETH_CURRENT);

	if (trim < 0x1B || trim > 0x35) {
		pr_crit("[NTKETHMAC]: Trim_C Fail, value= 0x%X\n", trim);
	}

	if (trim > 0) {
		ioremap_write(0xFD1302D4, (u32)trim);
		pr_crit("[NTKETHMAC]: Trim current = 0x%X\n",
				ioremap_read(0xFD1302D4));
	}


	if (Init_boot)
	{
		NVT_Phy_Init_Done = 0;

		// call by Init.
		init_timer(&NVT_Phy_InitTimer);
		NVT_Phy_InitTimer.function = (void *)nvt_Phy_InitTimer_function;
		NVT_Phy_InitTimer.expires = jiffies + (HZ*5/2);
		add_timer(&NVT_Phy_InitTimer);
	}
	else
	{
		/* call by resume */
		init_timer(&NVT_Phy_InitTimer2);
		NVT_Phy_InitTimer2.function = (void *)nvt_Phy_Resume_function;
		NVT_Phy_InitTimer2.expires = jiffies + (HZ * 5 / 2);
		add_timer(&NVT_Phy_InitTimer2);
	}

	synopGMAC_set_nvt_phy_mii(gmacdev);
	synopGMAC_set_nvt_phy_link_trigger_level(gmacdev);

	printk(KERN_CRIT "[NTKETHMAC]: NVT Internal Phy is Init.\n");
}

#ifdef CONFIG_NVT_ETH_PHY_POWER_DOWN
void nvt_internal_PHY_power_done(void){
	ioremap_OR_value(0xFD1302E8, 0x00000007);
	ioremap_OR_value(0xFD1302C0, 0x00000003);
	ioremap_OR_value(0xFD1302E0, 0x00000010);
	ioremap_OR_value(0xFD130000, 0x00000001);
	ioremap_OR_value(0xFD1300C4, 0x00000010);
	ioremap_AND_value(0xFD130084, (u32)(~(0x00000010)));
	ioremap_OR_value(0xFD1300C8, 0x00000001);
	ioremap_AND_value(0xFD130088, (u32)(~(0x00000001)));
	ioremap_OR_value(0xFD1300DC, 0x00000001);
	ioremap_OR_value(0xFD13009C, 0x00000001);
	ioremap_AND_value(0xFD1300F8, (u32)(~(0x00000060)));

	ioremap_OR_value(0xFD1300D0, 0x00000001);
	ioremap_OR_value(0xFD130090, 0x00000001);
	ioremap_OR_value(0xFD1300D8, 0x00000001);
	ioremap_OR_value(0xFD130098, 0x00000001);
	ioremap_OR_value(0xFD1300CC, 0x00000001);
	ioremap_OR_value(0xFD13008C, 0x00000001);

	return;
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
