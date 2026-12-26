/*
 * mdrv_sata_phy.h - Sgs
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

#ifndef __SGS_SATA_PHY_H__
#define __SGS_SATA_PHY_H__

#include <linux/phy/phy.h>

struct sata_phy_data
{
    const char *label;
    /*Later chips default revision 2, legacy chips are revision 1.*/
    u32 revision;
    u32 has_phy_trim_val;
};

struct sgs_sataphy
{
    struct device *        ahci_dev;
    struct device *        dev;
    struct phy *           phy;
    spinlock_t             lock;
    struct device *        sysfs_dev;     // for node /sys/class/sgs/
    dev_t                  dev_no;        // for dynamic major number allocation
    dev_t                  attribute_dev; // for dynamic major number allocation
    struct ahci_host_priv *hpriv;
    struct sata_phy_data * phy_data;
    int                    port_id;

    void __iomem *res_phyd;
    void __iomem *res_phya;
    void __iomem *res_gpctrl;
#ifdef CONFIG_ARCH_MERCURY6P
    void __iomem *res_phya2;
#endif
    void __iomem *res_ahci;
    void __iomem *res_ahci_port0;
    void __iomem *res_ahci_misc;

    int          hd_link;
    unsigned int bFirstOOB;
    int          phy_mode;

    bool ssc_mode;

    u32 tx_gen1_gen2_vpp[2];
    u32 tx_gen3_de_emphasis[3];
    // u32 rx_eq_cs[3];
    u32 rx_eq_ctle;
    u32 rx_eq_rs1[3];
    u32 rx_eq_rs2[3];

    void (*oreg8)(unsigned long reg_addr, u32 val);
    void (*oreg16)(unsigned long reg_addr, u32 val);
    void (*oreg32)(unsigned long reg_addr, u32 val);
    u8 (*ireg8)(unsigned long reg_addr);
    u16 (*ireg16)(unsigned long reg_addr);
    u32 (*ireg32)(unsigned long reg_addr);
};

#endif
