/*
 * mhal_sata_host.c- Sgs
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
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/version.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <registers.h>
#include <mhal_sata_host.h>
#include "ms_platform.h"
#include "mdrv_sata_phy.h"

#define GET_REG8_ADDR(x, y)  (x + (y)*2)
#define GET_REG16_ADDR(x, y) (x + (y)*4)
#define RIU_BASE_ADDR        0xFD000000

//#define BASE_REG_OTP3_PA GET_BASE_ADDR_BY_BANK(BASE_REG_RIU_PA, 0x102300)

void _MHal_SATA_Trim_init(struct sgs_sataphy *priv)
{
#if OTP_USED_DIS

#else
    u16 u16Temp   = 0;
    u16 u16Otp_48 = 0, u16Otp_49 = 0, u16Otp_4A = 0;
    // unsigned long port_base = priv->res_ahci_port0; //   BASE_REG_SATA0_SNPS_PORT0_PA; //   0x1A2880<<1
    unsigned long GHC_PHY_D = (unsigned long)priv->res_phyd; // 0x152600
    // unsigned long GHC_PHY2_ANA = priv->res_phya2; //  BASE_REG_SATA0_PHYA_2_PA; //  0x143D00

    u16Otp_48 = priv->ireg16(BASE_REG_OTP3_PA + REG_ID_48);
    u16Otp_49 = priv->ireg16(BASE_REG_OTP3_PA + REG_ID_49);
    u16Otp_4A = priv->ireg16(BASE_REG_OTP3_PA + REG_ID_4A);

    printk("%s ,u16Otp_48 = 0x%X, u16Otp_49 = 0x%X , u16Otp_4A = 0x%X\n", __func__, u16Otp_48, u16Otp_49, u16Otp_4A);

    if ((priv->port_id == 0) && (u16Otp_49 & BIT0))
    {
        // SATA_TX_R50 trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0B);
        u16Temp |= 0x0010;
        priv->oreg16((GHC_PHY_D + REG_ID_0B), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
        u16Temp &= ~(0x0F80);
        u16Temp |= ((u16Otp_48 & 0x1F) << 7); // read bit[4:0] to bit[11:7]
        priv->oreg16((GHC_PHY_D + REG_ID_2A), u16Temp);

        // SATA_RX_R50 trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0E);
        u16Temp |= 0x0004;
        priv->oreg16((GHC_PHY_D + REG_ID_0E), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_3C);
        u16Temp &= ~(0x01F0);
        u16Temp |= (((u16Otp_48 & 0x3E0) >> 5) << 4); // read bit[9:5] to bit[8:4]
        priv->oreg16((GHC_PHY_D + REG_ID_3C), u16Temp);

        // SATA_TX_R50_IBIAS trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_46);
        u16Temp |= (0x01 << 13);
        priv->oreg16((GHC_PHY_D + REG_ID_46), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_50);
        u16Temp &= ~(0x0FC00);
        u16Temp |= (u16Otp_48 & 0x0FC00); // read bit[15:10] to bit[15:10]
        priv->oreg16((GHC_PHY_D + REG_ID_50), u16Temp);

        printk("SATA_TX_R50 trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_2A) >> 7) & 0x1F);
        printk("SATA_RX_R50 trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_3C) >> 4) & 0x1F);
        printk("SATA_TX_R50_IBIAS trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_50) >> 10) & 0x3F);
        u16Temp = 1;
    }

    if ((priv->port_id == 1) && (u16Otp_4A & BIT1))
    {
        // SATA_TX_R50 trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0B);
        u16Temp |= 0x0010;
        priv->oreg16((GHC_PHY_D + REG_ID_0B), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
        u16Temp &= ~(0x0F80);
        u16Temp |= (((u16Otp_49 & 0x3E) >> 1) << 7); // read bit[5:1] to bit[11:7]
        priv->oreg16((GHC_PHY_D + REG_ID_2A), u16Temp);

        // SATA_RX_R50 trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0E);
        u16Temp |= 0x0004;
        priv->oreg16((GHC_PHY_D + REG_ID_0E), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_3C);
        u16Temp &= ~(0x01F0);
        u16Temp |= (((u16Otp_49 & 0x7C0) >> 6) << 4); // read bit[10:6] to bit[8:4]
        priv->oreg16((GHC_PHY_D + REG_ID_3C), u16Temp);

        // SATA_TX_R50_IBIAS trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_46);
        u16Temp |= (0x01 << 13);
        priv->oreg16((GHC_PHY_D + REG_ID_46), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_50);
        u16Temp &= ~(0x0FC00);
        u16Temp |= ((((u16Otp_4A & 0x01) << 5) | ((u16Otp_49 & 0xF800) >> 11))
                    << 10); // read bit[0] | read bit[15:11] to bit[15:10]
        priv->oreg16((GHC_PHY_D + REG_ID_50), u16Temp);

        printk("SATA_TX_R50 trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_2A) >> 7) & 0x1F);
        printk("SATA_RX_R50 trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_3C) >> 4) & 0x1F);
        printk("SATA_TX_R50_IBIAS trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_50) >> 10) & 0x3F);
        u16Temp = 1;
    }

    if (u16Temp == 0)
    {
        pr_err("%s ,sata%d use default trim\n", __func__, priv->port_id);

        // SATA_TX_R50 trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0B);
        u16Temp |= 0x0010;
        priv->oreg16((GHC_PHY_D + REG_ID_0B), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_2A);
        u16Temp &= ~(0x0F80);
        u16Temp |= (0x0010 << 7);
        priv->oreg16((GHC_PHY_D + REG_ID_2A), u16Temp);
        printk("SATA_TX_R50 trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_2A) >> 7) & 0x1F);

        // SATA_RX_R50 trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_0E);
        u16Temp |= 0x0004;
        priv->oreg16((GHC_PHY_D + REG_ID_0E), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_3C);
        u16Temp &= ~(0x01F0);
        u16Temp |= (0x0010 << 4);
        priv->oreg16((GHC_PHY_D + REG_ID_3C), u16Temp);
        printk("SATA_RX_R50 trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_3C) >> 4) & 0x1F);

        // SATA_TX_R50_IBIAS trim
        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_46);
        u16Temp |= (0x01 << 13);
        priv->oreg16((GHC_PHY_D + REG_ID_46), u16Temp);

        u16Temp = priv->ireg16(GHC_PHY_D + REG_ID_50);
        u16Temp &= ~(0xFC00);
        u16Temp |= (0x28 << 10);
        priv->oreg16((GHC_PHY_D + REG_ID_50), u16Temp);
        printk("SATA_TX_R50_IBIAS trim = 0x%04X\n", (priv->ireg16(GHC_PHY_D + REG_ID_50) >> 10) & 0x3F);
    }
#endif
}

int _MHal_SATA_Power_On(struct sgs_sataphy *priv)
{
#if CLK_USED_DIS
    return 0;
#else
    struct device_node *dev_node = NULL;
    struct clk **       sata_clks;
    struct clk *        clk_parent;
    int                 num_parents, i;

#if CONFIG_OF

    if (priv->port_id == 0)
        dev_node = of_find_compatible_node(NULL, NULL, SGS_SATA_DTS_NAME);
    if (priv->port_id == 1)
        dev_node = of_find_compatible_node(NULL, NULL, SGS_SATA1_DTS_NAME);
    // printk("%s , 6+0\n", __func__);
    if (!dev_node)
        return -ENODEV;

    num_parents = of_clk_get_parent_count(dev_node);
    if (num_parents > 0)
    {
        sata_clks = kzalloc((sizeof(struct clk *) * num_parents), GFP_KERNEL);
        if (sata_clks == NULL)
        {
            printk("[SATA%d]kzalloc failed!\n", priv->port_id);
            return -ENOMEM;
        }

        // enable all clk
        for (i = 0; i < num_parents; i++)
        {
            sata_clks[i] = of_clk_get(dev_node, i);
            if (IS_ERR(sata_clks[i]))
            {
                printk("Fail to get SATA%d clk!\n", priv->port_id);
                clk_put(sata_clks[i]);
                kfree(sata_clks);
                return -ENXIO;
            }

            /* Get parent clock */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 7, 0)
            clk_parent = clk_hw_get_parent_by_index(__clk_get_hw(sata_clks[i]), 0)->clk;
#else
            clk_parent = clk_get_parent_by_index(sata_clks[i], 0);
#endif
            if (IS_ERR(clk_parent))
            {
                printk("[SATA%d]can't get parent clock\n", priv->port_id);
                clk_put(sata_clks[i]);
                kfree(sata_clks);
                return -ENXIO;
            }
            /* Set clock parent */
            clk_set_parent(sata_clks[i], clk_parent);
            clk_prepare_enable(sata_clks[i]);
            clk_put(sata_clks[i]);
        }
        kfree(sata_clks);
    }

    // printk("%s , 6+1\n", __func__);
    return 0;
#else
    return -1;
#endif
#endif
}

// void MHal_SATA_Clock_Config(u32 misc_base, u32 port_base, bool enable)
void MHal_SATA_Clock_Config(struct sgs_sataphy *priv, bool enable)
{
    u16           u16Temp;
    unsigned long MISC_PA = (unsigned long)priv->res_ahci_misc;
    // int           portId  = 0;

    // Enable MAC Clock, bank is chip dependent
    // [0] phy clk gated
    // [1] phy clk invert
    // [3:2] 0: 108M
    // [8] clk gated
    // [9] clk invert
    // [11:10] 0: 432M
    // printk("%s , line = %d , enable = %d \n", __func__, __LINE__, enable);

    if (enable)
    {
        //*** Bank 0x143A h0000 => clear bit 12
        u16Temp = priv->ireg16(MISC_PA + REG_ID_00);
        u16Temp &= ~(0x1000); // reg_sata_swrst_all
        priv->oreg16((MISC_PA + REG_ID_00), u16Temp);

        if (_MHal_SATA_Power_On(priv))
        {
            printk("[SATA%d] Can't control clock with dtb, set registers directly!\n", priv->port_id);
            if (priv->port_id == 0)
            {
                priv->oreg16(BASE_REG_CLKGEN_PA + REG_ID_6E, 0x0000); //*** Bank 0x1038 h006E => 0x0000
                priv->oreg16(BASE_REG_CLKGEN_PA + REG_ID_6C, 0x0000); //*** Bank 0x1038 h006C => 0x0000
                priv->oreg16(BASE_REG_CLKGEN_PA + REG_ID_46, 0x0000); //*** Bank 0x1038 h0046 => 0x0000
            }

            if (priv->port_id == 1)
            {
                // Turn On SATA2 clock
                priv->oreg16(BASE_REG_CLKGEN_PA + REG_ID_6E, 0x0000); //*** Bank 0x1038 h006E => 0x0000
                priv->oreg16(BASE_REG_CLKGEN_PA + REG_ID_6C, 0x0000); //*** Bank 0x1038 h006C => 0x0000
                priv->oreg16(BASE_REG_CLKGEN_PA + REG_ID_47, 0x0000); //*** Bank 0x1038 h0047 => 0x0000
            }
        }

        /*This function must run after "Bank 0x143A h0000 => clear bit 12" and clock enable  */
        _MHal_SATA_Trim_init(priv);
    }
    else
    {
        u16Temp = priv->ireg16(MISC_PA + REG_ID_00);
        u16Temp |= 0x1000; // reg_sata_swrst_all
        priv->oreg16((MISC_PA + REG_ID_00), u16Temp);
    }

    printk("[SATA%d] Clock : %s\n", priv->port_id, (enable ? "ON" : "OFF"));
}

u32 MHal_SATA_get_max_speed(void)
{
    return E_PORT_SPEED_GEN3;
}
// EXPORT_SYMBOL_GPL(MHal_SATA_get_max_speed);

// void MHal_SATA_Setup_Port_Implement(u32 misc_base, u32 port_base, u32 hba_base)
void MHal_SATA_Setup_Port_Implement(struct sgs_sataphy *priv)
{
    //    void *mmio = priv->res_ahci_port0-0x100 ;

    //  Init FW to trigger controller
    priv->oreg32((unsigned long)(priv->res_ahci) + (SS_HOST_CAP), 0x00000000);

    // Port Implement
    priv->oreg32((unsigned long)(priv->res_ahci) + (SS_HOST_PORTS_IMPL), 0x00000001);
    priv->oreg32((unsigned long)(priv->res_ahci_port0) + (SS_PORT_CMD), 0x00000000);
}
// EXPORT_SYMBOL_GPL(MHal_SATA_Setup_Port_Implement);
