/*
 * mdrv_sata1_phy.c - Sgs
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

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/printk.h>
#include <linux/time.h>
#include <linux/timer.h>

#include "mdrv_sata_phy.h"
#include "mhal_sata_host.h"
#include "mhal_sata_host_ahci.h"
#include "ms_msys.h"
#include "ms_platform.h"
#include <cam_os_wrapper.h>

#define SGS_SATA1PHY_DTS_NAME "sgs, sata1phy"
static struct phy_provider *sata1phy_provider;
static struct sgs_sataphy * ssphy1_priv;

static int n_ports = 1; // config sata ports //TBD

extern int g_hd_link1[4];

struct _sgs_phy_adjust phy_adj1;

static int sgs_sata1phy_calibrate(struct phy *phy)
{
    // struct sgs_sataphy *priv = phy_get_drvdata(phy);
    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

static int sgs_sata1phy_set_mode(struct phy *phy, enum phy_mode mode, int submode)
{
    // struct sgs_sataphy *priv  = phy_get_drvdata(phy);
    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

static int sgs_sata1phy_reset(struct phy *phy)
{
    // struct sgs_sataphy *priv = phy_get_drvdata(phy);
    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

static int sgs_sata1phy_power_off(struct phy *phy)
{
    // struct sgs_sataphy *priv = phy_get_drvdata(phy);
    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

static int sgs_sata1phy_power_on(struct phy *phy)
{
    // struct sgs_sataphy *priv = phy_get_drvdata(phy);
    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

int __ss_sata_get_phy_mode1(struct sgs_sataphy *priv)
{
    struct device_node *    dev_node;
    struct platform_device *pdev;
    int                     phy_mode               = 2;
    u32                     ssc_mode               = 0;
    u32                     tx_gen1_gen2_vpp[2]    = {0xFF, 0xFF};
    u32                     tx_gen3_de_emphasis[3] = {0xFF, 0xFF, 0xFF};

    // u32 rx_eq_cs[3]  = {0xFF, 0xFF, 0xFF};
    u32 rx_eq_ctle   = 0xFF;
    u32 rx_eq_rs1[3] = {0xFF, 0xFF, 0xFF};
    u32 rx_eq_rs2[3] = {0xFF, 0xFF, 0xFF};

    dev_node = of_find_compatible_node(NULL, NULL, SGS_SATA1PHY_DTS_NAME);

    if (!dev_node)
        return -ENODEV;

    pdev = of_find_device_by_node(dev_node);
    if (!pdev)
    {
        of_node_put(dev_node);
        return -ENODEV;
    }

    of_property_read_u32(dev_node, "phy_mode", &phy_mode);
    of_property_read_u32(dev_node, "tx_ssc_mode", &ssc_mode);

    printk("[SATA1] phy_mode =%d , tx_ssc_mode = 0x%X\n", phy_mode, ssc_mode);
    of_property_read_u32_array(dev_node, "tx_gen1_gen2_Vpp", tx_gen1_gen2_vpp, 2);
    of_property_read_u32_array(dev_node, "tx_gen3_de_emphasis", tx_gen3_de_emphasis, 3);
    // of_property_read_u32_array(dev_node, "rx_eq_cs", rx_eq_cs, 3);
    of_property_read_u32(dev_node, "rx_eq_ctle", &rx_eq_ctle);
    of_property_read_u32_array(dev_node, "rx_eq_rs1", rx_eq_rs1, 3);
    of_property_read_u32_array(dev_node, "rx_eq_rs2", rx_eq_rs2, 3);

    if ((tx_gen1_gen2_vpp[0] != 0xFF) || (tx_gen1_gen2_vpp[1] != 0xFF))
    {
        printk("[SATA1] tx_gen1_gen2_Vpp = 0x%X, 0x%X\n", tx_gen1_gen2_vpp[0], tx_gen1_gen2_vpp[1]);
    }

    if (tx_gen3_de_emphasis[0] != 0xFF)
    {
        printk("[SATA1] tx_gen3_de_emphasis = 0x%X, 0x%X, 0x%X\n", tx_gen3_de_emphasis[0], tx_gen3_de_emphasis[1],
               tx_gen3_de_emphasis[2]);
    }

    /*
    if ((rx_eq_cs[0] != 0xFF) || (rx_eq_cs[1] != 0xFF) || (rx_eq_cs[2] != 0xFF))
    {
        printk("[SATA1] rx_eq_cs = 0x%X, 0x%X, 0x%X\n", rx_eq_cs[0], rx_eq_cs[1],
    rx_eq_cs[2]);
    }
    */

    if (rx_eq_ctle != 0xFF)
    {
        printk("[SATA1] rx_eq_ctle = 0x%X\n", rx_eq_ctle);
    }

    if ((rx_eq_rs1[0] != 0xFF) || (rx_eq_rs1[1] != 0xFF) || (rx_eq_rs1[2] != 0xFF))
    {
        printk("[SATA1] rx_eq_rs1 = 0x%X, 0x%X, 0x%X\n", rx_eq_rs1[0], rx_eq_rs1[1], rx_eq_rs1[2]);
    }

    if ((rx_eq_rs2[0] != 0xFF) || (rx_eq_rs2[1] != 0xFF) || (rx_eq_rs2[2] != 0xFF))
    {
        printk("[SATA1] rx_eq_rs2 = 0x%X, 0x%X, 0x%X\n", rx_eq_rs2[0], rx_eq_rs2[1], rx_eq_rs2[2]);
    }

    priv->phy_mode               = phy_mode;
    priv->ssc_mode               = ssc_mode;
    priv->tx_gen1_gen2_vpp[0]    = tx_gen1_gen2_vpp[0];
    priv->tx_gen1_gen2_vpp[1]    = tx_gen1_gen2_vpp[1];
    priv->tx_gen3_de_emphasis[0] = tx_gen3_de_emphasis[0];
    priv->tx_gen3_de_emphasis[1] = tx_gen3_de_emphasis[1];
    priv->tx_gen3_de_emphasis[2] = tx_gen3_de_emphasis[2];
    priv->rx_eq_ctle             = rx_eq_ctle;
    priv->rx_eq_rs1[0]           = rx_eq_rs1[0];
    priv->rx_eq_rs1[1]           = rx_eq_rs1[1];
    priv->rx_eq_rs1[2]           = rx_eq_rs1[2];
    priv->rx_eq_rs2[0]           = rx_eq_rs2[0];
    priv->rx_eq_rs2[1]           = rx_eq_rs2[1];
    priv->rx_eq_rs2[2]           = rx_eq_rs2[2];
    priv->hd_link                = phy_mode + 1;

    return phy_mode;
}

static ssize_t sata_link_store1(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    return 0;
}

static ssize_t sata_link_show1(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *       str     = buf;
    int          i       = 0;
    const int    nGen    = 4;
    unsigned int nStrLen = PAGE_SIZE;

    str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "link1 : 0, G1, G2,G3 \n");

    for (i = 0; i < nGen; ++i)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "link1[%d] = %d ,", i, g_hd_link1[i]);
    }

    str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "\n");

    return str - buf;
}

DEVICE_ATTR(sata_dump, 0644, sata_link_show1, sata_link_store1);

static ssize_t sata_de_emphasis_store1(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int nArg   = 0;
    int db     = 0;
    int enable = 0;
    int level  = 0;

    nArg = sscanf(buf, "%d %d %d", &enable, &db, &level);
    if (3 != nArg)
    {
        pr_err("[%s] invalid argument\n", __FUNCTION__);
        pr_err("usage:\n");
        pr_err("echo [enable] [db] [level]  > de_emphasis\n");
        pr_err("enable = 0 or 1\n");
        pr_err(
            "enable = 0 , db= [0,1,2] --> db value no active, refer to gen "
            "parameter, Gen1/Gen2/Gen3 work with their "
            "seperate level\n");
        pr_err("enable = 1 , db= 0 --> Gen3 run -1.5db\n");
        pr_err("enable = 1 , db= 1 --> Gen3 run -2.5db\n");
        pr_err("enable = 1 , db= 2 --> Gen3 run -3.5db\n");
        pr_err("level= 0 --> 0.4\n");
        pr_err("level= 1 --> 0.5\n");
        pr_err("level= 2 --> 0.6\n");
        pr_err("level= 3 --> 0.7\n");
        pr_err("level= 4 --> 0.8\n");
        pr_err("level= 5 --> 0.9 , with Gen3/Gen2 can apply, Gen1   can not apply\n");
        pr_err(
            "level= 6 --> 1.0 , with Gen3 can apply       , Gen1/2 can not "
            "apply\n");
        pr_err(
            "level= 7 --> 1.1 , with Gen3 can apply       , Gen1/2 can not "
            "apply\n");
        goto out;
    }

    if ((enable != 0) && (enable != 1))
    {
        pr_err("%s , not correct enable = %d\n", __func__, enable);
        goto out;
    }

    if (!((db >= DE_EMPHASIS_1p5_DB) && (db < DE_EMPHASIS_MAX_DB)))
    {
        pr_err("%s , not correct db = %d\n", __func__, db);
        goto out;
    }

    if (!((level >= DE_EMPHASIS_LEVEL_0p4) && (level < DE_EMPHASIS_LEVEL_MAX)))
    {
        pr_err("%s , not correct level = %d\n", __func__, level);
        goto out;
    }

    phy_adj1.dmhs.enable = enable;
    phy_adj1.dmhs.level  = level;
    phy_adj1.dmhs.db     = db;

    hal_sata_set_de_emphasis(ssphy1_priv, &phy_adj1);
    phy_adj1.new_de_emphasis = 1;
out:
    return count;
}

static ssize_t sata_de_emphasis_show1(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *       str     = buf;
    unsigned int nStrLen = PAGE_SIZE;

    if (phy_adj1.new_de_emphasis == 0)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "no set new de_emphasis , using default setting\n");

        goto out;
    }

    str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "Gen3 de_emphasis now is %s \n",
                         (phy_adj1.dmhs.enable == 1) ? ("enable") : ("disable"));

    if (phy_adj1.dmhs.enable == 1)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "current run on %s mode\n",
                             (phy_adj1.dmhs.db == 0)
                                 ? ("Gen3 -1.5db")
                                 : ((phy_adj1.dmhs.db == 1)
                                        ? ("Gen3 -2.5db")
                                        : ((phy_adj1.dmhs.db == 2) ? ("Gen3 -3.5db") : ("Gen3 -6.0db"))));
        //        "Gen3 -1.5db"
        //        "Gen3 -2.5db"
        //        "Gen3 -3.5db"
        //        "Gen3 -6.0db"
    }
    else
    {
        str +=
            CamOsSnprintf(str, nStrLen - (int)(str - buf), "current run on %s mode\n",
                          (phy_adj1.test_gen == 3) ? ("Gen3 Vppdiff")
                                                   : ((phy_adj1.test_gen == 2) ? ("Gen2 Vppdiff") : ("Gen1 Vppdiff")));
    }

    if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_0p4)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 0.4\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_0p5)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 0.5\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_0p6)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 0.6\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_0p7)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 0.7\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_0p8)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 0.8\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_0p9)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 0.9\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_1p0)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 1.0\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_1p1)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 1.1\n");
    }
    else if (phy_adj1.dmhs.level == DE_EMPHASIS_LEVEL_1p2)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is 1.2\n");
    }
    else
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now level is unknow , %d \n", phy_adj1.dmhs.level);
    }

out:
    pr_err("usage:\n");
    pr_err("echo [enable] [db] [level]  > de_emphasis\n");
    pr_err("enable = 0 or 1\n");
    pr_err(
        "enable = 0 , db= [0,1,2] --> db value no active, refer to gen "
        "parameter, Gen1/Gen2/Gen3 work with their "
        "seperate level\n");
    pr_err("enable = 1 , db= 0 --> Gen3 run -1.5db\n");
    pr_err("enable = 1 , db= 1 --> Gen3 run -2.5db\n");
    pr_err("enable = 1 , db= 2 --> Gen3 run -3.5db\n");
    pr_err("level= 0 --> 0.4\n");
    pr_err("level= 1 --> 0.5\n");
    pr_err("level= 2 --> 0.6\n");
    pr_err("level= 3 --> 0.7\n");
    pr_err("level= 4 --> 0.8\n");
    pr_err("level= 5 --> 0.9 , with Gen3/Gen2 can apply, Gen1   can not apply\n");
    pr_err("level= 6 --> 1.0 , with Gen3 can apply       , Gen1/2 can not apply\n");
    pr_err("level= 7 --> 1.1 , with Gen3 can apply       , Gen1/2 can not apply\n");

    return str - buf;
}
DEVICE_ATTR(de_emphasis, 0644, sata_de_emphasis_show1, sata_de_emphasis_store1);

static ssize_t cts_pattern_store1(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int nArg    = 0;
    int pattern = 0;

    nArg = sscanf(buf, "%d", &pattern);
    if (1 != nArg)
    {
        pr_err("[%s] invalid argument\n", __FUNCTION__);
        pr_err("usage:\n");
        pr_err("echo [pattern] > cts_pattern\n");
        pr_err("pattern= 0 --> HFTP\n");
        pr_err("pattern= 1 --> MFTP\n");
        pr_err("pattern= 2 --> LFTP\n");
        pr_err("pattern= 3 --> LBP\n");
        pr_err("pattern= 4 --> SSOP\n");

        goto out;
    }

    if (!((pattern >= 0) && (pattern <= 4)))
    {
        pr_err("%s , not correct pattern %d\n", __func__, pattern);
        goto out;
    }

    phy_adj1.cts_pattern     = pattern;
    phy_adj1.new_cts_pattern = 1;

    hal_sata_set_cts_pattern(ssphy1_priv, &phy_adj1);

    pr_err("\n\nnow cts patern is \n");

    if (phy_adj1.cts_pattern == 0)
    {
        pr_err("HFTP\n");
    }
    else if (phy_adj1.cts_pattern == 1)
    {
        pr_err("MFTP\n");
    }
    else if (phy_adj1.cts_pattern == 2)
    {
        pr_err("LFTP\n");
    }
    else if (phy_adj1.cts_pattern == 3)
    {
        pr_err("LBP\n");
    }
    else
    {
        pr_err("SSOP\n");
    }
out:
    return count;
}

static ssize_t cts_pattern_show1(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *       str     = buf;
    unsigned int nStrLen = PAGE_SIZE;

    if (phy_adj1.new_cts_pattern == 0)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "no set new pattern, using default setting\n");
        goto out;
    }

    if (phy_adj1.cts_pattern == 0)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now pattern is HFTP\n");
    }
    else if (phy_adj1.cts_pattern == 1)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now pattern is MFTP\n");
    }
    else if (phy_adj1.cts_pattern == 2)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now pattern is LFTP\n");
    }
    else if (phy_adj1.cts_pattern == 3)
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now pattern is LBP\n");
    }
    else
    {
        str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "now pattern is SSOP\n");
    }

    str +=
        CamOsSnprintf(str, nStrLen - (int)(str - buf), "gen now is %s \n",
                      (phy_adj1.test_gen == 3) ? ("6.0Gbps") : ((phy_adj1.test_gen == 2) ? ("3.0Gbps") : ("1.5Gbps")));

out:
    pr_err("usage:\n");
    pr_err("echo [pattern] > cts_pattern\n");
    pr_err("pattern= 0 --> HFTP\n");
    pr_err("pattern= 1 --> MFTP\n");
    pr_err("pattern= 2 --> LFTP\n");
    pr_err("pattern= 3 --> LBP\n");
    pr_err("pattern= 4 --> SSOP\n");

    return str - buf;
}
DEVICE_ATTR(cts_pattern, 0644, cts_pattern_show1, cts_pattern_store1);

static ssize_t test_gen_store1(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int nArg     = 0;
    int test_gen = 0;

    nArg = sscanf(buf, "%d", &test_gen);
    if (1 != nArg)
    {
        pr_err("[%s] invalid argument\n", __FUNCTION__);
        pr_err("usage:\n");
        pr_err("echo [test_gen] > test_gen\n");
        pr_err("test gen= 0 --> pattern gen output 1.5Gbps\n");
        pr_err("test gen= 1 --> pattern gen output 3.0Gbps\n");
        pr_err("test gen= 2 --> pattern gen output 6.0Gbps\n");
        goto out;
    }

    if (test_gen != 0 && test_gen != 1 && test_gen != 2)
    {
        pr_err("%s , not correct test_gen %d\n", __func__, test_gen);
        goto out;
    }
    phy_adj1.test_gen = test_gen;
    hal_sata_set_testGen(ssphy1_priv, phy_adj1.test_gen);
out:
    return count;
}

static ssize_t test_gen_show1(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *       str     = buf;
    unsigned int nStrLen = PAGE_SIZE;

    str +=
        CamOsSnprintf(str, nStrLen - (int)(str - buf), "test_gen now is %s \n",
                      (phy_adj1.test_gen == 2) ? ("6.0Gbps") : ((phy_adj1.test_gen == 1) ? ("3.0Gbps") : ("1.5Gbps")));

    pr_err("usage:\n");
    pr_err("echo [test_gen] > test_gen\n");
    pr_err("test gen= 0 --> pattern gen output 1.5Gbps\n");
    pr_err("test gen= 1 --> pattern gen output 3.0Gbps\n");
    pr_err("test gen= 2 --> pattern gen output 6.0Gbps\n");

    return str - buf;
}
DEVICE_ATTR(test_gen, 0644, test_gen_show1, test_gen_store1);

static ssize_t test_ssc_store1(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int nArg     = 0;
    int test_ssc = 0;

    nArg = sscanf(buf, "%d", &test_ssc);
    if (1 != nArg)
    {
        pr_err("[%s] invalid argument\n", __FUNCTION__);
        pr_err("usage:\n");
        pr_err("echo [test_ssc] > test_ssc\n");
        pr_err("test ssc= 0 --> disable test ssc\n");
        pr_err("test ssc= 1 --> enable test ssc\n");
        goto out;
    }

    if (test_ssc != 0 && test_ssc != 1)
    {
        pr_err("%s , not correct test_ssc %d\n", __func__, test_ssc);
        goto out;
    }
    phy_adj1.test_ssc = test_ssc;
    hal_sata_set_testSsc(ssphy1_priv, phy_adj1.test_ssc, phy_adj1.test_gen);
out:
    return count;
}

static ssize_t test_ssc_show1(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *       str     = buf;
    unsigned int nStrLen = PAGE_SIZE;

    str += CamOsSnprintf(str, nStrLen - (int)(str - buf), "test_ssc now is %s \n",
                         (phy_adj1.test_ssc == 1) ? ("enable") : ("disable"));

    pr_err("usage:\n");
    pr_err("echo [test_ssc] > test_ssc\n");
    pr_err("test ssc= 0 --> disable test ssc\n");
    pr_err("test ssc= 1 --> enable test ssc\n");

    return str - buf;
}

DEVICE_ATTR(test_ssc, 0644, test_ssc_show1, test_ssc_store1);

static int sgs_sata1phy_init(struct phy *phy)
{
    struct sgs_sataphy *priv = phy_get_drvdata(phy);

    ss_sata_init(priv, priv->phy_mode, n_ports);

    ss_sata_applySetting(1, priv->hpriv);

    ss_sata_applyDmhs(1, priv, &phy_adj1);

    if (alloc_chrdev_region(&priv->dev_no, 0, 1, "sata1") == 0)
    {
        int Major           = MAJOR(priv->dev_no);
        priv->attribute_dev = MKDEV(Major, 0);
        priv->sysfs_dev     = device_create(msys_get_sysfs_class(), NULL, priv->attribute_dev, NULL, "sata1");
    } /*replace device_create_file -> CamDeviceCreateFile*/
    device_create_file(priv->sysfs_dev, &dev_attr_sata_dump);

    device_create_file(priv->sysfs_dev, &dev_attr_de_emphasis);
    device_create_file(priv->sysfs_dev, &dev_attr_cts_pattern);
    device_create_file(priv->sysfs_dev, &dev_attr_test_gen);
    device_create_file(priv->sysfs_dev, &dev_attr_test_ssc);

    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

static int sgs_sata1phy_exit(struct phy *phy)
{
    struct sgs_sataphy *priv = phy_get_drvdata(phy);

    device_remove_file(priv->sysfs_dev, &dev_attr_sata_dump);
    device_remove_file(priv->sysfs_dev, &dev_attr_de_emphasis);
    device_remove_file(priv->sysfs_dev, &dev_attr_cts_pattern);
    device_remove_file(priv->sysfs_dev, &dev_attr_test_gen);
    device_remove_file(priv->sysfs_dev, &dev_attr_test_ssc);
    device_destroy(msys_get_sysfs_class(), priv->attribute_dev);
    unregister_chrdev_region(priv->dev_no, 1);

    // dev_info(&phy->dev, "%s\n", __func__);
    return 0;
}

static const struct phy_ops sgs_sata1phy_ops = {
    .init      = sgs_sata1phy_init,
    .exit      = sgs_sata1phy_exit,
    .power_on  = sgs_sata1phy_power_on,
    .power_off = sgs_sata1phy_power_off,
    .set_mode  = sgs_sata1phy_set_mode,
    .reset     = sgs_sata1phy_reset,
    .calibrate = sgs_sata1phy_calibrate,
    .owner     = THIS_MODULE,
};

static struct sata_phy_data m6p_sataphy1_data = {
    .revision = 1,
};

static const struct of_device_id sgs_sata1phy_dt_ids[] = {{
                                                              .compatible = "sgs, sata1phy",
                                                              .data       = &m6p_sataphy1_data,
                                                          },
                                                          {}};
MODULE_DEVICE_TABLE(of, sgs_sata1phy_dt_ids);

static int sgs_sata1phy_probe(struct platform_device *pdev)
{
    struct device_node *       np = pdev->dev.of_node;
    struct phy *               phy;
    struct device *            dev = &pdev->dev;
    struct sgs_sataphy *       priv_phy;
    const struct of_device_id *of_match_id;
    struct resource *          res;

    of_match_id = of_match_device(sgs_sata1phy_dt_ids, dev);
    if (!of_match_id)
    {
        dev_err(dev, "sata1 phy missing match\n");
        return -EINVAL;
    }

    if (!of_match_id->data)
    {
        dev_info(dev, "No extra sata1 phy data\n");
    }

    priv_phy = devm_kzalloc(dev, sizeof(*priv_phy), GFP_KERNEL);
    if (!priv_phy)
    {
        dev_err(dev, "devm_kzalloc failed for sata1 phy private data.\n");
        return -ENOMEM;
    }

    res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "phyd");
    // pr_err("%s , res->start = 0x%llX , res->end = 0x%llX\n", __func__ ,
    // res->start, res->end );
    //     priv_phy->res_phyd = devm_ioremap_resource(dev, res);
    priv_phy->res_phyd = (void *)((u32)res->start);
    //#ifdef CONFIG_ARM64
    //    priv_phy->res_phyd = (void *)(res->start + MS_IO_OFFSET);
    //#else
    //    priv_phy->res_phyd = (void *)((u32)(res->start + MS_IO_OFFSET));
    //#endif
    if (IS_ERR(priv_phy->res_phyd))
        return PTR_ERR(priv_phy->res_phyd);

    res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "phya");
    // pr_err("%s , res->start = 0x%llX , res->end = 0x%llX\n", __func__ ,
    // res->start, res->end );
    //     priv_phy->res_phya = devm_ioremap_resource(dev, res);
    priv_phy->res_phya = (void *)((u32)res->start);
    if (IS_ERR(priv_phy->res_phya))
        return PTR_ERR(priv_phy->res_phya);

    res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "gpctrl");
    // pr_err("%s , res->start = 0x%llX , res->end = 0x%llX\n", __func__ ,
    // res->start, res->end );
    //     priv_phy->res_phya = devm_ioremap_resource(dev, res);
    priv_phy->res_gpctrl = (void *)((u32)res->start);
    if (IS_ERR(priv_phy->res_gpctrl))
        return PTR_ERR(priv_phy->res_gpctrl);

    res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "ahci_misc");
    // pr_err("%s , res->start = 0x%llX , res->end = 0x%llX\n", __func__ ,
    // res->start, res->end );
    //    priv_phy->res_ahci_misc = devm_ioremap_resource(dev, res);
    priv_phy->res_ahci_misc = (void *)((u32)res->start);
    if (IS_ERR(priv_phy->res_ahci_misc))
        return PTR_ERR(priv_phy->res_ahci_misc);

#ifdef CONFIG_ARCH_MERCURY6P
    res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "phya2");
    // pr_err("%s , res->start = 0x%llX , res->end = 0x%llX\n", __func__ ,
    // res->start, res->end );
    //     priv_phy->res_phya2 = devm_ioremap_resource(dev, res);
    priv_phy->res_phya2 = (void *)((u32)res->start);
    if (IS_ERR(priv_phy->res_phya2))
        return PTR_ERR(priv_phy->res_phya2);
#endif

    phy = devm_phy_create(dev, np, &sgs_sata1phy_ops);
    if (IS_ERR(phy))
    {
        dev_err(dev, "failed to create sata1 PHY\n");
        return PTR_ERR(phy);
    }

    priv_phy->phy      = phy;
    priv_phy->dev      = dev;
    priv_phy->phy_data = (struct sata_phy_data *)of_match_id->data;
    phy_set_drvdata(phy, priv_phy);
    sata1phy_provider = devm_of_phy_provider_register(dev, of_phy_simple_xlate);

    memset(&phy_adj1, 0, sizeof(phy_adj1));

    priv_phy->tx_gen1_gen2_vpp[0] = priv_phy->tx_gen1_gen2_vpp[1] = 0xFF;
    priv_phy->tx_gen3_de_emphasis[0] = priv_phy->tx_gen3_de_emphasis[1] = priv_phy->tx_gen3_de_emphasis[2] = 0xFF;

    // priv_phy->rx_eq_cs[0] = priv_phy->rx_eq_cs[1] = priv_phy->rx_eq_cs[2] =
    // 0xFF;
    priv_phy->rx_eq_ctle   = 0xFF;
    priv_phy->rx_eq_rs1[0] = priv_phy->rx_eq_rs1[1] = priv_phy->rx_eq_rs1[2] = 0xFF;
    priv_phy->rx_eq_rs2[0] = priv_phy->rx_eq_rs2[1] = priv_phy->rx_eq_rs2[2] = 0xFF;
    __ss_sata_get_phy_mode1(priv_phy);
    // priv->phy_mode = phy_mode;
    // priv->ssc_mode = ssc_mode1;
    priv_phy->ireg8  = sgs_sata_inreg8;
    priv_phy->ireg16 = sgs_sata_inreg16;
    priv_phy->ireg32 = sgs_sata_inreg32;
    priv_phy->oreg8  = sgs_sata_outreg8;
    priv_phy->oreg16 = sgs_sata_outreg16;
    priv_phy->oreg32 = sgs_sata_outreg32;
    ssphy1_priv      = priv_phy;

    phy_adj1.test_gen = 0;
    phy_adj1.test_ssc = 0;

    return PTR_ERR_OR_ZERO(sata1phy_provider);
}

static int sgs_sata1phy_remove(struct platform_device *pdev)
{
    struct device *dev = &pdev->dev;

    devm_of_phy_provider_unregister(dev, sata1phy_provider);
    devm_kfree(dev, ssphy1_priv);
    return 0;
}

static struct platform_driver sgs_sata1phy_driver = {
    .probe  = sgs_sata1phy_probe,
    .remove = sgs_sata1phy_remove,
    .driver =
        {
            .name           = "sgs-sata1phy",
            .of_match_table = sgs_sata1phy_dt_ids,
        },
};

module_platform_driver(sgs_sata1phy_driver);

MODULE_ALIAS("platform:sgs-sata1-phy");
MODULE_AUTHOR("sgs Semiconductor");
MODULE_DESCRIPTION("Sgs SATA1 PHY driver");
MODULE_LICENSE("GPL v2");
