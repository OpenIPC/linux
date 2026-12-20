/*
* mhal_sata_host_ahci.c- Sigmastar
*
* Copyright (c) [2019~2020] SigmaStar Technology.
*
*
* This software is licensed under the terms of the GNU General Public
* License version 2, as published by the Free Software Foundation, and
* may be copied, distributed, and modified under those terms.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License version 2 for more details.
*
*/

#include <linux/kernel.h>
#include <asm/io.h>
#include <linux/delay.h>
#include "ms_platform.h"
#include "ahci.h"
#include "mhal_sata_host.h"
#include "mhal_sata_host_ahci.h"
#include "mdrv_sata_host_ahci.h"

//#define USE_MIPSPLL

extern int g_hd_link[4];
extern unsigned int phy_setting;

extern struct _sstar_phy_adjust  phy_adj;

extern u32 u32_gen1_gen2_vpp[];
extern u32 u32_gen3_de_emphasis[];

#if 0
static void ss_sata_clk_enable(void)
{
    // Enable Clock, bank is chip dependent
    writew(0x000c, (volatile void *)SSTAR_RIU_BASE + (0x100b64 << 1)); // [0] gate
    // [1] clk invert
    // [4:2] 0:240M, 1:216M, [3:clk_miu]
}
#endif
#if 0
static void ss_sata_clk_disable(void)
{
    MHal_SATA_Clock_Config(SATA_MISC_0_ADDRESS_START, SATA_GHC_0_P0_ADDRESS_START, FALSE);
}
#endif

static u32 sstar_sata_wait_reg(u32 reg_addr, u32 mask, u32 val, unsigned long interval, unsigned long timeout)
{
    u32 temp;
    unsigned long timeout_vale = 0;

    temp = readl((void *)reg_addr);

    while((temp & mask) == val)
    {
        msleep(interval);
        timeout_vale += interval;
        if (timeout_vale > timeout)
            break;
        temp = readl((void *)reg_addr);
    }
    return temp;
}

int __ss_ahci_store_hd_link(void __iomem *mmio)
{
    const int counter = 5;
    int i = 0;
    int status = 0;
    int link = 0;

    int max = -1 , ret = 0;

    //printk("%s , mmio = 0x%p \n", __func__ , mmio  );

    for(i = 0 ; i < counter ; ++i)
    {
        // address = SATA_MAC + PORT0_CMD , ex: devmem 0x1F345118 32 0x00000000
        writel(0x00000000, (volatile void *)(mmio + PORT0_CMD));
        // address = SATA_MAC + PORT0_SCTL , ex: devmem 0x1F34512C 32 0x00000031
        writel(0x00000031, (volatile void *)(mmio + PORT0_SCTL));
        ndelay(1000);

        // devmem ( SATA_AHCI + offset PORT0_SCTL ) 32 0x00000030
        writel(0x00000030, (volatile void *)(mmio + PORT0_SCTL));
        msleep(500);
        // check hd link status
        status = readl((volatile void *)(mmio + PORT0_SSTS));

        if(((status & 0x00000100) == 0)||((status & 0x0F) != 0x03))
        {
            g_hd_link[0]++;
            continue;
        }

        link = (status & 0x0F0)>>4;
        if(link > 3)
        {
            g_hd_link[0]++;
            printk("%s , strange status\n", __func__);
        }
        else
        {
            g_hd_link[link]++;
        }
    }

    // check max link
    for(i = 0 ; i < 4 ; i++)
    {
        if(g_hd_link[i] > max)
            max = g_hd_link[i];
    }

    for(i = 0 ; i < 4 ; i++)
    {
        if(g_hd_link[i] == max)
            ret = i;
    }

    //printk("%s ,hd_link = %d\n", __func__ , ret);

    return ret;
}

void ss_sata_misc_init(void *mmio, int n_ports)
{
    void __iomem *port_base = mmio + 0x100;    //   1A3480<<1  = 346900
    void __iomem *misc_base = mmio -(0x5FA00<<1); //  143A00<<1  = 287400  , 1A3400-143A00 = 5FA00

    MHal_SATA_Clock_Config((u32)misc_base, (u32)port_base, TRUE);
}

void ss_sata_phy_init(void *mmio,int phy_mode, int n_ports)
{
    //u32 hba_base = (u32)mmio; //  1A3400<<1
    u32 port_base = (u32)(mmio + 0x100); //   1A3480<<1
    u32 GHC_PHY_ANA = 0x0;
    u16 u16Temp;

    if ((n_ports < 1) || (n_ports > 4))
        pr_err("ERROR: PORT num you set is WRONG!!!\n");

    if ((phy_mode < 0) || (phy_mode > 2))
    {
        pr_err("%s ERROR: phy_mode set to default!\n" , __func__ );
        phy_mode = 2;
    }

    if(port_base == SATA_GHC_0_P0_ADDRESS_START)
    {
        GHC_PHY_ANA = SATA_GHC_0_PHY_ANA;  //  0x143C00
    }

    //printk("sata phy init  A\n");
    //*** Bank 0x1524 h0003 => 0x0
    writew(0x00000,  (volatile void *)SSTAR_RIU_BASE + (REG_USB3_SATA_PHYA_REG_03 << 1));   // M6 new register

    //*** Bank 0x143C h0020 => 0x0100
    writew(0x0100,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_20 << 1));

    //*** bringup script setting , Bank 0x143C h0030 => 0x1018 , and need to apply efuse  SATA_RXPLL_ICTRL_CDR trim setting 
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_30 << 1));
    u16Temp = (u16Temp & ~0x7F) | 0x0018;
    u16Temp = u16Temp | 0x1000;
    writew(u16Temp,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_30 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_30 << 1));
    //printk("%s , after Bank 0x143C 0x30 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143C h0033 => 0x0500
    writew(0x0500,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_33 << 1));

    //*** Bank 0x143C h0060 => 0x0002
    writew(0x0002,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_TXPLL_DET_SW << 1));

    //*** Bank 0x143C h0070 => 0x0062
    writew(0x0062,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_70 << 1));

    //*** Bank 0x143C h003E => 0x8000
    writew(0x8000,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_REG_3E << 1));

#ifdef USE_MIPSPLL
    //*** Bank 0x1032 h0011 => enable bit11
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + ((0x103200 + (0x11<<1)) << 1));
    u16Temp |= 0x0800;
    printk("Bank 0x1032 0x11 = 0x%x\n", u16Temp);
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + ((0x103200 + (0x11<<1)) << 1));

    //*** Bank 0x143C h0004 => 0x0000
    writew(0x0000,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_CLK_PMALIVE_SEL << 1));
#else
    //*** Bank 0x143C h0004 => 0x0002
    writew(0x0002,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_CLK_PMALIVE_SEL << 1));
#endif

    //*** Bank 0x143C h0044 => set bit 0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_SYNTH_SLD << 1));
    u16Temp |= 0x1;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_SYNTH_SLD << 1));
    u16Temp &= ~0x1;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHY_SYNTH_SLD << 1));

    //*** Bank 0x143B h000A => 0x440A
    writew(0x440A,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));

    //*** Bank 0x143B h0026 => 0x1905
    writew(0x1905,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_26 << 1));

    //*** Bank 0x143B h003E => 0xB659
    writew(0xB659,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_3E << 1));

    //*** Bank 0x143B h0040 => 0xD819
    writew(0xD819,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));

    //*** Bank 0x143B h0061 => 0x4000
    writew(0x4000,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_61 << 1));

    //*** Bank 0x143B h0064 => 0x0044
    writew(0x0044,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_64 << 1));

    //  riu_w 0x143B 0x12 0x4200
    if(phy_setting == 0)
        writew(0x4200,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_12 << 1));
    else
        writew(phy_setting,  (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_12 << 1));

    //*** Bank 0x143B h0012 => bit4~3 = 0x03
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_12 << 1));
    // printk("%s , pre Bank 0x143B 0x12 = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x03<<4);
    u16Temp |= (0x3 << 4) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_12 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_12 << 1));
    //printk("%s , after Bank 0x143B 0x12 = 0x%X\n", __func__ , u16Temp);   

    //*** Bank 0x143C h0054 => bit 15 = 1
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_54 << 1));
    //  printk("%s , pre Bank 0x143C 0x54 = 0x%X\n", __func__ , u16Temp);
    u16Temp |= (0x1 << 15) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_54 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_54 << 1));
    //  printk("%s , after Bank 0x143C 0x54 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143C h0058 => bit 8 = 1
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_58 << 1));
    // printk("%s , pre Bank 0x143C 0x58 = 0x%X\n", __func__ , u16Temp);
    u16Temp |= (0x1 << 8) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_58 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_58 << 1));
    // printk("%s , after Bank 0x143C 0x58 = 0x%X\n", __func__ , u16Temp);


    //*** Bank 0x143C h0015 => bit 2 = 1
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_15 << 1));
     //printk("%s , pre Bank 0x143C 0x15 = 0x%X\n", __func__ , u16Temp);
    u16Temp |= (0x1 << 2) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_15 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_15 << 1));
     //printk("%s , after Bank 0x143C 0x15 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143C h0005 => 0x0001
    writew(phy_mode, (volatile void *)SSTAR_RIU_BASE + ((GHC_PHY_ANA + (0x5 << 1)) << 1));

}

// int ss_sata_init(void __iomem *mmio , int phy_mode, int port_num)
 int ss_sata_init(struct sstar_ahci_priv *priv , int phy_mode, int port_num)
{
    u32 i;
    u32 u32Temp = 0, hba_base = 0, port_base = 0, misc_base = 0;
    void  *mmio = priv->res_ahci_port0-0x100 ;

    priv->mmio = mmio;

    hba_base = (u32)mmio; //  1A3400<<1
    port_base = (u32)(mmio + 0x100); //  1A3480<<1 + 0x100
    misc_base = (u32)(mmio - (0x5FA00<<1)); //  143A00<<1  = 287400  , 1A3400-143A00 = 5FA00

    //printk( "%s , line = %d\n" , __func__ , __LINE__);
    //pr_info("[%s] , hba_base  =0x%X \n", __func__ , hba_base );   //  0xFD346800
    //pr_info("[%s] , port_base =0x%X \n", __func__ , port_base );   //  0xFD346900
    //pr_info("[%s] , misc_base =0x%X \n", __func__ , misc_base );   // 0xFD287400

    //printk("sstar sata HW settings start!!!\n");
    ss_sata_misc_init(mmio, port_num);
    ss_sata_phy_init(mmio, phy_mode,port_num);
    //printk( "%s , line = %d\n" , __func__ , __LINE__);

    // AHCI init
    writew(HOST_RESET, (volatile void *)hba_base + (HOST_CTL));

    u32Temp = sstar_sata_wait_reg(HOST_CTL + (u32)mmio, HOST_RESET, HOST_RESET, 1, 500);
    if (u32Temp & HOST_RESET)
    {
        printk("SATA host reset fail!\n");
        return -1;
    }

    // Turn on AHCI_EN
    u32Temp = readl((void *)HOST_CTL + (u32)hba_base);
    if (u32Temp & HOST_AHCI_EN)
    {
        MHal_SATA_Setup_Port_Implement((u32)misc_base, (u32)port_base, (u32)hba_base);
        goto SS_HOST_AHCI_EN_DONE;
    }

    // Try AHCI_EN Trurn on for a few time
    for (i = 0; i < 5; i++)
    {
        u32Temp |= HOST_AHCI_EN;
        writel(u32Temp, (void *)HOST_CTL + (u32)hba_base);
        u32Temp = readl((void *)HOST_CTL + (u32)hba_base);
        if (u32Temp & HOST_AHCI_EN)
            break;
        msleep(10);
    }

    MHal_SATA_Setup_Port_Implement((u32)misc_base, (u32)port_base, (u32)hba_base);

SS_HOST_AHCI_EN_DONE:
    printk("sstar sata HW settings done!!!\n");
    return 0;
}
//EXPORT_SYMBOL(ss_sata_init);

void ss_sata_applySetting(struct ahci_host_priv *hpriv)
{
    struct sstar_ahci_priv *priv = hpriv->plat_data;

    priv->bFirstOOB= 1;
    priv->hd_link = __ss_ahci_store_hd_link(priv->res_ahci_port0 - 0x100);
    ss_sata_applyRxEq(priv);
   // pr_info("[%s] , priv->res_ahci_port0 =0x%p \n", __func__ , priv->res_ahci_port0 );   // 0xfd346900
    //pr_info("[%s] , priv->res_ahci_misc  =0x%p \n", __func__ , priv->res_ahci_misc );     // 0xfd287400
}


void hal_sata_set_testGen(int gen)
{
    u16 u16Temp;

    //*** Bank 0x143B h002A => bit3_2
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2A << 1));
    //printk("%s , pre Bank 0x143B 0x2A = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x3 << 2);
    u16Temp |= (gen << 2) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2A << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2A << 1));
    //printk("%s , after Bank 0x143B 0x2A = 0x%X\n", __func__ , u16Temp);
}

void hal_sata_set_db_level(int db, int level)
{
    int offset40_11_6 = 0;
    int offset40_15_12 = 0;
    int offset41_1_0 = 0;
    int offset45_8_6 = 0;
    u16 u16Temp;

    if(db==DE_EMPHASIS_1p5_DB)
    {
        if(level == DE_EMPHASIS_LEVEL_0p4)
        {// 0.4
            offset40_11_6 = 0x13;  offset40_15_12 = 0x03;  offset41_1_0 = 0x0;  offset45_8_6 = 0x01;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p5)
        {// 0.5
            offset40_11_6 = 0x17;  offset40_15_12 = 0x04;  offset41_1_0 = 0x0;  offset45_8_6 = 0x02;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p6)
        {// 0.6
            offset40_11_6 = 0x1C;  offset40_15_12 = 0x05;  offset41_1_0 = 0x0;  offset45_8_6 = 0x03;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p7)
        {// 0.7
            offset40_11_6 = 0x20;  offset40_15_12 = 0x06;  offset41_1_0 = 0x0;  offset45_8_6 = 0x04;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p8)
        {// 0.8
            offset40_11_6 = 0x25;  offset40_15_12 = 0x07;  offset41_1_0 = 0x0;  offset45_8_6 = 0x05;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p9)
        {// 0.9
            offset40_11_6 = 0x29;  offset40_15_12 = 0x08;  offset41_1_0 = 0x0;  offset45_8_6 = 0x06;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p0)
        {// 1.0
            offset40_11_6 = 0x2E;  offset40_15_12 = 0x09;  offset41_1_0 = 0x0;  offset45_8_6 = 0x07;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p1)
        {// 1.1
            offset40_11_6 = 0x33;  offset40_15_12 = 0x0A;  offset41_1_0 = 0x0;  offset45_8_6 = 0x07;
        }
        else
        {
            return;
        }
    }
    else if(db == DE_EMPHASIS_2p5_DB)
    {
        if(level == DE_EMPHASIS_LEVEL_0p4)
        {// 0.4
            offset40_11_6 = 0x12;  offset40_15_12 = 0x05;  offset41_1_0 = 0x0;  offset45_8_6 = 0x01;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p5)
        {// 0.5
            offset40_11_6 = 0x16;  offset40_15_12 = 0x06;  offset41_1_0 = 0x0;  offset45_8_6 = 0x02;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p6)
        {// 0.6
            offset40_11_6 = 0x1A;  offset40_15_12 = 0x08;  offset41_1_0 = 0x0;  offset45_8_6 = 0x03;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p7)
        {// 0.7
            offset40_11_6 = 0x1F;  offset40_15_12 = 0x09;  offset41_1_0 = 0x0;  offset45_8_6 = 0x04;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p8)
        {// 0.8
            offset40_11_6 = 0x23;  offset40_15_12 = 0x0A;  offset41_1_0 = 0x0;  offset45_8_6 = 0x05;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p9)
        {// 0.9
            offset40_11_6 = 0x27;  offset40_15_12 = 0x0B;  offset41_1_0 = 0x0;  offset45_8_6 = 0x06;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p0)
        {// 1.0
            offset40_11_6 = 0x2C;  offset40_15_12 = 0x0D;  offset41_1_0 = 0x0;  offset45_8_6 = 0x07;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p1)
        {// 1.1
            offset40_11_6 = 0x30;  offset40_15_12 = 0x0E;  offset41_1_0 = 0x0;  offset45_8_6 = 0x07;
        }
        else
        {
            return;
        }
    }
    else if(db == DE_EMPHASIS_3p5_DB)
    {
        if(level == DE_EMPHASIS_LEVEL_0p4)
        {// 0.4
            offset40_11_6 = 0x11;  offset40_15_12 = 0x07;  offset41_1_0 = 0x0;  offset45_8_6 = 0x01;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p5)
        {// 0.5
            offset40_11_6 = 0x14;  offset40_15_12 = 0x08;  offset41_1_0 = 0x0;  offset45_8_6 = 0x02;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p6)
        {// 0.6
            offset40_11_6 = 0x19;  offset40_15_12 = 0x0A;  offset41_1_0 = 0x0;  offset45_8_6 = 0x03;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p7)
        {// 0.7
            offset40_11_6 = 0x1D;  offset40_15_12 = 0x0B;  offset41_1_0 = 0x0;  offset45_8_6 = 0x04;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p8)
        {// 0.8
            offset40_11_6 = 0x21;  offset40_15_12 = 0x0D;  offset41_1_0 = 0x0;  offset45_8_6 = 0x05;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p9)
        {// 0.9
            offset40_11_6 = 0x26;  offset40_15_12 = 0x0F;  offset41_1_0 = 0x0;  offset45_8_6 = 0x06;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p0)
        {// 1.0
            offset40_11_6 = 0x2A;  offset40_15_12 = 0x01;  offset41_1_0 = 0x01;  offset45_8_6 = 0x07;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p1)
        {// 1.1
            offset40_11_6 = 0x2E;  offset40_15_12 = 0x03;  offset41_1_0 = 0x01;  offset45_8_6 = 0x07;
        }
        else
        {
            return;
        }
    }
    else
    {
        return;
    }

    //*** Bank 0x143B h0040 => bit11_6
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
    //printk("%s , pre Bank 0x143B 0x40 = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0X0FC0);
    u16Temp |= (offset40_11_6 << 6) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
    //printk("%s , after Bank 0x143B 0x40 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143B h0040 => bit15_12
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
    //printk("%s , pre Bank 0x143B 0x40 = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0X0F000);
    u16Temp |= (offset40_15_12 << 12) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
    //printk("%s , after Bank 0x143B 0x40 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143B h0041 => bit1_0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_41 << 1));
    //printk("%s , pre Bank 0x143B 0x41 = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0X03);
    u16Temp |= (offset41_1_0 << 0) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_41 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_41 << 1));
    //printk("%s , after Bank 0x143B 0x41 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143B h0045 => bit8_6
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
    //printk("%s , pre Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0X01C0);
    u16Temp |= (offset45_8_6 << 6) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
    //printk("%s , after Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
}

void hal_sata_set_VppLevel(int gen , int level)
{
    u16 u16Temp;

    int offset26_13_8 = 0;
    int offset3E_5_0 = 0;
    int offset40_5_0 = 0;
    int offset45_2_0 = 0;
    int offset45_5_3 = 0;
    int offset45_8_6 = 0;

    if((gen == SATA_GEN1) || (gen == SATA_GEN2)  || (gen == SATA_GEN3) )
    {
        //*** Bank 0x143B h00A => bit1 = 0x0
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
        //printk("%s , pre Bank 0x143B 0x0A = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0x1 << 1);
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
        //printk("%s , after Bank 0x143B 0x0A = 0x%X\n", __func__ , u16Temp);

        //*** Bank 0x143B h002F => bit15_14 = 0x01
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        //printk("%s , pre Bank 0x143B 0x2F = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0x3 << 14);
        u16Temp |= (0x2 << 14) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        //printk("%s , after Bank 0x143B 0x2F = 0x%X\n", __func__ , u16Temp);
    }

    if(gen == SATA_GEN1)
    {
        if(level == DE_EMPHASIS_LEVEL_0p4)
        {// 0.4
            offset26_13_8 = 0x14;
            offset45_2_0 = 0x01;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p5)
        {// 0.5
            offset26_13_8 = 0x19;
            offset45_2_0 = 0x02;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p6)
        {// 0.6
            offset26_13_8 = 0x1E;
            offset45_2_0 = 0x03;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p7)
        {// 0.7
            offset26_13_8 = 0x23;
            offset45_2_0 = 0x04;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p8)
        {// 0.8
            offset26_13_8 = 0x28;
            offset45_2_0 = 0x05;
        }
        else
        {
            printk("%s , gen = 0x%X , level = 0x%X not support\n", __func__, gen, level);
            return;
        }
        //*** Bank 0x143B h0026 => bit13_8
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_26 << 1));
        //printk("%s , pre Bank 0x143B 0x26 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X03F00);
        u16Temp |= (offset26_13_8 << 8) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_26 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_26 << 1));
        //printk("%s , after Bank 0x143B 0x26 = 0x%X\n", __func__ , u16Temp);

        //*** Bank 0x143B h0045 => bit2_0
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        //printk("%s , pre Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X07);
        u16Temp |= (offset45_2_0 << 0) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        //printk("%s , after Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
    }
    else if(gen == SATA_GEN2)
    {
        if(level == DE_EMPHASIS_LEVEL_0p4)
        {// 0.4
            offset3E_5_0 = 0x14;
            offset45_5_3 = 0x01;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p5)
        {// 0.5
            offset3E_5_0 = 0x19;
            offset45_5_3 = 0x02;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p6)
        {// 0.6
            offset3E_5_0 = 0x1E;
            offset45_5_3 = 0x03;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p7)
        {// 0.7
            offset3E_5_0 = 0x23;
            offset45_5_3 = 0x04;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p8)
        {// 0.8
            offset3E_5_0 = 0x28;
            offset45_5_3 = 0x05;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p9)
        {// 0.9
            offset3E_5_0 = 0x2D;
            offset45_5_3 = 0x06;
        }
        else
        {
            printk("%s , gen = 0x%X , level = 0x%X not support\n", __func__, gen, level);
            return;
        }
        //*** Bank 0x143B h003E => bit5_0
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_3E << 1));
        //printk("%s , pre Bank 0x143B 0x3E = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X03F);
        u16Temp |= (offset3E_5_0 << 0);
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_3E << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_3E << 1));
        //printk("%s , after Bank 0x143B 0x3E = 0x%X\n", __func__ , u16Temp);

        //*** Bank 0x143B h0045 => bit5_3
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        //printk("%s , pre Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X038);
        u16Temp |= (offset45_5_3 << 3) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        //printk("%s , after Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
    }
    else if(gen == SATA_GEN3)
    {
        if(level == DE_EMPHASIS_LEVEL_0p4)
        {// 0.4
            offset40_5_0 = 0x14;
            offset45_8_6 = 0x01;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p5)
        {// 0.5
            offset40_5_0 = 0x19;
            offset45_8_6 = 0x02;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p6)
        {// 0.6
            offset40_5_0 = 0x1E;
            offset45_8_6 = 0x03;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p7)
        {// 0.7
            offset40_5_0 = 0x23;
            offset45_8_6 = 0x04;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p8)
        {// 0.8
            offset40_5_0 = 0x28;
            offset45_8_6 = 0x05;
        }
        else if(level == DE_EMPHASIS_LEVEL_0p9)
        {// 0.9
            offset40_5_0 = 0x2D;
            offset45_8_6 = 0x06;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p0)
        {// 1.0
            offset40_5_0 = 0x32;
            offset45_8_6 = 0x07;
        }
        else if(level == DE_EMPHASIS_LEVEL_1p1)
        {// 1.1
            offset40_5_0 = 0x37;
            offset45_8_6 = 0x07;
        }
        else
        {
            printk("%s , gen = 0x%X , level = 0x%X not support\n", __func__, gen, level);
            return;
        }
        //*** Bank 0x143B h0040 => bit5_0
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
        //printk("%s , pre Bank 0x143B 0x40 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X03F);
        u16Temp |= (offset40_5_0 << 0);
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_40 << 1));
        //printk("%s , after Bank 0x143B 0x40 = 0x%X\n", __func__ , u16Temp);

        //*** Bank 0x143B h0045 => bit8_6
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        //printk("%s , pre Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X01C0);
        u16Temp |= (offset45_8_6 << 6) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_45 << 1));
        //printk("%s , after Bank 0x143B 0x45 = 0x%X\n", __func__ , u16Temp);

    }
    else
    {
        return;
    }
}

void hal_sata_set_cts_pattern(struct _sstar_phy_adjust *phy_adj)
{
    u16 u16Temp;

    int offset7C_15_0 = 0;
    int offset7D_15_0 = 0;
    int offset46_15_0 = 0;
    int offset21_15_0 = 0;

    if(phy_adj->test_gen == SATA_GEN1)
    {
        if(phy_adj->cts_pattern == SATA_CTS_PATTERN_HFTP)
        {
            offset7C_15_0 = 0x5555;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0205;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_MFTP)
        {
            offset7C_15_0 = 0x3333;  offset7D_15_0 = 0x13;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0205;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_LFTP)
        {
            offset7C_15_0 = 0x8E1C;  offset7D_15_0 = 0x17;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0205;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_LBP)
        {
            offset7C_15_0 = 0x2C2C;  offset7D_15_0 = 0x00;  offset46_15_0 = 0x6802;  offset21_15_0 = 0x0205;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_SSOP)
        {
            offset7C_15_0 = 0x32B3;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0205;
        }
    }
    else if(phy_adj->test_gen == SATA_GEN2)
    {
        if(phy_adj->cts_pattern == SATA_CTS_PATTERN_HFTP)
        {
            offset7C_15_0 = 0x5555;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0105;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_MFTP)
        {
            offset7C_15_0 = 0x5555;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0205;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_LFTP)
        {
            offset7C_15_0 = 0x8E1C;  offset7D_15_0 = 0x17;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0105;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_LBP)
        {
            offset7C_15_0 = 0x2C2C;  offset7D_15_0 = 0x00;  offset46_15_0 = 0x6802;  offset21_15_0 = 0x0105;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_SSOP)
        {
            offset7C_15_0 = 0x32B3;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0105;
        }
    }
    else if(phy_adj->test_gen == SATA_GEN3)
    {
        if(phy_adj->cts_pattern == SATA_CTS_PATTERN_HFTP)
        {
            offset7C_15_0 = 0x5555;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0005;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_MFTP)
        {
            offset7C_15_0 = 0x3333;  offset7D_15_0 = 0x13;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0005;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_LFTP)
        {
            offset7C_15_0 = 0x8E1C;  offset7D_15_0 = 0x17;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0005;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_LBP)
        {
            offset7C_15_0 = 0x2C2C;  offset7D_15_0 = 0x00;  offset46_15_0 = 0x6802;  offset21_15_0 = 0x0005;
        }
        else if(phy_adj->cts_pattern == SATA_CTS_PATTERN_SSOP)
        {
            offset7C_15_0 = 0x32B3;  offset7D_15_0 = 0x15;  offset46_15_0 = 0x2802;  offset21_15_0 = 0x0005;
        }
    }

    //*** Bank 0x143B h0A => bit8 = 0x01
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
    //printk("%s , pre Bank 0x143B 0x0A = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x1 << 8);
    u16Temp |= (0x1 << 8) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
    //printk("%s , after Bank 0x143B 0x0A = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143B h29 => bit1 = 0x01
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_29 << 1));
    //printk("%s , pre Bank 0x143B 0x29 = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x1 << 1);
    u16Temp |= (0x1 << 1) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_29 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_29 << 1));
    //printk("%s , after Bank 0x143B 0x29 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143B h0B => bit0 = 0x01
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0B << 1));
    //printk("%s , pre Bank 0x143B 0x0B = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x1 << 0);
    u16Temp |= (0x1 << 0) ;
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0B << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0B << 1));
    //printk("%s , after Bank 0x143B 0x0B = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143C h007C => bit15_0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_7C << 1));
    //printk("%s , pre Bank 0x143C 0x7C = 0x%X\n", __func__ , u16Temp);
    writew(offset7C_15_0, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_7C << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_7C << 1));
    //printk("%s , after Bank 0x143C 0x7C = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143C h007D => bit15_0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_7D << 1));
    //printk("%s , pre Bank 0x143C 0x7D = 0x%X\n", __func__ , u16Temp);
    writew(offset7D_15_0, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_7D << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_7D << 1));
    //printk("%s , after Bank 0x143C 0x7D = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143B h0046 => bit15_0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_46 << 1));
    //printk("%s , pre Bank 0x143B 0x46 = 0x%X\n", __func__ , u16Temp);
    writew(offset46_15_0, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_46 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_46 << 1));
    //printk("%s , after Bank 0x143B 0x46 = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x143C h0021 => bit15_0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_21 << 1));
    //printk("%s , pre Bank 0x143C 0x21 = 0x%X\n", __func__ , u16Temp);
    writew(offset21_15_0, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_21 << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYA_REG_21 << 1));
    //printk("%s , after Bank 0x143C 0x21 = 0x%X\n", __func__ , u16Temp);

}


void hal_sata_set_de_emphasis(struct _sstar_phy_adjust *phy_adj)
{
    u16 u16Temp;

    //*** Bank 0x143B h00A => bit1 = 0x0
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
    //printk("%s , pre Bank 0x143B 0x0A = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x1 << 1);
    writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
    u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_0A << 1));
    //printk("%s , after Bank 0x143B 0x0A = 0x%X\n", __func__ , u16Temp);

    if(phy_adj->dmhs.enable == 1)
    {
        //*** Bank 0x143B h002F => bit15_14 = 0x01
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        //printk("%s , pre Bank 0x143B 0x2F = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0x3 << 14);
        u16Temp |= (0x1 << 14) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        //printk("%s , after Bank 0x143B 0x2F = 0x%X\n", __func__ , u16Temp);

        hal_sata_set_testGen(SATA_GEN3);  // 2 = gen3
        //printk("%s , enable de-emphasis force change to test Gen3\n", __func__);
        //printk("%s , if cts_pattern active , please set cts_pattern again\n", __func__);
        phy_adj->test_gen = SATA_GEN3;   // 2 = gen3
        hal_sata_set_db_level(phy_adj->dmhs.db,phy_adj->dmhs.level);
    }
    else
    {
        //*** Bank 0x143B h002F => bit15_14 = 0x01
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        //printk("%s , pre Bank 0x143B 0x2F = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0x3 << 14);
        u16Temp |= (0x2 << 14) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_2F << 1));
        //printk("%s , after Bank 0x143B 0x2F = 0x%X\n", __func__ , u16Temp);
        hal_sata_set_testGen(phy_adj->test_gen);
        hal_sata_set_VppLevel(phy_adj->test_gen , phy_adj->dmhs.level);
    }

}

void ss_sata_applyDmhs(void)
{

    if(u32_gen1_gen2_vpp[0] != 0xFF && u32_gen1_gen2_vpp[0] <= DE_EMPHASIS_LEVEL_0p8)  // Gen1 Vppdiff 0.4/0.5/0.6/0.7/0.8
    {
        hal_sata_set_VppLevel(SATA_GEN1, u32_gen1_gen2_vpp[0]);
    }

    if(u32_gen1_gen2_vpp[1] != 0xFF && u32_gen1_gen2_vpp[1] <= DE_EMPHASIS_LEVEL_0p9)  // Gen2 Vppdiff 0.4/0.5/0.6/0.7/0.8/0.9
    {
        hal_sata_set_VppLevel(SATA_GEN2, u32_gen1_gen2_vpp[1]);
    }


    if(u32_gen3_de_emphasis[0] == 0)
    {
        if(u32_gen3_de_emphasis[2] != 0xFF && u32_gen3_de_emphasis[2] <= DE_EMPHASIS_LEVEL_MAX)  // Gen3 Vppdiff 0.4/0.5/0.6/0.7/0.8/0.9/1.0/1.1
        {
            hal_sata_set_VppLevel(SATA_GEN3, u32_gen3_de_emphasis[2]);
        }
    }
    else if(u32_gen3_de_emphasis[0] == 1)
    {
        if(u32_gen3_de_emphasis[1] > DE_EMPHASIS_MAX_DB)  // -1.5db/-2.5db/-3.5db
        {
            pr_err("%s wrong u32_gen3_de_emphasis[1]=0x%X\n",__func__, u32_gen3_de_emphasis[1]);
            return;
        }

        if(u32_gen3_de_emphasis[2] > DE_EMPHASIS_LEVEL_MAX) // vpp diff 0.4/0.5/0.6/0.7/0.8/0.9/1.0/1.1
        {
            pr_err("%s wrong u32_gen3_de_emphasis[2]=0x%X\n",__func__, u32_gen3_de_emphasis[2]);
            return;
        }

        phy_adj.dmhs.enable = u32_gen3_de_emphasis[0];
        phy_adj.dmhs.db  = u32_gen3_de_emphasis[1];
        phy_adj.dmhs.level = u32_gen3_de_emphasis[2];

        hal_sata_set_de_emphasis(&phy_adj);
        phy_adj.new_de_emphasis = 1;
    }
}
void ss_sata_applyRxEq(struct sstar_ahci_priv *priv)
{
    u16 u16Temp;

    if(priv->rx_eq_cs[0] != 0xFF && priv->rx_eq_cs[0] < 0x10)
    {//CS Gen1  //*** Bank 0x143B h0036 , bit11~8
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_36 << 1));
        //printk("%s , pre Bank 0x143B 0x36 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X0F00);
        u16Temp |= (priv->rx_eq_cs[0] << 8) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_36 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_36 << 1));
        //printk("%s , after Bank 0x143B 0x36 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_cs[1] != 0xFF && priv->rx_eq_cs[1] < 0x10)
    {//CS Gen2  //*** Bank 0x143B h0042 , bit3~0
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , pre Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X000F);
        u16Temp |= (priv->rx_eq_cs[1] << 0) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , after Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
    }


    if(priv->rx_eq_cs[2] != 0xFF && priv->rx_eq_cs[2] < 0x10)
    {//CS Gen3  //*** Bank 0x143B h0042 , bit7~4
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , pre Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X00F0);
        u16Temp |= (priv->rx_eq_cs[2] << 4) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , after Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_rs1[0] != 0xFF && priv->rx_eq_rs1[1] < 4)
    {//RS1 Gen1  //*** Bank 0x143B h0034 , bit11~10
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_34 << 1));
        //printk("%s , pre Bank 0x143B 0x34 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X0C00);
        u16Temp |= (priv->rx_eq_rs1[0] << 10) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_34 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_34 << 1));
        //printk("%s , after Bank 0x143B 0x34 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_rs1[1] != 0xFF && priv->rx_eq_rs1[1] < 4)
    {//RS1 Gen2  //*** Bank 0x143B h0042 , bit9~8
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , pre Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X0300);
        u16Temp |= (priv->rx_eq_rs1[1] << 8) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , after Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_rs1[2] != 0xFF && priv->rx_eq_rs1[2] < 4)
    {//RS1 Gen3  //*** Bank 0x143B h0042 , bit10~11
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , pre Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X0C00);
        u16Temp |= (priv->rx_eq_rs1[2] << 10) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , after Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_rs2[0] != 0xFF && priv->rx_eq_rs2[0] < 4)
    {//RS2 Gen1  //*** Bank 0x143B h0034 , bit13~12
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_34 << 1));
        //printk("%s , pre Bank 0x143B 0x34 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X3000);
        u16Temp |= (priv->rx_eq_rs2[0] << 12) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_34 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_34 << 1));
        //printk("%s , after Bank 0x143B 0x34 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_rs2[1] != 0xFF && priv->rx_eq_rs2[1] < 4)
    {//RS2 Gen2  //*** Bank 0x143B h0042 , bit13~12
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , pre Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0X3000);
        u16Temp |= (priv->rx_eq_rs2[1] << 12) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , after Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
    }

    if(priv->rx_eq_rs2[2] != 0xFF && priv->rx_eq_rs2[2] < 4)
    {//RS2 Gen3  //*** Bank 0x143B h0042 , bit15~14
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , pre Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
        u16Temp &= ~(0XC000);
        u16Temp |= (priv->rx_eq_rs2[2] << 14) ;
        writew(u16Temp, (volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        u16Temp = readw((volatile void *)SSTAR_RIU_BASE + (REG_SATA_PHYD_REG_42 << 1));
        //printk("%s , after Bank 0x143B 0x42 = 0x%X\n", __func__ , u16Temp);
    }

}


