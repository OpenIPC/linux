/*
 * AHCI SATA platform driver for NOVATECH IVOT SOCs
 *
 * Copyright (C) 2018 NOVATECH
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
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
#include <linux/gpio.h>
#include "ahci.h"
#include <linux/proc_fs.h>
#include <asm/uaccess.h>
#include <linux/kthread.h>

#define DRV_NAME	"NVT_SATA100_AHCI"
#define DRV_VERSION	"1.01.08"
#define MAX_CHIPS   4

#define ENABLE_NCQ_CAP              // turn on NCQ capibility

struct ahci_host_priv *nvt_hpriv[6];

static ssize_t ahci_nvt_transmit_led_message(struct ata_port *ap, u32 state,
					    ssize_t size);
static int ahci_nvt_hardreset(struct ata_link *link, unsigned int *class, unsigned long deadline);


static const struct ata_port_info ahci_port_info = {
	.flags		= AHCI_FLAG_COMMON,     /* AHCI_FLAG_COMMON | AHCI_HFLAG_IGN_IRQ_IF_ERR, */
	.pio_mask	= ATA_PIO4,
	.udma_mask	= ATA_UDMA6,
	.port_ops	= &ahci_pmp_retry_srst_ops,
};

static struct ata_port_operations ahci_nvt_ops = {
	.inherits		= &ahci_pmp_retry_srst_ops,
	.transmit_led_message   = ahci_nvt_transmit_led_message,
	.hardreset = ahci_nvt_hardreset,
};

static const struct ata_port_info ahci_port_nvt_info = {
	.flags		= AHCI_FLAG_COMMON | ATA_FLAG_EM | ATA_FLAG_SW_ACTIVITY,
    .link_flags	= ATA_LFLAG_SW_ACTIVITY,
	.pio_mask	= ATA_PIO4,
	.udma_mask	= ATA_UDMA6,
	.port_ops	= &ahci_nvt_ops,
};

static struct scsi_host_template ahci_platform_sht = {
        AHCI_SHT(DRV_NAME),
};

static int rxclkinv;
static int force_gen = 2;
static int ssc;
static int pd_off;
static int ahci_nvt_dev_hardreset_en = 0;
static int nvt_sata_en_bmap = 0;
static int sw_led_polarity = 0;
static int auto_powoff = 0;
static int auto_scan_period = 10;
static int auto_scan_on_time = 100;

static int phy_txffepost1 = 0x4;//R-0x820[3:0]
static int phy_txffepost2 = 0x0;//R-0x820[5:4]
static int phy_txffepre   = 0x0;//R-0x820[8:6]
static int phy_txampboost = 0x0;//R-0x820[10:9]
static int phy_txampredu  = 0x8;//R-0x820[15:11]
static int phy_txslewadj  = 0x7;//R-0x820[18:16]


module_param_named(rxclkinv, rxclkinv, int, 0444);
MODULE_PARM_DESC(rxclkinv, "enable RX CLK inv (0=disable, 1=enable)");

module_param_named(force_gen, force_gen, int, 0444);
MODULE_PARM_DESC(force_gen, "force_gen=1/2 (1=gen1, 2=gen2");

module_param_named(ssc, ssc, int, 0444);
MODULE_PARM_DESC(ssc, "enable spread spectrum (0=disable<default>, 1=enable)");

module_param_named(pd_off, pd_off, int, 0444);
MODULE_PARM_DESC(pd_off, "pd_off (0: turn on pd<default>, 1=no pd)");

module_param(ahci_nvt_dev_hardreset_en, int, 0444);
MODULE_PARM_DESC(ahci_nvt_dev_hardreset_en, "ahci nvt device hwreset enable");

module_param(nvt_sata_en_bmap, int, 0444);
MODULE_PARM_DESC(nvt_sata_en_bmap, "nvt sata enable bitmap");

module_param(sw_led_polarity, int, 0444);
MODULE_PARM_DESC(sw_led_polarity, "software led control polarity. 0:active low,idle high (default)   1:active high,idle low");

module_param(auto_powoff, int, 0444);
MODULE_PARM_DESC(auto_powoff, "this option can auto power off non-connected sata port after boot up. default is ON. Set 0 to DISABLE");

module_param(auto_scan_period, int, 0444);
MODULE_PARM_DESC(auto_scan_period, "auto power on/off scan period. unit in seconds. default is 10 seconds. Set 9999 to DISABLE on/off scan");

module_param(auto_scan_on_time, int, 0444);
MODULE_PARM_DESC(auto_scan_on_time, "auto power scan turn on time. unit in ms. default is 100 ms.");

module_param(phy_txffepost1, int, 0444);
MODULE_PARM_DESC(phy_txffepost1, "PHY REG 0x820 bit[3:0] default 0x4");

module_param(phy_txffepost2, int, 0444);
MODULE_PARM_DESC(phy_txffepost2, "PHY REG 0x820 bit[5:4] default 0x0");

module_param(phy_txffepre, int, 0444);
MODULE_PARM_DESC(phy_txffepre, "PHY REG 0x820 bit[8:6] default 0x0");

module_param(phy_txampboost, int, 0444);
MODULE_PARM_DESC(phy_txampboost, "PHY REG 0x820 bit[10:9] default 0x0");

module_param(phy_txampredu, int, 0444);
MODULE_PARM_DESC(phy_txampredu, "PHY REG 0x820 bit[15:11] default 0x8");

module_param(phy_txslewadj, int, 0444);
MODULE_PARM_DESC(phy_txslewadj, "PHY REG 0x820 bit[18:16] default 0x7");

static inline void nvt_sata100_phy_parameter_setting(
	struct platform_device *pdev, struct ahci_host_priv *hpriv, bool chgspeed)
{
	struct resource *res,*res2;
	void __iomem *io_addr,*io_addr2;
	u32 val,scontrol=0;

	res  = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	res2 = platform_get_resource(pdev, IORESOURCE_MEM, 1);

	io_addr2 = ioremap_nocache(res2->start, 0x100);
	if(io_addr2 == NULL)
		printk("addr map error!\n");

	if (rxclkinv) {
		writel(0x11, (void __iomem *) (io_addr2+0x30));
	}

	//printk("nvt_sata100_phy_parameter_setting 20200617 0x%08X chg=%d\r\n",readl((void __iomem *) (io_addr2+0x1C)),chgspeed);

	writel(0x40000000, (void __iomem *) (io_addr2+0x1C));

	writel(0x0, (void __iomem *) (io_addr2+0x18));			/*mode0 */
	//writel(0x80004C26, (void __iomem *) (io_addr+0x18));	/*mode1 */
	//writel(0x40004C26, (void __iomem *) (io_addr+0x18));	/*mode2 */


	// Force GEN-1/2
	if ((force_gen==1)||(force_gen==2)) {
		io_addr = ioremap_nocache(res->start+0x100, 0x100);
		if(io_addr == NULL)
			printk("addr map error!\n");

		//printk("status=0x%08X  control=0x%08X\r\n",readl((void __iomem *) (io_addr+0x28)),readl((void __iomem *) (io_addr+0x2C)));
		if((readl((void __iomem *) (io_addr+0x2C))&0xF0)==0) {
			// force gen2
			writel(force_gen<<4, (void __iomem *) (io_addr+0x2C));
		}
		if(chgspeed) {
			writel(1<<4, (void __iomem *) (io_addr+0x2C));
		}

		scontrol = readl((void __iomem *) (io_addr+0x2C));
		//printk("status=0x%08X  control=0x%08X\r\n",readl((void __iomem *) (io_addr+0x28)),readl((void __iomem *) (io_addr+0x2C)));
		iounmap((void *)io_addr);
	}


	writel(readl((void __iomem *) (io_addr2+0x20))& ~(0xF<<20), (void __iomem *) (io_addr2+0x20));

	writel(readl((void __iomem *) (io_addr2+0x04))& ~0x3, (void __iomem *) (io_addr2+0x04));
	msleep(5);

	// Release PHY_I2C_APB_RESETN
	writel(readl((void __iomem *) (io_addr2+0x04))| 0x2, (void __iomem *) (io_addr2+0x04));
	msleep(5);

	// PHY Init
	io_addr = ioremap_nocache(res2->start+0x80000, 0x6000);
	if(io_addr == NULL)
		printk("addr map error!\n");


	if(force_gen==2) {
		// DCO_SET_3G
		writel(0x04040000, (void __iomem *) (io_addr+0x850));

		if((scontrol & 0xF0) == 0x10) {
			// RATE_SET_1P5G
			writel(0x0006c7d0, (void __iomem *) (io_addr+0x0C0));
			writel(0x01430000, (void __iomem *) (io_addr+0x81C));
			writel(0x04040008, (void __iomem *) (io_addr+0x850));
		} else {
			// RATE_SET_3G
			writel(0x0006c7d0, (void __iomem *) (io_addr+0x0C0));
			writel(0x01420000, (void __iomem *) (io_addr+0x81C));
			writel(0x04040004, (void __iomem *) (io_addr+0x850));
		}

	} else if(force_gen==1) {
		// DCO_SET_3G
		writel(0x04040000, (void __iomem *) (io_addr+0x850));

		// RATE_SET_1P5G
		writel(0x0006c7d0, (void __iomem *) (io_addr+0x0C0));
		writel(0x01430000, (void __iomem *) (io_addr+0x81C));
		writel(0x04040008, (void __iomem *) (io_addr+0x850));
	}

	msleep(1);

	//if(1) {
	if(ssc) {
		//printk("TURN ON SSC\r\n");

		//mww 0xfdc8406c 0x00000079
		val =  readl((void __iomem *) (io_addr+0x406C));
		val &= ~(0xFF<<0);
		val |= (0x79<<0);
		writel(val, (void __iomem *) (io_addr+0x406C));

		val =  readl((void __iomem *) (io_addr+0x40AC));
		val &= ~(0xFF<<0);
		val |= (0xC8<<0);
		writel(val, (void __iomem *) (io_addr+0x40AC));

		//mww 0xfdc840a8 0x0000000d
		val =  readl((void __iomem *) (io_addr+0x40A8));
		val &= ~(0xFF<<0);
		val |= (0x0D<<0);
		writel(val, (void __iomem *) (io_addr+0x40A8));

		//mww 0xfdc84098 0x000000c7
		val =  readl((void __iomem *) (io_addr+0x4098));
		val &= ~(0xFF<<0);
		val |= (0xC7<<0);
		writel(val, (void __iomem *) (io_addr+0x4098));

		//mww 0xfdc84098 0x000000cf
		val =  readl((void __iomem *) (io_addr+0x4098));
		val &= ~(0xFF<<0);
		val |= (0xCF<<0);
		writel(val, (void __iomem *) (io_addr+0x4098));

		//mww 0xfdc84098 0x000000c7
		val =  readl((void __iomem *) (io_addr+0x4098));
		val &= ~(0xFF<<0);
		val |= (0xC7<<0);
		writel(val, (void __iomem *) (io_addr+0x4098));
	}

	// Gen3 tx emphasis
	//val =  readl((void __iomem *) (io_addr+0x820));
	//val &= ~(0xF<<0);
	//val |= (0x5<<0);
	//writel(val, (void __iomem *) (io_addr+0x820));

	writel(0x06400000+((phy_txffepost1 & 0xF)<<0)+((phy_txffepost2 & 0x3)<<4)+((phy_txffepre & 0x7)<<6)
	+((phy_txampboost & 0x3)<<9)+((phy_txampredu & 0x1F)<<11)+((phy_txslewadj & 0x7)<<16), (void __iomem *) (io_addr+0x820));

	// BEST_SETTING
	writel(0x0001f000, (void __iomem *) (io_addr+0x91C));
	writel(0x003ff3ff, (void __iomem *) (io_addr+0xF0));
	writel(0x00032060, (void __iomem *) (io_addr+0x910));
	writel(0x00003050, (void __iomem *) (io_addr+0x914));
	writel(0x7f8083ff, (void __iomem *) (io_addr+0xA0));
	writel(0x00008000, (void __iomem *) (io_addr+0x918));
	writel(0x08020000, (void __iomem *) (io_addr+0xA4));
	writel(0x77b0037f, (void __iomem *) (io_addr+0x0C));
	writel(0x32ff428d, (void __iomem *) (io_addr+0x00));
	writel(0x00000081, (void __iomem *) (io_addr+0x1070));
	writel(0x00000076, (void __iomem *) (io_addr+0x4000));
	writel(0x00000000, (void __iomem *) (io_addr+0x4074));
	writel(0x6026E200, (void __iomem *) (io_addr+0x854));
	writel(0x0029022D, (void __iomem *) (io_addr+0x818));
	writel(0x000000B1, (void __iomem *) (io_addr+0x4084));

	// Release PORn
	writel(readl((void __iomem *) (io_addr2+0x04))| 0x1, (void __iomem *) (io_addr2+0x04));
	msleep(10);

	/* debug select 0x1 is set to phy's debug */
	//writel(0x1, (void __iomem *) (io_addr+0x10));

	iounmap((void *)io_addr2);
	iounmap((void *)io_addr);

	return;
}

static int ahci_power_detect_thread(void * _plat_data)
{
	struct ahci_host_priv *hpriv = _plat_data;
	struct ahci_nvt_plat_data *plat_data = hpriv->plat_data;

	while(1) {

		if(((u32)readl((void __iomem *) (hpriv->mmio+0x128)) & 0xF) == 0x0) {

			writel(0x203, (void __iomem *) (plat_data->phy_va_base+0x04));

			msleep(auto_scan_on_time);

			//printk("R0x128 0x%08X  R0x110 0x%08X\n", (u32)readl((void __iomem *) (hpriv->mmio+0x128)), (u32)readl((void __iomem *) (hpriv->mmio+0x110)));

			if((((u32)readl((void __iomem *) (hpriv->mmio+0x128)) & 0xF) == 0x0)&&(!((u32)readl((void __iomem *) (hpriv->mmio+0x110)) & 0x40))) {
				//printk("port auto power off 0x%08X\n", (u32)hpriv->mmio);
				writel(0x208, (void __iomem *) (plat_data->phy_va_base+0x04));
			}

		}

		msleep(auto_scan_period*1000);

		if (kthread_should_stop())
			break;

	}

	return 0;
}


//static int ahci_nvt_poweroff(struct platform_device *pdev, struct ahci_nvt_plat_data *plat_data)
static int ahci_nvt_poweroff(struct ahci_host_priv *hpriv)
{
	struct ahci_nvt_plat_data *plat_data = hpriv->plat_data;


	if (auto_powoff && (!plat_data->powoffchk)) {

		// Wait connection ready
		msleep(200);

		//printk("R0x128 0x%08X\n", (u32)readl((void __iomem *) (hpriv->mmio+0x128)));
		if(((u32)readl((void __iomem *) (hpriv->mmio+0x128)) & 0xF) == 0x0) {
			printk("port auto power off 0x%08X\n", (u32)hpriv->mmio);

			writel(readl((void __iomem *) (plat_data->phy_va_base+0x04))& ~0x1, (void __iomem *) (plat_data->phy_va_base+0x04));
			writel(readl((void __iomem *) (plat_data->phy_va_base+0x04))& ~0x2, (void __iomem *) (plat_data->phy_va_base+0x04));
			writel(readl((void __iomem *) (plat_data->phy_va_base+0x04))|  0x8, (void __iomem *) (plat_data->phy_va_base+0x04));
		}

		plat_data->powoffchk++;

		if ((plat_data->powdet == NULL)&&(auto_scan_period != 9999)) {
			plat_data->powdet = kthread_run(ahci_power_detect_thread, hpriv, "ahci_power_detect_thread");
			if (IS_ERR(plat_data->powdet)) {
				printk("+%s[%d]:  ahci_power_detect_thread open error\n",__func__,__LINE__);
			}
		}
	}

	return 0;
}


static int ahci_nvt_hardreset(struct ata_link *link, unsigned int *class,
				unsigned long deadline)
{
	static const unsigned long timing[] = { 5, 100, 300};
	struct ata_port *ap = link->ap;
	struct ahci_port_priv *pp = ap->private_data;
	struct ahci_host_priv *hpriv = ap->host->private_data;
	struct platform_device *pdev = to_platform_device(ap->host->dev);
	u8 *d2h_fis = pp->rx_fis + RX_FIS_D2H_REG;
	struct ata_taskfile tf;
	bool online;
	u32 sstatus, scontrol;
	int rc;
	int retry = 10;
	struct ahci_nvt_plat_data *plat_data = hpriv->plat_data;

	ahci_stop_engine(ap);

	/* clear D2H reception area to properly wait for D2H FIS */
	ata_tf_init(link->device, &tf);
	tf.command = ATA_BUSY;
	ata_tf_to_fis(&tf, 0, 0, d2h_fis);


	do {

		if (plat_data->skip_one == 0) {
			plat_data->skip_one = 1;
			plat_data->ata_hrst = ahci_nvt_dev_hardreset_en;
		}
		else {
			nvt_sata100_phy_parameter_setting(pdev, hpriv, (retry<=6));
		}

		if (ahci_nvt_poweroff(hpriv) != 0) {
			printk("ahci_nvt_poweroff failed\n");
		}

		rc = sata_link_hardreset(link, timing, deadline, &online, NULL);

		if (sata_scr_read(link, SCR_STATUS, &sstatus))
			break;

		if ((sstatus & 0x3) == 0x0)
			break;
		if ((sstatus & 0x3) == 0x1)
			continue;

		sata_scr_read(link, SCR_CONTROL, &scontrol);

		/* connection establishment */
		//if (((sstatus & 0x3) == 0x3) && (((scontrol & 0x0f0) == 0x0) || ((scontrol & 0x0f0) == (sstatus & 0x0f0)))) {
		if ((sstatus & 0x3) == 0x3) {
			void __iomem *io_addr;
			struct resource *res2;

			if(!pd_off) {
				//res  = platform_get_resource(pdev, IORESOURCE_MEM, 0);
				res2 = platform_get_resource(pdev, IORESOURCE_MEM, 1);

				io_addr = ioremap_nocache(res2->start+0x80000, 0x6000);
				if(io_addr == NULL)
					printk("addr map error!\n");

				// MANUAL_TURN_OFF_PD
				//printk("MANUAL_TURN_OFF_PD\r\n");
				writel(0x00000EBA, (void __iomem *) (io_addr+0x908));
				writel(0x00008EBA, (void __iomem *) (io_addr+0x908));
				writel(0x00000104, (void __iomem *) (io_addr+0x904));
				writel(0x00008104, (void __iomem *) (io_addr+0x904));

				iounmap((void *)io_addr);
			}
			break;
		}
	} while (retry--);

	hpriv->start_engine(ap);

	if (online) {
		*class = ahci_dev_classify(ap);
	}

	DPRINTK("EXIT, rc=%d, class=%u\n", rc, *class);
	return rc;
}

static ssize_t ahci_nvt_transmit_led_message(struct ata_port *ap, u32 state,
					    ssize_t size)
{
	struct ahci_host_priv *hpriv = ap->host->private_data;
	struct ahci_port_priv *pp = ap->private_data;
	struct ahci_nvt_plat_data *plat_data = hpriv->plat_data;
	unsigned long flags;
	int pmp;
	struct ahci_em_priv *emp;
	//u32 val;

	//printk("ahci_nvt_transmit_led_message 0x%08X\n",state);

	/* get the slot number from the message */
	pmp = (state & EM_MSG_LED_PMP_SLOT) >> 8;
	if (pmp >= EM_MAX_SLOTS)
		return -EINVAL;
	emp = &pp->em_priv[pmp];

   /*
    * set on off led by ap->port_no
    */
    if((pmp == 0) && (plat_data->gpio_num0 > 0)) {
		if (state & EM_MSG_LED_VALUE_ON) {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num0, 1);
			else
				gpio_direction_output(plat_data->gpio_num0, 0);
		} else {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num0, 0);
			else
				gpio_direction_output(plat_data->gpio_num0, 1);
		}
    }

    if((pmp == 1) && (plat_data->gpio_num1 > 0)) {
		if (state & EM_MSG_LED_VALUE_ON) {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num1, 1);
			else
				gpio_direction_output(plat_data->gpio_num1, 0);
		} else {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num1, 0);
			else
				gpio_direction_output(plat_data->gpio_num1, 1);
		}
    }

    if((pmp == 2) && (plat_data->gpio_num2 > 0)) {
		if (state & EM_MSG_LED_VALUE_ON) {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num2, 1);
			else
				gpio_direction_output(plat_data->gpio_num2, 0);
		} else {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num2, 0);
			else
				gpio_direction_output(plat_data->gpio_num2, 1);
		}
    }

    if((pmp == 3) && (plat_data->gpio_num3 > 0)) {
		if (state & EM_MSG_LED_VALUE_ON) {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num3, 1);
			else
				gpio_direction_output(plat_data->gpio_num3, 0);
		} else {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num3, 0);
			else
				gpio_direction_output(plat_data->gpio_num3, 1);
		}
    }

    if((pmp == 4) && (plat_data->gpio_num4 > 0)) {
		if (state & EM_MSG_LED_VALUE_ON) {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num4, 1);
			else
				gpio_direction_output(plat_data->gpio_num4, 0);
		} else {
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num4, 0);
			else
				gpio_direction_output(plat_data->gpio_num4, 1);
		}
    }

	spin_lock_irqsave(ap->lock, flags);

	/* save off new led state for port/slot */
	emp->led_state = state;

	spin_unlock_irqrestore(ap->lock, flags);

	return size;
}

static const struct ata_port_info *ahci_nvt_get_port_info(
		struct platform_device *pdev, struct ahci_host_priv *hpriv)
{
	struct device *dev = &pdev->dev;
	struct ahci_nvt_plat_data *plat_data;
    struct resource *mem;
	int val=-1;
	char buf[16];

	plat_data = devm_kzalloc(dev, sizeof(*plat_data), GFP_KERNEL);
	if (!plat_data)
		return &ahci_port_info;

	mem = platform_get_resource(pdev, IORESOURCE_MEM, 1);
    if (!mem) {
        return &ahci_port_info;
    }

	plat_data->phy_va_base= devm_ioremap_resource(dev, mem);
	if (IS_ERR(plat_data->phy_va_base))
		return &ahci_port_info;

	/* alloc gpio resource*/
	plat_data->gpio_num0 = val;
	plat_data->gpio_num1 = val;
	plat_data->gpio_num2 = val;
	plat_data->gpio_num3 = val;
	plat_data->gpio_num4 = val;
	plat_data->powoffchk = 0;

	if(of_property_read_s32(dev->of_node,"gpio-id0", &val) >= 0) {
		plat_data->gpio_num0 = val;

		if(plat_data->gpio_num0 > 0) {
			sprintf(buf, "gpio_sata%d\n", plat_data->gpio_num0);

			gpio_request(plat_data->gpio_num0, buf);
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num0, 0);
			else
				gpio_direction_output(plat_data->gpio_num0, 1);
		}
	}

	if(of_property_read_s32(dev->of_node,"gpio-id1", &val) >= 0) {
		plat_data->gpio_num1 = val;

		if(plat_data->gpio_num1 > 0) {
			sprintf(buf, "gpio_sata%d\n", plat_data->gpio_num1);

			gpio_request(plat_data->gpio_num1, buf);
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num1, 0);
			else
				gpio_direction_output(plat_data->gpio_num1, 1);
		}
	}

	if(of_property_read_s32(dev->of_node,"gpio-id2", &val) >= 0) {
		plat_data->gpio_num2 = val;

		if(plat_data->gpio_num2 > 0) {
			sprintf(buf, "gpio_sata%d\n", plat_data->gpio_num2);

			gpio_request(plat_data->gpio_num2, buf);
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num2, 0);
			else
				gpio_direction_output(plat_data->gpio_num2, 1);
		}
	}

	if(of_property_read_s32(dev->of_node,"gpio-id3", &val) >= 0) {
		plat_data->gpio_num3 = val;

		if(plat_data->gpio_num3 > 0) {
			sprintf(buf, "gpio_sata%d\n", plat_data->gpio_num3);

			gpio_request(plat_data->gpio_num3, buf);
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num3, 0);
			else
				gpio_direction_output(plat_data->gpio_num3, 1);
		}
	}

	if(of_property_read_s32(dev->of_node,"gpio-id4", &val) >= 0) {
		plat_data->gpio_num4 = val;

		if(plat_data->gpio_num4 > 0) {
			sprintf(buf, "gpio_sata%d\n", plat_data->gpio_num4);

			gpio_request(plat_data->gpio_num4, buf);
			if(sw_led_polarity)
				gpio_direction_output(plat_data->gpio_num4, 0);
			else
				gpio_direction_output(plat_data->gpio_num4, 1);
		}
	}

	nvt_sata_en_bmap |= (0x1 << pdev->id);
	plat_data->id_bitmap = &nvt_sata_en_bmap;

	hpriv->em_loc = 0;
	hpriv->em_buf_sz = 4;
	hpriv->em_msg_type = EM_MSG_TYPE_LED;

	hpriv->plat_data = plat_data;

	nvt_sata100_phy_parameter_setting(pdev, hpriv, 0);

	dev_info(dev, "AHCI NVT GPIO LED control is enabled. (%d)(%d)(%d)(%d)(%d)\n"
		, plat_data->gpio_num0, plat_data->gpio_num1, plat_data->gpio_num2, plat_data->gpio_num3, plat_data->gpio_num4);
	return &ahci_port_nvt_info;
}


static int nvt_sata_reset_show(struct seq_file *sfile, void *v)
{
	seq_printf(sfile, "sata id  -> BIT_4 ~ BIT_7\n");
    seq_printf(sfile, "nvt_sata_reset hw reset  -> BIT_0\n");
    seq_printf(sfile, "nvt_sata_reset sw reset  -> BIT_1\n");
	if (ahci_nvt_dev_hardreset_en) {
		seq_printf(sfile, "nvt_sata_reset hw reset : device hw reset  -> BIT_2\n");
	}
	seq_printf(sfile, "example: <echo 0x02 > /proc/nvt_sata/nvt_sata_reset_trigger> to reset port0\n");
	seq_printf(sfile, "example: <echo 0x12 > /proc/nvt_sata/nvt_sata_reset_trigger> to reset port1\n");
    return 0;
}

static int nvt_sata_reset_open(struct inode *inode, struct file *file) {
	return single_open(file, nvt_sata_reset_show, PDE_DATA(inode));
}


static ssize_t nvt_sata_reset_write(struct file *file, const char __user *buffer,
                                                        size_t count, loff_t *ppos)
{
    unsigned int value_in;
    char value_str[32] = {'\0'};
	struct ahci_nvt_plat_data *plat_data;//nvt_hpriv[((value_in >> 4) & 0xF)]->plat_data;
	struct ata_port *ap;// = plat_data->host->ports[0];
	struct ata_link *link;// = &ap->link;
	struct ata_port_operations *ops;// = ap->ops;
	struct ata_eh_context *ehc;// = &link->eh_context;
	unsigned int *classes;// = ehc->classes;

    if(copy_from_user(value_str, buffer, count))
        return -EFAULT;

    value_str[count] = '\0';
    sscanf(value_str, "%x\n", &value_in);
	printk("\nnvt_sata_reset 0x%X  en=0x%X\n", value_in, nvt_sata_en_bmap);

	if (((value_in & 0xF) > (0x2 << ahci_nvt_dev_hardreset_en)) || ((nvt_sata_en_bmap & (0x1 << ((value_in >> 4) & 0xF))) == 0x0)) {
		printk("\nnvt_sata_reset input value invalid: 0x%X\n", value_in);
		return -EINVAL;
	}

	plat_data = nvt_hpriv[((value_in >> 4) & 0xF)]->plat_data;
	ap = plat_data->host->ports[0];
	link = &ap->link;
	ops = ap->ops;
	ehc = &link->eh_context;
	classes = ehc->classes;

	if ((value_in & 0xF) == 0x1) {
		//printk("\nnvt_sata_reset hardreset : device sw 0x%X\n", value_in);
		ops->hardreset(link, classes, 5000);
	}

	if ((value_in & 0xF) == 0x2) {
		//printk("\nnvt_sata_reset softreset 0x%X\n", value_in);
		ops->softreset(link, classes, 10000);
	}

	if ((ahci_nvt_dev_hardreset_en != 0) && (value_in & 0xF) == 0x4) {
		//printk("\nnvt_sata_reset hardreset : device hw 0x%X\n", value_in);
		plat_data->skip_one = 0;
		ops->hardreset(link, classes, 5000);
	}

    return count;
}

static struct file_operations nvt_sata_reset_ops = {
	.owner  = THIS_MODULE,
	.open   = nvt_sata_reset_open,
	.write  = nvt_sata_reset_write,
	.read   = seq_read,
	.llseek = seq_lseek,
	.release= single_release,
};

static struct proc_dir_entry *nvt_sata_proc_root	= NULL;
static struct proc_dir_entry *nvt_sata_proc_reset   = NULL;



int nvt_sata_proc_init(void) {
	const char name[16] = "nvt_sata";
	struct proc_dir_entry *root;
	int ret = 0;

	root = proc_mkdir(name, NULL);
	 if (!root) {
	 	ret = -ENOMEM;
		goto end;
	}

	nvt_sata_proc_root = root;

	nvt_sata_proc_reset = proc_create("nvt_sata_reset_trigger", S_IRUGO|S_IXUGO, nvt_sata_proc_root, &nvt_sata_reset_ops);
	if (!nvt_sata_proc_reset) {
		printk("create proc node 'nvt_sata_reset_trigger' failed!\n");
		ret = -EINVAL;
		goto err1;
	}

	return ret;

err1:
	proc_remove(nvt_sata_proc_root);

end:
	return ret;

}



void nvt_sata_proc_exit(void) {

	//if (nvt_sata_proc_reset) {
	//	remove_proc_entry(nvt_sata_proc_reset->name, nvt_sata_proc_root);
	//}

	if (nvt_sata_proc_root) {
		proc_remove(nvt_sata_proc_root);
		nvt_sata_proc_root = NULL;
	}
}









static int ahci_nvt_sata100_init(struct platform_device *pdev)
{
    static int print_msg = 1;
	struct resource *res,*res2;

	res  = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	res2 = platform_get_resource(pdev, IORESOURCE_MEM, 1);

    printk(DRV_NAME " driver version " DRV_VERSION " (0x%08X)(0x%08X)\n", res->start, res2->start);
    if (print_msg) {
		void __iomem *io_addr;

		/* SET SATAPHY Force Mode: 960*(2^23) / 0x04CCCCCB = 100MHz */
		io_addr = ioremap_nocache(0xFE010000, 0x1000);
		if(io_addr == NULL)
			printk("addr map error!\n");

		writel(0xCB, (void __iomem *) (io_addr+0x94));
		writel(0xCC, (void __iomem *) (io_addr+0x98));
		writel(0xCC, (void __iomem *) (io_addr+0x9C));
		writel(0x04, (void __iomem *) (io_addr+0xA0));
		writel(0x01, (void __iomem *) (io_addr+0x804));
		iounmap((void *)io_addr);

		print_msg = 0;
	}

	if ((res->start == 0xF9E00000) && (res2->start == 0xFDC00000)) {
		struct clk              *clk,*phy_clk;

		clk = clk_get(&pdev->dev, "f9e00000.sata0");
		if (!IS_ERR(clk)) {
			clk_prepare(clk);
			clk_enable(clk);
		} else {
			pr_err("%s: %s not found\n", __func__, dev_name(&pdev->dev));
		}

		phy_clk = clk_get(&pdev->dev, "sata_phy_clk0");
		if (!IS_ERR(phy_clk)) {
			clk_prepare(phy_clk);
			clk_enable(phy_clk);
		} else {
			pr_err("%s: %s not found\n", __func__, dev_name(&pdev->dev));
		}

	} else if ((res->start == 0xF9F00000) && (res2->start == 0xFDD00000)) {
		struct clk              *clk,*phy_clk;

		clk = clk_get(&pdev->dev, "f9f00000.sata1");
		if (!IS_ERR(clk)) {
			clk_prepare(clk);
			clk_enable(clk);
		} else {
			pr_err("%s: %s not found\n", __func__, dev_name(&pdev->dev));
		}

		phy_clk = clk_get(&pdev->dev, "sata_phy_clk1");
		if (!IS_ERR(phy_clk)) {
			clk_prepare(phy_clk);
			clk_enable(phy_clk);
		} else {
			pr_err("%s: %s not found\n", __func__, dev_name(&pdev->dev));
		}

	} else {
		printk("dtsi info error. (0x%08X)(0x%08X)\n", res->start, res2->start);
	}

    return 0;
}

static int ahci_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct ahci_host_priv *hpriv;
	int rc;
    u32 val;
	static int first = 1;

    of_property_read_u32(dev->of_node,"device-id", &val);
    pdev->id = val;

    rc = ahci_nvt_sata100_init(pdev);
    if (rc) {
        return rc;
    }

	hpriv = ahci_platform_get_resources(pdev);
	if (IS_ERR(hpriv))
		return PTR_ERR(hpriv);

	rc = ahci_platform_enable_resources(hpriv);
	if (rc)
		return rc;

    of_property_read_u32(dev->of_node,"ports-implemented", &hpriv->force_port_map);

	nvt_hpriv[pdev->id] = hpriv;

#ifdef ENABLE_NCQ_CAP
    hpriv->flags |= AHCI_HFLAG_YES_NCQ;
#else
    hpriv->flags |= AHCI_HFLAG_NO_NCQ;
#endif

	rc = ahci_platform_init_host(pdev, hpriv, ahci_nvt_get_port_info(pdev, hpriv),
				     &ahci_platform_sht);
	if (rc)
		goto disable_resources;

	val = readl(hpriv->mmio + 0x16C);
	val &= ~(0x3 << 19);
	val |= (0x2 << 19);
	writel( val, (hpriv->mmio + 0x16C));

	writel(300000, (hpriv->mmio + 0xA0));

	//pdev->dev.dma_parms->max_segment_size = 512*1024;

	if (first) {
		nvt_sata_proc_init();
		first = 0;
	}

	return 0;
disable_resources:
	ahci_platform_disable_resources(hpriv);
	return rc;
}

static int ahci_nvt_sata100_exit(struct platform_device *pdev)
{

    return 0;
}

static int ahci_remove(struct platform_device *pdev)
{
    ata_platform_remove_one(pdev);

	ahci_nvt_sata100_exit(pdev);

    return 0;
}

static SIMPLE_DEV_PM_OPS(ahci_pm_ops, ahci_platform_suspend,
			 ahci_platform_resume);

static const struct of_device_id ahci_of_match[] = {
    { .compatible = "novatech,nvt_sata100", },
	{},
};
MODULE_DEVICE_TABLE(of, ahci_of_match);

static struct platform_driver ahci_driver = {
	.probe = ahci_probe,
	.remove = ahci_remove,
	.driver = {
		.name = "nvt_sata100", /*"ahci",*/
		.owner = THIS_MODULE,
		.of_match_table = ahci_of_match,
		.pm = &ahci_pm_ops,
	},
};
module_platform_driver(ahci_driver);

MODULE_AUTHOR("Klins Chen");
MODULE_DESCRIPTION("NOVATECH AHCI SATA driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:ahci");
MODULE_VERSION(DRV_VERSION);

