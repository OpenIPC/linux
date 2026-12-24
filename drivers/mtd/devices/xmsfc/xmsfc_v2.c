#include <linux/init.h>                     
#include <linux/module.h>                   
#include <linux/device.h>                   
#include <linux/interrupt.h>                
#include <linux/slab.h>                     
#include <linux/mtd/mtd.h>                  
#include <linux/mtd/partitions.h>           
#include <linux/delay.h>                    
#include <linux/sched.h>                    
#include <asm/setup.h>                      
#include <linux/io.h>                       
#include <linux/kernel.h>                   
#include <linux/platform_device.h>       
#include <linux/mtd/split_layout.h>
#include "../../mtdcore.h"

#include "xmsfc_v2.h"
#include "nor-bank.h"

extern const struct xmsfc_params xmsfc_params_table[];
extern const struct xmsfc_params xmsfc_params_default;

static inline void spi_flash_read_ready(u8 dummy_byte)
{
	if(dummy_byte == 0)
	{
		writel(0x04, XM_SFC_V2_CFG1);
		writel(0x02, XM_SFC_V2_CFG2);
	}
	else
	{
		writel(0x0C, XM_SFC_V2_CFG1);
		writel(0x02, XM_SFC_V2_CFG2);
	}

}

static int xmsfc_reg_erase(struct mtd_info *mtd, struct erase_info *instr) 
{
	unsigned long long offset = instr->addr;    
	unsigned long long length = instr->len;
	unsigned int timeout = 0x10000000;
	struct xmsfc_host *host = MTD_TO_HOST(mtd);

	if (offset + length > mtd->size) {
		DBG_MSG("erase area out of range of mtd.\n");
		return -EINVAL;
	}    

	if ((unsigned int)offset & (mtd->erasesize-1)) {
		DBG_MSG("erase start address is not alignment.\n");
		return -EINVAL;
	}    
	//
	if ((unsigned int)length & (mtd->erasesize-1)) {
		DBG_MSG("erase length is not alignment.\n");
		return -EINVAL;
	}    

	mutex_lock(&host->lock);
	writel(0x05, XM_SFC_V2_CFG1);
	writel(0x02, XM_SFC_V2_CFG2);
	writel(0x05, XM_SFC_V2_PST_CMD);
	writel(host->cmd_erase, XM_SFC_V2_CMD);
	while (length)
	{   
		writel(offset, XM_SFC_V2_ADDR);
		writel(FL_OP1, XM_SFC_V2_OP);

		while((readl(XM_SFC_V2_ST) & FL_OP1_OK)  == 0)
		{
			if(--timeout == 0)
			{
				instr->state = MTD_ERASE_FAILED;
				mutex_unlock(&host->lock);
				return -EIO;
			}
		} 

		offset += mtd->erasesize; 
		length -= mtd->erasesize;
	}   
	instr->state = MTD_ERASE_DONE;
	mutex_unlock(&host->lock);
	mtd_erase_callback(instr);

	return 0;
}

static int xmsfc_reg_write(struct mtd_info *mtd, loff_t to, size_t len,
		    size_t *retlen, const u_char *buf)
{
	struct xmsfc_host *host = MTD_TO_HOST(mtd);
	unsigned char *ptr = (unsigned char *)buf;
	int num = 0;
	int remain = 0;
	int index = 0;

	if ((to + len) > mtd->size) {
		DBG_MSG("write data out of range.\n");
		return -EINVAL;
	}

	*retlen = 0;
	if (!len) {
		DBG_MSG("write length is 0.\n");
		return 0;
	}
	mutex_lock(&host->lock);
	writel(0x05, XM_SFC_V2_CFG1);
	writel(0x02, XM_SFC_V2_CFG2);
	writel(0x05, XM_SFC_V2_PST_CMD);
	writel(host->cmd_write, XM_SFC_V2_CMD);

	while(len > 0)
	{
		remain = (to % XM_SFC_V2_BUF_SIZE);
		num = ((len >= XM_SFC_V2_BUF_SIZE - remain) ?  XM_SFC_V2_BUF_SIZE - remain : len);
		
		writel(to, XM_SFC_V2_ADDR);
		writel(num - 1, XM_SFC_V2_RW_NUM);

		index = 0;
		while(index < num)
		{
			writel(*(unsigned int *)(ptr + index), XM_SFC_V2_RAM + index);
			index += 4;
		}

		writel(FL_OP4, XM_SFC_V2_OP);
		while((readl(XM_SFC_V2_ST) & FL_OP4_OK)  == 0);

		to  += num; 
		ptr += num;
		len -= num;  
	}
	*retlen = (size_t)(ptr - buf);

	mutex_unlock(&host->lock);
	return 0;
}
static int xmsfc_bus_read(struct mtd_info *mtd, loff_t from, size_t len,
		size_t *retlen, u_char *buf)  
{
	int num;
	int result = -EIO;
	unsigned char *ptr = buf;
	struct xmsfc_host *host = MTD_TO_HOST(mtd);

	if ((from + len) > mtd->size) {
		DBG_MSG("read area out of range.\n");
		return -EINVAL;
	}

	*retlen = 0;
	if (!len) {
		DBG_MSG("read length is 0.\n");
		return 0;
	}

	mutex_lock(&host->lock);
	spi_flash_read_ready(host->dummy_byte);

	while (len > 0)
	{
		//num = ((from + len) >= spi->chipsize) ? (spi->chipsize - from) : len;
		num = len;
		memcpy(ptr, (char *)host->iobase + from, num);
		from += num;
		ptr  += num;
		len  -= num;
	}
	*retlen = (size_t)(ptr - buf);
	result = 0;

	mutex_unlock(&host->lock);
	return result;
}

static int xmsfc_read_cmd(u8 cmd, void *data, size_t data_len)
{
	if(cmd == SPI_NOR_CMD_READ_JEDECID)
	{   
		writel(0x00, XM_SFC_V2_CFG1);
		writel(0x00, XM_SFC_V2_CFG2);
		writel(SPI_NOR_CMD_READ_JEDECID, XM_SFC_V2_CMD);
		writel(2, XM_SFC_V2_RW_NUM);
		writel(FL_OP3, XM_SFC_V2_OP);

		udelay(1);
		while((readl(XM_SFC_V2_ST) & FL_OP3_OK)  == 0);

		*((u32*)data) = readl(XM_SFC_V2_R_SR_ID) & 0x00FFFFFF;
	}   
	return 0;
}

static u8 xmsfc_unlock_read(u8 cmd)
{
	writel(0x00, XM_SFC_V2_CFG1);
	writel(0x00, XM_SFC_V2_CFG2);
	writel(cmd, XM_SFC_V2_CMD);
	writel(0, XM_SFC_V2_RW_NUM);
	writel(FL_OP3, XM_SFC_V2_OP);
	while((readl(XM_SFC_V2_ST) & FL_OP3_OK)  == 0);
	return readl(XM_SFC_V2_R_SR_ID) & 0xff;
}

static void xmsfc_unlock_wait(void)
{
	int i;

	for (i = 0; i < 100000 && (xmsfc_unlock_read(SPI_NOR_CMD_READ_ST) & 0x01); i++)
		udelay(10);
}

static void xmsfc_unlock_write(u8 cmd, unsigned int val, int len)
{
	writel(cmd == 0x04 ? 0x00 : 0x01, XM_SFC_V2_CFG1);
	writel(0x00, XM_SFC_V2_CFG2);
	writel(cmd, XM_SFC_V2_CMD);
	if (len) {
		writel(val, XM_SFC_V2_SRW);
		writel(len - 1, XM_SFC_V2_RW_NUM);
		writel(FL_OP4, XM_SFC_V2_OP);
		while((readl(XM_SFC_V2_ST) & FL_OP4_OK)  == 0);
	} else {
		writel(FL_OP1, XM_SFC_V2_OP);
		while((readl(XM_SFC_V2_ST) & FL_OP1_OK)  == 0);
	}
	xmsfc_unlock_wait();
}

static void xmsfc_unlock(unsigned int jedec)
{
	const u8 mfr = jedec >> 16, dev = jedec >> 8;
	const int xmc = mfr == 0x20 && (dev == 0x40 || dev == 0x41 ||
			dev == 0x50);
	const int sr2f = mfr == 0xef || mfr == 0xc8 || xmc || mfr == 0x5e ||
			 mfr == 0x68 || mfr == 0x85 || mfr == 0x0b || mfr == 0xa1 ||
			 mfr == 0xe0 || mfr == 0xba || mfr == 0x54 ||
			 mfr == 0xd8 || mfr == 0xf8 || mfr == 0xe5;
	const int wps = mfr == 0xef || xmc;
	const u8 mask = sr2f && jedec != 0xc84019 ? 0xfc : 0xbc;
	u8 sr1, sr2 = 0, sr3 = 0;

	xmsfc_unlock_wait();
	xmsfc_unlock_write(0x98, 0, 0);
	sr1 = xmsfc_unlock_read(SPI_NOR_CMD_READ_ST);
	if (sr1 != 0xff) {
		if (sr2f)
			sr2 = xmsfc_unlock_read(SPI_NOR_CMD_READ_ST2);
		if (wps)
			sr3 = xmsfc_unlock_read(0x15);
		if ((sr1 & mask) || (sr2 & 0x41)) {
			if (sr2f)
				xmsfc_unlock_write(SPI_NOR_CMD_WRITE_ST,
						   (sr2 & ~0x41) << 8 |
						   (sr1 & ~mask & ~0x03), 2);
			else
				xmsfc_unlock_write(SPI_NOR_CMD_WRITE_ST,
						   sr1 & ~mask & ~0x03, 1);
			if (sr2f && (xmsfc_unlock_read(SPI_NOR_CMD_READ_ST) & mask))
				xmsfc_unlock_write(SPI_NOR_CMD_WRITE_ST,
						   sr1 & ~mask & ~0x03, 1);
			if (sr2f && (xmsfc_unlock_read(SPI_NOR_CMD_READ_ST2) & 0x41))
				xmsfc_unlock_write(0x31, sr2 & ~0x41, 1);
		}
		if (sr3 & 0x04)
			xmsfc_unlock_write(0x11, sr3 & ~0x04, 1);
	}
	xmsfc_unlock_write(0x04, 0, 0);

	sr1 = xmsfc_unlock_read(SPI_NOR_CMD_READ_ST);
	sr2 = sr2f ? xmsfc_unlock_read(SPI_NOR_CMD_READ_ST2) : 0;
	sr3 = wps ? xmsfc_unlock_read(0x15) : 0;
	if (sr1 != 0xff && ((sr1 & mask) || (sr2 & 0x41) || (sr3 & 0x04)))
		printk(KERN_WARNING "XMSFCV2: flash still write-protected (SR %02x %02x %02x): WP# held low?\n",
		       sr1, sr2, sr3);
}

static int xmsfc_set_bank(void *priv, u8 bank)
{
	writel(bank, XM_SFC_V2_RAM);
	xmsfc_unlock_write(NOR_CMD_WREAR, bank, 1);
	return 0;
}

static int xmsfc_get_bank(void *priv)
{
	return xmsfc_unlock_read(NOR_CMD_RDEAR);
}

static int  xmsfc_driver_probe(struct platform_device * plat_dev)  
{
	struct mtd_info   *mtd;
	int nr_parts = 0;    
	int ret;
	struct xmsfc_host *host;
	const struct xmsfc_params *params; 
	struct mtd_partition *parts = NULL;
	static char const *part_probes[] = {       
		"cmdlinepart",                         
		NULL,                                  
	};          

	unsigned int jedec = 0;

	/*
	 * Pads 9-14 carry the flash bus on the XM510, XM530 and XM550. Not
	 * on the V200 cameras (XM530V200, XM533, XM535, XM232): their vendor
	 * kernels and U-Boots never mux them for the flash, and the U-Boots
	 * set pad 14 (pad 12 on the XM232) to 0. Nor do the XM8521DV200's
	 * and XM8536E's (XM8520V200). The XM8520D keeps the mux.
	 */
#if !defined(CONFIG_XM530_V200) || \
	(!defined(CONFIG_XM530_SATA_NONE) && !defined(CONFIG_XM8520V200))
	gpio_write(GPIO_DRIVE_8MA | GPIO_MUX2_EN, GPIO_FLASH_CLK);
	gpio_write(GPIO_DRIVE_8MA | GPIO_MUX2_EN, GPIO_FLASH_CSN);
	gpio_write(GPIO_DRIVE_8MA | GPIO_MUX2_EN, GPIO_FLASH_DI);
	gpio_write(GPIO_DRIVE_8MA | GPIO_MUX2_EN, GPIO_FLASH_DO);
	gpio_write(GPIO_DRIVE_8MA | GPIO_MUX2_EN, GPIO_FLASH_WPN);
	gpio_write(GPIO_DRIVE_8MA | GPIO_MUX2_EN, GPIO_FLASH_HOLD);
#endif

	writel(readl(XM_SFC_V2_CTRL) | (1 << 7), XM_SFC_V2_CTRL);

	if(xmsfc_read_cmd(SPI_NOR_CMD_READ_JEDECID, &jedec, sizeof(jedec)))
	{
		 printk(KERN_ERR "XMSFCV2: Failed to get idcodes\n");
		 return -ENODEV;
	}
	
	params = xmsfc_params_table;
	for (; params->name != NULL; params++)
	{   
		if ((params->jedec) == jedec)
			break;
	}   
	if (!params->name) 
	{   
		/* Not in the table: the default's commands, the size from the ID */
		static struct xmsfc_params generic;
		u8 cap = jedec & 0xff;

		generic = xmsfc_params_default;
		generic.jedec = jedec;
		if (cap >= 0x14 && cap <= 0x1c)
			generic.size = 1U << cap;
		else if (cap >= 0x20 && cap <= 0x22)
			generic.size = 1U << (cap - 6);
		params = &generic;
		printk(KERN_WARNING "XMSFCV2: flash ID %#x is not in the table: %u MiB\n",
		       jedec, generic.size >> 20);
	}
	else
	{
		printk(KERN_INFO "XMSFCV2: flash name:%s size:%#x\n", params->name, params->size);
	}


	xmsfc_unlock(jedec);

	host = kmalloc(sizeof(struct xmsfc_host), GFP_KERNEL);
	if (!host)  
		return -ENOMEM;    
	memset(host, 0, sizeof(struct xmsfc_host));
	platform_set_drvdata(plat_dev, host);

	host->iobase = ioremap_nocache(XMSF_BASE_ADDR, XMSF_BASE_LEN);
	if (!host->iobase) {
		printk(KERN_ERR "spi buffer ioremap failed.\n");
		goto fail;
	}    

	if(readl(XM_SFC_V2_MODE_ST) == 0)
	{
		host->cmd_erase = params->cmd_erase;
		host->cmd_write = params->cmd_write;
		host->cmd_read  = params->cmd_read;
		host->dummy_byte = 0;
	}
	else //目前只支持 地址1线quad spi
	{
		host->cmd_erase = params->cmd_erase;
		host->cmd_write = params->cmd_quad_write;
		host->cmd_read  = params->cmd_quad_read;
		host->dummy_byte = 1;
	}

	mutex_init(&host->lock); 
	mtd = host->mtd;
	mtd->name = (char *)plat_dev->name;
	mtd->type = MTD_NORFLASH;  
	mtd->writesize = 1;
	mtd->flags = MTD_CAP_NORFLASH;
	mtd->owner = THIS_MODULE; 
	mtd->_erase = xmsfc_reg_erase;
	mtd->_write = xmsfc_reg_write;
	mtd->_read  = xmsfc_bus_read;
	mtd->size = nor_bank_size(params->size, NULL, xmsfc_set_bank, xmsfc_get_bank);
	mtd->erasesize = params->erasesize;
	nor_bank_init(mtd);

	/* firmware.bin: its own partitions, not the command line's */
	ret = mtd_split_layout_register(mtd);
	if (!ret)
		return 0;
	if (ret == -EBUSY) {
		/*
		 * Partitions of mtd are still listed: the probe goes on as
		 * registered, so the driver stays bound to them and its flash.
		 */
		dev_err(&plat_dev->dev, "split NOR layout left partitions behind\n");
		return 0;
	}
	if (ret < 0)
		dev_warn(&plat_dev->dev, "split NOR layout not registered (%d), "
			 "taking the command line's partitions\n", ret);

	nr_parts = parse_mtd_partitions(mtd, part_probes, &parts, 0); 

	return mtd_device_register(mtd, parts, nr_parts) == 1 ? -ENODEV : 0;

fail:
	if (host->iobase)
		iounmap(host->iobase);
	kfree(host);
	platform_set_drvdata(plat_dev, NULL);
	return -EIO;
}
static int  xmsfc_driver_remove(struct platform_device * plat_dev)   
{
	struct xmsfc_host *host = platform_get_drvdata(plat_dev);

	mtd_device_unregister(host->mtd);

	if (host->iobase)
		iounmap(host->iobase);

	kfree(host);
	platform_set_drvdata(plat_dev, NULL);

	return 0;
}

static void xmsfc_driver_shutdown(struct platform_device *pltdev) 
{

}

static struct platform_driver xmsfc_driver_pltdrv = {
	.probe      = xmsfc_driver_probe,
	.remove     = xmsfc_driver_remove,
	.shutdown   = xmsfc_driver_shutdown,
	.driver.name    = "xm_sfc",
	.driver.owner   = THIS_MODULE,
	.driver.bus = &platform_bus_type,
};

static struct platform_device xmsfc_device_pltdev = {
	.name           = "xm_sfc",
	.id             = -1,
};

static int __init xmsfc_module_init(void)
{
	int result = 0; 

	printk(KERN_DEBUG "XM Spi Flash Controller Device Driver Version 1.0\n");

	result = platform_driver_register(&xmsfc_driver_pltdrv);
	if (result < 0) 
		return result;

	result = platform_device_register(&xmsfc_device_pltdev);
	if (result < 0) { 
		platform_driver_unregister(&xmsfc_driver_pltdrv);
		return result;
	}    

	return result;
}

static void __exit xmsfc_module_exit(void)
{
	platform_device_unregister(&xmsfc_device_pltdev);
	platform_driver_unregister(&xmsfc_driver_pltdrv);
}

module_init(xmsfc_module_init);
module_exit(xmsfc_module_exit);

MODULE_LICENSE("GPL");
