/*
 * mdr_sata_host_ahci_platform.c- Sgs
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
#include <linux/module.h>
#include <linux/pm.h>
#include <linux/device.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/libata.h>
#include <linux/ahci_platform.h>
#include <linux/acpi.h>
#include <linux/pci_ids.h>
#include <linux/printk.h>
#include <linux/timer.h>
#include <linux/time.h>

#include "ms_msys.h"
#include "ms_platform.h"
#include <cam_os_wrapper.h>

#include "libata.h"
#include "libata-transport.h"

#include "ahci.h"
#include "mdrv_sata_phy.h"
#include "mhal_sata_host.h"
#include "mhal_sata_host_ahci.h"
#include "mdrv_sata_common.h"

#define SS_DRV_NAME "ahci_sgs"

#define SGS_AHCI_SHT(drv_name) ATA_NCQ_SHT(drv_name), .shost_attrs = ahci_shost_attrs, .sdev_attrs = ahci_sdev_attrs

#define SATA_SGS_HOST_FLAGS (ATA_FLAG_SATA | ATA_FLAG_PIO_DMA | ATA_FLAG_ACPI_SATA | ATA_FLAG_AN | ATA_FLAG_NCQ)

#define PMP_GSCR_SII_POL 129

static unsigned int sgs_ahci_fill_sg(struct ata_queued_cmd *qc, void *cmd_tbl)
{
    struct scatterlist *sg;
    struct ahci_sg *    ahci_sg = cmd_tbl + AHCI_CMD_TBL_HDR_SZ;
    unsigned int        si;

    VPRINTK("ENTER\n");

    /*
     * Next, the S/G list.
     */
    for_each_sg(qc->sg, sg, qc->n_elem, si)
    {
        dma_addr_t addr   = sg_dma_address(sg);
        u32        sg_len = sg_dma_len(sg);

        // pr_err("%s , addr = 0x%llX ahci_sg[si].addr =0x%X , ahci_sg[si].addr_hi=0x%X\n", __func__, addr,
        //            cpu_to_le32(addr & 0xffffffff), cpu_to_le32((addr >> 16) >> 16));

#ifdef CONFIG_SS_SATA_AHCI_PLATFORM_HOST

#ifndef CONFIG_TEST_ALL_LINUX_MMU_MAP
        ahci_sg[si].addr    = (u32)(Chip_Phys_to_MIU(cpu_to_le32(addr & 0xffffffff)));
        ahci_sg[si].addr_hi = (u32)(Chip_Phys_to_MIU(cpu_to_le32((addr >> 16) >> 16)));
#else
        dma_addr_t miu_addr = Chip_Phys_to_MIU(addr);
        ahci_sg[si].addr    = (u32)cpu_to_le32(miu_addr & 0xffffffff);
        ahci_sg[si].addr_hi = (u32)(cpu_to_le32(miu_addr >> 16) >> 16);
#endif

#else
        ahci_sg[si].addr    = cpu_to_le32(addr & 0xffffffff);
        ahci_sg[si].addr_hi = cpu_to_le32((addr >> 16) >> 16);
#endif
        ahci_sg[si].flags_size = cpu_to_le32(sg_len - 1);

        // pr_err("%s , ahci_sg[si].addr =0x%X , ahci_sg[si].addr_hi=0x%X\n", __func__,ahci_sg[si].addr ,
        // ahci_sg[si].addr_hi );
    }

    return si;
}

static enum ata_completion_errors sgs_ahci_qc_prep(struct ata_queued_cmd *qc)
{
    struct ata_port *      ap       = qc->ap;
    struct ahci_port_priv *pp       = ap->private_data;
    int                    is_atapi = ata_is_atapi(qc->tf.protocol);
    void *                 cmd_tbl;
    u32                    opts;
    const u32              cmd_fis_len = 5; /* five dwords */
    unsigned int           n_elem;

    /*
     * Fill in command table information.  First, the header,
     * a SATA Register - Host to Device command FIS.
     */
    cmd_tbl = pp->cmd_tbl + qc->hw_tag * AHCI_CMD_TBL_SZ;

    ata_tf_to_fis(&qc->tf, qc->dev->link->pmp, 1, cmd_tbl);
    if (is_atapi)
    {
        memset(cmd_tbl + AHCI_CMD_TBL_CDB, 0, 32);
        memcpy(cmd_tbl + AHCI_CMD_TBL_CDB, qc->cdb, qc->dev->cdb_len);
    }

    n_elem = 0;
    if (qc->flags & ATA_QCFLAG_DMAMAP)
        n_elem = sgs_ahci_fill_sg(qc, cmd_tbl);

    /*
     * Fill in command slot information.
     */
    opts = cmd_fis_len | n_elem << 16 | (qc->dev->link->pmp << 12);
    if (qc->tf.flags & ATA_TFLAG_WRITE)
        opts |= AHCI_CMD_WRITE;
    if (is_atapi)
        opts |= AHCI_CMD_ATAPI | AHCI_CMD_PREFETCH;

    ahci_fill_cmd_slot(pp, qc->hw_tag, opts);

    return AC_ERR_OK;
}

static void sgs_ahci_host_stop(struct ata_host *host)
{
#ifdef CONFIG_SS_SATA_AHCI_PLATFORM_HOST
    struct device *            dev   = host->dev;
    struct ahci_platform_data *pdata = dev_get_platdata(dev);
#endif

    struct ahci_host_priv *hpriv = host->private_data;

#ifdef CONFIG_SS_SATA_AHCI_PLATFORM_HOST
    if (pdata && pdata->exit)
        pdata->exit(dev);
#endif

    ahci_platform_disable_resources(hpriv);
}

static void sgs_ahci_sw_activity(struct ata_link *link)
{
    struct ata_port *      ap  = link->ap;
    struct ahci_port_priv *pp  = ap->private_data;
    struct ahci_em_priv *  emp = &pp->em_priv[link->pmp];

    if (!(link->flags & ATA_LFLAG_SW_ACTIVITY))
        return;

    emp->activity++;
    if (!timer_pending(&emp->timer))
        mod_timer(&emp->timer, jiffies + msecs_to_jiffies(10));
}

static void sgs_ahci_sw_activity_blink(struct timer_list *t)
{
    struct ahci_em_priv *emp  = from_timer(emp, t, timer);
    struct ata_link *    link = emp->link;
    struct ata_port *    ap   = link->ap;

    unsigned long led_message = emp->led_state;
    u32           activity_led_state;
    unsigned long flags;

    led_message &= EM_MSG_LED_VALUE;
    led_message |= ap->port_no | (link->pmp << 8);

    /* check to see if we've had activity.  If so,
     * toggle state of LED and reset timer.  If not,
     * turn LED to desired idle state.
     */
    spin_lock_irqsave(ap->lock, flags);
    if (emp->saved_activity != emp->activity)
    {
        emp->saved_activity = emp->activity;
        /* get the current LED state */
        activity_led_state = led_message & EM_MSG_LED_VALUE_ON;

        if (activity_led_state)
            activity_led_state = 0;
        else
            activity_led_state = 1;

        /* clear old state */
        led_message &= ~EM_MSG_LED_VALUE_ACTIVITY;

        /* toggle state */
        led_message |= (activity_led_state << 16);
        mod_timer(&emp->timer, jiffies + msecs_to_jiffies(100));
    }
    else
    {
        /* switch to idle */
        led_message &= ~EM_MSG_LED_VALUE_ACTIVITY;
        if (emp->blink_policy == BLINK_OFF)
            led_message |= (1 << 16);
    }
    spin_unlock_irqrestore(ap->lock, flags);
    ap->ops->transmit_led_message(ap, led_message, 4);
}

static void sgs_ahci_init_sw_activity(struct ata_link *link)
{
    struct ata_port *      ap  = link->ap;
    struct ahci_port_priv *pp  = ap->private_data;
    struct ahci_em_priv *  emp = &pp->em_priv[link->pmp];

    /* init activity stats, setup timer */
    emp->saved_activity = emp->activity = 0;
    emp->link                           = link;
    timer_setup(&emp->timer, sgs_ahci_sw_activity_blink, 0);

    /* check our blink policy and set flag for link if it's enabled */
    if (emp->blink_policy)
        link->flags |= ATA_LFLAG_SW_ACTIVITY;
}

static unsigned int sgs_ahci_qc_issue(struct ata_queued_cmd *qc)
{
    struct ata_port *      ap        = qc->ap;
    void __iomem *         port_mmio = ahci_port_base(ap);
    struct ahci_port_priv *pp        = ap->private_data;

    /* Keep track of the currently active link.  It will be used
     * in completion path to determine whether NCQ phase is in
     * progress.
     */
    pp->active_link = qc->dev->link;

#ifdef CONFIG_SS_SATA_AHCI_PLATFORM_HOST
    Chip_Flush_MIU_Pipe();
#endif

    if (ata_is_ncq(qc->tf.protocol))
        writel(1 << qc->hw_tag, port_mmio + PORT_SCR_ACT);

    if (pp->fbs_enabled && pp->fbs_last_dev != qc->dev->link->pmp)
    {
        u32 fbs = readl(port_mmio + PORT_FBS);
        fbs &= ~(PORT_FBS_DEV_MASK | PORT_FBS_DEC);
        fbs |= qc->dev->link->pmp << PORT_FBS_DEV_OFFSET;
        writel(fbs, port_mmio + PORT_FBS);
        pp->fbs_last_dev = qc->dev->link->pmp;
    }
#if 0
    pr_err("%s, 6+0, qc->tag = 0x%X, port_mmio + PORT_LST_ADDR_HI = 0x%08X, port_mmio + PORT_LST_ADDR = 0x%08X\n",
	    __func__, qc->tag, readl(port_mmio + PORT_LST_ADDR_HI), readl(port_mmio + PORT_LST_ADDR));

    pr_err("%s, 6+0, port_mmio + PORT_FIS_ADDR_HI = 0x%08X, port_mmio + PORT_FIS_ADDR = 0x%08X\n",
		    __func__, readl(port_mmio + PORT_FIS_ADDR_HI), readl(port_mmio + PORT_FIS_ADDR));
#endif
    writel(1 << qc->hw_tag, port_mmio + PORT_CMD_ISSUE);

    sgs_ahci_sw_activity(qc->dev->link);

    return 0;
}

static void sgs_sata_print_link_status(struct ata_link *link)
{
    u32 sstatus, scontrol, tmp;

    if (sata_scr_read(link, SCR_STATUS, &sstatus))
        return;
    sata_scr_read(link, SCR_CONTROL, &scontrol);

    if (ata_phys_link_online(link))
    {
        tmp = (sstatus >> 4) & 0xf;
        ata_link_info(link, "sgs SATA link up %s (SStatus %X SControl %X)\n", sata_spd_string(tmp), sstatus, scontrol);
        if (ata_is_host_link(link))
        {
            ss_sata_ssc_enable(link, 1, tmp - 1);
        }
    }
    else
    {
        ata_link_info(link, "sgs SATA link down (SStatus %X SControl %X)\n", sstatus, scontrol);
        if (ata_is_host_link(link))
        {
            ss_sata_ssc_enable(link, 0, 0);
        }
    }
}

static void sgs_ata_std_postreset(struct ata_link *link, unsigned int *classes)
{
    u32 serror;

    DPRINTK("ENTER\n");

    /* reset complete, clear SError */
    if (!sata_scr_read(link, SCR_ERROR, &serror))
        sata_scr_write(link, SCR_ERROR, serror);

    /* print link status */
    sgs_sata_print_link_status(link);

    DPRINTK("EXIT\n");
}

static void sgs_ahci_postreset(struct ata_link *link, unsigned int *class)
{
    struct ata_port *ap        = link->ap;
    void __iomem *   port_mmio = ahci_port_base(ap);
    u32              new_tmp, tmp;

    sgs_ata_std_postreset(link, class);

    /* Make sure port's ATAPI bit is set appropriately */
    new_tmp = tmp = readl(port_mmio + PORT_CMD);
    if (*class == ATA_DEV_ATAPI)
        new_tmp |= PORT_CMD_ATAPI;
    else
        new_tmp &= ~PORT_CMD_ATAPI;
    if (new_tmp != tmp)
    {
        writel(new_tmp, port_mmio + PORT_CMD);
        readl(port_mmio + PORT_CMD); /* flush */
    }
}

static int __sgs_sata_set_spd_needed(struct ata_link *link, u32 *scontrol)
{
    struct ata_link *      host_link = &link->ap->link;
    u32                    limit, target, spd;
    struct ata_host *      host  = link->ap->host;
    struct ahci_host_priv *hpriv = host->private_data;
    struct sgs_sataphy *   priv  = hpriv->plat_data;

    limit = link->sata_spd_limit;

    /* Don't configure downstream link faster than upstream link.
     * It doesn't speed up anything and some PMPs choke on such
     * configuration.
     */
    if (!ata_is_host_link(link) && host_link->sata_spd)
        limit &= (1 << host_link->sata_spd) - 1;

    if (priv->phy_mode != 2)
    {
        spd   = priv->phy_mode + 1;
        limit = (((1 << spd) - 1) < (limit) ? ((1 << spd) - 1) : (limit));
    }

    if (limit == UINT_MAX)
        target = 0;
    else
        target = fls(limit);

    spd       = (*scontrol >> 4) & 0xf;
    *scontrol = (*scontrol & ~0xf0) | ((target & 0xf) << 4);

    return spd != target;
}

static int sgs_sata_set_spd_needed(struct ata_link *link)
{
    u32 scontrol;

    if (sata_scr_read(link, SCR_CONTROL, &scontrol))
        return 1;

    return __sgs_sata_set_spd_needed(link, &scontrol);
}

static int sgs_sata_set_spd(struct ata_link *link)
{
    u32 scontrol;
    int rc;

    rc = sata_scr_read(link, SCR_CONTROL, &scontrol);
    if (rc)
        return rc;

    if (!__sgs_sata_set_spd_needed(link, &scontrol))
        return 0;
    else
    {
#ifdef CONFIG_ARCH_MERCURY6P
        if (CamOsChipRevision() < 0x02)
        {
            struct ata_host *      host  = link->ap->host;
            struct ahci_host_priv *hpriv = host->private_data;
            struct sgs_sataphy *   priv  = hpriv->plat_data;
            u32                    spd   = 0;
            // unsigned long mmio        = (unsigned long)priv->res_ahci;
            unsigned long GHC_PHY_ANA = (unsigned long)priv->res_phya; //;BASE_REG_SATA0_PHYA_PA; //  0x143C00

            spd = (scontrol >> 4) & 0xf;

            // gen3 no need
            if (spd == 2)
            {
                // gen2
                priv->oreg16((GHC_PHY_ANA + REG_ID_56), 0x0078);
            }
            else if (spd == 1)
            {
                // gen1
                priv->oreg16((GHC_PHY_ANA + REG_ID_56), 0x03C0);
            }
        }
#endif
    }

    rc = sata_scr_write(link, SCR_CONTROL, scontrol);
    if (rc)
        return rc;

    return 1;
}

#if defined(CONFIG_SGS_APPLY_HD_LINK)
static int sgs_sata_link_hardreset(struct ata_link *link, const unsigned long *timing, unsigned long deadline,
                                   bool *online, int (*check_ready)(struct ata_link *))
{
    u32 scontrol;
    int rc;

    DPRINTK("ENTER\n");

    if (online)
        *online = false;

    if (ata_is_host_link(link))
    {
        ss_sata_ssc_enable(link, 0, 0);
    }

    if (sgs_sata_set_spd_needed(link))
    {
        /* SATA spec says nothing about how to reconfigure
         * spd.  To be on the safe side, turn off phy during
         * reconfiguration.  This works for at least ICH7 AHCI
         * and Sil3124.
         */
        rc = sata_scr_read(link, SCR_CONTROL, &scontrol);
        if (rc)
            goto out;

        scontrol = (scontrol & 0x0f0) | 0x304;

        rc = sata_scr_write(link, SCR_CONTROL, scontrol);
        if (rc)
            goto out;

        sgs_sata_set_spd(link);
    }

    /* issue phy wake/reset */
    rc = sata_scr_read(link, SCR_CONTROL, &scontrol);
    if (rc)
        goto out;

    scontrol = (scontrol & 0x0f0) | 0x301;

    rc = sata_scr_write_flush(link, SCR_CONTROL, scontrol);
    if (rc)
        goto out;

    /* Couldn't find anything in SATA I/II specs, but AHCI-1.1
     * 10.4.2 says at least 1 ms.
     */
    ata_msleep(link->ap, 1);

    if (ata_is_host_link(link))
    {
        ahci_port_apply_hd_link(link);
    }

    /* bring link back */
    rc = sata_link_resume(link, timing, deadline);
    if (rc)
        goto out;
    /* if link is offline nothing more to do */
    if (ata_phys_link_offline(link))
        goto out;

    /* Link is online.  From this point, -ENODEV too is an error. */
    if (online)
        *online = true;

    if (sata_pmp_supported(link->ap) && ata_is_host_link(link))
    {
        /* If PMP is supported, we have to do follow-up SRST.
         * Some PMPs don't send D2H Reg FIS after hardreset if
         * the first port is empty.  Wait only for
         * ATA_TMOUT_PMP_SRST_WAIT.
         */
        if (check_ready)
        {
            unsigned long pmp_deadline;

            pmp_deadline = ata_deadline(jiffies, ATA_TMOUT_PMP_SRST_WAIT);
            if (time_after(pmp_deadline, deadline))
                pmp_deadline = deadline;
            ata_wait_ready(link, pmp_deadline, check_ready);
        }
        rc = -EAGAIN;
        goto out;
    }

    rc = 0;
    if (check_ready)
        rc = ata_wait_ready(link, deadline, check_ready);
out:
    if (rc && rc != -EAGAIN)
    {
        /* online is set iff link is online && reset succeeded */
        if (online)
            *online = false;
        ata_link_err(link, "COMRESET failed (errno=%d)\n", rc);
    }

    if ((online) && (*online == true) && ata_is_host_link(link))
    {
        ahci_port_apply_hd_link_end(link);
    }

    DPRINTK("EXIT, rc=%d\n", rc);
    return rc;
}
#else
static int sgs_sata_link_hardreset(struct ata_link *link, const unsigned long *timing, unsigned long deadline,
                                   bool *online, int (*check_ready)(struct ata_link *))
{
    u32 scontrol;
    int rc;

    DPRINTK("ENTER\n");

    if (online)
        *online = false;

    if (sgs_sata_set_spd_needed(link))
    {
        /* SATA spec says nothing about how to reconfigure
         * spd.  To be on the safe side, turn off phy during
         * reconfiguration.  This works for at least ICH7 AHCI
         * and Sil3124.
         */
        rc = sata_scr_read(link, SCR_CONTROL, &scontrol);
        if (rc)
            goto out;

        scontrol = (scontrol & 0x0f0) | 0x304;

        rc = sata_scr_write(link, SCR_CONTROL, scontrol);
        if (rc)
            goto out;

        sgs_sata_set_spd(link);
    }

    /* issue phy wake/reset */
    rc = sata_scr_read(link, SCR_CONTROL, &scontrol);
    if (rc)
        goto out;

    scontrol = (scontrol & 0x0f0) | 0x301;

    rc = sata_scr_write_flush(link, SCR_CONTROL, scontrol);
    if (rc)
        goto out;

    /* Couldn't find anything in SATA I/II specs, but AHCI-1.1
     * 10.4.2 says at least 1 ms.
     */
    ata_msleep(link->ap, 1);

    /* bring link back */
    rc = sata_link_resume(link, timing, deadline);
    if (rc)
        goto out;
    /* if link is offline nothing more to do */
    if (ata_phys_link_offline(link))
        goto out;

    /* Link is online.  From this point, -ENODEV too is an error. */
    if (online)
        *online = true;

    if (sata_pmp_supported(link->ap) && ata_is_host_link(link))
    {
        /* If PMP is supported, we have to do follow-up SRST.
         * Some PMPs don't send D2H Reg FIS after hardreset if
         * the first port is empty.  Wait only for
         * ATA_TMOUT_PMP_SRST_WAIT.
         */
        if (check_ready)
        {
            unsigned long pmp_deadline;

            pmp_deadline = ata_deadline(jiffies, ATA_TMOUT_PMP_SRST_WAIT);
            if (time_after(pmp_deadline, deadline))
                pmp_deadline = deadline;
            ata_wait_ready(link, pmp_deadline, check_ready);
        }
        rc = -EAGAIN;
        goto out;
    }

    rc = 0;
    if (check_ready)
        rc = ata_wait_ready(link, deadline, check_ready);
out:
    if (rc && rc != -EAGAIN)
    {
        /* online is set iff link is online && reset succeeded */
        if (online)
            *online = false;
        ata_link_err(link, "COMRESET failed (errno=%d)\n", rc);
    }

    DPRINTK("EXIT, rc=%d\n", rc);
    return rc;
}
#endif

static int sgs_sata_std_hardreset(struct ata_link *link, unsigned int *class, unsigned long deadline)
{
    const unsigned long *timing = sata_ehc_deb_timing(&link->eh_context);
    bool                 online;
    int                  rc;

    /* do hardreset */
    rc = sgs_sata_link_hardreset(link, timing, deadline, &online, NULL);
    return online ? -EAGAIN : rc;
}

static int sgs_ahci_do_hardreset(struct ata_link *link, unsigned int *class, unsigned long deadline, bool *online)
{
    const unsigned long *  timing  = sata_ehc_deb_timing(&link->eh_context);
    struct ata_port *      ap      = link->ap;
    struct ahci_port_priv *pp      = ap->private_data;
    struct ahci_host_priv *hpriv   = ap->host->private_data;
    u8 *                   d2h_fis = pp->rx_fis + RX_FIS_D2H_REG;
    struct ata_taskfile    tf;
    int                    rc;

    DPRINTK("ENTER\n");

    hpriv->stop_engine(ap);

    /* clear D2H reception area to properly wait for D2H FIS */
    ata_tf_init(link->device, &tf);
    tf.command = ATA_BUSY;
    ata_tf_to_fis(&tf, 0, 0, d2h_fis);

    rc = sgs_sata_link_hardreset(link, timing, deadline, online, ahci_check_ready);

    hpriv->start_engine(ap);

    if (*online)
        *class = ahci_dev_classify(ap);

    DPRINTK("EXIT, rc=%d, class=%u\n", rc, *class);
    return rc;
}

static int sgs_ahci_hardreset(struct ata_link *link, unsigned int *class, unsigned long deadline)
{
    bool online;

    return sgs_ahci_do_hardreset(link, class, deadline, &online);
}

static int sgs_ahci_exec_polled_cmd(struct ata_port *ap, int pmp, struct ata_taskfile *tf, int is_cmd, u16 flags,
                                    unsigned long timeout_msec)
{
    const u32              cmd_fis_len = 5; /* five dwords */
    struct ahci_port_priv *pp          = ap->private_data;
    void __iomem *         port_mmio   = ahci_port_base(ap);
    u8 *                   fis         = pp->cmd_tbl;
    u32                    tmp;

    /* prep the command */
    ata_tf_to_fis(tf, pmp, is_cmd, fis);
    ahci_fill_cmd_slot(pp, 0, cmd_fis_len | flags | (pmp << 12));

    /* set port value for softreset of Port Multiplier */
    if (pp->fbs_enabled && pp->fbs_last_dev != pmp)
    {
        tmp = readl(port_mmio + PORT_FBS);
        tmp &= ~(PORT_FBS_DEV_MASK | PORT_FBS_DEC);
        tmp |= pmp << PORT_FBS_DEV_OFFSET;
        writel(tmp, port_mmio + PORT_FBS);
        pp->fbs_last_dev = pmp;
    }

    /* issue & wait */
    writel(1, port_mmio + PORT_CMD_ISSUE);

    if (timeout_msec)
    {
        tmp = ata_wait_register(ap, port_mmio + PORT_CMD_ISSUE, 0x1, 0x1, 1, timeout_msec);
        if (tmp & 0x1)
        {
            ahci_kick_engine(ap);
            return -EBUSY;
        }
    }
    else
        readl(port_mmio + PORT_CMD_ISSUE); /* flush */

    return 0;
}

static void sgs_ahci_enable_fbs(struct ata_port *ap)
{
    struct ahci_host_priv *hpriv     = ap->host->private_data;
    struct ahci_port_priv *pp        = ap->private_data;
    void __iomem *         port_mmio = ahci_port_base(ap);
    u32                    fbs;
    int                    rc;

    if (!pp->fbs_supported)
        return;

    fbs = readl(port_mmio + PORT_FBS);
    if (fbs & PORT_FBS_EN)
    {
        pp->fbs_enabled  = true;
        pp->fbs_last_dev = -1; /* initialization */
        return;
    }

    rc = hpriv->stop_engine(ap);
    if (rc)
        return;

    writel(fbs | PORT_FBS_EN, port_mmio + PORT_FBS);
    fbs = readl(port_mmio + PORT_FBS);
    if (fbs & PORT_FBS_EN)
    {
        dev_info(ap->host->dev, "FBS is enabled\n");
        pp->fbs_enabled  = true;
        pp->fbs_last_dev = -1; /* initialization */
    }
    else
        dev_err(ap->host->dev, "Failed to enable FBS\n");

    hpriv->start_engine(ap);
}

static void sgs_ahci_disable_fbs(struct ata_port *ap)
{
    struct ahci_host_priv *hpriv     = ap->host->private_data;
    struct ahci_port_priv *pp        = ap->private_data;
    void __iomem *         port_mmio = ahci_port_base(ap);
    u32                    fbs;
    int                    rc;

    if (!pp->fbs_supported)
        return;

    fbs = readl(port_mmio + PORT_FBS);
    if ((fbs & PORT_FBS_EN) == 0)
    {
        pp->fbs_enabled = false;
        return;
    }

    rc = hpriv->stop_engine(ap);
    if (rc)
        return;

    writel(fbs & ~PORT_FBS_EN, port_mmio + PORT_FBS);
    fbs = readl(port_mmio + PORT_FBS);
    if (fbs & PORT_FBS_EN)
        dev_err(ap->host->dev, "Failed to disable FBS\n");
    else
    {
        dev_info(ap->host->dev, "FBS is disabled\n");
        pp->fbs_enabled = false;
    }

    hpriv->start_engine(ap);
}

static void sgs_ahci_pmp_attach(struct ata_port *ap)
{
    void __iomem *         port_mmio = ahci_port_base(ap);
    struct ahci_port_priv *pp        = ap->private_data;
    u32                    cmd;

    cmd = readl(port_mmio + PORT_CMD);
    cmd |= PORT_CMD_PMP;
    writel(cmd, port_mmio + PORT_CMD);

    sgs_ahci_enable_fbs(ap);

    pp->intr_mask |= PORT_IRQ_BAD_PMP;

    /*
     * We must not change the port interrupt mask register if the
     * port is marked frozen, the value in pp->intr_mask will be
     * restored later when the port is thawed.
     *
     * Note that during initialization, the port is marked as
     * frozen since the irq handler is not yet registered.
     */
    if (!(ap->pflags & ATA_PFLAG_FROZEN))
        writel(pp->intr_mask, port_mmio + PORT_IRQ_MASK);
}

static void sgs_ahci_pmp_detach(struct ata_port *ap)
{
    void __iomem *         port_mmio = ahci_port_base(ap);
    struct ahci_port_priv *pp        = ap->private_data;
    u32                    cmd;

    sgs_ahci_disable_fbs(ap);

    cmd = readl(port_mmio + PORT_CMD);
    cmd &= ~PORT_CMD_PMP;
    writel(cmd, port_mmio + PORT_CMD);

    pp->intr_mask &= ~PORT_IRQ_BAD_PMP;

    /* see comment above in ahci_pmp_attach() */
    if (!(ap->pflags & ATA_PFLAG_FROZEN))
        writel(pp->intr_mask, port_mmio + PORT_IRQ_MASK);
}

int sgs_ahci_do_softreset(struct ata_link *link, unsigned int *class, int pmp, unsigned long deadline,
                          int (*check_ready)(struct ata_link *link))
{
    struct ata_port *      ap     = link->ap;
    struct ahci_host_priv *hpriv  = ap->host->private_data;
    struct ahci_port_priv *pp     = ap->private_data;
    const char *           reason = NULL;
    unsigned long          now, msecs;
    struct ata_taskfile    tf;
    bool                   fbs_disabled = false;
    int                    rc;

    DPRINTK("ENTER\n");

    /* prepare for SRST (AHCI-1.1 10.4.1) */
    rc = ahci_kick_engine(ap);
    if (rc && rc != -EOPNOTSUPP)
        ata_link_warn(link, "failed to reset engine (errno=%d)\n", rc);

    /*
     * According to AHCI-1.2 9.3.9: if FBS is enable, software shall
     * clear PxFBS.EN to '0' prior to issuing software reset to devices
     * that is attached to port multiplier.
     */
    if (!ata_is_host_link(link) && pp->fbs_enabled)
    {
        sgs_ahci_disable_fbs(ap);
        fbs_disabled = true;
    }

    ata_tf_init(link->device, &tf);

    /* issue the first H2D Register FIS */
    msecs = 0;
    now   = jiffies;
    if (time_after(deadline, now))
        msecs = jiffies_to_msecs(deadline - now);

    tf.ctl |= ATA_SRST;
    if (sgs_ahci_exec_polled_cmd(ap, pmp, &tf, 0, AHCI_CMD_RESET | AHCI_CMD_CLR_BUSY, msecs))
    {
        rc     = -EIO;
        reason = "1st FIS failed";
        goto fail;
    }

    /* spec says at least 5us, but be generous and sleep for 1ms */
    ata_msleep(ap, 1);

    /* issue the second H2D Register FIS */
    tf.ctl &= ~ATA_SRST;
    sgs_ahci_exec_polled_cmd(ap, pmp, &tf, 0, 0, 0);

    /* wait for link to become ready */
    rc = ata_wait_after_reset(link, deadline, check_ready);
    if (rc == -EBUSY && hpriv->flags & AHCI_HFLAG_SRST_TOUT_IS_OFFLINE)
    {
        /*
         * Workaround for cases where link online status can't
         * be trusted.  Treat device readiness timeout as link
         * offline.
         */
        ata_link_info(link, "device not ready, treating as offline\n");
        *class = ATA_DEV_NONE;
    }
    else if (rc)
    {
        /* link occupied, -ENODEV too is an error */
        reason = "device not ready";
        goto fail;
    }
    else
        *class = ahci_dev_classify(ap);

    rc = 0;

fail:
    /* re-enable FBS if disabled before */
    if (fbs_disabled)
        sgs_ahci_enable_fbs(ap);

    if (rc == 0)
    {
        DPRINTK("EXIT, class=%u\n", *class);
    }
    else
    {
        ata_link_err(link, "softreset failed (%s)\n", reason);
    }
    return rc;
}

static int sgs_ahci_softreset(struct ata_link *link, unsigned int *class, unsigned long deadline)
{
    int pmp = sata_srst_pmp(link);

    DPRINTK("ENTER\n");

    return sgs_ahci_do_softreset(link, class, pmp, deadline, ahci_check_ready);
}

static void sgs_ahci_power_up(struct ata_port *ap)
{
    struct ahci_host_priv *hpriv     = ap->host->private_data;
    void __iomem *         port_mmio = ahci_port_base(ap);
    u32                    cmd;

    cmd = readl(port_mmio + PORT_CMD) & ~PORT_CMD_ICC_MASK;

    /* spin up device */
    if (hpriv->cap & HOST_CAP_SSS)
    {
        cmd |= PORT_CMD_SPIN_UP;
        writel(cmd, port_mmio + PORT_CMD);
    }

    /* wake up link */
    writel(cmd | PORT_CMD_ICC_ACTIVE, port_mmio + PORT_CMD);
}

static void sgs_ahci_start_port(struct ata_port *ap)
{
    struct ahci_host_priv *hpriv = ap->host->private_data;
    struct ahci_port_priv *pp    = ap->private_data;
    struct ata_link *      link;
    struct ahci_em_priv *  emp;
    ssize_t                rc;
    int                    i;

    /* enable FIS reception */
    ahci_start_fis_rx(ap);

    /* enable DMA */
    if (!(hpriv->flags & AHCI_HFLAG_DELAY_ENGINE))
        hpriv->start_engine(ap);

    /* turn on LEDs */
    if (ap->flags & ATA_FLAG_EM)
    {
        ata_for_each_link(link, ap, EDGE)
        {
            emp = &pp->em_priv[link->pmp];

            /* EM Transmit bit maybe busy during init */
            for (i = 0; i < EM_MAX_RETRY; i++)
            {
                rc = ap->ops->transmit_led_message(ap, emp->led_state, 4);
                /*
                 * If busy, give a breather but do not
                 * release EH ownership by using msleep()
                 * instead of ata_msleep().  EM Transmit
                 * bit is busy for the whole host and
                 * releasing ownership will cause other
                 * ports to fail the same way.
                 */
                if (rc == -EBUSY)
                    msleep(1);
                else
                    break;
            }
        }
    }

    if (ap->flags & ATA_FLAG_SW_ACTIVITY)
        ata_for_each_link(link, ap, EDGE) sgs_ahci_init_sw_activity(link);
}

static int sgs_ahci_port_resume(struct ata_port *ap)
{
    pm_runtime_get_sync(ap->dev);

    sgs_ahci_power_up(ap);
    sgs_ahci_start_port(ap);

    if (sata_pmp_attached(ap))
        sgs_ahci_pmp_attach(ap);
    else
        sgs_ahci_pmp_detach(ap);

    return 0;
}

static int sgs_sata_pmp_eh_handle_disabled_links(struct ata_port *ap)
{
    struct ata_link *link;
    unsigned long    flags;
    int              rc;

    spin_lock_irqsave(ap->lock, flags);

    ata_for_each_link(link, ap, EDGE)
    {
        if (!(link->flags & ATA_LFLAG_DISABLED))
            continue;

        spin_unlock_irqrestore(ap->lock, flags);

        /* Some PMPs require hardreset sequence to get
         * SError.N working.
         */
        sgs_sata_link_hardreset(link, sata_deb_timing_normal, ata_deadline(jiffies, ATA_TMOUT_INTERNAL_QUICK), NULL,
                                NULL);

        /* unconditionally clear SError.N */
        rc = sata_scr_write(link, SCR_ERROR, SERR_PHYRDY_CHG);
        if (rc)
        {
            ata_link_err(link, "failed to clear SError.N (errno=%d)\n", rc);
            return rc;
        }

        spin_lock_irqsave(ap->lock, flags);
    }

    spin_unlock_irqrestore(ap->lock, flags);

    return 0;
}

static unsigned int sgs_sata_pmp_read(struct ata_link *link, int reg, u32 *r_val)
{
    struct ata_port *   ap      = link->ap;
    struct ata_device * pmp_dev = ap->link.device;
    struct ata_taskfile tf;
    unsigned int        err_mask;

    ata_tf_init(pmp_dev, &tf);
    tf.command  = ATA_CMD_PMP_READ;
    tf.protocol = ATA_PROT_NODATA;
    tf.flags |= ATA_TFLAG_ISADDR | ATA_TFLAG_DEVICE | ATA_TFLAG_LBA48;
    tf.feature = reg;
    tf.device  = link->pmp;

    err_mask = ata_exec_internal(pmp_dev, &tf, NULL, DMA_NONE, NULL, 0, SATA_PMP_RW_TIMEOUT);
    if (err_mask)
        return err_mask;

    *r_val = tf.nsect | tf.lbal << 8 | tf.lbam << 16 | tf.lbah << 24;
    return 0;
}

static unsigned int sgs_sata_pmp_write(struct ata_link *link, int reg, u32 val)
{
    struct ata_port *   ap      = link->ap;
    struct ata_device * pmp_dev = ap->link.device;
    struct ata_taskfile tf;

    ata_tf_init(pmp_dev, &tf);
    tf.command  = ATA_CMD_PMP_WRITE;
    tf.protocol = ATA_PROT_NODATA;
    tf.flags |= ATA_TFLAG_ISADDR | ATA_TFLAG_DEVICE | ATA_TFLAG_LBA48;
    tf.feature = reg;
    tf.device  = link->pmp;
    tf.nsect   = val & 0xff;
    tf.lbal    = (val >> 8) & 0xff;
    tf.lbam    = (val >> 16) & 0xff;
    tf.lbah    = (val >> 24) & 0xff;

    return ata_exec_internal(pmp_dev, &tf, NULL, DMA_NONE, NULL, 0, SATA_PMP_RW_TIMEOUT);
}

static int sgs_sata_pmp_read_gscr(struct ata_device *dev, u32 *gscr)
{
    static const int gscr_to_read[] = {0, 1, 2, 32, 33, 64, 96};
    int              i;

    for (i = 0; i < ARRAY_SIZE(gscr_to_read); i++)
    {
        int          reg = gscr_to_read[i];
        unsigned int err_mask;

        err_mask = sgs_sata_pmp_read(dev->link, reg, &gscr[reg]);
        if (err_mask)
        {
            ata_dev_err(dev, "failed to read PMP GSCR[%d] (Emask=0x%x)\n", reg, err_mask);
            return -EIO;
        }
    }

    return 0;
}

static int sgs_sata_pmp_same_pmp(struct ata_device *dev, const u32 *new_gscr)
{
    const u32 *old_gscr = dev->gscr;
    u16        old_vendor, new_vendor, old_devid, new_devid;
    int        old_nr_ports, new_nr_ports;

    old_vendor   = sata_pmp_gscr_vendor(old_gscr);
    new_vendor   = sata_pmp_gscr_vendor(new_gscr);
    old_devid    = sata_pmp_gscr_devid(old_gscr);
    new_devid    = sata_pmp_gscr_devid(new_gscr);
    old_nr_ports = sata_pmp_gscr_ports(old_gscr);
    new_nr_ports = sata_pmp_gscr_ports(new_gscr);

    if (old_vendor != new_vendor)
    {
        ata_dev_info(dev, "Port Multiplier vendor mismatch '0x%x' != '0x%x'\n", old_vendor, new_vendor);
        return 0;
    }

    if (old_devid != new_devid)
    {
        ata_dev_info(dev, "Port Multiplier device ID mismatch '0x%x' != '0x%x'\n", old_devid, new_devid);
        return 0;
    }

    if (old_nr_ports != new_nr_ports)
    {
        ata_dev_info(dev, "Port Multiplier nr_ports mismatch '0x%x' != '0x%x'\n", old_nr_ports, new_nr_ports);
        return 0;
    }

    return 1;
}

static const char *sgs_sata_pmp_spec_rev_str(const u32 *gscr)
{
    u32 rev = gscr[SATA_PMP_GSCR_REV];

    if (rev & (1 << 3))
        return "1.2";
    if (rev & (1 << 2))
        return "1.1";
    if (rev & (1 << 1))
        return "1.0";
    return "<unknown>";
}

static int sgs_sata_pmp_configure(struct ata_device *dev, int print_info)
{
    struct ata_port *ap       = dev->link->ap;
    u32 *            gscr     = dev->gscr;
    u16              vendor   = sata_pmp_gscr_vendor(gscr);
    u16              devid    = sata_pmp_gscr_devid(gscr);
    unsigned int     err_mask = 0;
    const char *     reason;
    int              nr_ports, rc;

    nr_ports = sata_pmp_gscr_ports(gscr);

    if (nr_ports <= 0 || nr_ports > SATA_PMP_MAX_PORTS)
    {
        rc     = -EINVAL;
        reason = "invalid nr_ports";
        goto fail;
    }

    if ((ap->flags & ATA_FLAG_AN) && (gscr[SATA_PMP_GSCR_FEAT] & SATA_PMP_FEAT_NOTIFY))
        dev->flags |= ATA_DFLAG_AN;

    /* monitor SERR_PHYRDY_CHG on fan-out ports */
    err_mask = sgs_sata_pmp_write(dev->link, SATA_PMP_GSCR_ERROR_EN, SERR_PHYRDY_CHG);
    if (err_mask)
    {
        rc     = -EIO;
        reason = "failed to write GSCR_ERROR_EN";
        goto fail;
    }

    /* Disable sending Early R_OK.
     * With "cached read" HDD testing and multiple ports busy on a SATA
     * host controller, 3x26 PMP will very rarely drop a deferred
     * R_OK that was intended for the host. Symptom will be all
     * 5 drives under test will timeout, get reset, and recover.
     */
    if (vendor == 0x1095 && (devid == 0x3726 || devid == 0x3826))
    {
        u32 reg;

        err_mask = sgs_sata_pmp_read(&ap->link, PMP_GSCR_SII_POL, &reg);
        if (err_mask)
        {
            rc     = -EIO;
            reason = "failed to read Sil3x26 Private Register";
            goto fail;
        }
        reg &= ~0x1;
        err_mask = sgs_sata_pmp_write(&ap->link, PMP_GSCR_SII_POL, reg);
        if (err_mask)
        {
            rc     = -EIO;
            reason = "failed to write Sil3x26 Private Register";
            goto fail;
        }
    }

    if (print_info)
    {
        ata_dev_info(dev,
                     "Port Multiplier %s, "
                     "0x%04x:0x%04x r%d, %d ports, feat 0x%x/0x%x\n",
                     sgs_sata_pmp_spec_rev_str(gscr), vendor, devid, sata_pmp_gscr_rev(gscr), nr_ports,
                     gscr[SATA_PMP_GSCR_FEAT_EN], gscr[SATA_PMP_GSCR_FEAT]);

        if (!(dev->flags & ATA_DFLAG_AN))
            ata_dev_info(dev,
                         "Asynchronous notification not supported, "
                         "hotplug won't work on fan-out ports. Use warm-plug instead.\n");
    }

    return 0;

fail:
    ata_dev_err(dev, "failed to configure Port Multiplier (%s, Emask=0x%x)\n", reason, err_mask);
    return rc;
}

static int sgs_sata_pmp_revalidate(struct ata_device *dev, unsigned int new_class)
{
    struct ata_link *link = dev->link;
    struct ata_port *ap   = link->ap;
    u32 *            gscr = (void *)ap->sector_buf;
    int              rc;

    DPRINTK("ENTER\n");

    ata_eh_about_to_do(link, NULL, ATA_EH_REVALIDATE);

    if (!ata_dev_enabled(dev))
    {
        rc = -ENODEV;
        goto fail;
    }

    /* wrong class? */
    if (ata_class_enabled(new_class) && new_class != ATA_DEV_PMP)
    {
        rc = -ENODEV;
        goto fail;
    }

    /* read GSCR */
    rc = sgs_sata_pmp_read_gscr(dev, gscr);
    if (rc)
        goto fail;

    /* is the pmp still there? */
    if (!sgs_sata_pmp_same_pmp(dev, gscr))
    {
        rc = -ENODEV;
        goto fail;
    }

    memcpy(dev->gscr, gscr, sizeof(gscr[0]) * SATA_PMP_GSCR_DWORDS);

    rc = sgs_sata_pmp_configure(dev, 0);
    if (rc)
        goto fail;

    ata_eh_done(link, NULL, ATA_EH_REVALIDATE);

    DPRINTK("EXIT, rc=0\n");
    return 0;

fail:
    ata_dev_err(dev, "PMP revalidation failed (errno=%d)\n", rc);
    DPRINTK("EXIT, rc=%d\n", rc);
    return rc;
}

/**
 *	sata_pmp_revalidate_quick - revalidate SATA PMP quickly
 *	@dev: PMP device to revalidate
 *
 *	Make sure the attached PMP is accessible.
 *
 *	LOCKING:
 *	Kernel thread context (may sleep).
 *
 *	RETURNS:
 *	0 on success, -errno otherwise.
 */
static int sgs_sata_pmp_revalidate_quick(struct ata_device *dev)
{
    unsigned int err_mask;
    u32          prod_id;

    err_mask = sgs_sata_pmp_read(dev->link, SATA_PMP_GSCR_PROD_ID, &prod_id);
    if (err_mask)
    {
        ata_dev_err(dev, "failed to read PMP product ID (Emask=0x%x)\n", err_mask);
        return -EIO;
    }

    if (prod_id != dev->gscr[SATA_PMP_GSCR_PROD_ID])
    {
        ata_dev_err(dev, "PMP product ID mismatch\n");
        /* something weird is going on, request full PMP recovery */
        return -EIO;
    }

    return 0;
}

static void sgs_sata_pmp_detach(struct ata_device *dev)
{
    struct ata_link *link = dev->link;
    struct ata_port *ap   = link->ap;
    struct ata_link *tlink;
    unsigned long    flags;

    ata_dev_info(dev, "Port Multiplier detaching\n");

    WARN_ON(!ata_is_host_link(link) || dev->devno || link->pmp != SATA_PMP_CTRL_PORT);

    if (ap->ops->pmp_detach)
        ap->ops->pmp_detach(ap);

    ata_for_each_link(tlink, ap, EDGE) ata_eh_detach_dev(tlink->device);

    spin_lock_irqsave(ap->lock, flags);
    ap->nr_pmp_links = 0;
    link->pmp        = 0;
    spin_unlock_irqrestore(ap->lock, flags);
}

static int sgs_sata_pmp_eh_recover_pmp(struct ata_port *ap, ata_prereset_fn_t prereset, ata_reset_fn_t softreset,
                                       ata_reset_fn_t hardreset, ata_postreset_fn_t postreset)
{
    struct ata_link *      link   = &ap->link;
    struct ata_eh_context *ehc    = &link->eh_context;
    struct ata_device *    dev    = link->device;
    int                    tries  = ATA_EH_PMP_TRIES;
    int                    detach = 0, rc = 0;
    int                    reval_failed = 0;

    DPRINTK("ENTER\n");

    if (dev->flags & ATA_DFLAG_DETACH)
    {
        detach = 1;
        rc     = -ENODEV;
        goto fail;
    }

retry:
    ehc->classes[0] = ATA_DEV_UNKNOWN;

    if (ehc->i.action & ATA_EH_RESET)
    {
        struct ata_link *tlink;

        /* reset */
        rc = ata_eh_reset(link, 0, prereset, softreset, hardreset, postreset);
        if (rc)
        {
            ata_link_err(link, "failed to reset PMP, giving up\n");
            goto fail;
        }

        /* PMP is reset, SErrors cannot be trusted, scan all */
        ata_for_each_link(tlink, ap, EDGE)
        {
            struct ata_eh_context *ehc = &tlink->eh_context;

            ehc->i.probe_mask |= ATA_ALL_DEVICES;
            ehc->i.action |= ATA_EH_RESET;
        }
    }

    /* If revalidation is requested, revalidate and reconfigure;
     * otherwise, do quick revalidation.
     */
    if (ehc->i.action & ATA_EH_REVALIDATE)
        rc = sgs_sata_pmp_revalidate(dev, ehc->classes[0]);
    else
        rc = sgs_sata_pmp_revalidate_quick(dev);

    if (rc)
    {
        tries--;

        if (rc == -ENODEV)
        {
            ehc->i.probe_mask |= ATA_ALL_DEVICES;
            detach = 1;
            /* give it just two more chances */
            tries = min(tries, 2);
        }

        if (tries)
        {
            /* consecutive revalidation failures? speed down */
            if (reval_failed)
                sata_down_spd_limit(link, 0);
            else
                reval_failed = 1;

            ehc->i.action |= ATA_EH_RESET;
            goto retry;
        }
        else
        {
            ata_dev_err(dev, "failed to recover PMP after %d tries, giving up\n", ATA_EH_PMP_TRIES);
            goto fail;
        }
    }

    /* okay, PMP resurrected */
    ehc->i.flags = 0;

    DPRINTK("EXIT, rc=0\n");
    return 0;

fail:
    sgs_sata_pmp_detach(dev);
    if (detach)
        ata_eh_detach_dev(dev);
    else
        ata_dev_disable(dev);

    DPRINTK("EXIT, rc=%d\n", rc);
    return rc;
}

static int sgs_sata_pmp_handle_link_fail(struct ata_link *link, int *link_tries)
{
    struct ata_port *ap = link->ap;
    unsigned long    flags;

    if (link_tries[link->pmp] && --link_tries[link->pmp])
        return 1;

    spin_lock_irqsave(ap->lock, flags);
    /* disable this link */
    if (!(link->flags & ATA_LFLAG_DISABLED))
    {
        ata_link_warn(link, "failed to recover link after %d tries, disabling\n", ATA_EH_PMP_LINK_TRIES);
        link->flags |= ATA_LFLAG_DISABLED;
    }
    spin_unlock_irqrestore(ap->lock, flags);

    ata_dev_disable(link->device);
    link->eh_context.i.action = 0;

    return 0;
}

static int sgs_sata_pmp_eh_recover(struct ata_port *ap)
{
    struct ata_port_operations *ops = ap->ops;
    int                         pmp_tries, link_tries[SATA_PMP_MAX_PORTS];
    struct ata_link *           pmp_link = &ap->link;
    struct ata_device *         pmp_dev  = pmp_link->device;
    struct ata_eh_context *     pmp_ehc  = &pmp_link->eh_context;
    u32 *                       gscr     = pmp_dev->gscr;
    struct ata_link *           link;
    struct ata_device *         dev;
    unsigned int                err_mask;
    u32                         gscr_error, sntf;
    int                         cnt, rc;

    pmp_tries                                               = ATA_EH_PMP_TRIES;
    ata_for_each_link(link, ap, EDGE) link_tries[link->pmp] = ATA_EH_PMP_LINK_TRIES;

retry:
    /* PMP attached? */
    if (!sata_pmp_attached(ap))
    {
        rc = ata_eh_recover(ap, ops->prereset, ops->softreset, ops->hardreset, ops->postreset, NULL);
        if (rc)
        {
            ata_for_each_dev(dev, &ap->link, ALL) ata_dev_disable(dev);
            return rc;
        }

        if (pmp_dev->class != ATA_DEV_PMP)
            return 0;

        /* new PMP online */
        ata_for_each_link(link, ap, EDGE) link_tries[link->pmp] = ATA_EH_PMP_LINK_TRIES;

        /* fall through */
    }

    /* recover pmp */
    rc = sgs_sata_pmp_eh_recover_pmp(ap, ops->prereset, ops->softreset, ops->hardreset, ops->postreset);
    if (rc)
        goto pmp_fail;

    /* PHY event notification can disturb reset and other recovery
     * operations.  Turn it off.
     */
    if (gscr[SATA_PMP_GSCR_FEAT_EN] & SATA_PMP_FEAT_NOTIFY)
    {
        gscr[SATA_PMP_GSCR_FEAT_EN] &= ~SATA_PMP_FEAT_NOTIFY;

        err_mask = sgs_sata_pmp_write(pmp_link, SATA_PMP_GSCR_FEAT_EN, gscr[SATA_PMP_GSCR_FEAT_EN]);
        if (err_mask)
        {
            ata_link_warn(pmp_link, "failed to disable NOTIFY (err_mask=0x%x)\n", err_mask);
            goto pmp_fail;
        }
    }

    /* handle disabled links */
    rc = sgs_sata_pmp_eh_handle_disabled_links(ap);
    if (rc)
        goto pmp_fail;

    /* recover links */
    rc = ata_eh_recover(ap, ops->pmp_prereset, ops->pmp_softreset, ops->pmp_hardreset, ops->pmp_postreset, &link);
    if (rc)
        goto link_fail;

    /* clear SNotification */
    rc = sata_scr_read(&ap->link, SCR_NOTIFICATION, &sntf);
    if (rc == 0)
        sata_scr_write(&ap->link, SCR_NOTIFICATION, sntf);

    /*
     * If LPM is active on any fan-out port, hotplug wouldn't
     * work.  Return w/ PHY event notification disabled.
     */
    ata_for_each_link(link, ap, EDGE) if (link->lpm_policy > ATA_LPM_MAX_POWER) return 0;

    /*
     * Connection status might have changed while resetting other
     * links, enable notification and check SATA_PMP_GSCR_ERROR
     * before returning.
     */

    /* enable notification */
    if (pmp_dev->flags & ATA_DFLAG_AN)
    {
        gscr[SATA_PMP_GSCR_FEAT_EN] |= SATA_PMP_FEAT_NOTIFY;

        err_mask = sgs_sata_pmp_write(pmp_link, SATA_PMP_GSCR_FEAT_EN, gscr[SATA_PMP_GSCR_FEAT_EN]);
        if (err_mask)
        {
            ata_dev_err(pmp_dev, "failed to write PMP_FEAT_EN (Emask=0x%x)\n", err_mask);
            rc = -EIO;
            goto pmp_fail;
        }
    }

    /* check GSCR_ERROR */
    err_mask = sgs_sata_pmp_read(pmp_link, SATA_PMP_GSCR_ERROR, &gscr_error);
    if (err_mask)
    {
        ata_dev_err(pmp_dev, "failed to read PMP_GSCR_ERROR (Emask=0x%x)\n", err_mask);
        rc = -EIO;
        goto pmp_fail;
    }

    cnt = 0;
    ata_for_each_link(link, ap, EDGE)
    {
        if (!(gscr_error & (1 << link->pmp)))
            continue;

        if (sgs_sata_pmp_handle_link_fail(link, link_tries))
        {
            ata_ehi_hotplugged(&link->eh_context.i);
            cnt++;
        }
        else
        {
            ata_link_warn(link, "PHY status changed but maxed out on retries, giving up\n");
            ata_link_warn(link, "Manually issue scan to resume this link\n");
        }
    }

    if (cnt)
    {
        ata_port_info(ap, "PMP SError.N set for some ports, repeating recovery\n");
        goto retry;
    }

    return 0;

link_fail:
    if (sgs_sata_pmp_handle_link_fail(link, link_tries))
    {
        pmp_ehc->i.action |= ATA_EH_RESET;
        goto retry;
    }

    /* fall through */
pmp_fail:
    /* Control always ends up here after detaching PMP.  Shut up
     * and return if we're unloading.
     */
    if (ap->pflags & ATA_PFLAG_UNLOADING)
        return rc;

    if (!sata_pmp_attached(ap))
        goto retry;

    if (--pmp_tries)
    {
        pmp_ehc->i.action |= ATA_EH_RESET;
        goto retry;
    }

    ata_port_err(ap, "failed to recover PMP after %d tries, giving up\n", ATA_EH_PMP_TRIES);
    sgs_sata_pmp_detach(pmp_dev);
    ata_dev_disable(pmp_dev);

    return rc;
}

static void sgs_sata_pmp_error_handler(struct ata_port *ap)
{
    ata_eh_autopsy(ap);
    ata_eh_report(ap);
    sgs_sata_pmp_eh_recover(ap);
    ata_eh_finish(ap);
}

static void sgs_ahci_error_handler(struct ata_port *ap)
{
    struct ahci_host_priv *hpriv = ap->host->private_data;

    if (!(ap->pflags & ATA_PFLAG_FROZEN))
    {
        /* restart engine */
        hpriv->stop_engine(ap);
        hpriv->start_engine(ap);
    }

    sgs_sata_pmp_error_handler(ap);

    if (!ata_dev_enabled(ap->link.device))
        hpriv->stop_engine(ap);
}

static int sgs_ahci_port_start(struct ata_port *ap)
{
    struct ahci_host_priv *hpriv = ap->host->private_data;
    struct device *        dev   = ap->host->dev;
    struct ahci_port_priv *pp;
    void *                 mem;
    dma_addr_t             mem_dma;
    size_t                 dma_sz, rx_fis_sz;

    pp = devm_kzalloc(dev, sizeof(*pp), GFP_KERNEL);
    if (!pp)
        return -ENOMEM;

    if (ap->host->n_ports > 1)
    {
        pp->irq_desc = devm_kzalloc(dev, 8, GFP_KERNEL);
        if (!pp->irq_desc)
        {
            devm_kfree(dev, pp);
            return -ENOMEM;
        }
        snprintf(pp->irq_desc, 8, "%s%d", dev_driver_string(dev), ap->port_no);
    }

    /* check FBS capability */
    if ((hpriv->cap & HOST_CAP_FBS) && sata_pmp_supported(ap))
    {
        void __iomem *port_mmio = ahci_port_base(ap);
        u32           cmd       = readl(port_mmio + PORT_CMD);
        if (cmd & PORT_CMD_FBSCP)
            pp->fbs_supported = true;
        else if (hpriv->flags & AHCI_HFLAG_YES_FBS)
        {
            dev_info(dev, "port %d can do FBS, forcing FBSCP\n", ap->port_no);
            pp->fbs_supported = true;
        }
        else
            dev_warn(dev, "port %d is not capable of FBS\n", ap->port_no);
    }

    if (pp->fbs_supported)
    {
        dma_sz    = AHCI_PORT_PRIV_FBS_DMA_SZ;
        rx_fis_sz = AHCI_RX_FIS_SZ * 16;
    }
    else
    {
        dma_sz    = AHCI_PORT_PRIV_DMA_SZ;
        rx_fis_sz = AHCI_RX_FIS_SZ;
    }

    //    of_dma_configure(dev,dev->of_node,true);
    //    dma_set_mask_and_coherent(dev,DMA_BIT_MASK(64));

    mem = dmam_alloc_coherent(dev, dma_sz, &mem_dma, GFP_KERNEL);
    if (!mem)
        return -ENOMEM;
    memset(mem, 0, dma_sz);

    /*
     * First item in chunk of DMA memory: 32-slot command table,
     * 32 bytes each in size
     */
    pp->cmd_slot = mem;
#ifdef CONFIG_SS_SATA_AHCI_PLATFORM_HOST
    // Translate physical address to bus address since SATA engine uses bus address.
    mem_dma = (dma_addr_t)Chip_Phys_to_MIU(mem_dma);
#endif
    pp->cmd_slot_dma = mem_dma;

    mem += AHCI_CMD_SLOT_SZ;
    mem_dma += AHCI_CMD_SLOT_SZ;

    /*
     * Second item: Received-FIS area
     */
    pp->rx_fis     = mem;
    pp->rx_fis_dma = mem_dma;

    mem += rx_fis_sz;
    mem_dma += rx_fis_sz;

    /*
     * Third item: data area for storing a single command
     * and its scatter-gather table
     */
    pp->cmd_tbl     = mem;
    pp->cmd_tbl_dma = mem_dma;

    // pr_err("%s , pp->cmd_tbl = 0x%p , pp->cmd_tbl_dma = 0x%llX \n",__func__ , pp->cmd_tbl , pp->cmd_tbl_dma);

    /*
     * Save off initial list of interrupts to be enabled.
     * This could be changed later
     */
    pp->intr_mask = DEF_PORT_IRQ;

    /*
     * Switch to per-port locking in case each port has its own MSI vector.
     */
    if (hpriv->flags & AHCI_HFLAG_MULTI_MSI)
    {
        spin_lock_init(&pp->lock);
        ap->lock = &pp->lock;
    }

    ap->private_data = pp;

    /* engage engines, captain */
    return sgs_ahci_port_resume(ap);
}

struct ata_port_operations sgs_ahci_platform_ops = {
    .inherits      = &ahci_ops,
    .qc_prep       = sgs_ahci_qc_prep,
    .qc_issue      = sgs_ahci_qc_issue,
    .host_stop     = sgs_ahci_host_stop,
    .softreset     = sgs_ahci_softreset,
    .hardreset     = sgs_ahci_hardreset,
    .postreset     = sgs_ahci_postreset,
    .pmp_softreset = sgs_ahci_softreset,
    .pmp_hardreset = sgs_sata_std_hardreset,
    .pmp_postreset = sgs_ata_std_postreset,
    .error_handler = sgs_ahci_error_handler,
    .pmp_attach    = sgs_ahci_pmp_attach,
    .pmp_detach    = sgs_ahci_pmp_detach,
#ifdef CONFIG_PM
    //  .port_suspend       = ahci_port_suspend,  this no need
    .port_resume = sgs_ahci_port_resume,
#endif
    .port_start = sgs_ahci_port_start,
};

static const struct ata_port_info ahci_port_info = {
    .flags     = SATA_SGS_HOST_FLAGS,
    .pio_mask  = ATA_PIO4,
    .udma_mask = ATA_UDMA6,
    .port_ops  = &sgs_ahci_platform_ops,
};

#ifdef CONFIG_ARM64
static struct scsi_host_template ahci_platform_sht = {
    SGS_AHCI_SHT(SS_DRV_NAME),
    .can_queue    = 24,                   // SATA_SGS_QUEUE_DEPTH,
    .sg_tablesize = 128,                  // SATA_SGS_USED_PRD,
    .dma_boundary = 0xFFFFFFFFFFFFFFFFUL, // ATA_DMA_BOUNDARY,
};
#else
static struct scsi_host_template ahci_platform_sht = {
    SGS_AHCI_SHT(SS_DRV_NAME),
    .can_queue = 24,              // SATA_SGS_QUEUE_DEPTH,
    .sg_tablesize = 128,          // SATA_SGS_USED_PRD,
    .dma_boundary = 0xFFFFFFFFUL, // ATA_DMA_BOUNDARY,
};
#endif

static SIMPLE_DEV_PM_OPS(ahci_sgs_pm_ops, sgs_ahci_suspend, sgs_ahci_resume);

static const struct of_device_id ahci_of_match[] = {
    {
        .compatible = "sgs,sata",
    },
    /* Keep the following compatibles for device tree compatibility */
    {},
};

MODULE_DEVICE_TABLE(of, ahci_of_match);

static int ahci_sgs_probe(struct platform_device *pdev)
{
    const struct of_device_id *of_id;
    struct device *            dev = &pdev->dev;
    struct ahci_host_priv *    hpriv;
    struct resource *          res;
    struct sgs_sataphy *       priv;
    // int                        phy_mode = 2;
    int  ret;
    bool fbs_mode;

    hpriv = ahci_platform_get_resources(pdev, 0); // linux 4.19 changed the parameters of ahci_platform_get_resources()
                                                  // , we only need use "0" to apply this new change .
    if (IS_ERR(hpriv))
        return PTR_ERR(hpriv);

    priv = phy_get_drvdata(hpriv->phys[0]);

    of_id = of_match_node(ahci_of_match, pdev->dev.of_node);
    if (!of_id)
    {
        printk("%s , dts error\n", __func__);
        return -ENODEV;
    }
    priv->ahci_dev = dev;

    res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "ahci_port0");
    // pr_err("%s , res->start = 0x%llX , res->end = 0x%llX\n", __func__ , res->start, res->end );
    //    priv->res_ahci_port0 = devm_ioremap_resource(dev, res);

#ifdef CONFIG_ARM64
    priv->res_ahci_port0 = (void *)(res->start + MS_IO_OFFSET);
#else
    priv->res_ahci_port0 = (void *)((u32)(res->start + MS_IO_OFFSET));
#endif
    if (IS_ERR(priv->res_ahci_port0))
        return PTR_ERR(priv->res_ahci_port0);

    priv->res_ahci = hpriv->mmio;
    priv->hpriv    = hpriv;
    priv->port_id  = 0;

    hpriv->plat_data = priv;

    // pr_err("%s , phyd = 0x%X , phya = 0x%X , gpctrl = 0x%X\n", __func__, (uint)priv->res_phyd, (uint)priv->res_phya,
    //        (uint)priv->res_gpctrl);
    // pr_err("%s , hba = 0x%X , port = 0x%X , misc = 0x%X\n", __func__, (uint)priv->res_ahci,
    // (uint)priv->res_ahci_port0,
    //        (uint)priv->res_ahci_misc);

    fbs_mode = of_property_read_bool(pdev->dev.of_node, "fbs_mode");
    if (fbs_mode)
    {
        hpriv->flags |= AHCI_HFLAG_YES_FBS; // hpriv->flags doest not match the  struct ata_port_info parameter . we
                                            // need set the flags paramter before ahci_platform_init_host();
    }
    else
    {
        hpriv->flags |= AHCI_HFLAG_NO_FBS;
    }

    ret = ahci_platform_enable_resources(hpriv);
    if (ret)
        return ret;

    ret = ahci_platform_init_host(pdev, hpriv, &ahci_port_info, &ahci_platform_sht);
    if (ret)
    {
        goto disable_resources;
    }

    pr_info("[%s] , SGS AHCI SATA registered \n", __func__);

    return 0;

disable_resources:
    ahci_platform_disable_resources(hpriv);
    return ret;
}

#ifdef CONFIG_ARM64
static const struct acpi_device_id ahci_acpi_match[] = {
    {ACPI_DEVICE_CLASS(PCI_CLASS_STORAGE_SATA_AHCI, 0xffffffffffffffff)},
    {},
};

#else
static const struct acpi_device_id ahci_acpi_match[] = {
    {ACPI_DEVICE_CLASS(PCI_CLASS_STORAGE_SATA_AHCI, 0xFFFFFFFF)},
    {},
};

#endif

MODULE_DEVICE_TABLE(acpi, ahci_acpi_match);

static int sgs_ahci_remove(struct platform_device *pdev)
{
    // struct ata_host *       host  = dev_get_drvdata(&pdev->dev);
    // struct ahci_host_priv * hpriv = host->private_data;
    int ret;

    pr_warn("[%s] , remove\n", __func__);

    ret = ata_platform_remove_one(pdev);
    if (ret)
        return ret;

    pr_warn("[%s] , remove down\n", __func__);

    return 0;
}

static struct platform_driver ahci_driver = {
    .probe  = ahci_sgs_probe,
    .remove = sgs_ahci_remove,
    .driver =
        {
            .name             = SS_DRV_NAME,
            .of_match_table   = ahci_of_match,
            .acpi_match_table = ahci_acpi_match,
            .pm               = &ahci_sgs_pm_ops,
        },
};
module_platform_driver(ahci_driver);

MODULE_AUTHOR("sgs Semiconductor");
MODULE_DESCRIPTION("SGS AHCI SATA platform driver");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.00");
