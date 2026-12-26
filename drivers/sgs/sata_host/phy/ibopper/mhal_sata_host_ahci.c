/*
 * mhal_sata_host_ahci.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
#include <cam_os_wrapper.h>
#include "ms_platform.h"
#include "ahci.h"
#include "mdrv_sata_phy.h"
#include "mhal_sata_host.h"
#include "mhal_sata_host_ahci.h"

//#define USE_MIPSPLL

int g_hd_link0[4] = {0};
int g_hd_link1[4] = {0};

#if 0
static void ss_sata_clk_enable(void)
{
    // Enable Clock, bank is chip dependent
    writew(0x000c, (volatile void *)SGS_RIU_BASE + (0x100b64 << 1)); // [0] gate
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

#define SGS_SATA_PHYDUMP_DBG 0

void sgs_sata_outreg8(unsigned long reg_addr, u32 val)
{
    OUTREG8(reg_addr, (u8)val);
#if SGS_SATA_PHYDUMP_DBG
    printk("%s reg:0x%x, val:0x%x\n", __func__, reg_addr, val);
#endif
}

void sgs_sata_outreg16(unsigned long reg_addr, u32 val)
{
    OUTREG16(reg_addr, (u16)val);
#if SGS_SATA_PHYDUMP_DBG
    printk("%s reg:0x%x, val:0x%x\n", __func__, reg_addr, val);
#endif
}

void sgs_sata_outreg32(unsigned long reg_addr, u32 val)
{
    writel(val, (void *)reg_addr);
#if SGS_SATA_PHYDUMP_DBG
    printk("%s reg:0x%x, val:0x%x\n", __func__, reg_addr, val);
#endif
}

u8 sgs_sata_inreg8(unsigned long reg_addr)
{
#if SGS_SATA_PHYDUMP_DBG
    printk("%s reg:0x%x, val:0x%x\n", __func__, reg_addr, INREG8(reg_addr));
#endif
    return INREG8(reg_addr);
}

u16 sgs_sata_inreg16(unsigned long reg_addr)
{
#if SGS_SATA_PHYDUMP_DBG
    printk("%s reg:0x%x, val:0x%x\n", __func__, reg_addr, INREG16(reg_addr));
#endif
    return INREG16(reg_addr);
}

u32 sgs_sata_inreg32(unsigned long reg_addr)
{
#if SGS_SATA_PHYDUMP_DBG
    printk("%s reg:0x%x, val:0x%x\n", __func__, reg_addr, readl((void *)reg_addr));
#endif
    return readl((void *)reg_addr);
}

// static u32 sgs_sata_wait_reg(u32 reg_addr, u32 mask, u32 val, unsigned long interval, unsigned long timeout)
static u32 sgs_sata_wait_reg(struct sgs_sataphy *priv, void *reg_addr, u32 mask, u32 val, unsigned long interval,
                             unsigned long timeout)
{
    u32           temp;
    unsigned long timeout_vale = 0;

    temp = priv->ireg32((unsigned long)reg_addr);

    while ((temp & mask) == val)
    {
        msleep(interval);
        timeout_vale += interval;
        if (timeout_vale > timeout)
            break;
        temp = priv->ireg32((unsigned long)reg_addr);
    }
    return temp;
}

int __ss_ahci_store_hd_link(struct sgs_sataphy *priv)
{
    const int counter = 5;
    int       i       = 0;
    int       status  = 0;
    int       link    = 0;
    int *     hd_link;
    int       max = -1, ret = 0;

#if 0
    printk("%s , mmio = 0x%X \n", __func__, (unsigned int)priv->res_ahci);
    printk("%s , BASE_REG_SATA0_SNPS_PA = 0x%X , IO_ADDRESS(BASE_REG_SATA0_SNPS_PA) = 0x%lX \n", __func__,
	   BASE_REG_SATA0_SNPS_PA, IO_ADDRESS(BASE_REG_SATA0_SNPS_PA));
    printk("%s , BASE_REG_SATA1_SNPS_PA = 0x%X , IO_ADDRESS(BASE_REG_SATA1_SNPS_PA) = 0x%lX \n", __func__,
	   BASE_REG_SATA1_SNPS_PA, IO_ADDRESS(BASE_REG_SATA1_SNPS_PA));
#endif

    if ((unsigned long)priv->res_ahci == IO_ADDRESS(BASE_REG_SATA0_SNPS_PA))
    {
        hd_link = g_hd_link0;
    }
    else if ((unsigned long)priv->res_ahci == IO_ADDRESS(BASE_REG_SATA1_SNPS_PA))
    {
        // pr_err("%s , i am sata2\n", __func__);
        hd_link = g_hd_link1;
    }
    else
    {
        printk("%s , fail hd_link = %d\n", __func__, ret);
        return ret;
    }

    //    priv->res_ahci_port0 = ( void *) (0x01F345000 + 0xFFFFFF80DE000000);   //(void *) (0x1F345100);
    //    priv->res_ahci_misc = ( void *) (0x01F2A4A00+ 0xFFFFFF80DE000000);  //(void *) (0x1F2A4A00);

    status = priv->ireg32((unsigned long)(priv->res_ahci + PORT0_SSTS));

    // printk("%s , 1st enable OOB status = 0x%X \n", __func__, status);

    for (i = 0; i < counter; ++i)
    {
        // address = SATA_MAC + PORT0_CMD , ex: devmem 0x1F345118 32 0x00000000
        priv->oreg32((unsigned long)(priv->res_ahci + PORT0_CMD), 0x00000000);
        // address = SATA_MAC + PORT0_SCTL , ex: devmem 0x1F34512C 32 0x00000031
        priv->oreg32((unsigned long)(priv->res_ahci + PORT0_SCTL), 0x00000001);
        ndelay(1000);

        // devmem ( SATA_AHCI + offset PORT0_SCTL ) 32 0x00000030
        priv->oreg32((unsigned long)(priv->res_ahci + PORT0_SCTL), 0x00000000);
        msleep(500);

        // check hd link status
        status = priv->ireg32((unsigned long)(priv->res_ahci + PORT0_SSTS));

        // printk("%s , status = 0x%X \n", __func__, status);

        if (((status & 0x00000100) == 0) || ((status & 0x0F) != 0x03))
        {
            hd_link[0]++;
            continue;
        }

        link = (status & 0x0F0) >> 4;
        if (link > 3)
        {
            hd_link[0]++;
            printk("%s , strange status\n", __func__);
        }
        else
        {
            hd_link[link]++;
        }
    }

    // check max link
    for (i = 0; i < 4; i++)
    {
        if (hd_link[i] > max)
            max = hd_link[i];
    }

    for (i = 0; i < 4; i++)
    {
        if (hd_link[i] == max)
            ret = i;
    }

    // printk("%s ,hd_link = %d\n", __func__, ret);

    return ret;
}

void ss_sata_misc_init(struct sgs_sataphy *priv)
{
    // void __iomem *port_base = priv->res_ahci + 0x100UL;    //   1A2880<<1  = 345100
    // void __iomem *misc_base = priv->res_ahci_misc; //  152500<<1  = 2A4A00  , 1A2800-152500 = 50300

    MHal_SATA_Clock_Config(priv, TRUE);
}

void ss_sata_phy_init(struct sgs_sataphy *priv, int phy_mode, int n_ports)
{
    // u32 hba_base = (u32)mmio; //  1A2800<<1
    // unsigned long port_base = (unsigned long) priv->res_ahci_port0;//(unsigned long)(mmio + 0x100); //   1A2880<<1
    //    u16 u16Temp;
    // unsigned long port_base = BASE_REG_SATA0_SNPS_PORT0_PA; //   0x1A2880<<1
    unsigned long GHC_PHY_D   = (unsigned long)priv->res_phyd;      // BASE_REG_SATA0_PHYD_PA;    // 0x152600
    unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya;      // BASE_REG_SATA0_PHYA_PA;    //  0x152700
    unsigned long GHC_GP_CTRL = (unsigned long)priv->res_gpctrl;    // BASE_REG_SATA0_GP_CTRL_PA; //  0x152800
    unsigned long MISC_PA     = (unsigned long)priv->res_ahci_misc; // BASE_REG_SATA0_MISC_PA;    //  0x152500
    u16           u16Temp     = 0;

    if ((n_ports < 1) || (n_ports > 4))
        pr_err("ERROR: PORT num you set is WRONG!!!\n");

    if ((phy_mode < 0) || (phy_mode > 2))
    {
        pr_err("%s ERROR: phy_mode set to default!\n", __func__);
        phy_mode = 2;
    }

    // pr_err("%s GHC_PHY_D = 0x%lX \n", __func__, GHC_PHY_D);
    // pr_err("%s GHC_PHY_ANA = 0x%lX \n", __func__, GHC_PHY_ANA);
    //  pr_err("%s GHC_PHY2_ANA = 0x%lX \n", __func__, GHC_PHY2_ANA);
    // pr_err("%s GHC_GP_CTRL  = 0x%lX \n", __func__, GHC_GP_CTRL);
    //  pr_err("%s GHC_GP_CTRL  = 0x%lX \n", __func__, (GHC_GP_CTRL + REG_ID_21));
    //  pr_err("%s GHC_GP_CTRL  = 0x%lX \n", __func__, IO_ADDRESS(GHC_GP_CTRL + REG_ID_21));

    priv->oreg16((MISC_PA + REG_ID_00), 0x0000);

    // printk("sata phy init A\n"); // this printk is used to check sata bank active status

    priv->oreg16((GHC_GP_CTRL + REG_ID_21), 0x0000); //*** Bank 0x1528 h0021 => 0x0 , sata interrupt mask

    priv->oreg16((GHC_PHY_D + REG_ID_0D), 0xC000);   //*** Bank 0x1526 h000D => 0xC000
    priv->oreg16((GHC_PHY_ANA + REG_ID_20), 0x0100); //*** Bank 0x1527 h0020 => 0x0100

    //*** bringup script setting , Bank 0x1527 h0030 => 0x1008 , and need to apply efuse  SATA_RXPLL_ICTRL_CDR trim
    // setting
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_30);
    u16Temp = (u16Temp & ~0x0F) | 0x000E;
    u16Temp = u16Temp | 0x1000;
    priv->oreg16((GHC_PHY_ANA + REG_ID_30), u16Temp);

    priv->oreg16((GHC_PHY_ANA + REG_ID_33), 0x0500); //*** Bank 0x143C h0033 => 0x0500
    priv->oreg16((GHC_PHY_ANA + REG_ID_05), 0x0002); //*** Bank 0x143C h0005 => 0x0002

    priv->oreg16((GHC_PHY_ANA + REG_ID_56), 0x0168); // riu_w 0x1527 0x56 0x0168

    priv->oreg16((GHC_PHY_ANA + REG_ID_60), 0x0002); //*** Bank 0x1527 h0060 => 0x0002
    priv->oreg16((GHC_PHY_ANA + REG_ID_70), 0x0062); //*** Bank 0x1527 h0070 => 0x0062
    priv->oreg16((GHC_PHY_ANA + REG_ID_3E), 0x8000); //*** Bank 0x1527 h003E => 0x8000
    priv->oreg16((GHC_PHY_ANA + REG_ID_04), 0x0002); //*** Bank 0x1527 h0004 => 0x0002
    priv->oreg16((GHC_PHY_D + REG_ID_26), 0x2003);   //*** Bank 0x1526 h0026 => 0x1905
    priv->oreg16((GHC_PHY_D + REG_ID_3E), 0xB6E0);   //*** Bank 0x1526 h003E => 0xB659
    priv->oreg16((GHC_PHY_D + REG_ID_3F), 0x1060);   //*** Bank 0x1526 h003E => 0xB659
    priv->oreg16((GHC_PHY_D + REG_ID_40), 0x18A9);   //*** Bank 0x1526 h0040 => 0xD819
    priv->oreg16((GHC_PHY_D + REG_ID_41), 0x147C);   //*** Bank 0x1526 h0040 => 0xD819
    priv->oreg16((GHC_PHY_D + REG_ID_61), 0x4000);   //*** Bank 0x1526 h0061 => 0x4000
    priv->oreg16((GHC_PHY_D + REG_ID_64), 0x0044);   //*** Bank 0x1526 h0064 => 0x0044
    priv->oreg16((GHC_PHY_D + REG_ID_0B), 0x0010);   //*** Bank 0x1526 h000B => 0x0010
    priv->oreg16((GHC_PHY_D + REG_ID_2C), 0x4812);   //*** Bank 0x1526 h002C => 0x4812
    priv->oreg16((GHC_PHY_D + REG_ID_0E), 0x8904);   //*** Bank 0x1526 h000E => 0x8904
    // priv->oreg16((GHC_PHY_D + REG_ID_2A), 0x0100);   //*** Bank 0x1526 h002A => 0x0100
    // priv->oreg16((GHC_PHY_D + REG_ID_50), 0x0300);   //*** Bank 0x1526 h0050 => 0x8300
    priv->oreg16((GHC_PHY_D + REG_ID_46), 0x2802); //*** Bank 0x1526 h0046 => 0x2802

    // #chiyun suggestion
    priv->oreg16((GHC_PHY_D + REG_ID_0A), 0x4412);   //*** Bank 0x1526 h000A => 0x4402 # 1526 h0A[6:2] = 5'b00000
    priv->oreg16((GHC_PHY_D + REG_ID_28), 0x1018);   //*** Bank 0x1526 h0028 => 0x1018 # 1526 h28[5:0] = 6'b011000
    priv->oreg16((GHC_PHY_D + REG_ID_3F), 0x1060);   //*** Bank 0x1526 h003F => 0x1060 # 1526 h3F[7:2] = 6'b011000
    priv->oreg16((GHC_PHY_D + REG_ID_12), 0x4230);   //*** Bank 0x1526 h0012 => 0x4200 # 1526 h12[12] = 1'b0
    priv->oreg16((GHC_PHY_ANA + REG_ID_40), 0x0A3D); //*** Bank 0x1527 h0040 => 0x147C # 1527 h41[13:8] = 6'b011110
    priv->oreg16((GHC_PHY_ANA + REG_ID_41), 0x0017); //*** Bank 0x1527 h0041 => 0x147C # 1527 h41[13:8] = 6'b011110

    priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0000); //*** Bank 0x1527 h0044 => 0x0000
    udelay(100);
    priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0001); //*** Bank 0x1527 h0044 => 0x0001
    udelay(100);

    priv->oreg16((GHC_PHY_ANA + REG_ID_21), 0x0005); //*** Bank 0x1527 h0021 => 0x0010 # 1527 h21[7:0] = 8'b00010000
    priv->oreg16((GHC_PHY_ANA + REG_ID_10), 0x0000); //*** Bank 1527 h11[15:0],10[15:0] = 32'h2a00 0000
    priv->oreg16((GHC_PHY_ANA + REG_ID_11), 0x0A00); //*** Bank 1527 h11[15:0],10[15:0] = 32'h2a00 0000
    priv->oreg16((GHC_PHY_ANA + REG_ID_31), 0x0005); //*** Bank 0x1527 h0031 => 0x0005 # 1527 h31[7:0] = 8'd5
    priv->oreg16((GHC_PHY_ANA + REG_ID_54), 0xB132); //*** Bank 0x1527 h0054 => 0xB132 # 1527 h54[15] = 1'b1
    priv->oreg16((GHC_PHY_ANA + REG_ID_58), 0x0100); //*** Bank 0x1527 h0058 => 0x0100 # 1527 h58[8] =1'b1

    priv->oreg16((GHC_PHY_ANA + REG_ID_30), 0x100E); //***
    priv->oreg16((GHC_PHY_D + REG_ID_42), 0x5542);   //*** Bank 0x1526 h0042 => 0x5542

    priv->oreg16((GHC_PHY_ANA + REG_ID_71), 0x02EE); //*** Bank 0x1527 h0071 => 0x02EE
    priv->oreg16((GHC_PHY_ANA + REG_ID_72), 0x0870); //*** Bank 0x1527 h0072 => 0x0870
    priv->oreg16((GHC_PHY_ANA + REG_ID_73), 0x0002); //*** Bank 0x1527 h0073 => 0x0002

    priv->oreg16((GHC_PHY_ANA + REG_ID_57), 0x0000); //*** Bank 0x1527 h0057 => 0x0000

    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_20);
    u16Temp = (u16Temp & ~0x001F) | 0x12;
    priv->oreg16((GHC_PHY_D + REG_ID_20), u16Temp);
    //#chiyun suggestion end
    //*** Bank 0x1527 h0005 => 0x0001
    priv->oreg16((GHC_PHY_ANA + REG_ID_05), phy_mode);
}

int ss_sata_init(struct sgs_sataphy *priv, int phy_mode, int port_num)
{
    u32           i;
    u32           u32Temp  = 0;
    unsigned long hba_base = 0, port_base = 0, misc_base = 0;
    void *        mmio = priv->res_ahci_port0 - 0x100;

    hba_base  = (unsigned long)mmio;             //  1A2800<<1
    port_base = (unsigned long)(mmio + 0x100UL); //  1A2800<<1 + 0x100
    misc_base = (unsigned long)priv->res_ahci_misc;

    // printk("%s , line = %d\n", __func__, __LINE__);
    // pr_info("[%s] , hba_base  =0x%lX \n", __func__, hba_base);  //  0xFD345000
    // pr_info("[%s] , port_base =0x%lX \n", __func__, port_base); //  0xFD345100
    // pr_info("[%s] , misc_base =0x%lX \n", __func__, misc_base); // 0xFD2A4A00

    //    pr_info("[%s] , port_base =0x%08lX \n", __func__ , (unsigned long) priv->res_ahci_port0 );   //  0xFD345000
    //    pr_info("[%s] , misc_base =0x%08lX \n", __func__ , (unsigned long) priv->res_ahci_misc );   // 0xFD2A4A00

    printk("sgs sata HW settings start!!!\n");
    ss_sata_misc_init(priv);
    // printk("%s , line = %d\n", __func__, __LINE__);

    ss_sata_phy_init(priv, phy_mode, port_num);

    // printk( "%s , line = %d\n" , __func__ , __LINE__);

    // AHCI init
    priv->oreg32(hba_base + (HOST_CTL), HOST_RESET);

    u32Temp = sgs_sata_wait_reg(priv, HOST_CTL + mmio, HOST_RESET, HOST_RESET, 1, 500);
    if (u32Temp & HOST_RESET)
    {
        printk("SATA host reset fail!\n");
        return -1;
    }

    // Turn on AHCI_EN
    u32Temp = priv->ireg32(HOST_CTL + hba_base);
    if (u32Temp & HOST_AHCI_EN)
    {
        MHal_SATA_Setup_Port_Implement(priv);
        goto SS_HOST_AHCI_EN_DONE;
    }

    // Try AHCI_EN Trurn on for a few time
    for (i = 0; i < 5; i++)
    {
        u32Temp |= HOST_AHCI_EN;
        priv->oreg32(HOST_CTL + hba_base, u32Temp);
        u32Temp = priv->ireg32(HOST_CTL + hba_base);
        if (u32Temp & HOST_AHCI_EN)
            break;
        msleep(10);
    }

    MHal_SATA_Setup_Port_Implement(priv);

SS_HOST_AHCI_EN_DONE:
    printk("sgs sata HW settings done!!!\n");
    return 0;
}
// EXPORT_SYMBOL(ss_sata_init);

void ss_sata_applySetting(int portNum, struct ahci_host_priv *hpriv)
{
    struct sgs_sataphy *priv = hpriv->plat_data;

    priv->bFirstOOB = 1;
#if defined(CONFIG_SGS_APPLY_HD_LINK_VOTE)
    priv->hd_link = __ss_ahci_store_hd_link(priv);
#endif
    ss_sata_applyRxEq(portNum, priv);

    // pr_info("[%s] , priv->res_ahci_port0 =0x%p \n", __func__ , priv->res_ahci_port0 );   // 0xfd345100
    // pr_info("[%s] , priv->res_ahci_misc  =0x%p \n", __func__ , priv->res_ahci_misc );     // 0xfd2A4A00
}

void hal_sata_set_testGen(struct sgs_sataphy *priv, int gen)
{
    u16           u16Temp;
    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA; // 0x152600

    //*** Bank 0x1526 h002A => bit3_2
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
    // printk("\n%s , pre Bank 0x1526 0x2A = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x3 << 2);
    u16Temp |= (gen << 2);
    priv->oreg16((GHC_PHY_D + REG_ID_2A), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
    // printk("%s , after Bank 0x1526 0x2A = 0x%X\n", __func__, u16Temp);
}

void hal_sata_set_testSsc(struct sgs_sataphy *priv, int enable, int gen)
{
    unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya; // BASE_REG_SATA0_PHYA_PA; // 0x152700

    // ************************
    // **** in the future , this function must optimize with ss_sata_ssc_enable(), duplicated code .
    // ************************
    if (enable == 1)
    {
        //*** Bank 0x1527 h0044 => 0x0000
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0000);
        udelay(10);

        if ((gen == 0) || (gen == 1))
        {
            //*** Bank 0x1527 h0040 => 0x1906
            priv->oreg16((GHC_PHY_ANA + REG_ID_40), 0x1906);
        }
        else
        {
            //*** Bank 0x1527 h0040 => 0x1800
            priv->oreg16((GHC_PHY_ANA + REG_ID_40), 0x1800);
        }

        udelay(10);

        //*** Bank 0x1527 h0041 => 0x0017
        priv->oreg16((GHC_PHY_ANA + REG_ID_41), 0x0017);
        udelay(10);

        //*** Bank 0x1527 h0044 => 0x0001
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0001);
        udelay(10);

        //*** Bank 0x1527 h0043 => 0x04C2
        priv->oreg16((GHC_PHY_ANA + REG_ID_43), 0x04C2);
        udelay(10);

        //*** Bank 0x1527 h0044 => 0x0110
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0110);
        udelay(10);

        //*** Bank 0x1527 h0042 => 0x0002
        priv->oreg16((GHC_PHY_ANA + REG_ID_42), 0x0002);
        udelay(10);
    }
    else
    {
        //*** Bank 0x1527 h0044 => 0x0000
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0000);
        udelay(10);

        //*** Bank 0x1527 h0040 => 0x0A3D
        priv->oreg16((GHC_PHY_ANA + REG_ID_40), 0x0A3D);
        udelay(10);

        //*** Bank 0x1527 h0041 => 0x0017
        priv->oreg16((GHC_PHY_ANA + REG_ID_41), 0x0017);
        udelay(10);

        //*** Bank 0x1527 h0044 => 0x0001
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0001);
        udelay(10);

        //*** Bank 0x1527 h0043 => 0x04C2
        priv->oreg16((GHC_PHY_ANA + REG_ID_43), 0x04C2);
        udelay(10);

        //*** Bank 0x1527 h0044 => 0x0100
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0100);
        udelay(10);

        //*** Bank 0x1527 h0042 => 0x0000
        priv->oreg16((GHC_PHY_ANA + REG_ID_42), 0x0000);
        udelay(10);
    }
}

void hal_sata_set_db_level(struct sgs_sataphy *priv, int db, int level)
{
    int table_offset41_7_2[DE_EMPHASIS_MAX_DB][DE_EMPHASIS_LEVEL_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4,  5,    6,   7,   8
        {0x13, 0x16, 0x1B, 0x20, 0x25, 0x29, 0x2E, 0x32, 0x37},
        {0x11, 0x15, 0x15, 0x1A, 0x24, 0x28, 0x2D, 0x30, 0x34},
        {0x10, 0x14, 0x19, 0x1C, 0x23, 0x26, 0x29, 0x2F, 0x32},
        {0x0F, 0x13, 0x16, 0x1A, 0x1F, 0x22, 0x25, 0x29, 0x2D},
    };

    int table_offset41_13_8[DE_EMPHASIS_MAX_DB][DE_EMPHASIS_LEVEL_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4,  5,    6,   7,   8
        {0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B},
        {0x05, 0x06, 0x07, 0x09, 0x0A, 0x0B, 0x0C, 0x0E, 0x0F},
        {0x07, 0x08, 0x0A, 0x0B, 0x0D, 0x0F, 0x10, 0x12, 0x14},
        {0x0A, 0x0D, 0x0F, 0x12, 0x14, 0x17, 0x19, 0x1C, 0x1E}};

    int table_offset26_3_1[DE_EMPHASIS_MAX_DB][DE_EMPHASIS_LEVEL_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4,  5,    6,   7,   8
        {0x04, 0x04, 0x05, 0x05, 0x06, 0x06, 0x07, 0x07, 0x07},
        {0x04, 0x04, 0x05, 0x05, 0x06, 0x06, 0x07, 0x07, 0x07},
        {0x04, 0x04, 0x05, 0x05, 0x06, 0x06, 0x07, 0x07, 0x07},
        {0x04, 0x04, 0x05, 0x05, 0x06, 0x06, 0x07, 0x07, 0x07},
    };

    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;   // 0x152600

    int offset41_7_2  = 0;
    int offset41_13_8 = 0;
    int offset26_3_1  = 0;
    u16 u16Temp       = 0;

    if ((db < 0) || (db >= DE_EMPHASIS_MAX_DB))
    {
        pr_err("%s , bad db = 0x%X\n", __func__, db);
        return;
    }

    if ((level < 0) || (level >= DE_EMPHASIS_LEVEL_MAX))
    {
        pr_err("%s , bad level = 0x%X\n", __func__, level);
        return;
    }

    offset41_7_2  = table_offset41_7_2[db][level];
    offset41_13_8 = table_offset41_13_8[db][level];
    offset26_3_1  = table_offset26_3_1[db][level];

    //*** Bank 0x1526 h0041 => bit7_02
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_41);
    // printk("%s , pre Bank 0x1526 0x41 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0X0FC);
    u16Temp |= (offset41_7_2 << 2);
    priv->oreg16((GHC_PHY_D + REG_ID_41), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_41);
    // printk("%s , after Bank 0x1526 0x41 = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h0041 => bit13_8
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_41);
    // printk("%s , pre Bank 0x1526 0x41 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0X03F00);
    u16Temp |= (offset41_13_8 << 8);
    priv->oreg16((GHC_PHY_D + REG_ID_41), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_41);
    // printk("%s , after Bank 0x1526 0x41 = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h0026 => bit3_1
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_26);
    // printk("%s , pre Bank 0x1526 0x26 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0X0E);
    u16Temp |= (offset26_3_1 << 1);
    priv->oreg16((GHC_PHY_D + REG_ID_26), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_26);
    // printk("%s , after Bank 0x1526 0x26 = 0x%X\n", __func__, u16Temp);
}

void hal_sata_set_VppLevel(struct sgs_sataphy *priv, int gen, int level)
{
    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;   // 0x152600
    int           table_offset26_3_1[DE_EMPHASIS_LEVEL_MAX] = {0x04, 0x04, 0x05, 0x05, 0x06, 0x06, 0x07, 0x07, 0x07};

    int table_offset41_7_2[SATA_MAX_GEN][DE_EMPHASIS_LEVEL_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4,  5,    6,   7,   8
        {0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x2F},
        {0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x2F},
        {0x14, 0x19, 0x1E, 0x23, 0x28, 0x2D, 0x32, 0x37, 0x3C},
    };

    int offset26_3_1 = 0;
    int offset41_7_2 = 0;
    u16 u16Temp;

    if ((gen == SATA_GEN1) && (level < 0 || level > DE_EMPHASIS_LEVEL_0p8))
    {
        pr_err("%s , bad gen = 0x%0X level = 0x%X\n", __func__, gen, level);
        return;
    }

    if ((gen == SATA_GEN2) && (level < 0 || level > DE_EMPHASIS_LEVEL_0p9))
    {
        pr_err("%s , bad gen = 0x%0X level = 0x%X\n", __func__, gen, level);
        return;
    }

    if ((gen == SATA_GEN3) && (level < 0 || level > DE_EMPHASIS_LEVEL_1p2))
    {
        pr_err("%s , bad gen = 0x%0X level = 0x%X\n", __func__, gen, level);
        return;
    }

    //*** Bank 0x143D h0F => bit12= 1 , opposite to hal_sata_set_db_level()
    // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
    // printk("%s , pre Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);
    // u16Temp &= ~(0x01 << 12);
    // priv->oreg16((GHC_PHY2_ANA + REG_ID_0F), u16Temp);
    // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
    // printk("%s , after Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);

    offset41_7_2 = table_offset41_7_2[gen][level];
    offset26_3_1 = table_offset26_3_1[level];

    //*** Bank 0x1526 h0041 => bit7_2
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_41);
    // printk("%s , pre Bank 0x1526 0x41 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0X0FC);
    u16Temp |= (offset41_7_2 << 2);
    priv->oreg16((GHC_PHY_D + REG_ID_41), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_41);
    // printk("%s , after Bank 0x1526 0x41 = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h0026 => bit3_1
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_26);
    // printk("%s , pre Bank 0x1526 0x26 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0X0E);
    u16Temp |= (offset26_3_1 << 1);
    priv->oreg16((GHC_PHY_D + REG_ID_26), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_26);
    // printk("%s , after Bank 0x1526 0x26 = 0x%X\n", __func__, u16Temp);

    return;
}

void hal_sata_set_cts_pattern(struct sgs_sataphy *priv, struct _sgs_phy_adjust *phy_adj)
{
    int table_offset46_15_0[3][SATA_CTS_PATTERN_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4
        {0x2802, 0x2802, 0x2802, 0x4802, 0x2802}, // done
        {0x2802, 0x2802, 0x2802, 0x4802, 0x2802}, // done
        {0x2802, 0x2802, 0x2802, 0x4802, 0x2802}, // done
    };

    int table_offset7D_15_0_head[3][SATA_CTS_PATTERN_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4
        {0x0005, 0x0003, 0x0007, 0x0000, 0x0005}, // done
        {0x0005, 0x0003, 0x0007, 0x0000, 0x0005}, // done
        {0x0005, 0x0003, 0x0007, 0x0000, 0x0005}, // done
    };

    int table_offset7C_15_0[3][SATA_CTS_PATTERN_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4
        {0x5555, 0x3333, 0x8E1C, 0x2C2C, 0x32B3}, // done
        {0x5555, 0x3333, 0x8E1C, 0x2C2C, 0x32B3}, // done
        {0x5555, 0x3333, 0x8E1C, 0x2C2C, 0x32B3}, // done
    };

    int table_offset7D_15_0_tail[3][SATA_CTS_PATTERN_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4
        {0x0015, 0x0013, 0x0017, 0x0000, 0x0015}, // done
        {0x0015, 0x0013, 0x0017, 0x0000, 0x0015}, // done
        {0x0015, 0x0013, 0x0017, 0x0000, 0x0015}, // done
    };
    /*
        int table_offset21_15_0[3][SATA_CTS_PATTERN_MAX] = {
            // 0 ,  1 ,  2,  3 ,  4
            {0x0004, 0x0004, 0x0004, 0x0004, 0x0004},
            {0x0008, 0x0008, 0x0008, 0x0008, 0x0008},
            {0x0010, 0x0010, 0x0010, 0x0010, 0x0010},
        };
    */
    u16 u16Temp;

    int offset7C_15_0      = 0;
    int offset7D_15_0_head = 0;
    int offset7D_15_0_tail = 0;
    int offset46_15_0      = 0;
    //    int offset21_15_0      = 0;

    unsigned long GHC_PHY_D   = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;    // 0x152600
    unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya; // BASE_REG_SATA0_PHYA_PA;    //  0x152700

    if ((phy_adj->test_gen < 0) || (phy_adj->test_gen >= SATA_MAX_GEN))
    {
        pr_err("%s , bad test_gen = 0x%X\n", __func__, phy_adj->test_gen);
        return;
    }

    if ((phy_adj->cts_pattern < 0) || (phy_adj->cts_pattern >= SATA_CTS_PATTERN_MAX))
    {
        pr_err("%s , bad cts_pattern = 0x%X\n", __func__, phy_adj->cts_pattern);
        return;
    }

    offset7D_15_0_head = table_offset7D_15_0_head[phy_adj->test_gen][phy_adj->cts_pattern];
    offset7D_15_0_tail = table_offset7D_15_0_tail[phy_adj->test_gen][phy_adj->cts_pattern];

    offset7C_15_0 = table_offset7C_15_0[phy_adj->test_gen][phy_adj->cts_pattern];
    offset46_15_0 = table_offset46_15_0[phy_adj->test_gen][phy_adj->cts_pattern];

    //    offset21_15_0 = table_offset21_15_0[phy_adj->test_gen][phy_adj->cts_pattern];

    //*** Bank 0x1526 h0A => bit8 = 0x01
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0A);
    // printk("%s , pre Bank 0x1526 0x0A = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x1 << 8);
    u16Temp |= (0x1 << 8);
    priv->oreg16((GHC_PHY_D + REG_ID_0A), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0A);
    // printk("%s , after Bank 0x1526 0x0A = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h29 => bit1 = 0x01
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_29);
    // printk("%s , pre Bank 0x1526 0x29 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x1 << 1);
    u16Temp |= (0x1 << 1);
    priv->oreg16((GHC_PHY_D + REG_ID_29), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_29);
    // printk("%s , after Bank 0x1526 0x29 = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h0B => bit0 = 0x01
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0B);
    // printk("%s , pre Bank 0x1526 0x0B = 0x%X\n", __func__ , u16Temp);
    u16Temp &= ~(0x1 << 0);
    u16Temp |= (0x1 << 0);
    priv->oreg16((GHC_PHY_D + REG_ID_0B), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0B);
    // printk("%s , after Bank 0x1526 0x0B = 0x%X\n", __func__ , u16Temp);

    //*** Bank 0x1526 h46 , bit15~0
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_46);
    // printk("%s , pre Bank 0x1526 0x46 = 0x%X\n", __func__, u16Temp);
    priv->oreg16((GHC_PHY_D + REG_ID_46), offset46_15_0);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_46);
    // printk("%s , after Bank 0x1526 0x46 = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1527 h7D , bit15~0  head
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_7D);
    // printk("%s , pre Bank 0x1527 0x7D = 0x%X\n", __func__, u16Temp);
    priv->oreg16((GHC_PHY_ANA + REG_ID_7D), offset7D_15_0_head);
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_7D);
    // printk("%s , after Bank 0x1527 0x7D = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1527 h7C , bit15~0  head
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_7C);
    // printk("%s , pre Bank 0x1527 0x7C = 0x%X\n", __func__, u16Temp);
    priv->oreg16((GHC_PHY_ANA + REG_ID_7C), offset7C_15_0);
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_7C);
    // printk("%s , after Bank 0x1527 0x7C = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1527 h7D , bit15~0  tail
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_7D);
    // printk("%s , pre Bank 0x1527 0x7D = 0x%X\n", __func__, u16Temp);
    priv->oreg16((GHC_PHY_ANA + REG_ID_7D), offset7D_15_0_tail);
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_7D);
    // printk("%s , after Bank 0x1527 0x7D = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1527 h21 , bit10~8 , 0x00 or 0x01 or 0x02
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_21);
    // printk("%s , pre Bank 0x1527 0x21 = 0x%X\n", __func__, u16Temp);

    u16Temp &= ~(0x07 << 8);

    if (phy_adj->test_gen == SATA_GEN1)
    {
        u16Temp |= (0x02 << 8);
    }
    else if (phy_adj->test_gen == SATA_GEN2)
    {
        u16Temp |= (0x01 << 8);
    }
    else if (phy_adj->test_gen == SATA_GEN3)
    {
        u16Temp |= (0x00 << 8);
    }

    priv->oreg16((GHC_PHY_ANA + REG_ID_21), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_ANA + REG_ID_21);
    // printk("%s , after Bank 0x1527 0x21 = 0x%X\n", __func__, u16Temp);
}

void hal_sata_set_de_emphasis(struct sgs_sataphy *priv, struct _sgs_phy_adjust *phy_adj)
{
    u16 u16Temp;

    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;    // 0x152600
    // unsigned long GHC_PHY_ANA  = (unsigned long) priv->res_phya;//BASE_REG_SATA0_PHYA_PA;    //  0x152700
    // unsigned long GHC_GP_CTRL  = (unsigned long) priv->res_gpctrl;//BASE_REG_SATA0_GP_CTRL_PA; //  0x152800
    // unsigned long MISC_PA      = (unsigned long) priv->res_ahci_misc;//BASE_REG_SATA0_MISC_PA;

    //*** Bank 0x1526 h00A => bit6~5= 0x03 , bit1~0 = 0x03
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0A);
    // printk("%s , pre Bank 0x1526 0x0A = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x063);
    u16Temp |= 0x063;
    priv->oreg16((GHC_PHY_D + REG_ID_0A), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0A);
    // printk("%s , after Bank 0x1526 0x0A = 0x%X\n", __func__, u16Temp);

    //***this setting has in phy_init(), Bank 0x1526 h26 => bit0= 1

    /*****
    // 0x143D, offset 0x0F = 1 , emphasis mode
    // 0x143D, offset 0x0F = 0 , vpp level
    // choice one mode
    *****/

    //*** Bank 0x1526 h002F => bit15_12 = 0x00
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2F);
    // printk("%s , pre Bank 0x1526 0x2F = 0x%X\n", __func__, u16Temp);
    //  u16Temp &= ~(0x3 << 14);
    //  u16Temp |= (0x2 << 14);
    //  u16Temp &= ~(0x0C000);
    u16Temp &= ~(0x0F000);
    priv->oreg16((GHC_PHY_D + REG_ID_2F), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2F);
    // printk("%s , after Bank 0x1526 0x2F = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h2A => bit14~13 = 0x00 , bit1~0 = 0x02
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
    // printk("%s , pre Bank 0x1526 0x2A = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x06003);
    u16Temp |= 0x02;
    priv->oreg16((GHC_PHY_D + REG_ID_2A), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
    // printk("%s , after Bank 0x1526 0x2A = 0x%X\n", __func__, u16Temp);

    //***this setting has in phy_init(),  Bank 0x1526 h002A => bit3_2 = 0x00 or 0x01 or 0x02

    if (phy_adj->dmhs.enable == 1)
    {
        //*** Bank 0x143D h0F => bit12= 1
        // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
        // printk("%s , pre Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);
        // u16Temp |= (0x01 << 12);
        // priv->oreg16((GHC_PHY2_ANA + REG_ID_0F), u16Temp);
        // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
        // printk("%s , after Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);

        hal_sata_set_testGen(priv, SATA_GEN3); // 2 = gen3
        // printk("%s , enable de-emphasis force change to test Gen3\n", __func__);
        // printk("%s , if cts_pattern active , please set cts_pattern again\n", __func__);
        phy_adj->test_gen = SATA_GEN3; // 2 = gen3
        hal_sata_set_db_level(priv, phy_adj->dmhs.db, phy_adj->dmhs.level);
    }
    else
    {
        //*** Bank 0x143D h0F => bit12= 0 , opposite to hal_sata_set_db_level()
        // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
        // printk("%s , pre Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);
        // u16Temp &= ~(0x01 << 12);
        // priv->oreg16((GHC_PHY2_ANA + REG_ID_0F), u16Temp);
        // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
        // printk("%s , after Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);

        hal_sata_set_testGen(priv, phy_adj->test_gen);
        hal_sata_set_VppLevel(priv, phy_adj->test_gen, phy_adj->dmhs.level);
    }
}

void hal_sata_prepare_disk_Dmhs(struct sgs_sataphy *priv)
{
    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;   // 0x152600
    u16           u16Temp;

    //*** Bank 0x1526 h00A => bit1~0 = 0x03 , bit6~5 = 0x00
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0A);
    // printk("%s , pre Bank 0x1526 0x0A = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x063);
    u16Temp |= 0x03;
    priv->oreg16((GHC_PHY_D + REG_ID_0A), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0A);
    // printk("%s , after Bank 0x1526 0x0A = 0x%X\n", __func__, u16Temp);

    //***this setting has in phy_init(), Bank 0x1526 h26 => bit0= 1

    //*** Bank 0x143D h0F => bit12= 1
    // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
    // printk("%s , pre Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);
    // u16Temp |= (0x01 << 12);
    // priv->oreg16((GHC_PHY2_ANA + REG_ID_0F), u16Temp);
    // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
    // printk("%s , after Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h002F => bit15_12 = 0x00
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2F);
    // printk("%s , pre Bank 0x1526 0x2F = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x0F000);
    priv->oreg16((GHC_PHY_D + REG_ID_2F), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2F);
    // printk("%s , after Bank 0x1526 0x2F = 0x%X\n", __func__, u16Temp);

    //*** Bank 0x1526 h2A => bit14~13 = 0x00 , bit1~0 = 0x02
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
    // printk("%s , pre Bank 0x1526 0x2A = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0x06000);
    u16Temp |= 0x02;
    priv->oreg16((GHC_PHY_D + REG_ID_2A), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
    // printk("%s , after Bank 0x1526 0x2A = 0x%X\n", __func__, u16Temp);

    //***this setting work with phy_mode,Bank 0x1526 h2A , bit3~2 = 0x00 or 0x01 or 0x02
}

void hal_sata_set_disk_Gen12_VppLevel(struct sgs_sataphy *priv, int gen, int level)
{
    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;   // 0x152600

    int table_offset28_5_0[DE_EMPHASIS_LEVEL_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4,  5,    6,   7,  8
        0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x2F,
    };

    int table_offset3F_7_2[DE_EMPHASIS_LEVEL_MAX] = {
        // 0 ,  1 ,  2,  3 ,  4,  5,    6,   7,  8
        0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x2F,
    };

    int table_offset26_3_1[DE_EMPHASIS_LEVEL_MAX] = {
        // 0 , 1 ,  2,  3 ,  4,  5,  6,  7,  8
        0x04, 0x04, 0x05, 0x05, 0x06, 0x06, 0x07, 0x07, 0x07,
    };

    int offset26_3_1 = 0;
    int offset28_5_0 = 0;
    int offset3F_7_2 = 0;
    u16 u16Temp;

    if ((gen == SATA_GEN1) && (level < 0 || level > DE_EMPHASIS_LEVEL_0p8))
    {
        pr_err("%s , bad gen = 0x%0X level = 0x%X\n", __func__, gen, level);
        return;
    }
    else if ((gen == SATA_GEN2) && (level < 0 || level > DE_EMPHASIS_LEVEL_0p9))
    {
        pr_err("%s , bad gen = 0x%0X level = 0x%X\n", __func__, gen, level);
        return;
    }
    /*
        else
        {
            pr_err("%s , bad gen = 0x%0X \n", __func__, gen);
            return;
        }
    */
    // pr_err("%s, port = 0x%X , gen = 0x%X , level = 0x%X \n", __func__, portNum, gen, level);

    offset28_5_0 = table_offset28_5_0[level];
    offset26_3_1 = table_offset26_3_1[level];
    offset3F_7_2 = table_offset3F_7_2[level];

    if (gen == SATA_GEN1)
    {
        //*** Bank 0x1526 h0028 => bit5_0
        //*** Bank 0x1526 h0028 => bit13_8 = 0x00
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_28);
        // printk("%s , pre Bank 0x1526 0x28 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X3F);
        u16Temp &= ~(0X3F << 8);
        u16Temp |= (offset28_5_0);
        priv->oreg16((GHC_PHY_D + REG_ID_28), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_28);
        // printk("%s , after Bank 0x1526 0x28 = 0x%X\n", __func__, u16Temp);
    }
    else if (gen == SATA_GEN2)
    {
        //*** Bank 0x1526 h003F => bit7_2
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_3F);
        // printk("%s , pre Bank 0x1526 0x3F = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X0FC);
        u16Temp &= ~(0X3F << 8);
        u16Temp |= (offset3F_7_2 << 2);
        priv->oreg16((GHC_PHY_D + REG_ID_3F), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_3F);
        // printk("%s , after Bank 0x1526 0x3F = 0x%X\n", __func__, u16Temp);
    }

    //*** Bank 0x1526 h0026 => bit3_1
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_26);
    // printk("%s , pre Bank 0x1526 0x26 = 0x%X\n", __func__, u16Temp);
    u16Temp &= ~(0X0E);
    u16Temp |= (offset26_3_1 << 1);
    priv->oreg16((GHC_PHY_D + REG_ID_26), u16Temp);
    u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_26);
    // printk("%s , after Bank 0x1526 0x26 = 0x%X\n", __func__, u16Temp);

    return;
}

void ss_sata_applyDmhs(int portNum, struct sgs_sataphy *priv, struct _sgs_phy_adjust *phy_adj)
{ //  apply to disk
    // unsigned long GHC_PHY_D    = (unsigned long) priv->res_phyd;//BASE_REG_SATA0_PHYD_PA;   // 0x152600
    //  u16 u16Temp = 0;

    if (priv->tx_gen1_gen2_vpp[0] != 0xFF && priv->tx_gen1_gen2_vpp[0] <= DE_EMPHASIS_LEVEL_0p8)
    { // Gen1 Vppdiff 0.4/0.5/0.6/0.7/0.8
        hal_sata_prepare_disk_Dmhs(priv);
        hal_sata_set_disk_Gen12_VppLevel(priv, SATA_GEN1, priv->tx_gen1_gen2_vpp[0]);
    }
    /*
    else
    {
        pr_err("%s , bad Gen1 Vpp = 0x%X \n", __func__, priv->tx_gen1_gen2_vpp[0]);
    }
    */

    if (priv->tx_gen1_gen2_vpp[1] != 0xFF && priv->tx_gen1_gen2_vpp[1] <= DE_EMPHASIS_LEVEL_0p9)
    { // Gen2 Vppdiff 0.4/0.5/0.6/0.7/0.8/0.9
        hal_sata_prepare_disk_Dmhs(priv);
        hal_sata_set_disk_Gen12_VppLevel(priv, SATA_GEN2, priv->tx_gen1_gen2_vpp[1]);
    }
    /*
    else
    {
        pr_err("%s , bad Gen2 Vpp = 0x%X \n", __func__, priv->tx_gen1_gen2_vpp[1]);
    }
    */

    if ((priv->tx_gen3_de_emphasis[0] == 0) && (priv->tx_gen3_de_emphasis[2] < DE_EMPHASIS_LEVEL_MAX))
    { // Gen3 Vppdiff 0.4/0.5/0.6/0.7/0.8/0.9/1.0/1.1

        hal_sata_prepare_disk_Dmhs(priv);
        hal_sata_set_VppLevel(priv, SATA_GEN3, priv->tx_gen3_de_emphasis[2]);
    }
    else if ((priv->tx_gen3_de_emphasis[0] == 1)
             && ((priv->tx_gen3_de_emphasis[1] < DE_EMPHASIS_MAX_DB)
                 && (priv->tx_gen3_de_emphasis[2] < DE_EMPHASIS_LEVEL_MAX)))
    { // -1.5db/-2.5db/-3.5db  // vpp diff 0.4/0.5/0.6/0.7/0.8/0.9/1.0/1.1

        hal_sata_prepare_disk_Dmhs(priv);

        //*** Bank 0x143D h0F => bit12= 1 , opposite to hal_sata_set_db_level()
        // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
        // printk("%s , pre Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);
        // u16Temp |= (0x01 << 12);
        // priv->oreg16((GHC_PHY2_ANA + REG_ID_0F), u16Temp);
        // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_0F);
        // printk("%s , after Bank 0x143D 0x0F = 0x%X\n", __func__, u16Temp);

        phy_adj->dmhs.enable = priv->tx_gen3_de_emphasis[0];
        phy_adj->dmhs.db     = priv->tx_gen3_de_emphasis[1];
        phy_adj->dmhs.level  = priv->tx_gen3_de_emphasis[2];

        // hal_sata_set_testGen(portNum, SATA_GEN3); // 2 = gen3
        //  printk("%s , enable de-emphasis force change to test Gen3\n", __func__);
        //  printk("%s , if cts_pattern active , please set cts_pattern again\n", __func__);
        phy_adj->test_gen = SATA_GEN3; // 2 = gen3
        hal_sata_set_db_level(priv, phy_adj->dmhs.db, phy_adj->dmhs.level);

        phy_adj->new_de_emphasis = 1;
    }
    /*
    else
    {
        pr_err("%s, bad Gen3 [1]= 0x%X, [2]= 0x%X \n", __func__, priv->tx_gen3_de_emphasis[1],
               priv->tx_gen3_de_emphasis[2]);
    }
    */
}

void ss_sata_applyRxEq(int portNum, struct sgs_sataphy *priv)
{
    u16           u16Temp;
    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // BASE_REG_SATA0_PHYD_PA;   // 0x152600

    // if (priv->rx_eq_ctle != 0xFF && priv->rx_eq_ctle < 0x1F)
    //{ // CTLE , *** Bank 0x143D h002B , bit4~0

    // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_2B);
    //  printk("%s , pre Bank 0x143D 0x2B = 0x%X\n", __func__, u16Temp);
    // u16Temp &= ~(0X001F);
    // u16Temp |= (priv->rx_eq_ctle);
    // priv->oreg16((GHC_PHY2_ANA + REG_ID_2B), u16Temp);
    // u16Temp = priv->ireg16(GHC_PHY2_ANA + REG_ID_2B);
    //  printk("%s , after Bank 0x143D 0x2B = 0x%X\n", __func__, u16Temp);
    //}

    if (priv->rx_eq_rs1[0] != 0xFF && priv->rx_eq_rs1[1] < 4)
    { // RS1 Gen1  //*** Bank 0x1526 h0034 , bit11~10

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_34);
        // printk("%s , pre Bank 0x1526 0x34 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X0C00);
        u16Temp |= (priv->rx_eq_rs1[0] << 10);
        priv->oreg16((GHC_PHY_D + REG_ID_34), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_34);
        // printk("%s , after Bank 0x1526 0x34 = 0x%X\n", __func__, u16Temp);
    }

    if (priv->rx_eq_rs1[1] != 0xFF && priv->rx_eq_rs1[1] < 4)
    { // RS1 Gen2  //*** Bank 0x1526 h0042 , bit9~8

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , pre Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X0300);
        u16Temp |= (priv->rx_eq_rs1[1] << 8);
        priv->oreg16((GHC_PHY_D + REG_ID_42), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , after Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
    }

    if (priv->rx_eq_rs1[2] != 0xFF && priv->rx_eq_rs1[2] < 4)
    { // RS1 Gen3  //*** Bank 0x1526 h0042 , bit10~11

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , pre Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X0C00);
        u16Temp |= (priv->rx_eq_rs1[2] << 10);
        priv->oreg16((GHC_PHY_D + REG_ID_42), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , after Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
    }

    if (priv->rx_eq_rs2[0] != 0xFF && priv->rx_eq_rs2[0] < 4)
    { // RS2 Gen1  //*** Bank 0x1526 h0034 , bit13~12

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_34);
        // printk("%s , pre Bank 0x1526 0x34 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X3000);
        u16Temp |= (priv->rx_eq_rs2[0] << 12);
        priv->oreg16((GHC_PHY_D + REG_ID_34), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_34);
        // printk("%s , after Bank 0x1526 0x34 = 0x%X\n", __func__, u16Temp);
    }

    if (priv->rx_eq_rs2[1] != 0xFF && priv->rx_eq_rs2[1] < 4)
    { // RS2 Gen2  //*** Bank 0x1526 h0042 , bit13~12

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , pre Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0X3000);
        u16Temp |= (priv->rx_eq_rs2[1] << 12);
        priv->oreg16((GHC_PHY_D + REG_ID_42), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , after Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
    }

    if (priv->rx_eq_rs2[2] != 0xFF && priv->rx_eq_rs2[2] < 4)
    { // RS2 Gen3  //*** Bank 0x1526 h0042 , bit15~14

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , pre Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
        u16Temp &= ~(0XC000);
        u16Temp |= (priv->rx_eq_rs2[2] << 14);
        priv->oreg16((GHC_PHY_D + REG_ID_42), u16Temp);
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_42);
        // printk("%s , after Bank 0x1526 0x42 = 0x%X\n", __func__, u16Temp);
    }
}
