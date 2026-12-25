/*
 * mdrv_sata_common.c- Sgs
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

int ahci_port_apply_hd_link(struct ata_link *link)
{
    struct ata_host *      host  = link->ap->host;
    struct ahci_host_priv *hpriv = host->private_data;
    struct sgs_sataphy *   priv  = hpriv->plat_data;
    // void __iomem *          mmio        = priv->res_ahci;//NULL;
    unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya; // BASE_REG_SATA0_PHYA_PA; //  0x152700

    u32       sstatus, scontrol, tmp;
    const int count = 5;
    int       i     = 0;

    // if ((CamOsChipRevision() >= 0x02))
    //{ // pre-apply_hd_link
    // pr_err("%s, 6+%d\n", __func__, __LINE__);
    priv->oreg16((GHC_PHY_ANA + REG_ID_30), 0x104E); //  0x1527 0x30 104e
    //}

    sata_scr_read(link, SCR_CONTROL, &scontrol);
    scontrol = (scontrol & 0x0f0) | 0x300;
    ata_msleep(link->ap, 1);
    sata_scr_write_flush(link, SCR_CONTROL, scontrol);

    ata_msleep(link->ap, 2);
    if (sata_scr_read(link, SCR_STATUS, &sstatus))
        return -1;

    tmp = (sstatus >> 4) & 0xf;
    // printk("%s , sstatus = 0x%X , hd_link = 0x%X \n", __func__, sstatus, priv->hd_link);

    if (tmp == priv->hd_link)
        return 0;

    for (i = 0; i < count; i++)
    {
        /* issue phy wake/reset */
        sata_scr_read(link, SCR_CONTROL, &scontrol);
        scontrol = (scontrol & 0x0f0) | 0x301;
        sata_scr_write_flush(link, SCR_CONTROL, scontrol);

        ata_msleep(link->ap, 1);

        scontrol = (scontrol & 0x0f0) | 0x300;
        sata_scr_write_flush(link, SCR_CONTROL, scontrol);

        ata_msleep(link->ap, 2);
        sata_scr_read(link, SCR_STATUS, &sstatus);
        tmp = (sstatus >> 4) & 0xf;
        if (tmp == priv->hd_link)
        {
            printk("%s ,retry = %d success \n", __func__, i);
            return 0;
        }
    }

    printk("%s ,retry = %d fail \n", __func__, i);

    return -1;
}
EXPORT_SYMBOL(ahci_port_apply_hd_link);

int ahci_port_apply_hd_link_end(struct ata_link *link)
{
    struct ata_host *      host  = link->ap->host;
    struct ahci_host_priv *hpriv = host->private_data;
    struct sgs_sataphy *   priv  = hpriv->plat_data;
    // void __iomem *          mmio  = priv->res_ahci;//NULL;
    unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya; // BASE_REG_SATA0_PHYA_PA; //  0x143C00

    // pr_err("%s, 6+%d\n", __func__, __LINE__);
    // if ((CamOsChipRevision() >= 0x02))
    //{
    {
        // pr_err("%s, 6+%d\n", __func__, __LINE__);
        priv->oreg16((GHC_PHY_ANA + REG_ID_30), 0x100E); //  0x1527 0x30 100e
    }

    return 0;
}
EXPORT_SYMBOL(ahci_port_apply_hd_link_end);

void ss_sata_ssc_enable(struct ata_link *link, bool enable, unsigned int spd)
{
    struct ata_host *      host  = link->ap->host;
    struct ahci_host_priv *hpriv = host->private_data;
    struct sgs_sataphy *   priv  = hpriv->plat_data;
    // void __iomem *          mmio  = priv->res_ahci;//NULL;
    unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya; // BASE_REG_SATA0_PHYA_PA; //  0x152700

    if (priv->ssc_mode != 1)
        return;

    // pr_err("%s, enable = %d\n", __func__, enable);

    if (enable)
    {
        //*** Bank 0x1527 h0044 => 0x0000
        priv->oreg16((GHC_PHY_ANA + REG_ID_44), 0x0000);
        udelay(10);

        if ((spd == 0) || (spd == 1))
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
    udelay(100);
}
EXPORT_SYMBOL_GPL(ss_sata_ssc_enable);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("sgs Semiconductor");
MODULE_DESCRIPTION("SGS AHCI SATA COMMON FUNTION");
