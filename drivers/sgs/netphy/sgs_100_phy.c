/*
 * sgs_100_phy.c- Sgs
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
#include <linux/phy.h>
#include <linux/module.h>
#include <linux/delay.h>

//-------------------------------------------------------------------------------------------------
//  Driver Compiler Options
//-------------------------------------------------------------------------------------------------
#define NETPHYINFO_ENABLE 0

//-------------------------------------------------------------------------------------------------
//  Local Defines
//-------------------------------------------------------------------------------------------------
#if NETPHYINFO_ENABLE
#define NETPHY_PRINT(x, args...) \
    {                            \
        printk(x, ##args);       \
    }
#else
#define NETPHY_PRINT(x, args...) \
    {                            \
    }
#endif

#define SGS_100_PHY_ID     0x11112222
#define SGS_100_PHY_ID_MSK 0xffffffff

typedef struct
{
    int cnt_restart;
} sgs_phy_priv_t;

//-------------------------------------------------------------------------------------------------
//  Implementation
//-------------------------------------------------------------------------------------------------
extern int albany_config_init(void);

static int sgs_phy_config_init(struct phy_device *phydev)
{
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
    // phy_write(phydev, MII_BMCR, 0x1000);
    // phy_write(phydev, MII_BMCR, 0x1000);
    // return genphy_config_init(phydev);
    albany_config_init();
    return 0;
}

static int sgs_phy_reset(struct phy_device *phydev)
{
#if 0
    phy_write(phydev, MII_BMCR, BMCR_RESET);
    msleep(50);
    phy_write(phydev, MII_BMCR, 0);
    msleep(10);
    phy_write(phydev, MII_BMCR, 0x1000);
    phy_write(phydev, MII_BMCR, 0x1000);
#endif
    return 0;
}

#define PHY_AN(phydev, cnt)                                                        \
    {                                                                              \
        (cnt)++;                                                                   \
        if (10 < (cnt))                                                            \
        {                                                                          \
            phy_write((phydev), MII_BMCR, 0x1200);                                 \
            NETPHY_PRINT("[%s][%d] restart an process\n", __FUNCTION__, __LINE__); \
            (cnt) = 0;                                                             \
            return 1;                                                              \
        }                                                                          \
    }

static int sgs_phy_patch(struct phy_device *phydev)
{
    u32 hcd_link_st_ok, an_100t_link_st = 0;
    // static unsigned int phy_restart_cnt = 0;
    u32             an_state1 = 0;
    u32             an_state2 = 0;
    u32             an_state3 = 0;
    sgs_phy_priv_t *priv      = (sgs_phy_priv_t *)phydev->priv;

    if (0 == phydev->link)
    {
        return 0;
    }
    if (SPEED_100 != phydev->speed)
    {
        return 0;
    }

    hcd_link_st_ok = phy_read(phydev, 0x21);
    if (0xffff == hcd_link_st_ok)
        return 0;
    an_100t_link_st = phy_read(phydev, 0x22);
    if (0xffff == an_100t_link_st)
        return 0;

    if ((!(hcd_link_st_ok & 0x100) && ((an_100t_link_st & 0x300) == 0x200)))
    {
        // phy_restart_cnt++;
        // gu32PhyResetCount1++;
        NETPHY_PRINT("[%s][%d] hcd_link_st_ok:0x%08x, an_100t_link_st:0x%08x\n", __FUNCTION__, __LINE__, hcd_link_st_ok,
                     an_100t_link_st);
        PHY_AN(phydev, priv->cnt_restart);
    }
    else if (((hcd_link_st_ok & 0x100) && !(an_100t_link_st & 0x300)))
    {
        // phy_restart_cnt++;
        // gu32PhyResetCount1++;
        NETPHY_PRINT("[%s][%d] hcd_link_st_ok:0x%08x, an_100t_link_st:0x%08x\n", __FUNCTION__, __LINE__, hcd_link_st_ok,
                     an_100t_link_st);
        PHY_AN(phydev, priv->cnt_restart);
    }

    /* Monitor AN state*/

    an_state1 = phy_read(phydev, 0x2e);
    if (0xffff == an_state1)
        return 0;
    an_state2 = phy_read(phydev, 0x2e);
    if (0xffff == an_state2)
        return 0;
    an_state3 = phy_read(phydev, 0x2e);
    if (0xffff == an_state3)
        return 0;

    if ((an_state1 != an_state2) || (an_state1 != an_state3))
    {
        NETPHY_PRINT("[%s][%d] an_state 1:0x%08x, 2:0x%08x, 3:0x%08x\n", __FUNCTION__, __LINE__, an_state1, an_state2,
                     an_state3);
        return 0;
    }

    if ((an_state1 & 0xf000) == 0x3000)
    {
        // phy_restart_cnt++;
        // gu32PhyResetCount3++;
        NETPHY_PRINT("[%s][%d] an_state=0x%x\n", __FUNCTION__, __LINE__, an_state1);
        PHY_AN(phydev, priv->cnt_restart);
    }
    else if ((an_state1 & 0xf000) == 0x2000)
    {
        // phy_restart_cnt++;
        // gu32PhyResetCount4++;
        NETPHY_PRINT("[%s][%d] an_state=0x%x\n", __FUNCTION__, __LINE__, an_state1);
        PHY_AN(phydev, priv->cnt_restart);
    }
    return 0;
}

static int sgs_phy_update_speed_patch(struct phy_device *phydev)
{
    u32 hcd_link_st_ok = 0;
    u32 phy_speed      = 0;
    u32 detect_100m    = 0;
    u32 link_partner   = 0;

    if (0 == phydev->link)
    {
        NETPHY_PRINT("[%s][%d] link fail! phydev_link:%d\n", __FUNCTION__, __LINE__, phydev->link);
        return 0;
    }

    phy_speed = phy_read(phydev, 0x00);
    if (0xffff == phy_speed)
        return 0;
    hcd_link_st_ok = phy_read(phydev, 0x21);
    if (0xffff == hcd_link_st_ok)
        return 0;
    detect_100m = phy_read(phydev, 0x22);
    if (0xffff == detect_100m)
        return 0;
    link_partner = phy_read(phydev, 0x05);
    if (0xffff == link_partner)
        return 0;

    if (!(hcd_link_st_ok & 0x100))
    {
        NETPHY_PRINT("[%s][%d] link fail! hcd_link_st:0x%08x\n", __FUNCTION__, __LINE__, hcd_link_st_ok);
        return 0;
    }

    // in 10M case, but 100M signal
    if (!(phy_speed & 0x2000) && (detect_100m & 0x20))
    {
        if (link_partner & 0x180)
        {
            // link partner ability 100M
            NETPHY_PRINT("[%s][%d] speed change 10 -> 100\n", __FUNCTION__, __LINE__);
            phy_write((phydev), MII_BMCR, 0x1200); // auto negotiation
        }
        else
        {
            // do nothing
        }
    }

    if (phy_speed & 0x2000)
    {
        phydev->speed = SPEED_100;
        NETPHY_PRINT("[%s] SPEED_100 \n", __FUNCTION__);
    }
    else
    {
        phydev->speed = SPEED_10;
        NETPHY_PRINT("[%s] SPEED_10 \n", __FUNCTION__);
    }

    if (phy_speed & 0x100)
    {
        phydev->duplex = DUPLEX_FULL;
        NETPHY_PRINT("[%s] DUPLEX_FULL \n", __FUNCTION__);
    }
    else
    {
        phydev->duplex = DUPLEX_HALF;
        NETPHY_PRINT("[%s] DUPLEX_HALF \n", __FUNCTION__);
    }

    return 0;
}

static int sgs_phy_read_status(struct phy_device *phydev)
{
    int ret;
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);

    ret = genphy_read_status(phydev);
    // ret = _sgs_phy_read_status(phydev);
    if ((0 == ret) && (1 == phydev->link))
    {
        sgs_phy_patch(phydev);
        sgs_phy_update_speed_patch(phydev);
    }
    return ret;
}

static int sgs_phy_config_aneg(struct phy_device *phydev)
{
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
    // genphy_config_aneg(phydev);
    return genphy_config_aneg(phydev);
    // genphy_restart_aneg(phydev);
    // return 0;
}

static int sgs_phy_probe(struct phy_device *phydev)
{
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);

    phydev->priv = kzalloc(sizeof(sgs_phy_priv_t), GFP_KERNEL);
    if (NULL == phydev->priv)
        return -ENOMEM;
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
    return 0;
}

static void sgs_phy_remove(struct phy_device *phydev)
{
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
    if (phydev->priv)
    {
        kfree(phydev->priv);
    }
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
}

extern void mhal_sgs_100_phy_suspend(void);

static int sgs_phy_suspend(struct phy_device *phydev)
{
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
    mhal_sgs_100_phy_suspend();
    return 0;
}

static int sgs_phy_resume(struct phy_device *phydev)
{
    // printk("[%s][%d]\n", __FUNCTION__, __LINE__);
    return albany_config_init();
}

static struct phy_driver __maybe_unused sgs_phy_drvs[] = {
    {
        .phy_id      = SGS_100_PHY_ID,
        .phy_id_mask = SGS_100_PHY_ID_MSK,
        .name        = "SGS 10/100 Ethernet Phy",
        /* PHY_BASIC_FEATURES */
        .config_aneg = sgs_phy_config_aneg,
        .read_status = sgs_phy_read_status,
        .config_init = sgs_phy_config_init,
        .soft_reset  = sgs_phy_reset,
        .probe       = sgs_phy_probe,
        .remove      = sgs_phy_remove,
        .suspend     = sgs_phy_suspend,
        .resume      = sgs_phy_resume,
    },
};

module_phy_driver(sgs_phy_drvs);

static struct mdio_device_id __maybe_unused sgs_phy_tbl[] = {{SGS_100_PHY_ID, SGS_100_PHY_ID_MSK}, {}};
MODULE_DEVICE_TABLE(mdio, sgs_phy_tbl);

MODULE_DESCRIPTION("SGS 100 PHY driver");
MODULE_LICENSE("GPL");
