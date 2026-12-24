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
#include "xmsfc.h"

#define NOR_BANK_OP(mtd, op)	((mtd)->op)
#include "nor-bank.h"

extern const struct xmsfc_params xmsfc_params_table[];
extern const struct xmsfc_params xmsfc_params_default;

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
	while (length)
	{   
		writel(offset, XMSFC_REG_ADDR);
		writel(host->cmd_erase, XMSFC_REG_CMD);
		writel(XMSFC_OP2, XMSFC_REG_OP);

		while((readl(XMSFC_REG_ST) & XMSFC_OP2_OK)  == 0)
		{
			if(--timeout == 0)
			{
				instr->state = MTD_ERASE_FAILED;
				mutex_unlock(&host->lock);
				return -EIO;
			}
		} 

		//this command for MPW
		writel(0x05,XMSFC_REG_CMD);
		writel(XMSFC_OP3, XMSFC_REG_OP);
		while((readl(XMSFC_REG_ST) & XMSFC_OP3_OK)  == 0)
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
	int index = 0;
	int remain = 0;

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

	while(len > 0)
	{
		remain = (to % XMSFC_REG_BUF_SIZE);
		num = ((len >= XMSFC_REG_BUF_SIZE - remain) ?  XMSFC_REG_BUF_SIZE - remain : len);
		
		writel(to, XMSFC_REG_ADDR);
		writel(num - 1, XMSFC_REG_WRNUM);

		index = 0;
		while(index < num)
		{
			writel(*(ptr + index), XMSFC_REG_BUF + 4 * index);
			index++;
		}
		writel(host->cmd_write, XMSFC_REG_CMD);
		writel(XMSFC_OP6, XMSFC_REG_OP);
		while((readl(XMSFC_REG_ST) & XMSFC_OP6_OK)  == 0);

		//this command for MPW
		writel(0x05,XMSFC_REG_CMD);
		writel(XMSFC_OP3, XMSFC_REG_OP);
		while((readl(XMSFC_REG_ST) & XMSFC_OP3_OK)  == 0);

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


int xmsfc_entry_quad_1addr(const struct xmsfc_params *params)
{
	unsigned int value = 0;

	// read st
	writel(XMSFC_CMD_READ_ST2, XMSFC_REG_CMD);
	writel(0, XMSFC_REG_RW_SR_BSEL);
	writel(XMSFC_OP3, XMSFC_REG_OP);
	while((readl(XMSFC_REG_ST) & XMSFC_OP3_OK)  == 0);
	value = readl(XMSFC_REG_SRR);
	
	writel((value << 8) | 0x0200 , XMSFC_REG_SRW);
	writel(XMSFC_CMD_WRITE_ST, XMSFC_REG_CMD); 
	writel(1, XMSFC_REG_RW_SR_BSEL);
	writel(XMSFC_OP4, XMSFC_REG_OP);
	while((readl(XMSFC_REG_ST) & XMSFC_OP4_OK)  == 0);

	writel(XMSFC_CMD_READ_ST2, XMSFC_REG_CMD);
	writel(0, XMSFC_REG_RW_SR_BSEL);
	writel(XMSFC_OP3, XMSFC_REG_OP);
	while((readl(XMSFC_REG_ST) & XMSFC_OP3_OK)  == 0);
	value = readl(XMSFC_REG_SRR);

	if((value & 0x02) == 0)
	{
		return -1;
	}

	writel(params->cmd_read, XMSFC_REG_CACHE_CMD);
	writel(0x00, XMSFC_REG_MODE);
	writel(0x01, XMSFC_REG_MODE);
	while((readl(XMSFC_REG_MODE_ST) & 0x01)  == 0);

	return 0;
}



static int xmsfc_read_cmd(u8 cmd, void *data, size_t data_len)
{
	if(cmd == XMSFC_CMD_READ_JEDECID)
	{   
		writel(XMSFC_CMD_READ_JEDECID, XMSFC_REG_CMD);
		writel(2, XMSFC_REG_RW_SR_BSEL);
		writel(XMSFC_OP3, XMSFC_REG_OP);

		udelay(1);
		while((readl(XMSFC_REG_ST) & XMSFC_OP3_OK)  == 0);

		*((u32*)data) = readl(XMSFC_REG_SRR) & 0x00FFFFFF;
	}   
	return 0;
}

static u8 xmsfc_unlock_read(u8 cmd)
{
	writel(cmd, XMSFC_REG_CMD);
	writel(0, XMSFC_REG_RW_SR_BSEL);
	writel(XMSFC_OP3, XMSFC_REG_OP);
	while((readl(XMSFC_REG_ST) & XMSFC_OP3_OK)  == 0);
	return readl(XMSFC_REG_SRR) & 0xff;
}

static void xmsfc_unlock_wait(void)
{
	int i;

	for (i = 0; i < 100000 && (xmsfc_unlock_read(0x05) & 0x01); i++)
		udelay(10);
}

static void xmsfc_unlock_write(u8 cmd, unsigned int val, int len)
{
	writel(val, XMSFC_REG_SRW);
	writel(cmd, XMSFC_REG_CMD);
	writel(len - 1, XMSFC_REG_RW_SR_BSEL);
	writel(XMSFC_OP4, XMSFC_REG_OP);
	while((readl(XMSFC_REG_ST) & XMSFC_OP4_OK)  == 0);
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
	sr1 = xmsfc_unlock_read(0x05);
	if (sr1 == 0xff)
		return;
	if (sr2f)
		sr2 = xmsfc_unlock_read(0x35);
	if (wps)
		sr3 = xmsfc_unlock_read(0x15);
	if ((sr1 & mask) || (sr2 & 0x41)) {
		if (sr2f)
			xmsfc_unlock_write(0x01, (sr2 & ~0x41) << 8 |
					   (sr1 & ~mask & ~0x03), 2);
		else
			xmsfc_unlock_write(0x01, sr1 & ~mask & ~0x03, 1);
		if (sr2f && (xmsfc_unlock_read(0x05) & mask))
			xmsfc_unlock_write(0x01, sr1 & ~mask & ~0x03, 1);
		if (sr2f && (xmsfc_unlock_read(0x35) & 0x41))
			xmsfc_unlock_write(0x31, sr2 & ~0x41, 1);
	}
	if (sr3 & 0x04)
		xmsfc_unlock_write(0x11, sr3 & ~0x04, 1);

	sr1 = xmsfc_unlock_read(0x05);
	sr2 = sr2f ? xmsfc_unlock_read(0x35) : 0;
	sr3 = wps ? xmsfc_unlock_read(0x15) : 0;
	if ((sr1 & mask) || (sr2 & 0x41) || (sr3 & 0x04))
		printk(KERN_WARNING "XMSFC: flash still write-protected (SR %02x %02x %02x): WP# held low?\n",
		       sr1, sr2, sr3);
}

static int xmsfc_set_bank(void *priv, u8 bank)
{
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

	if(xmsfc_read_cmd(XMSFC_CMD_READ_JEDECID, &jedec, sizeof(jedec)))
	{
		 printk(KERN_ERR "XMSFC: Failed to get idcodes\n");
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
		printk(KERN_WARNING "XMSFC: flash ID %#x is not in the table: %u MiB\n",
		       jedec, generic.size >> 20);
	}
	else
	{
		printk(KERN_INFO "XMSFC: flash name:%s size:%#x\n", params->name, params->size);
	}

	if((params->flags & FLAG_QUAD_ONE_ADDR) == 1)
	{
		if(xmsfc_entry_quad_1addr(params))
			return -ENODEV;
		printk(KERN_INFO "XMSFC: flash entry quad one addr\n");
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
	host->cmd_erase = params->cmd_erase;
	host->cmd_write = params->cmd_write;
	host->cmd_read  = params->cmd_read;

	mutex_init(&host->lock); 
	mtd = host->mtd;
	mtd->name = (char *)plat_dev->name;
	mtd->type = MTD_NORFLASH;  
	mtd->writesize = 1;
	mtd->flags = MTD_CAP_NORFLASH;
	mtd->owner = THIS_MODULE; 
	mtd->erase = xmsfc_reg_erase;
	mtd->write = xmsfc_reg_write;
	mtd->read  = xmsfc_bus_read;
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
