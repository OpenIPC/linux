/*
 * SFC controller for SPI protocol, use FIFO and DMA;
 *
 * Copyright (c) 2015 Ingenic
 * Author: <xiaoyang.fu@ingenic.com>
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
*/

#include <linux/init.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/sched.h>
#include <linux/errno.h>
#include <linux/err.h>
#include <linux/clk.h>
#include <linux/gpio.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/partitions.h>
#include <linux/mtd/split_layout.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/sizes.h>
#include <linux/log2.h>
#include <asm/uaccess.h>
#include <asm/irq.h>
#include <asm/io.h>
#include <asm/page.h>
#include "sfc_flash.h"
#include "spinor.h"
#include "ingenic_sfc_common.h"
#include "ingenic_sfc_drv.h"

//#define DEBUG_CLONER_PARAMS

#define STATUS_SUSPND	(1<<0)

#ifdef CONFIG_SPI_DUAL_MODE
static struct spi_nor_cmd_info read_standard_table = {
	.cmd = SPINOR_OP_READ_1_1_2,
	.dummy_byte = 8,
	.addr_nbyte = 3,
	.transfer_mode = 1,
};
#else
static struct spi_nor_cmd_info read_standard_table = {
	.cmd = SPINOR_OP_READ,
	.dummy_byte = 0,
	.addr_nbyte = 3,
	.transfer_mode = 0,
};
#endif
static struct spi_nor_cmd_info read_quad_table = {
	.cmd = SPINOR_OP_READ_1_1_4,
	.dummy_byte = 8,
	.addr_nbyte = 3,
	.transfer_mode = 5,
};
static struct spi_nor_cmd_info write_standard_table = {
	.cmd = SPINOR_OP_PP,
	.dummy_byte = 0,
	.addr_nbyte = 3,
	.transfer_mode = 0,
};
static struct spi_nor_cmd_info write_quad_table = {
	.cmd = SPINOR_OP_QPP,
	.dummy_byte = 0,
	.addr_nbyte = 3,
	.transfer_mode = 5,
};
static struct spi_nor_cmd_info sector_erase_table_32k = {
	.cmd = SPINOR_OP_BE_32K,
	.dummy_byte = 0,
	.addr_nbyte = 3,
	.transfer_mode = 0,
};

static struct spi_nor_cmd_info sector_erase_table_64k = {
	.cmd = SPINOR_OP_SE,
	.dummy_byte = 0,
	.addr_nbyte = 3,
	.transfer_mode = 0,
};
static struct spi_nor_cmd_info wr_en_table = {
	.cmd = SPINOR_OP_WREN,
	.dummy_byte = 0,
	.addr_nbyte = 0,
	.transfer_mode = 0,
};
static struct spi_nor_cmd_info en4byte_table = {
	.cmd = SPINOR_OP_EN4B,
	.dummy_byte = 0,
	.addr_nbyte = 0,
	.transfer_mode = 0,
};
static struct spi_nor_st_info quad_set_table = {
	.cmd = SPINOR_OP_WRSR_1,
	.bit_shift = 1,
	.mask = 1,
	.val = 1,
	.len = 1,
	.dummy = 0,
};
static struct spi_nor_st_info quad_get_table = {
	.cmd = SPINOR_OP_RDSR_1,
	.bit_shift = 1,
	.mask = 1,
	.val = 1,
	.len = 1,
	.dummy = 0,
};
static struct spi_nor_st_info busy_table = {
	.cmd = SPINOR_OP_RDSR,
	.bit_shift = 0,
	.mask = 1,
	.val = 0,
	.len = 1,
	.dummy = 0,
};
static struct spi_nor_cmd_info enotp_table = {
	.cmd = SPINOR_OP_ENOTP,
	.dummy_byte = 0,
	.addr_nbyte = 0,
	.transfer_mode = 0,
};
static struct spi_nor_cmd_info exotp_table = {
	.cmd = SPINOR_OP_EXOTP,
	.dummy_byte = 0,
	.addr_nbyte = 0,
	.transfer_mode = 0,
};

static struct burner_params *burner_params;
struct sfc_flash *to_ingenic_spi_norflash(struct mtd_info *mtd_info)
{
	return container_of(mtd_info, struct sfc_flash, mtd);
}

int32_t sfc_nor_reset(struct sfc_flash *flash)
{
	struct sfc_cdt_xfer xfer;
	memset(&xfer, 0, sizeof(xfer));

	/* set Index */
	xfer.cmd_index = NOR_RESET_ENABLE;

	/* set addr */
	xfer.rowaddr = 0;
	xfer.columnaddr = 0;

	/* set transfer config */
	xfer.dataen = DISABLE;

	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	memset(&xfer, 0, sizeof(xfer));

	/* set Index */
	xfer.cmd_index = NOR_RESET;

	/* set addr */
	xfer.rowaddr = 0;
	xfer.columnaddr = 0;

	/* set transfer config */
	xfer.dataen = DISABLE;

	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	udelay(100);
	return 0;
}

int sfc_nor_read_id(struct sfc_flash *flash)
{
	struct sfc_cdt_xfer xfer;
	unsigned char buf[3];
	unsigned int chip_id = 0;
	memset(&xfer, 0, sizeof(xfer));

	/* set Index */
	xfer.cmd_index = NOR_READ_ID;

	/* set addr */
	xfer.rowaddr = 0;
	xfer.columnaddr = 0;

	/* set transfer config */
	xfer.dataen = ENABLE;
	xfer.config.datalen = 3;
	xfer.config.data_dir = GLB0_TRAN_DIR_READ;
	xfer.config.ops_mode = CPU_OPS;
	xfer.config.buf = buf;

	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	if(xfer.config.ops_mode == DMA_OPS)
		dma_cache_sync(NULL, (void *)xfer.config.buf, xfer.config.datalen, DMA_FROM_DEVICE);

	chip_id = ((buf[0] & 0xff) << 16) | ((buf[1] & 0xff) << 8) | (buf[2] & 0xff);

	return chip_id;
}

static unsigned int sfc_do_read(struct sfc_flash *flash, unsigned int addr, unsigned char *buf, size_t len)
{
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct sfc_cdt_xfer xfer;
	memset(&xfer, 0, sizeof(xfer));

#ifdef CONFIG_SPI_QUAD_MODE
	/* T41添加，解决SFC 4线读异常情况 */
	if (flash->mtd.sfc_index == 0)
	{
		asm __volatile__(
				"       .set    push                            \n"
				"       .set    noreorder                       \n"
				"       .set    noat                            \n"
				"       la      $12, 0xb0010024                 \n"
				"       la      $13, 0xb0010034                 \n"
				"       la      $24, 0xb0010028                 \n"
				"       la      $25, 0xb0010038                 \n"
				"       li      $2,  0x1f800000                 \n"
				"       sw      $2, 0($12)                      \n"
				"       sw      $2, 0($13)                      \n"
				"       sw      $2, 0($24)                      \n"
				"       sw      $2, 0($25)                      \n"
				"       nop                                     \n"
				"       .set    pop                             \n"
				);
	} else if (flash->mtd.sfc_index == 1) {
		asm __volatile__(
				"       .set    push                            \n"
				"       .set    noreorder                       \n"
				"       .set    noat                            \n"
				"       la      $12, 0xb0010024                 \n"
				"       la      $13, 0xb0010034                 \n"
				"       la      $24, 0xb0010028                 \n"
				"       la      $25, 0xb0010038                 \n"
				"       li      $2,  0xe0700000                 \n"
				"       sw      $2, 0($12)                      \n"
				"       sw      $2, 0($13)                      \n"
				"       sw      $2, 0($24)                      \n"
				"       sw      $2, 0($25)                      \n"
				"       nop                                     \n"
				"       .set    pop                             \n"
				);
	}
#endif

	/* set Index */
	if (nor_info->quad_succeed) {
		xfer.cmd_index = NOR_READ_QUAD;
	} else {
		xfer.cmd_index = NOR_READ_STANDARD;
	}

	/* set addr */
	xfer.columnaddr = 0;
	xfer.rowaddr = addr;

	/* set transfer config */
	xfer.dataen = ENABLE;
	xfer.config.datalen = len;
	xfer.config.data_dir = GLB0_TRAN_DIR_READ;
	xfer.config.ops_mode = DMA_OPS;
	xfer.config.buf = buf;

	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	if(xfer.config.ops_mode == DMA_OPS)
		dma_cache_sync(NULL, (void *)buf, len, DMA_FROM_DEVICE);

	return len;
}

static unsigned  int sfc_do_write(struct sfc_flash *flash, unsigned int addr, const unsigned char *buf, size_t len)
{
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct sfc_cdt_xfer xfer;
	memset(&xfer, 0, sizeof(xfer));

	/* set Index */
	if (nor_info->quad_succeed) {
		xfer.cmd_index = NOR_WRITE_QUAD_ENABLE;
	} else {
		xfer.cmd_index = NOR_WRITE_STANDARD_ENABLE;
	}

	/* set addr */
	xfer.columnaddr = 0;
	xfer.rowaddr = addr;

	/* set transfer config */
	xfer.dataen = ENABLE;
	xfer.config.datalen = len;
	xfer.config.data_dir = GLB0_TRAN_DIR_WRITE;
	xfer.config.ops_mode = DMA_OPS;
	xfer.config.buf = (uint8_t *)buf;

	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	return len;
}

static int sfc_do_erase(struct sfc_flash *flash, uint32_t addr, uint32_t flash_erase_size)
{
	struct sfc_cdt_xfer xfer;

	memset(&xfer, 0, sizeof(xfer));

	/* set Index */
	switch (flash_erase_size)
	{
		case 0x1000:
		case 0x8000:
			xfer.cmd_index = NOR_ERASE_WRITE_ENABLE_32K;
			break;
		case 0x10000:
			xfer.cmd_index = NOR_ERASE_WRITE_ENABLE_64K;
			break;
		default:
			return -EINVAL;
	}

	/* set addr */
	xfer.rowaddr = addr;

	/* set transfer config */
	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	return 0;
}

static int sfc_read(struct sfc_flash *flash, loff_t from, size_t len, unsigned char *buf)
{
	int32_t ret;

	//memset(flash->sfc->desc, 0, sizeof(struct sfc_desc) * DESC_MAX_NUM);  //1024 bytes space

	/* create DMA Descriptors */
	ret = create_sfc_desc(flash, buf, len);
	if(ret < 0){
		dev_err(flash->dev, "%s create descriptors error. -%d\n", __func__, ret);
		return ret;
	}

	//dump_desc(flash->sfc, ret);

	/* DMA Descriptors read */
	ret = sfc_do_read(flash, (unsigned int)from, buf, len);

	return ret;
}

static int sfc_write(struct sfc_flash *flash, loff_t to, size_t len, const unsigned char *buf)
{
	int32_t ret;

	//memset(flash->sfc->desc, 0, sizeof(struct sfc_desc) * DESC_MAX_NUM);  //1024 bytes space

	/* create DMA Descriptors */
	ret = create_sfc_desc(flash, (unsigned char *)buf, len);
	if(ret < 0){
		dev_err(flash->dev, "%s create descriptors error. -%d\n", __func__, ret);
		return ret;
	}

	//dump_desc(flash->sfc, ret);

	/* DMA Descriptors write */
	ret = sfc_do_write(flash, (unsigned int)to, buf, len);

	return ret;
}

static int ingenic_spi_norflash_read(struct mtd_info *mtd, loff_t from, size_t len,size_t *retlen, unsigned char *buf)
{
	struct sfc_flash *flash = to_ingenic_spi_norflash(mtd);

	mutex_lock(&flash->lock);
	*retlen = sfc_read(flash, from, len, buf);
	mutex_unlock(&flash->lock);

	return 0;
}

static int ingenic_spi_norflash_write(struct mtd_info *mtd, loff_t to, size_t len,
		size_t *retlen, const unsigned char *buf)
{
	u32 page_offset, actual_len;
	struct sfc_flash *flash = to_ingenic_spi_norflash(mtd);
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct spi_nor_info *spi_nor_info = nor_info->nor_flash_info;
	int ret;

	mutex_lock(&flash->lock);

	page_offset = to & (spi_nor_info->page_size - 1);
	/* do all the bytes fit onto one page? */
	if (page_offset + len <= spi_nor_info->page_size) {
		ret = sfc_write(flash, (unsigned int)to, len, buf);
		*retlen = ret;
	} else {
		u32 i;

		/* the size of data remaining on the first page */
		actual_len = spi_nor_info->page_size - page_offset;
		ret = sfc_write(flash, (unsigned int)to, actual_len, buf);
		*retlen += ret;

		/* write everything in flash->page_size chunks */
		for (i = actual_len; i < len; i += mtd->writesize) {
			actual_len = len - i;
			if (actual_len >= mtd->writesize)
				actual_len = mtd->writesize;

			ret = sfc_write(flash, (unsigned int)to + i, actual_len, buf + i);
			*retlen += ret;
		}
	}
	mutex_unlock(&flash->lock);
	return 0;
}

static int ingenic_spi_norflash_erase(struct mtd_info *mtd, struct erase_info *instr)
{
	struct sfc_flash *flash = to_ingenic_spi_norflash(mtd);
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct spi_nor_info *spi_nor_info = nor_info->nor_flash_info;
	uint32_t addr, end;
	int ret;

	mutex_lock(&flash->lock);

	addr = (instr->addr & (mtd->erasesize - 1));
	if (addr) {
		dev_err(flash->dev, "%s eraseaddr no align\n", __func__);
		mutex_unlock(&flash->lock);
		return -EINVAL;
	}
	end = (instr->len & (mtd->erasesize - 1));
	if (end) {
		dev_err(flash->dev,"%s erasesize no align\n", __func__);
		mutex_unlock(&flash->lock);
		return -EINVAL;
	}
	addr = (uint32_t)instr->addr;
	end = addr + (uint32_t)instr->len;

	while (addr < end) {
		ret = sfc_do_erase(flash, addr, spi_nor_info->erase_size);
		if (ret) {
			dev_err(flash->dev,"erase error !\n");
			mutex_unlock(&flash->lock);
			instr->state = MTD_ERASE_FAILED;
			return ret;
		}
		addr += spi_nor_info->erase_size;
	}
	mutex_unlock(&flash->lock);
	instr->state = MTD_ERASE_DONE;

	mtd_erase_callback(instr);
	return 0;
}
#if 0
static int32_t ingenic_spi_norflash_read_params(struct sfc_flash *flash, loff_t from, size_t len, uint8_t *buf)
{
	struct sfc_cdt_xfer xfer;
	memset(&xfer, 0, sizeof(xfer));

	xfer.cmd_index = NOR_READ_STANDARD;

	xfer.columnaddr = 0;
	xfer.rowaddr = from;

	xfer.dataen =  ENABLE;
	xfer.config.datalen = len;
	xfer.config.data_dir = GLB0_TRAN_DIR_READ;
	xfer.config.ops_mode = CPU_OPS;
	xfer.config.buf = buf;

	if(sfc_sync_cdt(flash->sfc, &xfer)) {
		dev_err(flash->dev,"sfc_sync_cdt error ! %s %s %d\n",__FILE__,__func__,__LINE__);
		return -EIO;
	}

	return 0;
}
#endif
#ifdef DEBUG_CLONER_PARAMS
static void dump_cloner_params(struct burner_params *params)
{
	struct spi_nor_info *spi_nor_info;

	spi_nor_info = &params->spi_nor_info;

	printk("name=%s\n", spi_nor_info->name);
	printk("id=0x%x\n", spi_nor_info->id);
#ifdef CONFIG_SPI_DUAL_MODE
	printk("read_dual->cmd=0x%x\n",		spi_nor_info->read_standard.cmd);
	printk("read_dual->dummy=0x%x\n",		spi_nor_info->read_standard.dummy_byte);
	printk("read_dual->addr_nbyte=0x%x\n",	spi_nor_info->read_standard.addr_nbyte);
	printk("read_dual->transfer_mode=0x%x\n",	spi_nor_info->read_standard.transfer_mode);
#else
	printk("read_standard->cmd=0x%x\n",		spi_nor_info->read_standard.cmd);
	printk("read_standard->dummy=0x%x\n",		spi_nor_info->read_standard.dummy_byte);
	printk("read_standard->addr_nbyte=0x%x\n",	spi_nor_info->read_standard.addr_nbyte);
	printk("read_standard->transfer_mode=0x%x\n",	spi_nor_info->read_standard.transfer_mode);
#endif
	printk("read_quad->cmd=0x%x\n",			spi_nor_info->read_quad.cmd);
	printk("read_quad->dummy=0x%x\n",		spi_nor_info->read_quad.dummy_byte);
	printk("read_quad->addr_nbyte=0x%x\n",		spi_nor_info->read_quad.addr_nbyte);
	printk("read_quad->transfer_mode=0x%x\n",	spi_nor_info->read_quad.transfer_mode);

	printk("write_standard->cmd=0x%x\n",		spi_nor_info->write_standard.cmd);
	printk("write_standard->dummy=0x%x\n",		spi_nor_info->write_standard.dummy_byte);
	printk("write_standard->addr_nbyte=0x%x\n",	spi_nor_info->write_standard.addr_nbyte);
	printk("write_standard->transfer_mode=0x%x\n",	spi_nor_info->write_standard.transfer_mode);

	printk("write_quad->cmd=0x%x\n",		spi_nor_info->write_quad.cmd);
	printk("write_quad->dummy=0x%x\n",		spi_nor_info->write_quad.dummy_byte);
	printk("write_quad->addr_nbyte=0x%x\n",		spi_nor_info->write_quad.addr_nbyte);
	printk("write_quad->transfer_mode=0x%x\n",	spi_nor_info->write_quad.transfer_mode);

	printk("sector_erase->cmd=0x%x\n",		spi_nor_info->sector_erase.cmd);
	printk("sector_erase->dummy=0x%x\n",		spi_nor_info->sector_erase.dummy_byte);
	printk("sector_erase->addr_nbyte=0x%x\n",	spi_nor_info->sector_erase.addr_nbyte);
	printk("sector_erase->transfer_mode=0x%x\n",	spi_nor_info->sector_erase.transfer_mode);

	printk("wr_en->cmd=0x%x\n",		spi_nor_info->wr_en.cmd);
	printk("wr_en->dummy=0x%x\n",		spi_nor_info->wr_en.dummy_byte);
	printk("wr_en->addr_nbyte=0x%x\n",	spi_nor_info->wr_en.addr_nbyte);
	printk("wr_en->transfer_mode=0x%x\n",	spi_nor_info->wr_en.transfer_mode);

	printk("en4byte->cmd=0x%x\n",		spi_nor_info->en4byte.cmd);
	printk("en4byte->dummy=0x%x\n",		spi_nor_info->en4byte.dummy_byte);
	printk("en4byte->addr_nbyte=0x%x\n",	spi_nor_info->en4byte.addr_nbyte);
	printk("en4byte->transfer_mode=0x%x\n",	spi_nor_info->en4byte.transfer_mode);

	printk("quad_set->cmd=0x%x\n",		spi_nor_info->quad_set.cmd);
	printk("quad_set->bit_shift=0x%x\n",		spi_nor_info->quad_set.bit_shift);
	printk("quad_set->mask=0x%x\n",		spi_nor_info->quad_set.mask);
	printk("quad_set->val=0x%x\n",		spi_nor_info->quad_set.val);
	printk("quad_set->len=0x%x\n",		spi_nor_info->quad_set.len);
	printk("quad_set->dummy=0x%x\n",	spi_nor_info->quad_set.dummy);

	printk("quad_get->cmd=0x%x\n",		spi_nor_info->quad_get.cmd);
	printk("quad_get->bit_shift=0x%x\n",		spi_nor_info->quad_get.bit_shift);
	printk("quad_get->mask=0x%x\n",		spi_nor_info->quad_get.mask);
	printk("quad_get->val=0x%x\n",		spi_nor_info->quad_get.val);
	printk("quad_get->len=0x%x\n",		spi_nor_info->quad_get.len);
	printk("quad_get->dummy=0x%x\n",	spi_nor_info->quad_get.dummy);

	printk("busy->cmd=0x%x\n",		spi_nor_info->busy.cmd);
	printk("busy->bit_shift=0x%x\n",		spi_nor_info->busy.bit_shift);
	printk("busy->mask=0x%x\n",		spi_nor_info->busy.mask);
	printk("busy->val=0x%x\n",		spi_nor_info->busy.val);
	printk("busy->len=0x%x\n",		spi_nor_info->busy.len);
	printk("busy->dummy=0x%x\n",		spi_nor_info->busy.dummy);

	printk("quad_ops_mode=%d\n",	spi_nor_info->quad_ops_mode);
	printk("addr_ops_mode=%d\n",	spi_nor_info->addr_ops_mode);

	printk("tCHSH=%d\n",	spi_nor_info->tCHSH);
	printk("tSLCH=%d\n",	spi_nor_info->tSLCH);
	printk("tSHSL_RD=%d\n", spi_nor_info->tSHSL_RD);
	printk("tSHSL_WR=%d\n", spi_nor_info->tSHSL_WR);

	printk("chip_size=%d\n",	spi_nor_info->chip_size);
	printk("page_size=%d\n",	spi_nor_info->page_size);
	printk("erase_size=%d\n",	spi_nor_info->erase_size);

	printk("chip_erase_cmd=0x%x\n",	spi_nor_info->chip_erase_cmd);
}
#endif

static int ingenic_spi_norflash_sfdp(struct sfc_flash *flash, u32 addr, u8 *buf, int len)
{
	struct sfc_cdt cdt[NOR_READ_QUAD + 1];
	struct sfc_cdt_xfer xfer;

	cdt[NOR_READ_QUAD].link = CMD_LINK(0, ROW_ADDR, TM_STD_SPI);
	cdt[NOR_READ_QUAD].xfer = CMD_XFER(3, DISABLE, 8, ENABLE, 0x5a);
	cdt[NOR_READ_QUAD].staExp = 0;
	cdt[NOR_READ_QUAD].staMsk = 0;
	write_cdt(flash->sfc, cdt, NOR_READ_QUAD, NOR_READ_QUAD);

	memset(&xfer, 0, sizeof(xfer));
	xfer.cmd_index = NOR_READ_QUAD;
	xfer.rowaddr = addr;
	xfer.dataen = ENABLE;
	xfer.config.datalen = len;
	xfer.config.data_dir = GLB0_TRAN_DIR_READ;
	xfer.config.ops_mode = CPU_OPS;
	xfer.config.buf = buf;
	return sfc_sync_cdt(flash->sfc, &xfer);
}

static u64 ingenic_spi_norflash_sfdp_size(struct sfc_flash *flash)
{
	u8 hdr[8], ph[8], bfpt[8];
	u32 dw2, ptp;
	int i, n;

	if (ingenic_spi_norflash_sfdp(flash, 0, hdr, sizeof(hdr)) ||
	    memcmp(hdr, "SFDP", 4))
		return 0;
	n = hdr[6] + 1;
	for (i = 0; i < n && i < 8; i++) {
		if (ingenic_spi_norflash_sfdp(flash, 8 + i * 8, ph, sizeof(ph)))
			return 0;
		if (ph[0] != 0x00 || ph[7] != 0xff || ph[3] < 2)
			continue;
		ptp = ph[4] | ph[5] << 8 | ph[6] << 16;
		if (ingenic_spi_norflash_sfdp(flash, ptp, bfpt, sizeof(bfpt)))
			return 0;
		dw2 = bfpt[4] | bfpt[5] << 8 | bfpt[6] << 16 | (u32)bfpt[7] << 24;
		if (dw2 & BIT(31))
			return (dw2 & 0x7fffffff) < 64 ? (1ULL << (dw2 & 0x7fffffff)) >> 3 : 0;
		return ((u64)dw2 + 1) >> 3;
	}
	return 0;
}

static int ingenic_spi_norflash_generic(struct sfc_flash *flash, unsigned int chip_id)
{
	struct spi_nor_info *info = &burner_params->spi_nor_info;
	const char *how = "its SFDP";
	u8 cap = chip_id & 0xff;
	int addr;
	u64 size;

	size = ingenic_spi_norflash_sfdp_size(flash);
	if (size < SZ_1M || size > SZ_256M || !is_power_of_2(size)) {
		how = "its JEDEC id";
		size = 0;
		if (cap >= 0x14 && cap <= 0x1c)
			size = 1ULL << cap;
		else if (cap >= 0x20 && cap <= 0x22)
			size = 1ULL << (cap - 6);
	}
	if (!size) {
		dev_err(flash->dev, "JEDEC id %06x: no SFDP and no size in the id\n", chip_id);
		return -EINVAL;
	}
	addr = size > SZ_16M ? 4 : 3;
	snprintf(info->name, sizeof(info->name), "jedec-%06x", chip_id);
	info->id = chip_id;
	info->read_standard.cmd = SPINOR_OP_READ;
	info->read_standard.addr_nbyte = addr;
	info->read_quad = info->read_standard;
	info->write_standard = write_standard_table;
	info->write_standard.addr_nbyte = addr;
	info->write_quad = info->write_standard;
	info->sector_erase_32k = sector_erase_table_32k;
	info->sector_erase_32k.addr_nbyte = addr;
	info->sector_erase_64k = sector_erase_table_64k;
	info->sector_erase_64k.addr_nbyte = addr;
	info->wr_en = wr_en_table;
	info->en4byte = en4byte_table;
	info->enotp = enotp_table;
	info->exotp = exotp_table;
	info->quad_set = quad_set_table;
	info->quad_get = quad_get_table;
	info->busy = busy_table;
	info->addr_ops_mode = addr == 4;
	info->tCHSH = 5;
	info->tSLCH = 5;
	info->tSHSL_RD = 20;
	info->tSHSL_WR = 20;
	info->chip_size = size;
	info->page_size = 256;
	info->erase_size = SZ_64K;
	info->addr_len = addr;
	info->chip_erase_cmd = SPINOR_OP_CHIP_ERASE;
	dev_info(flash->dev, "JEDEC id %06x is not in the table: %llu KiB from %s\n",
		 chip_id, (unsigned long long)(size >> 10), how);
	return 0;
}

static int ingenic_spi_norflash_reg(struct sfc_flash *flash, u8 cmd, u8 *buf,
				    int len, int dir)
{
	struct sfc_cdt cdt[NOR_READ_QUAD + 1];
	struct sfc_cdt_xfer xfer;
	int en = len ? ENABLE : DISABLE;

	cdt[NOR_READ_QUAD].link = CMD_LINK(0, DEFAULT_ADDRMODE, TM_STD_SPI);
	cdt[NOR_READ_QUAD].xfer = CMD_XFER(0, DISABLE, 0, en, cmd);
	cdt[NOR_READ_QUAD].staExp = 0;
	cdt[NOR_READ_QUAD].staMsk = 0;
	write_cdt(flash->sfc, cdt, NOR_READ_QUAD, NOR_READ_QUAD);

	memset(&xfer, 0, sizeof(xfer));
	xfer.cmd_index = NOR_READ_QUAD;
	xfer.dataen = en;
	xfer.config.datalen = len;
	xfer.config.data_dir = dir;
	xfer.config.ops_mode = CPU_OPS;
	xfer.config.buf = buf;
	return sfc_sync_cdt(flash->sfc, &xfer);
}

static u8 ingenic_spi_norflash_read_reg(struct sfc_flash *flash, u8 cmd)
{
	u8 r[4];

	if (ingenic_spi_norflash_reg(flash, cmd, r, 1, GLB0_TRAN_DIR_READ))
		return 0xff;
	return r[0];
}

static void ingenic_spi_norflash_write_reg(struct sfc_flash *flash, u8 cmd,
					   const u8 *buf, int len)
{
	u8 w[4] = { 0 };
	int i;

	if (len)
		memcpy(w, buf, len);
	ingenic_spi_norflash_reg(flash, SPINOR_OP_WREN, NULL, 0, GLB0_TRAN_DIR_WRITE);
	ingenic_spi_norflash_reg(flash, cmd, w, len, GLB0_TRAN_DIR_WRITE);
	for (i = 0; i < 1000; i++) {
		if (!(ingenic_spi_norflash_read_reg(flash, SPINOR_OP_RDSR) & 1))
			break;
		usleep_range(1000, 2000);
	}
}

static void ingenic_spi_norflash_unlock(struct sfc_flash *flash, unsigned int id)
{
	const u8 mfr = id >> 16, dev = id >> 8;
	const int xmc = mfr == 0x20 &&
			(dev == 0x40 || dev == 0x41 || dev == 0x50);
	int sr2 = mfr == 0xef || mfr == 0xc8 || xmc || mfr == 0x5e ||
			mfr == 0x68 || mfr == 0x85 || mfr == 0x0b || mfr == 0xa1 ||
			mfr == 0xe0 || mfr == 0xba || mfr == 0x54 ||
			mfr == 0xd8 || mfr == 0xf8 || mfr == 0xe5;
	u8 mask = sr2 && (id & 0xffffff) != 0xc84019 ? 0xfc : 0xbc;
	u8 sr[2], r = 0;

	if (((mfr == 0xef || xmc) && (r = ingenic_spi_norflash_read_reg(flash, 0x15)) != 0xff &&
	     r & BIT(2)) ||
	    (mfr == 0xc2 && (r = ingenic_spi_norflash_read_reg(flash, 0x2b)) != 0xff && r & BIT(7)) ||
	    mfr == 0xbf) {
		ingenic_spi_norflash_write_reg(flash, 0x98, NULL, 0);
		if (mfr != 0xc2 && mfr != 0xbf) {
			r &= ~BIT(2);
			ingenic_spi_norflash_write_reg(flash, 0x11, &r, 1);
		}
	}
	sr[0] = ingenic_spi_norflash_read_reg(flash, 0x05);
	sr[1] = sr2 ? ingenic_spi_norflash_read_reg(flash, 0x35) : 0;
	if (sr[1] == 0xff) {
		sr2 = 0;
		mask = 0xbc;
		sr[1] = 0;
	}
	if (sr[0] == 0xff || (!(sr[0] & mask) && !(sr[1] & 0x41)))
		return;
	pr_info("ingenic_sfc: write protection (SR %02x %02x), clearing\n", sr[0], sr[1]);
	sr[0] &= ~mask;
	sr[1] &= ~0x41;
	ingenic_spi_norflash_write_reg(flash, 0x01, sr, sr2 ? 2 : 1);
	r = sr[1];
	sr[0] = ingenic_spi_norflash_read_reg(flash, 0x05);
	sr[1] = sr2 ? ingenic_spi_norflash_read_reg(flash, 0x35) : 0;
	if (sr2 && (sr[0] & mask)) {
		sr[0] &= ~mask;
		ingenic_spi_norflash_write_reg(flash, 0x01, sr, 1);
		sr[0] = ingenic_spi_norflash_read_reg(flash, 0x05);
		sr[1] = ingenic_spi_norflash_read_reg(flash, 0x35);
	}
	if (sr[1] & 0x41) {
		ingenic_spi_norflash_write_reg(flash, 0x31, &r, 1);
		sr[1] = ingenic_spi_norflash_read_reg(flash, 0x35);
	}
	if ((sr[0] & mask) || (sr[1] & 0x41))
		pr_warn("ingenic_sfc: still write-protected (SR %02x %02x): WP# held low?\n",
			sr[0], sr[1]);
}

static int ingenic_spi_norflash_get_params(struct sfc_flash *flash)
{
	int i = 0;
	int32_t err = 0;
	unsigned int chip_id;
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct ingenic_sfc_info *ingenic_sfc_info = flash->pdata_params;

	burner_params = kzalloc(sizeof(struct burner_params), GFP_KERNEL);
	if (!burner_params) {
		dev_err(flash->dev, "Failed to alloc mem for params\n");
		err = -ENOMEM;
		goto err_params;
	}

	chip_id = sfc_nor_read_id(flash);
	burner_params->spi_nor_info_size = ARRAY_SIZE(spi_nor_info_table);

	for(i = 0; i < burner_params->spi_nor_info_size; i++)
	{
		if(chip_id == spi_nor_info_table[i].id)
		{
			if(spi_nor_info_table[i].addr_len == 4)
			{
				read_standard_table.addr_nbyte = 4;
				read_quad_table.addr_nbyte = 4;
				write_standard_table.addr_nbyte = 4;
				write_quad_table.addr_nbyte = 4;
				sector_erase_table_32k.addr_nbyte =4;
				sector_erase_table_64k.addr_nbyte =4;
			}
			quad_set_table.cmd = spi_nor_info_table[i].quad_set.cmd;
			quad_set_table.bit_shift = spi_nor_info_table[i].quad_set.bit_shift;
			quad_get_table.cmd = spi_nor_info_table[i].quad_get.cmd;
			quad_get_table.bit_shift = spi_nor_info_table[i].quad_get.bit_shift;
			spi_nor_info_table[i].read_standard		= read_standard_table;
			spi_nor_info_table[i].read_quad			= read_quad_table;
			spi_nor_info_table[i].write_standard	= write_standard_table;
			spi_nor_info_table[i].write_quad		= write_quad_table;
			spi_nor_info_table[i].sector_erase_32k	= sector_erase_table_32k;
			spi_nor_info_table[i].sector_erase_64k	= sector_erase_table_64k;
			spi_nor_info_table[i].wr_en				= wr_en_table;
			spi_nor_info_table[i].en4byte			= en4byte_table;
			spi_nor_info_table[i].enotp				= enotp_table;
			spi_nor_info_table[i].exotp				= exotp_table;
			spi_nor_info_table[i].quad_set			= quad_set_table;
			spi_nor_info_table[i].quad_get			= quad_get_table;
			spi_nor_info_table[i].busy				= busy_table;
			burner_params->spi_nor_info				= spi_nor_info_table[i];
			dev_info(flash->dev,"Found Supported nor device, BE = %dK, id = %x, name = %s\n", spi_nor_info_table[i].erase_size/1024, chip_id, spi_nor_info_table[i].name);
			break;
		}
	}

	if(i == burner_params->spi_nor_info_size)
	{
		if((chip_id != 0)&&(chip_id < 0xffffff))
		{
			if (ingenic_spi_norflash_generic(flash, chip_id))
				return EINVAL;
		}else{
			printk("read or write error! Unsupported ID %x\n", chip_id);
			return EINVAL;
		}
	}

#if 0
	ret = jz_spi_norflash_read_params(flash, SPIFLASH_PARAMER_OFFSET, sizeof(struct burner_params), (uint8_t *)burner_params);
	if (ret) {
		dev_err(flash->dev, "Failed to read params (burned by Burner)\n");
		err = -EINVAL;
		goto err_read_params;
	}
#endif

	//add crc check for params
	nor_info->nor_flash_info = NULL;
	nor_info->nor_flash_info = &burner_params->spi_nor_info;
#if 0
	nor_info->norflash_partitions = &burner_params->norflash_partitions;
	nor_info->nor_pri_data = &burner_params->nor_pri_data;
#endif
	if (ingenic_sfc_info && ingenic_sfc_info->use_board_info) {
		printk("use_board_info is set!!!\n");
		if (ingenic_sfc_info->flash_param)
			nor_info->nor_flash_info = ingenic_sfc_info->flash_param;
		if (ingenic_sfc_info->flash_partition) {
			nor_info->norflash_partitions->num_partition_info = ingenic_sfc_info->num_partition;
			memcpy(nor_info->norflash_partitions->nor_partition, ingenic_sfc_info->flash_partition, sizeof(struct nor_partition) * ingenic_sfc_info->num_partition);
		}
	}

	if ((!nor_info->nor_flash_info)) {
		printk("WARNING : cannot get nor flash params !!!\n");
		err = -EINVAL;
		goto err_read_params;
	}

#ifdef DEBUG_CLONER_PARAMS
	dump_cloner_params(burner_params);
#endif
	return 0;
err_read_params:
	kfree(burner_params);
err_params:
	return err;
}
/* Keep established MTD/JFFS2 geometry unless this controller's board
 * explicitly requests the smaller erase unit for the qualified flash.
 * Work on the private builtin copy, never the global flash-ID table or
 * board-provided parameter storage. */
static int ingenic_spi_norflash_apply_erase_policy(struct sfc_flash *flash)
{
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct spi_nor_info *params = nor_info->nor_flash_info;

	if (!of_property_read_bool(flash->dev->of_node,
				   "ingenic,spi-nor-4k-erase"))
		return 0;

	if (params != &burner_params->spi_nor_info ||
	    params->id != 0xc84018) {
		dev_err(flash->dev,
			"4KiB erase opt-in requires builtin c84018 parameters\n");
		return -EINVAL;
	}

	params->erase_size = 4 * 1024;
	dev_info(flash->dev, "using board-selected 4KiB NOR erase unit\n");
	return 0;
}

static ssize_t sfc_nor_partition_offset_show(struct device *dev,
		struct device_attribute *attr,
		char *buf)
{
	return sprintf(buf,"0x%x\n", SPIFLASH_PARAMER_OFFSET + sizeof(int) * 2 + sizeof(struct spi_nor_info));
}

static DEVICE_ATTR(sfc_nor_partition_offset, S_IRUGO | S_IWUSR,
		sfc_nor_partition_offset_show,
		NULL);

static ssize_t sfc_nor_params_offset_show(struct device *dev,
		struct device_attribute *attr,
		char *buf)
{
	return sprintf(buf,"0x%x\n",SPIFLASH_PARAMER_OFFSET);
}

static DEVICE_ATTR(sfc_nor_params_offset, S_IRUGO | S_IWUSR,
		sfc_nor_params_offset_show,
		NULL);

/*add your attr in here*/
static struct attribute *sfc_norflash_info_attributes[] = {
	&dev_attr_sfc_nor_partition_offset.attr,
	&dev_attr_sfc_nor_params_offset.attr,
	NULL
};

static const struct attribute_group sfc_norflash_info_attr_group = {
	.attrs = sfc_norflash_info_attributes
};

/*
 *MK_CMD(cdt, cmd, LINK, ADDRMODE, DATA_EN)
 *MK_ST(cdt, st, LINK, ADDRMODE, ADDR_WIDTH, POLL_EN, DATA_EN, TRAN_MODE)
 */
static void params_to_cdt(struct spi_nor_info *params, struct sfc_cdt *cdt)
{
	struct spi_nor_cmd_info erase = params->sector_erase_32k;

	/* Reuse the small-erase CDT slots without changing burner parameters.
	 * Selected parameters advertising 4KiB require the standard sector command;
	 * the callback steps by that same erase_size, never by 32KiB.
	 */
	if (params->erase_size == 0x1000)
		erase.cmd = SPINOR_OP_BE_4K;

	/* 4.nor singleRead */
	MK_CMD(cdt[NOR_READ_STANDARD], params->read_standard, 0, ROW_ADDR, ENABLE);

	/* 5.nor quadRead */
	MK_CMD(cdt[NOR_READ_QUAD], params->read_quad, 0, ROW_ADDR, ENABLE);

	/* 6. nor writeStandard */
	MK_CMD(cdt[NOR_WRITE_STANDARD_ENABLE], params->wr_en, 1, DEFAULT_ADDRMODE, DISABLE);
	MK_CMD(cdt[NOR_WRITE_STANDARD], params->write_standard, 1, ROW_ADDR, ENABLE);
	MK_ST(cdt[NOR_WRITE_STANDARD_FINISH], params->busy, 0, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

	/* 7. nor writeQuad */
	MK_CMD(cdt[NOR_WRITE_QUAD_ENABLE], params->wr_en, 1, DEFAULT_ADDRMODE, DISABLE);
	MK_CMD(cdt[NOR_WRITE_QUAD], params->write_quad, 1, ROW_ADDR, ENABLE);
	MK_ST(cdt[NOR_WRITE_QUAD_FINISH], params->busy, 0, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

	/* 8. nor erase */
	MK_CMD(cdt[NOR_ERASE_WRITE_ENABLE_32K], params->wr_en, 1, DEFAULT_ADDRMODE, DISABLE);
	MK_CMD(cdt[NOR_ERASE_32K], erase, 1, ROW_ADDR, DISABLE);
	MK_ST(cdt[NOR_ERASE_FINISH_32K], params->busy, 0, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

	MK_CMD(cdt[NOR_ERASE_WRITE_ENABLE_64K], params->wr_en, 1, DEFAULT_ADDRMODE, DISABLE);
	MK_CMD(cdt[NOR_ERASE_64K], params->sector_erase_64k, 1, ROW_ADDR, DISABLE);
	MK_ST(cdt[NOR_ERASE_FINISH_64K], params->busy, 0, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

	/* 9. quad mode */
	if(params->quad_ops_mode){
		if(!params->otp_ops_mode){
			MK_CMD(cdt[NOR_QUAD_SET_ENABLE], params->wr_en, 1, DEFAULT_ADDRMODE, DISABLE);
			MK_ST(cdt[NOR_QUAD_SET], params->quad_set, 1, DEFAULT_ADDRMODE, 0, DISABLE, ENABLE, TM_STD_SPI);  //disable poll, enable data

			MK_ST(cdt[NOR_QUAD_FINISH], params->busy, 1, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

			MK_ST(cdt[NOR_QUAD_GET], params->quad_get, 0, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

		} else {
			MK_CMD(cdt[NOR_ENTER_OTP], params->enotp, 1, DEFAULT_ADDRMODE, DISABLE);

			MK_CMD(cdt[NOR_OTP_QUAD_SET_ENABLE], params->wr_en, 1, DEFAULT_ADDRMODE, DISABLE);
			MK_ST(cdt[NOR_OTP_QUAD_SET], params->quad_set, 1, DEFAULT_ADDRMODE, 0, DISABLE, ENABLE, TM_STD_SPI);  //disable poll, enable data

			MK_ST(cdt[NOR_OTP_QUAD_FINISH], params->busy, 1, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

			MK_ST(cdt[NOR_OTP_QUAD_GET], params->quad_get, 1, DEFAULT_ADDRMODE, 0, ENABLE, DISABLE, TM_STD_SPI);

			MK_CMD(cdt[NOR_EXIT_OTP], params->exotp, 0, DEFAULT_ADDRMODE, DISABLE);
		}
	}

	/* 10. nor write ENABLE */
	MK_CMD(cdt[NOR_WRITE_ENABLE], params->wr_en, 0, DEFAULT_ADDRMODE, DISABLE);

	/* 11. entry 4byte mode */
	MK_CMD(cdt[NOR_EN_4BYTE], params->en4byte, 0, DEFAULT_ADDRMODE, DISABLE);

}

static void nor_create_cdt_table(struct sfc_flash *flash, uint32_t flag)
{
	struct spinor_flashinfo *nor_info = flash->flash_info;
	struct spi_nor_info *nor_flash_info;
	struct sfc_cdt sfc_cdt[INDEX_MAX_NUM];

	memset(sfc_cdt, 0, sizeof(sfc_cdt));

	/* 1.nor reset */
	sfc_cdt[NOR_RESET_ENABLE].link = CMD_LINK(1, DEFAULT_ADDRMODE, TM_STD_SPI);
	sfc_cdt[NOR_RESET_ENABLE].xfer = CMD_XFER(0, DISABLE, 0, DISABLE, SPINOR_OP_RSTEN);
	sfc_cdt[NOR_RESET_ENABLE].staExp = 0;
	sfc_cdt[NOR_RESET_ENABLE].staMsk = 0;

	sfc_cdt[NOR_RESET].link = CMD_LINK(0, DEFAULT_ADDRMODE, TM_STD_SPI);
	sfc_cdt[NOR_RESET].xfer = CMD_XFER(0, DISABLE, 0, DISABLE, SPINOR_OP_RST);
	sfc_cdt[NOR_RESET].staExp = 0;
	sfc_cdt[NOR_RESET].staMsk = 0;


	/* 2.nor read id */
	sfc_cdt[NOR_READ_ID].link = CMD_LINK(0, DEFAULT_ADDRMODE, TM_STD_SPI);
	sfc_cdt[NOR_READ_ID].xfer = CMD_XFER(0, DISABLE, 0, ENABLE, SPINOR_OP_RDID);
	sfc_cdt[NOR_READ_ID].staExp = 0;
	sfc_cdt[NOR_READ_ID].staMsk = 0;


	/* 3. nor get status */
	sfc_cdt[NOR_GET_STATUS].link = CMD_LINK(0, DEFAULT_ADDRMODE, TM_STD_SPI);
	sfc_cdt[NOR_GET_STATUS].xfer = CMD_XFER(0, DISABLE, 0, ENABLE, SPINOR_OP_RDSR);
	sfc_cdt[NOR_GET_STATUS].staExp = 0;
	sfc_cdt[NOR_GET_STATUS].staMsk = 0;

	sfc_cdt[NOR_GET_STATUS_1].link = CMD_LINK(0, DEFAULT_ADDRMODE, TM_STD_SPI);
	sfc_cdt[NOR_GET_STATUS_1].xfer = CMD_XFER(0, DISABLE, 0, ENABLE, SPINOR_OP_RDSR_1);
	sfc_cdt[NOR_GET_STATUS_1].staExp = 0;
	sfc_cdt[NOR_GET_STATUS_1].staMsk = 0;

	sfc_cdt[NOR_GET_STATUS_2].link = CMD_LINK(0, DEFAULT_ADDRMODE, TM_STD_SPI);
	sfc_cdt[NOR_GET_STATUS_2].xfer = CMD_XFER(0, DISABLE, 0, ENABLE, SPINOR_OP_RDSR_2);
	sfc_cdt[NOR_GET_STATUS_2].staExp = 0;
	sfc_cdt[NOR_GET_STATUS_2].staMsk = 0;

	if(flag == DEFAULT_CDT){
		/* 4.nor singleRead */
		sfc_cdt[NOR_READ_STANDARD].link = CMD_LINK(0, ROW_ADDR, TM_STD_SPI);
		sfc_cdt[NOR_READ_STANDARD].xfer = CMD_XFER(DEFAULT_ADDRSIZE, DISABLE, 0, ENABLE, SPINOR_OP_READ);
		sfc_cdt[NOR_READ_STANDARD].staExp = 0;
		sfc_cdt[NOR_READ_STANDARD].staMsk = 0;

		/* first create cdt table */
		write_cdt(flash->sfc, sfc_cdt, NOR_RESET_ENABLE, NOR_READ_STANDARD);
	}


	if(flag == UPDATE_CDT){
		nor_flash_info = nor_info->nor_flash_info;
		params_to_cdt(nor_flash_info, sfc_cdt);

		/* second create cdt table */
		write_cdt(flash->sfc, sfc_cdt, NOR_READ_STANDARD, NOR_EN_4BYTE);
	}
	//dump_cdt(flash->sfc);
}

static int request_sfc_desc(struct sfc_flash *flash)
{
	struct sfc *sfc = flash->sfc;
	sfc->desc = (struct sfc_desc *)dma_alloc_coherent(flash->dev, sizeof(struct sfc_desc) * DESC_MAX_NUM, &sfc->desc_pyaddr, GFP_KERNEL);
	if(flash->sfc->desc == NULL){
		return -ENOMEM;
	}
	sfc->desc_max_num = DESC_MAX_NUM;

	return 0;
}

int ingenic_sfc_nor_probe(struct sfc_flash *flash)
{
	int err = 0,ret = 0,sfc_index = -1;
	struct spinor_flashinfo *nor_info;
	int tchsh;
	int tslch;
	int tshsl_rd;
	int tshsl_wr;
	char mtdname[16];

	nor_info = kzalloc(sizeof(*nor_info), GFP_KERNEL);
	if(!nor_info) {
		dev_err(flash->dev, "alloc nor_info failed!\n");
		kfree(flash);
		return -ENOMEM;
	}
	flash->flash_info = nor_info;

	set_flash_timing(flash->sfc, DEF_TCHSH, DEF_TSLCH, DEF_TSHSL_R, DEF_TSHSL_W);

	/* request DMA Descriptor space */
	ret = request_sfc_desc(flash);
	if(ret){
		dev_err(flash->dev, "Failure to request DMA descriptor space!\n");
		ret = -ENOMEM;
		goto err_sfc_desc_request;
	}

	/* try creating default CDT table */
	flash->create_cdt_table = nor_create_cdt_table;
	flash->create_cdt_table(flash, DEFAULT_CDT);

	/* Reset nor flash once in the kernel, off by default */
#ifdef CONFIG_JZ_SFC_NOR_RESET
	dev_info(flash->dev, "Reset the nor flash\n");
	ret = sfc_nor_reset(flash);
	if(ret) {
		dev_warn(flash->dev, "Failed to reset nor flash, Try to go on\n");
	}
#endif

	ret = ingenic_spi_norflash_get_params(flash);
	if (ret) {
		ret = -ENODEV;
		dev_err(flash->dev, "Failed to match correct nor flash device!\n");
		goto err_match_device;
	}

	ret = ingenic_spi_norflash_apply_erase_policy(flash);
	if (ret)
		goto err_nor_params;

	ingenic_spi_norflash_unlock(flash, sfc_nor_read_id(flash));

	/* Update to private CDT table */
	flash->create_cdt_table(flash, UPDATE_CDT);

	sfc_index  = of_alias_get_id(flash->dev->of_node, "sfc");
	sprintf(mtdname, "sfc%d_nor", sfc_index );
	flash->mtd.name     = mtdname;
	flash->mtd.sfc_index= sfc_index ;
	flash->mtd.owner    = THIS_MODULE;
	flash->mtd.type     = MTD_NORFLASH;
	flash->mtd.flags    = MTD_CAP_NORFLASH;
	flash->mtd.erasesize    = nor_info->nor_flash_info->erase_size;
	flash->mtd.writesize    = nor_info->nor_flash_info->page_size;
	flash->mtd.size     = nor_info->nor_flash_info->chip_size;
	flash->mtd._erase   = ingenic_spi_norflash_erase;
	flash->mtd._read    = ingenic_spi_norflash_read;
	flash->mtd._write   = ingenic_spi_norflash_write;

	tchsh = nor_info->nor_flash_info->tCHSH;
	tslch = nor_info->nor_flash_info->tSLCH;
	tshsl_rd = nor_info->nor_flash_info->tSHSL_RD;
	tshsl_wr = nor_info->nor_flash_info->tSHSL_WR;
	set_flash_timing(flash->sfc, tchsh, tslch, tshsl_rd, tshsl_wr);

	sfc_nor_get_special_ops(flash);

#ifdef CONFIG_SPI_QUAD_MODE
	ret = nor_info->nor_flash_ops->set_quad_mode(flash);
	if (ret < 0) {
		nor_info->quad_succeed = 0;
		dev_info(flash->dev, "set quad mode error !\n");
	} else {
		nor_info->quad_succeed = 1;
		dev_info(flash->dev, "nor flash quad mode is set, now use quad mode!\n");
	}
#else
	nor_info->quad_succeed = 0;
	if (read_standard_table.transfer_mode == 0) {
		dev_info(flash->dev, "nor flash now use standard mode!\n");
	} else {
		dev_info(flash->dev, "nor flash now use dual mode!\n");
	}
#endif

	/* if nor flash size is greater than 16M, use 4byte mode */
	if(flash->mtd.size > NOR_SIZE_16M) {
		if (nor_info->nor_flash_ops->set_4byte_mode) {
			nor_info->nor_flash_ops->set_4byte_mode(flash);
		}
	}

	/* firmware.bin: its own partitions, not the command line's */
	ret = mtd_split_layout_register(&flash->mtd);
	if (ret == -EBUSY) {
		/*
		 * Partitions of flash->mtd are still listed: the probe goes on as
		 * registered, so the driver stays bound and flash is not freed
		 * under them (the caller frees it on any error).
		 */
		dev_err(flash->dev, "split NOR layout left partitions behind\n");
		ret = 0;
	} else if (ret < 0)
		dev_warn(flash->dev, "split NOR layout not registered (%d), "
			 "taking the command line's partitions\n", ret);
	if (ret) {
		ret = mtd_device_parse_register(&flash->mtd, NULL, NULL, NULL, 0);
		if (ret) {
			ret = -ENODEV;
			dev_err(flash->dev, "Failed to parse register!\n");
			goto err_parse_register;
		}
	}

	flash->attr_group = &sfc_norflash_info_attr_group;
	ret = sysfs_create_group(&flash->dev->kobj, flash->attr_group);
	if (err) {
		dev_err(flash->dev, "failed to register sysfs\n");
		ret = -EIO;
		goto err_create_group;
	}

	dev_info(flash->dev,"SPI NOR MTD LOAD OK\n");
	return 0;

err_create_group:
	mtd_device_unregister(&flash->mtd);
err_parse_register:
err_nor_params:
	kfree(burner_params);
err_match_device:
err_sfc_desc_request:
	dma_free_coherent(flash->dev, sizeof(struct sfc_desc) * DESC_MAX_NUM, flash->sfc->desc, flash->sfc->desc_pyaddr);
//err_sfc_res_init:
	kfree(nor_info);
	kfree(flash);
	return ret;

}

int ingenic_sfc_nor_suspend(struct sfc_flash *flash)
{
	return 0;
}

int ingenic_sfc_nor_resume(struct sfc_flash *flash)
{
	int ret = 0;
	struct spinor_flashinfo *nor_info = flash->flash_info;
	int tchsh,tslch,tshsl_rd,tshsl_wr;

	set_flash_timing(flash->sfc, DEF_TCHSH, DEF_TSLCH, DEF_TSHSL_R, DEF_TSHSL_W);

	flash->create_cdt_table(flash, DEFAULT_CDT);
	ret = sfc_nor_reset(flash);
	if(ret) {
		dev_warn(flash->dev, "Failed to reset nor flash, Try to go on\n");
	}

	flash->create_cdt_table(flash, UPDATE_CDT);

	tchsh = nor_info->nor_flash_info->tCHSH;
	tslch = nor_info->nor_flash_info->tSLCH;
	tshsl_rd = nor_info->nor_flash_info->tSHSL_RD;
	tshsl_wr = nor_info->nor_flash_info->tSHSL_WR;
	set_flash_timing(flash->sfc, tchsh, tslch, tshsl_rd, tshsl_wr);

#ifdef CONFIG_SPI_QUAD_MODE
	ret = nor_info->nor_flash_ops->set_quad_mode(flash);
	if (ret < 0) {
		nor_info->quad_succeed = 0;
		dev_info(flash->dev, "set quad mode error !\n");
	} else {
		nor_info->quad_succeed = 1;
		dev_info(flash->dev, "nor flash quad mode is set, now use quad mode!\n");
	}
#else
	nor_info->quad_succeed = 0;
	if (read_standard_table.transfer_mode == 0) {
		dev_info(flash->dev, "nor flash now use standard mode!\n");
	} else {
		dev_info(flash->dev, "nor flash now use dual mode!\n");
	}
#endif

	/* if nor flash size is greater than 16M, use 4byte mode */
	if(flash->mtd.size > NOR_SIZE_16M) {
		if (nor_info->nor_flash_ops->set_4byte_mode) {
			nor_info->nor_flash_ops->set_4byte_mode(flash);
		}
	}
	return 0;
}
