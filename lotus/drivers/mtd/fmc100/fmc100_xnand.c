#define DEVNAME "fmc100"

/*
 * Copyright (c) LOTUS. All rights reserved.
 */
#include <linux/kernel.h>
#include <linux/clk.h>
#include <asm/io.h>
#include <linux/dma-mapping.h>
#include <linux/slab.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/lotus/flash_stats.h>
#include <linux/mtd/openipc-spinand.h>

#include "../nand/raw/internals.h"
#include "../lotus_flash.h"
#include "../syncnand/nand_sync.h"
#include "fmc100_reg.h"
#include "fmc100_host.h"
#ifndef CONFIG_OPENIPC_FLASH_WIDTH
#define CONFIG_OPENIPC_FLASH_WIDTH 1
#endif
#ifndef CONFIG_OPENIPC_FLASH_READ_HZ
#define CONFIG_OPENIPC_FLASH_READ_HZ 50000000
#endif
#ifndef CONFIG_OPENIPC_FLASH_WRITE_HZ
#define CONFIG_OPENIPC_FLASH_WRITE_HZ 25000000
#endif

struct page_info {
	int page_addr;

	char *pagebuf;
	dma_addr_t dma_pagebuf;
	int pagesize;

	char *oobbuf;
	dma_addr_t dma_oobbuf;
	int oobsize;

	int status;
};

#define TO_XNAND_ADDR(_xnand) \
	((u64)(_xnand)->cmdfunc->page_addr << (_xnand)->chip->page_shift)

#define EPM(_oobbuf, _epmoffset) (*(u16 *)((u8 *)_oobbuf + _epmoffset))
#define BBM(_oobbuf) (*(u8 *)_oobbuf)

/******************************************************************************/

static void __maybe_unused nand_register_dump(struct lotus_fmc_host *host)
{
	int ix;

	printk("Register dump:");
	for (ix = 0; ix <= 0xF0; ix += 0x04) {
		if (!(ix & 0x0F))
			printk("\n0x%08X: ", (0xf9950000 + ix));
		printk("%08X ", lotus_fmc_read(host, ix));
	}
	printk("\n");
}
/******************************************************************************/

static int lotus_fmc100_xnand_wait_device_ready(struct flash_regop *regop)
{
	int status;
	ulong deadline;

	deadline = jiffies + 4 * HZ;
	do {
		status = regop->read_sr(regop);
		if (status & NAND_STATUS_READY)
			return 0;

		schedule_timeout_uninterruptible(1);

	} while (!time_after_eq(jiffies, deadline));

	pr_err("wait device ready timeout.\n");

	return -1;
}
/*****************************************************************************/

static u8 *lotus_fmc100_spinand_read_raw_bbm(struct lotus_fmc_xnand *xnand)
{
	struct lotus_fmc_host *lotus_fmc = xnand->host;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;
	struct flash_regop_info info = {0};

	info.priv = lotus_fmc;
	info.cmd = SPINAND_OP_PGRD;
	info.nr_cmd = 1;
	info.addrl = cmdfunc->page_addr;
	info.addr_cycle = 3;
	xnand->regop->read_reg(&info);
	xnand->regop->wait_device_ready(xnand->regop);

	info.cmd = SPINAND_OP_READ;
	info.nr_cmd = 1;
	info.sz_buf = 2;
	info.addrl = xnand->pagesize;
	info.addr_cycle = 2;
	info.dummy = 1;
	xnand->regop->read_reg(&info);

	return (u8 *)lotus_fmc->iobase;
}
/*****************************************************************************/

static u8 *lotus_fmc100_nand_read_raw_bbm(struct lotus_fmc_xnand *xnand)
{
	struct lotus_fmc_host *lotus_fmc = xnand->host;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;
	struct flash_regop_info info = {0};

	info.priv = lotus_fmc;
	info.cmd = (NAND_CMD_READSTART << 8) | NAND_CMD_READ0;
	info.nr_cmd = 2;

	info.addrl = (cmdfunc->page_addr << 16) + xnand->pagesize;
	info.addrh = cmdfunc->page_addr >> 16;
	info.addr_cycle = xnand->read_addr_cycle;

	info.sz_buf = 2;
	info.wait_ready = true;
	xnand->regop->read_reg(&info);

	return (u8 *)lotus_fmc->iobase;
}
/*****************************************************************************/

static int lotus_fmc100_spinand_read_sr(struct flash_regop *drv)
{
	u8 retsr = 0;
	u8 status = 0;
	struct flash_regop_info info = {0};

	info.priv = drv->priv;
	info.cmd = SPINAND_OP_RDSR;
	info.nr_cmd = 1;
	info.addr_cycle = 1;
	info.buf = &status;
	info.sz_buf = 1;

	info.addrl = 0xA0;
	drv->read_reg(&info);

	if (!(status & 0x38))
		retsr = NAND_STATUS_WP;

	info.addrl = 0xC0;
	drv->read_reg(&info);

	if (!(status & SPINAND_STATUS_OIP))
		retsr |= NAND_STATUS_READY;

	return retsr;
}
/*****************************************************************************/

static int lotus_fmc100_nand_read_sr(struct flash_regop *drv)
{
	u8 status = 0;
	struct flash_regop_info info = {0};

	info.priv = drv->priv;
	info.cmd = NAND_CMD_STATUS;
	info.nr_cmd = 1;
	info.buf = &status;
	info.sz_buf = 1;
	drv->read_reg(&info);

	return status;
}
/******************************************************************************/

static int lotus_fmc100_xnand_dev_ready(struct nand_chip *chip)
{
	u8 status;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;

	status = xnand->regop->read_sr(xnand->regop);

	return (status & NAND_STATUS_READY ? 1 : 0);
}
/******************************************************************************/

static bool lotus_fmc100_xnand_is_page_empty(struct lotus_fmc_xnand *xnand,
					 u8 oob_bitsflip)
{
	u16 epm = EPM(xnand->oobbuf, xnand->epmoffset);

	if (!epm)
		return false;

	if (epm == 0xFFFF)
		return true;

	/* ecc failed && bitflips < 4 bits */
	if (oob_bitsflip > xnand->ecc_strength && hweight16(epm) > 12)
		return true;

	return false;
}
/******************************************************************************/

static bool lotus_fmc100_xnand_is_bad_block(struct lotus_fmc_xnand *xnand,
					u8 oob_bitsflip)
{
	u8 bbm = BBM(xnand->oobbuf);

	if (!bbm)
		return true;

	if (bbm == 0xFF) {
		u16 epm = EPM(xnand->oobbuf, xnand->epmoffset);

		if (!epm) /* we have written this page, it is a good page. */
			return false;

		/*
		 * this is a empty page, maybe only bbm is 0x00, and corrected to
		 * 0xFF. only spansion nand meet this problem.
		 * other nand bad block page or oob is all zero.
		 */

		if (oob_bitsflip >= 8 && xnand->manuf == NAND_MFR_AMD) {
			bbm = *(u8 *)xnand->read_raw_bbm(xnand);
			if (!bbm)
				return true;
		}

		return false;
	}

	/* bbm != 0xFF && ecc success. */
	if (oob_bitsflip <= xnand->ecc_strength)
		return true;

	/* bbm != 0xFF && ecc fail && bbm > 2 bits fliping */
	if (hweight8(bbm) < 6)
		return true;

	/* bbm != 0xFF && ecc fail && bits fliping <= 2 */
	return false;
}
/******************************************************************************/

static inline int lotus_fmc100_xnand_dma_map(struct lotus_fmc_xnand *xnand,
					 struct page_info *page, u32 dmaaddr_reg,
					 enum dma_data_direction direction)
{
	struct lotus_fmc_host *lotus_fmc = xnand->host;

	page->dma_pagebuf = dma_map_single(xnand->dev, page->pagebuf,
		page->pagesize, direction);
	if (dma_mapping_error(xnand->dev, page->dma_pagebuf)) {
		pr_err("dma_map_single fail.\n");
		return -ENOMEM;
	}

	lotus_fmc_write(lotus_fmc, (u32)page->dma_pagebuf, dmaaddr_reg);

	if (xnand->pagesize >= SZ_8K) {
		u32 phyaddr = (u32)page->dma_pagebuf + SZ_4K;

		lotus_fmc_write(lotus_fmc, phyaddr, dmaaddr_reg + 0x4);

		if (xnand->pagesize >= SZ_16K) {
			lotus_fmc_write(lotus_fmc, phyaddr + SZ_4K, dmaaddr_reg + 0x8);
			lotus_fmc_write(lotus_fmc, phyaddr + SZ_8K, dmaaddr_reg + 0xC);
		}
	}

	page->dma_oobbuf = dma_map_single(xnand->dev, page->oobbuf,
		page->oobsize, direction);
	if (dma_mapping_error(xnand->dev, page->dma_oobbuf)) {
		pr_err("dma_map_single fail.\n");

		dma_unmap_single(xnand->dev, page->dma_pagebuf,
			page->pagesize, direction);

		return -ENOMEM;
	}
	lotus_fmc_write(lotus_fmc, (u32)page->dma_oobbuf, dmaaddr_reg + 0x10);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_xnand_dma_transfer(struct lotus_fmc_xnand *xnand,
				       enum dma_data_direction direction)
{
	int ret;
	u32 regval;
	struct lotus_fmc_host *lotus_fmc = xnand->host;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;
	struct lotus_fmc_reg *reg;
	struct page_info page;

	if (direction == DMA_FROM_DEVICE)
		reg = &xnand->reg.read;
	else
		reg = &xnand->reg.write;

	page.pagebuf = xnand->pagebuf;
	page.pagesize = xnand->pagesize;
	page.oobbuf = xnand->oobbuf;
	page.oobsize = xnand->oobsize;

	ret = lotus_fmc100_xnand_dma_map(xnand, &page, LOTUS_FMC100_DMA_SADDR_D0,
		direction);
	if (ret)
		return ret;

	if (xnand->ecc_strength == 0)
		lotus_fmc_write(lotus_fmc, LOTUS_FMC100_DMA_LEN_MASK(xnand->oobsize),
			LOTUS_FMC100_DMA_LEN);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_CFG);
	regval &= ~LOTUS_FMC100_CFG_ECC_TYPE_MASK;
	if (xnand->ecc_strength)
		regval |= xnand->reg.fmc_cfg_ecc_type;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_CFG);

	/* set address cycle and chip select */
	regval = reg->op_cfg;
	if (lotus_fmc->chipselect)
		regval |= LOTUS_FMC100_OP_CFG_FM_CS;
	regval |= LOTUS_FMC100_OP_CFG_OEN_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_OP_CFG);

	/* set randomizer */
	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_GLOBAL_CFG);
	if (xnand->randomizer_en)
		regval |= LOTUS_FMC100_GLOBAL_CFG_RANDOMIZER_EN;
	else
		regval &= ~LOTUS_FMC100_GLOBAL_CFG_RANDOMIZER_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_GLOBAL_CFG);

	/* set address */
	lotus_fmc_write(lotus_fmc, cmdfunc->page_addr << 16, LOTUS_FMC100_ADDRL);
	lotus_fmc_write(lotus_fmc, cmdfunc->page_addr >> 16, LOTUS_FMC100_ADDRH);

	/* set command */
	lotus_fmc_write(lotus_fmc, reg->cmd, LOTUS_FMC100_CMD);

	lotus_fmc->irq_enable(lotus_fmc);

	lotus_fmc_write(lotus_fmc, reg->op_ctrl, LOTUS_FMC100_OP_CTRL);

	lotus_fmc->wait_dma_finish(lotus_fmc);

	/* disable dma done interrupt */
	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_INT_EN);
	regval &= ~LOTUS_FMC100_INT_EN_OP_DONE;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_INT_EN);

	dma_unmap_single(xnand->dev, page.dma_pagebuf, page.pagesize,
		direction);
	dma_unmap_single(xnand->dev, page.dma_oobbuf, page.oobsize,
		direction);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_set_nand_fast_timing(struct lotus_fmc_xnand *nand)
{
	u32 regval;
	struct lotus_fmc_host *lotus_fmc = nand->host;

	lotus_fmc_write(lotus_fmc, nand->reg.fmc_pnd_pwidth_cfg,
		LOTUS_FMC100_PND_PWIDTH_CFG);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_GLOBAL_CFG);
	regval |= LOTUS_FMC100_GLOBAL_CFG_EDO_MODE;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_GLOBAL_CFG);

	lotus_fmc_write(lotus_fmc, LOTUS_FMC100_READ_TIMING_TUNE_VALUE,
		    LOTUS_FMC100_READ_TIMING_TUNE);
	return 0;
}
/******************************************************************************/

static int lotus_fmc100_set_nand_slow_timing(struct lotus_fmc_xnand *nand)
{
	u32 regval;
	struct lotus_fmc_host *lotus_fmc = nand->host;

	lotus_fmc_write(lotus_fmc, 0xFFF, LOTUS_FMC100_PND_PWIDTH_CFG);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_GLOBAL_CFG);
	regval &= ~LOTUS_FMC100_GLOBAL_CFG_EDO_MODE;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_GLOBAL_CFG);

	lotus_fmc_write(lotus_fmc, 0, LOTUS_FMC100_READ_TIMING_TUNE);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_xnand_do_read_retry(struct lotus_fmc_xnand *xnand)
{
	int retry_mode = 1;
	struct nand_read_retry_info info = {0};

	info.drv = xnand->regop;

	/*
	 * 1. spinand not support read retry now
	 * 2. some NAND will failed when config read retry register in fast timing.
	 */
	lotus_fmc100_set_nand_slow_timing(xnand);

	if (xnand->read_retry->entry)
		xnand->read_retry->entry(&info);

	while (retry_mode < xnand->read_retry->count) {
		u32 regval;

		xnand->read_retry->setup(&info, retry_mode);

		lotus_fmc100_set_nand_fast_timing(xnand);
		lotus_fmc100_xnand_dma_transfer(xnand, DMA_FROM_DEVICE);
		lotus_fmc100_set_nand_slow_timing(xnand);

		/* ecc success */
		regval = lotus_fmc_read(xnand->host, LOTUS_FMC100_INT);
		if (!(regval & LOTUS_FMC100_INT_ERR_INVALID))
			break;

		retry_mode++;
	}

	xnand->stats->read_retry(xnand->stats, TO_XNAND_ADDR(xnand),
		retry_mode);

	if (xnand->read_retry->exit)
		xnand->read_retry->exit(&info);

	lotus_fmc100_set_nand_fast_timing(xnand);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_xnand_fix_read(struct lotus_fmc_xnand *xnand)
{
	u8 ecc[16] = {0};
	int max_bitsflip = 0;

	xnand->ctrl_info->dump(xnand, ecc, &max_bitsflip);

	if (xnand->cmdfunc->command == NAND_CMD_READOOB) {
		xnand->is_bad_block = lotus_fmc100_xnand_is_bad_block(xnand,
			ecc[xnand->ctrl_info->nr_ecc_sect - 1]);

		BBM(xnand->oobbuf) = xnand->is_bad_block ? 0x00 : 0xFF;

		if (xnand->is_bad_block)
			return 0;
	}

	xnand->is_empty_page = lotus_fmc100_xnand_is_page_empty(xnand,
		ecc[xnand->ctrl_info->nr_ecc_sect - 1]);
	if (xnand->is_empty_page)
		return 0;

	if (max_bitsflip > xnand->ecc_strength && xnand->read_retry) {
		lotus_fmc100_xnand_do_read_retry(xnand);
		xnand->ctrl_info->dump(xnand, ecc, &max_bitsflip);
	}

	xnand->stats->read(xnand->stats, TO_XNAND_ADDR(xnand),
		(u64)xnand->pagesize, ecc);

	if (max_bitsflip > xnand->ecc_strength)
		xnand->is_uc_err = true;

	return 0;
}
/******************************************************************************/

static void lotus_fmc100_spinand_cmd_readid(struct lotus_fmc_xnand *xnand)
{
	u8 id[FLASH_ID_LEN];
	static int cs[2] = {0};
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = SPINAND_OP_RDID;
	info.nr_cmd = 1;
	info.addr_cycle = 1;
	info.buf = id;
	info.sz_buf = sizeof(id);
	xnand->regop->read_reg(&info);

	/*
	 * only printf once each spi-nand chip, and support one spi-nand chip
	 */
	if (!cs[xnand->host->chipselect & 0x01] && id[0]) {
		cs[xnand->host->chipselect & 0x01] = 1;
		pr_info("id: 0x%02X 0x%02X 0x%02X 0x%02X\n", id[0], id[1], id[2], id[3]);

		memcpy(xnand->id, id, sizeof(id));
	}
}
/******************************************************************************/

static void lotus_fmc100_nand_cmd_readid(struct lotus_fmc_xnand *xnand)
{
	u8 id[FLASH_ID_LEN];
	static int cs[2] = {0};
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = NAND_CMD_READID;
	info.nr_cmd = 1;
	info.addr_cycle = 1;
	info.buf = id;
	info.sz_buf = sizeof(id);
	xnand->regop->read_reg(&info);

	/* only printk once each xnand chip  */
	if (!cs[xnand->host->chipselect & 0x01] && id[0]) {
		cs[xnand->host->chipselect & 0x01] = 1;
		pr_info("0x%02X 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X\n",
			id[0], id[1], id[2], id[3], id[4], id[5], id[6], id[7]);
		memcpy(xnand->id, id, sizeof(id));
	}
}
/******************************************************************************/

static void lotus_fmc100_nand_cmd_reset(struct lotus_fmc_xnand *xnand)
{
	struct flash_regop_info info = {0};
	struct lotus_fmc_host *host = xnand->host;

	info.priv = xnand->host;
	info.cmd = IS_NAND_SYNCMODE_ONFI(host) ? NAND_CMD_SYNC_RESET : NAND_CMD_RESET;
	info.nr_cmd = 1;
	info.wait_ready = true;
	xnand->regop->write_reg(&info);
}
/******************************************************************************/

static void lotus_fmc100_spinand_cmd_reset(struct lotus_fmc_xnand *xnand)
{
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = SPINAND_OP_RESET;
	info.nr_cmd = 1;
	xnand->regop->write_reg(&info);

	/* GigaDevice request after 300ns, read status register. */
	ndelay(300);

	xnand->regop->wait_device_ready(xnand->regop);

	/* before read id, there is no special spinand driver */
	if (xnand->spinand_drv)
		xnand->spinand_drv->chip_prepare(xnand->regop);
}
/******************************************************************************/

static void lotus_fmc100_nand_cmd_erase(struct lotus_fmc_xnand *xnand)
{
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = (NAND_CMD_ERASE2 << 8) | NAND_CMD_ERASE1;
	info.nr_cmd = 2;
	info.addrl = xnand->cmdfunc->page_addr;
	info.addr_cycle = xnand->erase_addr_cycle;
	info.wait_ready = true;
	xnand->regop->write_reg(&info);
}
/******************************************************************************/

static void lotus_fmc100_spinand_cmd_erase(struct lotus_fmc_xnand *xnand)
{
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = SPINAND_OP_WREN;
	info.nr_cmd = 1;
	xnand->regop->write_reg(&info);

	info.cmd = SPINAND_OP_BE;
	info.nr_cmd = 1;
	info.addrl = xnand->cmdfunc->page_addr;
	info.addr_cycle = 3;
	xnand->regop->write_reg(&info);

	xnand->regop->wait_device_ready(xnand->regop);
}
/******************************************************************************/

static void __maybe_unused lotus_fmc100_spinand_reg_read(struct lotus_fmc_xnand *xnand)
{
	u32 regval;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;
	struct lotus_fmc_host *lotus_fmc = xnand->host;
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = SPINAND_OP_PGRD;
	info.nr_cmd = 1;
	info.addrl = cmdfunc->page_addr;
	info.addr_cycle = 3;
	xnand->regop->write_reg(&info);
	xnand->regop->wait_device_ready(xnand->regop);

	/* enable ecc and pagesize */
	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_CFG);
	regval &= ~LOTUS_FMC100_CFG_ECC_TYPE_MASK;
	regval |= xnand->reg.fmc_cfg_ecc_type;
	regval &= ~LOTUS_FMC100_CFG_PAGE_SIZE_MASK;
	regval |= xnand->reg.fmc_cfg_page_size;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_CFG);

	/* disable randomizer */
	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_GLOBAL_CFG);
	regval &= ~LOTUS_FMC100_GLOBAL_CFG_RANDOMIZER_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_GLOBAL_CFG);

	/* set address */
	lotus_fmc_write(lotus_fmc, 0, LOTUS_FMC100_ADDRH);
	lotus_fmc_write(lotus_fmc, 0, LOTUS_FMC100_ADDRL);

	/* set chip select, address number, dummy */
	regval = LOTUS_FMC100_OP_CFG_ADDR_NUM(2);
	regval |= LOTUS_FMC100_OP_CFG_DUMMY_NUM(1);
	if (lotus_fmc->chipselect)
		regval |= LOTUS_FMC100_OP_CFG_FM_CS;
	regval |= LOTUS_FMC100_OP_CFG_OEN_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_OP_CFG);

	lotus_fmc_write(lotus_fmc, 0, LOTUS_FMC100_OP_PARA);

	lotus_fmc_write(lotus_fmc, SPINAND_OP_READ, LOTUS_FMC100_CMD);

	regval = LOTUS_FMC100_OP_REG_OP_START |
		LOTUS_FMC100_OP_DUMMY_EN |
		LOTUS_FMC100_OP_CMD1_EN |
		LOTUS_FMC100_OP_READ_DATA_EN |
		LOTUS_FMC100_OP_ADDR_EN;

	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_OP);
	lotus_fmc->wait_host_ready(lotus_fmc);
}
/******************************************************************************/

static void lotus_fmc100_xnand_read_cache(struct lotus_fmc_xnand *xnand, int page_addr)
{
	int ret;
	char *pagebuf, *oobbuf;
	struct flash_cache *cache = xnand->cache;

	xnand->is_empty_page = false;
	xnand->is_bad_block = false;
	xnand->is_uc_err = false;

	ret = cache->get_status_lock_read_page(cache, page_addr);
	switch (ret) {
	default:
	case FLASHCACHE_PAGE_BADBLOCK:
	case FLASHCACHE_DISABLE:
		lotus_fmc100_xnand_dma_transfer(xnand, DMA_FROM_DEVICE);
		lotus_fmc100_xnand_fix_read(xnand);
		break;

	case FLASHCACHE_PAGE_CACHE:
		cache->get_cache(cache, page_addr, &pagebuf, &oobbuf);
		xnand->pagebuf = pagebuf;
		memcpy(xnand->oobbuf, oobbuf, cache->oobsize);
		break;

	case FLASHCACHE_PAGE_EMPTY:
		xnand->is_empty_page = true;
		break;

	case FLASHCACHE_PAGE_UNKNOWN:
		ret = cache->new_cache(cache, page_addr, &pagebuf, &oobbuf);
		if (!ret)
			xnand->pagebuf = pagebuf;
		else
			break;

		lotus_fmc100_xnand_dma_transfer(xnand, DMA_FROM_DEVICE);
		lotus_fmc100_xnand_fix_read(xnand);

		if (xnand->is_empty_page) {
			cache->discard_cache(cache, page_addr, 1,
				FLASHCACHE_PAGE_EMPTY);
			break;
		}

		if (xnand->is_bad_block) {
			cache->discard_cache(cache, page_addr, 1,
				FLASHCACHE_PAGE_BADBLOCK);
			break;
		}

		if (xnand->is_uc_err) {
			cache->discard_cache(cache, page_addr, 1,
				FLASHCACHE_PAGE_UNKNOWN);
			break;
		}

		memcpy(oobbuf, xnand->oobbuf, cache->oobsize);

		break;
	}
}
/******************************************************************************/

static void lotus_fmc100_xnand_cmdfunc(struct nand_chip *chip, unsigned int command,
				   int column, int page_addr)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;
	struct mtd_info * mtd = nand_to_mtd(chip);

	cmdfunc->command = command;

	switch (command) {
	case NAND_CMD_READOOB:
		column += xnand->pagesize;
		fallthrough;
	case NAND_CMD_READ0:
		cmdfunc->column = column;
		cmdfunc->page_addr = page_addr;
		cmdfunc->offset = 0;

		lotus_fmc100_xnand_read_cache(xnand, cmdfunc->page_addr);

		if (xnand->is_uc_err)
			mtd->ecc_stats.failed++;

		break;

	case NAND_CMD_ERASE1:
		cmdfunc->page_addr = page_addr;
		break;

	case NAND_CMD_ERASE2:
		xnand->cmd_erase(xnand);

		xnand->stats->erase(xnand->stats, TO_XNAND_ADDR(xnand),
			(u64)xnand->blocksize);

		xnand->cache->discard_cache(xnand->cache, cmdfunc->page_addr,
			xnand->page_per_block, FLASHCACHE_PAGE_EMPTY);

		break;

	case NAND_CMD_SEQIN:
		cmdfunc->column = column;
		cmdfunc->offset = 0;
		cmdfunc->page_addr = page_addr;

		break;

	case NAND_CMD_PAGEPROG:
		EPM(xnand->oobbuf, xnand->epmoffset) = 0;

		lotus_fmc100_xnand_dma_transfer(xnand, DMA_TO_DEVICE);

		xnand->cache->discard_cache(xnand->cache, cmdfunc->page_addr,
			1, FLASHCACHE_PAGE_UNKNOWN);

		xnand->stats->write(xnand->stats, TO_XNAND_ADDR(xnand),
			(u64)xnand->pagesize);

		break;

	case NAND_CMD_STATUS:
		/* deal in read_byte */
		break;

	case NAND_CMD_READID:
		xnand->cmd_readid(xnand);
		cmdfunc->offset = 0;
		break;

	case NAND_CMD_RESET:
		xnand->cmd_reset(xnand);
		break;

	case NAND_CMD_RNDIN:
	case NAND_CMD_PARAM:
	case NAND_CMD_RNDOUT:
	default:
		cmdfunc->offset = 0;
		pr_err("not support command 0x%08x:\n", command);
		break;
	}
}
/*****************************************************************************/

static void lotus_fmc100_xnand_select_chip(struct nand_chip *chip, int chipselect)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	xnand->host->chipselect = chipselect;
}
/*****************************************************************************/

static uint8_t lotus_fmc100_xnand_read_byte(struct nand_chip *chip)
{
	u8 retval;
	int offset;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;
	struct mtd_info * mtd = nand_to_mtd(chip);

	if (cmdfunc->command == NAND_CMD_STATUS)
		return xnand->regop->read_sr(xnand->regop);

	cmdfunc->offset++;

	if (cmdfunc->command == NAND_CMD_READID)
		return readb(xnand->host->iobase + cmdfunc->offset - 1);

	if (xnand->is_empty_page) {
		retval = 0xFF;
		goto exit;
	}

	offset = cmdfunc->column + cmdfunc->offset - 1;

	if (offset < mtd->writesize) {
		isb();
		retval = readb(xnand->pagebuf + offset);
	} else {
		isb();
		retval = readb(xnand->oobbuf + offset - mtd->writesize);
	}

exit:
	if (cmdfunc->command == NAND_CMD_READOOB) {
		xnand->cache->unlock_read_page(xnand->cache, xnand->cmdfunc->page_addr);
		xnand->pagebuf = xnand->org_pagebuf;
	}

	return retval;
}
/*****************************************************************************/

static void lotus_fmc100_xnand_read_buf(struct nand_chip *chip, uint8_t *buf, int len)
{
	int offset;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;

	if (xnand->is_empty_page) {
		memset(buf, 0xFF, len);
		goto exit;
	}

	offset = cmdfunc->column + cmdfunc->offset;

	if (offset >= xnand->pagesize)
		memcpy(buf, xnand->oobbuf + offset - xnand->pagesize, len);
	else if (offset + len <= xnand->pagesize)
		memcpy(buf, xnand->pagebuf + offset, len);
	else {
		int nr_copy = xnand->pagesize - offset;
		memcpy(buf, xnand->pagebuf + offset, nr_copy);
		memcpy(buf + nr_copy, xnand->oobbuf, len - nr_copy);
	}
exit:
	cmdfunc->offset += len;

	if (cmdfunc->command == NAND_CMD_READOOB) {
		xnand->cache->unlock_read_page(xnand->cache, xnand->cmdfunc->page_addr);
		xnand->pagebuf = xnand->org_pagebuf;
	}
}
/******************************************************************************/

static int lotus_fmc100_xnand_read_page(struct nand_chip *chip,
				    uint8_t *buf, int oob_required, int page)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;

	if (xnand->is_empty_page) {
		memset(buf, 0xFF, xnand->pagesize);
		if (oob_required)
			memset(chip->oob_poi, 0xFF, xnand->oobsize);
	} else {
		memcpy(buf, xnand->pagebuf, xnand->pagesize);
		if (oob_required)
			memcpy(chip->oob_poi, xnand->oobbuf, xnand->oobsize);
	}

	xnand->cache->unlock_read_page(xnand->cache, xnand->cmdfunc->page_addr);
	xnand->pagebuf = xnand->org_pagebuf;

	return 0;
}
/******************************************************************************/

static void lotus_fmc100_xnand_write_buf(struct nand_chip *chip, const uint8_t *buf,
				     int len)
{
	int offset;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct cmdfunc_data *cmdfunc = xnand->cmdfunc;

	offset = cmdfunc->column + cmdfunc->offset;

	if (offset >= xnand->pagesize)
		memcpy(xnand->oobbuf + offset - xnand->pagesize, buf, len);
	else if (offset + len <= xnand->pagesize)
		memcpy(xnand->pagebuf + offset, buf, len);
	else {
		int nr_copy = xnand->pagesize - offset;
		memcpy(xnand->pagebuf + offset, buf, nr_copy);
		memcpy(xnand->oobbuf, buf + nr_copy, len - nr_copy);
	}

	cmdfunc->offset += len;
}
/******************************************************************************/

static int lotus_fmc100_xnand_write_page(struct nand_chip *chip,
				     const uint8_t *buf, int oob_required, int page)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;

	memcpy(xnand->pagebuf, buf, xnand->pagesize);
	if (oob_required)
		memcpy(xnand->oobbuf, chip->oob_poi, xnand->oobsize);

	return 0;
}
/******************************************************************************/

static u32 lotus_fmc100_ecc_strength_reg(u32 value, bool _to_reg)
{
	int ix;
	u32 ecc_strength_reg[] = {
		0,  LOTUS_FMC100_CFG_ECC_TYPE_NONE,
		8,  LOTUS_FMC100_CFG_ECC_TYPE_8BIT,
		16, LOTUS_FMC100_CFG_ECC_TYPE_16BIT,
		24, LOTUS_FMC100_CFG_ECC_TYPE_24BIT,
		28, LOTUS_FMC100_CFG_ECC_TYPE_28BIT,
		40, LOTUS_FMC100_CFG_ECC_TYPE_40BIT,
		64, LOTUS_FMC100_CFG_ECC_TYPE_64BIT,
	};

	if (_to_reg) {
		for (ix = 0; ix < ARRAY_SIZE(ecc_strength_reg); ix += 2)
			if (ecc_strength_reg[ix] == value)
				return ecc_strength_reg[ix+1];
	} else {
		for (ix = 0; ix < ARRAY_SIZE(ecc_strength_reg); ix += 2)
			if (ecc_strength_reg[ix+1] == value)
				return ecc_strength_reg[ix];
	}

	panic(DEVNAME ": invalid ecc strength or register. value:0x%08x\n", value);

	return 0;
}
/******************************************************************************/

static u32 lotus_fmc100_pagesize_reg(u32 value, bool _to_reg)
{
	int ix;
	u32 pagesize_reg[] = {
		SZ_2K,  LOTUS_FMC100_CFG_PAGE_SIZE_2K,
		SZ_4K,  LOTUS_FMC100_CFG_PAGE_SIZE_4K,
		SZ_8K,  LOTUS_FMC100_CFG_PAGE_SIZE_8K,
		SZ_16K, LOTUS_FMC100_CFG_PAGE_SIZE_16K,
	};

	if (_to_reg) {
		for (ix = 0; ix < ARRAY_SIZE(pagesize_reg); ix += 2)
			if (pagesize_reg[ix] == value)
				return pagesize_reg[ix+1];
	} else {
		for (ix = 0; ix < ARRAY_SIZE(pagesize_reg); ix += 2)
			if (pagesize_reg[ix+1] == value)
				return pagesize_reg[ix];
	}

	panic(DEVNAME ": invalid pagesize or register. value:0x%08x\n", value);

	return 0;
}
/******************************************************************************/

u32 lotus_fmc100_syncmode_reg(u32 value, u32 _to_reg)
{
	int ix;
	u32 syncmode_reg[] = {
		NAND_MODE_SYNC_ONFI23,  LOTUS_FMC100_CFG_NFMODE_ONFI23,
		NAND_MODE_SYNC_ONFI30,  LOTUS_FMC100_CFG_NFMODE_ONFI30,
		NAND_MODE_SYNC_TOGGLE10, LOTUS_FMC100_CFG_NFMODE_TOGGLE10,
		NAND_MODE_SYNC_TOGGLE20, LOTUS_FMC100_CFG_NFMODE_TOGGLE20,
	};

	if (_to_reg) {
		for (ix = 0; ix < ARRAY_SIZE(syncmode_reg); ix += 2)
			if (syncmode_reg[ix] == value)
				return syncmode_reg[ix+1];
	} else {
		for (ix = 0; ix < ARRAY_SIZE(syncmode_reg); ix += 2)
			if (syncmode_reg[ix+1] == value)
				return syncmode_reg[ix];
	}

	return 0;
}
/******************************************************************************/

static void lotus_fmc100_dump_bitflip(void *host, u8 ecc[16], int *max_bitsflip)
{
	u32 *e = (u32 *)ecc;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)host;
	struct lotus_fmc_host *lotus_fmc = xnand->host;

	e[0] = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_FMC_ERR_NUM0_BUF0);

	if (xnand->pagesize >= SZ_8K) {
		e[1] = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_FMC_ERR_NUM0_BUF0 + 0x4);

		if (xnand->pagesize >= SZ_16K) {
			e[2] = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_FMC_ERR_NUM0_BUF0 + 0x8);
			e[3] = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_FMC_ERR_NUM0_BUF0 + 0xC);
		}
	}

	if (max_bitsflip) {
		int ix;
		*max_bitsflip = 0;

		for (ix = 0; ix < xnand->ctrl_info->nr_ecc_sect; ix++) {
			if (*max_bitsflip < ecc[ix])
				*max_bitsflip = ecc[ix];
		}
	}
}

static int nand_ooblayout_ecc(struct mtd_info *mtd, int section,
		  struct mtd_oob_region *oobregion)
{
	if (section)
		return -ERANGE;

	oobregion->length = 32; /* 32 */
	oobregion->offset = mtd->oobsize - oobregion->length;

	return 0;
}

static int nand_ooblayout_free(struct mtd_info *mtd, int section,
		  struct mtd_oob_region *oobregion)
{
	if (section)
		return -ERANGE;

	oobregion->length = 30; /* 30 */
	oobregion->offset = 2; /* 2 */

	return 0;
}

struct mtd_ooblayout_ops g_fmc100_xnand_ooblayout = {
	.ecc = nand_ooblayout_ecc,
	.free = nand_ooblayout_free,
};

#ifdef CONFIG_LOTUS_NAND_FS_MAY_NO_YAFFS2
static int nand_ooblayout_ecc_2k16bit(struct mtd_info *mtd, int section,
		  struct mtd_oob_region *oobregion)
{
	if (section)
		return -ERANGE;

	oobregion->length = 6;
	oobregion->offset = 6;

	return 0;
}

static int nand_ooblayout_free_2k16bit(struct mtd_info *mtd, int section,
		  struct mtd_oob_region *oobregion)
{
	if (section)
		return -ERANGE;

	oobregion->length = 6;
	oobregion->offset = 2;

	return 0;
}

static struct mtd_ooblayout_ops g_fmc100_xnand_ooblayout_2k16bit = {
	.ecc = nand_ooblayout_ecc_2k16bit,
	.free = nand_ooblayout_free_2k16bit,
};

static int nand_ooblayout_ecc_4k16bit(struct mtd_info *mtd, int section,
		  struct mtd_oob_region *oobregion)
{
	if (section)
		return -ERANGE;

	oobregion->length = 14;
	oobregion->offset = 14;

	return 0;
}

static int nand_ooblayout_free_4k16bit(struct mtd_info *mtd, int section,
		  struct mtd_oob_region *oobregion)
{
	if (section)
		return -ERANGE;

	oobregion->length = 14;
	oobregion->offset = 2;

	return 0;
}

static struct mtd_ooblayout_ops g_fmc100_xnand_ooblayout_4k16bit = {
	.ecc = nand_ooblayout_ecc_4k16bit,
	.free = nand_ooblayout_free_4k16bit,
};
#endif

#define SET_CTRL_INFO(_pagesize, _ecc_strength, _sz_data, _sz_ecc, _threshold, _ooblayout) { \
	.pagesize = (_pagesize), \
	.ecc = { .strength = (_ecc_strength), .step = SZ_1K, }, \
	.section = { .sz_data = (_sz_data), .sz_ecc = (_sz_ecc), }, \
	.threshold = (_threshold), \
	.ooblayout = (_ooblayout), \
	.dump = lotus_fmc100_dump_bitflip, \
	.nr_ecc_sect = 0, }

/******************************************************************************/

static struct nand_ctrl_info lotus_fmc100_nand_ctrl_info[] = {
	SET_CTRL_INFO(SZ_2K, 8,  1040, 14, 7, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_2K, 16, 1028, 28, 14, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_2K, 24, 1040, 42, 21, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_2K, 28, 1040, 50, 25, &g_fmc100_xnand_ooblayout),

	SET_CTRL_INFO(SZ_4K, 8,  1032, 14, 7, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_4K, 16, 1028, 28, 14, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_4K, 24, 1032, 42, 21, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_4K, 28, 1032, 50, 25, &g_fmc100_xnand_ooblayout),

	SET_CTRL_INFO(SZ_8K, 24, 1028, 42, 21, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_8K, 28, 1028, 50, 25, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_8K, 40, 1028, 70, 34, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_8K, 64, 1028, 112, 58, &g_fmc100_xnand_ooblayout),

	SET_CTRL_INFO(SZ_16K, 40, 1026, 70, 34, &g_fmc100_xnand_ooblayout),
	SET_CTRL_INFO(SZ_16K, 64, 1026, 112, 58, &g_fmc100_xnand_ooblayout),

	{0},
};
/******************************************************************************/

static struct nand_ctrl_info lotus_fmc100_spinand_ctrl_info[] = {
	SET_CTRL_INFO(SZ_2K, 8,  1040, 14, 7, &g_fmc100_xnand_ooblayout),
#ifdef CONFIG_LOTUS_NAND_FS_MAY_NO_YAFFS2
	SET_CTRL_INFO(SZ_2K, 16, 1028, 28, 14, &g_fmc100_xnand_ooblayout_2k16bit),
#endif
	SET_CTRL_INFO(SZ_2K, 24, 1040, 42, 21, &g_fmc100_xnand_ooblayout),

	SET_CTRL_INFO(SZ_4K, 8,  1032, 14, 7, &g_fmc100_xnand_ooblayout),
#ifdef CONFIG_LOTUS_NAND_FS_MAY_NO_YAFFS2
	SET_CTRL_INFO(SZ_4K, 16, 1028, 28, 14, &g_fmc100_xnand_ooblayout_4k16bit),
#endif
	SET_CTRL_INFO(SZ_4K, 24, 1032, 42, 21, &g_fmc100_xnand_ooblayout),

	{0},
};
/******************************************************************************/

static int lotus_fmc100_xnand_sanely_check(struct mtd_info *mtd, struct nand_chip *chip,
				       struct lotus_fmc_xnand *xnand)
{
	if (mtd->writesize != xnand->pagesize) {
		panic(DEVNAME ": xnand chip pagesize:%d, controller pagesize:%d, conflic.\n",
			mtd->writesize, xnand->pagesize);
	}

	pr_info("Block:%dB Page:%dB OOB:%dB ",
		mtd->erasesize, mtd->writesize, mtd->oobsize);

	if (xnand->pagesize == SZ_2K && xnand->ecc_strength <= 8)
		pr_info("ECC:%dbits/512 ", xnand->ecc_strength >> 1);
	else
		pr_info("ECC:%dbits/1K ", xnand->ecc_strength);

	pr_info("Chip:%lldB ", mtd->size);

	if (xnand->ifmode == LOTUS_FMC_IFMODE_SPINAND)
		pr_info("maxclk:%luM ", xnand->clk_rate / 2000000);

	if (xnand->read_retry)
		pr_info("read-retry ");

	if (xnand->host->flags & NAND_MODE_SYNC_ONFI23)
		pr_info("ONFI DDR 2.3 ");
	else if (xnand->host->flags & NAND_MODE_SYNC_ONFI30)
		pr_info("ONFI DDR 3.0 ");
	else if (xnand->host->flags & NAND_MODE_SYNC_TOGGLE10)
		pr_info("Toggle DDR 1.0 ");
	else if (xnand->host->flags & NAND_MODE_SYNC_TOGGLE20)
		pr_info("Toggle DDR 2.0 ");

	pr_info("\n");

	return 0;
}

static int lotus_fmc100_xnand_mtd_erase(struct mtd_info *mtd, struct erase_info *instr)
{
	int ret;
	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct lotus_fmc_host *host = xnand->host;

	mutex_lock(&host->lock);
	host->set_ifmode(host, xnand->ifmode);

	ret = xnand->mtd_func->_erase(mtd, instr);

	mutex_unlock(&host->lock);

	return ret;
}

static int lotus_fmc100_xnand_mtd_panic_write(struct mtd_info *mtd, loff_t to,
					  size_t len, size_t *retlen,
					  const u_char *buf)
{
	int ret;
	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct lotus_fmc_host *host = xnand->host;

	mutex_lock(&host->lock);
	host->set_ifmode(host, xnand->ifmode);

	ret = xnand->mtd_func->_panic_write(mtd, to, len, retlen, buf);

	mutex_unlock(&host->lock);

	return ret;
}
/******************************************************************************/

static int lotus_fmc100_xnand_mtd_read_oob(struct mtd_info *mtd, loff_t from,
				       struct mtd_oob_ops *ops)
{
	int ret;
	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct lotus_fmc_host *host = xnand->host;

	mutex_lock(&host->lock);
	host->set_ifmode(host, xnand->ifmode);

	ret = xnand->mtd_func->_read_oob(mtd, from, ops);

	mutex_unlock(&host->lock);

	return ret;
}
/******************************************************************************/

static int lotus_fmc100_xnand_mtd_write_oob(struct mtd_info *mtd, loff_t to,
					struct mtd_oob_ops *ops)
{
	int ret;
	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct lotus_fmc_host *host = xnand->host;

	mutex_lock(&host->lock);
	host->set_ifmode(host, xnand->ifmode);

	ret = xnand->mtd_func->_write_oob(mtd, to, ops);

	mutex_unlock(&host->lock);

	return ret;
}
/******************************************************************************/

static int lotus_fmc100_xnand_mtd_block_isbad(struct mtd_info *mtd, loff_t ofs)
{
	int ret;
	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct lotus_fmc_host *host = xnand->host;

	mutex_lock(&host->lock);
	host->set_ifmode(host, xnand->ifmode);

	ret = xnand->mtd_func->_block_isbad(mtd, ofs);

	mutex_unlock(&host->lock);

	return ret;
}
/******************************************************************************/

static int lotus_fmc100_xnand_mtd_block_markbad(struct mtd_info *mtd, loff_t ofs)
{
	int ret;
	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct lotus_fmc_host *host = xnand->host;

	mutex_lock(&host->lock);
	host->set_ifmode(host, xnand->ifmode);

	ret = xnand->mtd_func->_block_markbad(mtd, ofs);

	mutex_unlock(&host->lock);

	return ret;
}
/******************************************************************************/

static int lotus_fmc100_xnand_regop_open(void *priv)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)priv;
	struct lotus_fmc_host *lotus_fmc = xnand->host;

	mutex_lock(&lotus_fmc->lock);
	lotus_fmc->set_ifmode(lotus_fmc, xnand->ifmode);
	xnand->chip->legacy.select_chip(xnand->chip, 0);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_xnand_regop_release(void *priv)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)priv;
	struct lotus_fmc_host *lotus_fmc = xnand->host;

	mutex_unlock(&lotus_fmc->lock);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_nand_read_mp_start(struct lotus_fmc_xnand *nand, int page_addr,
				       int nr_pages)
{
	u32 regval;
	int fail_addr;
	struct lotus_fmc_host *lotus_fmc = nand->host;
	struct lotus_fmc_reg *reg = &nand->reg.read;

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_CFG);
	regval &= ~LOTUS_FMC100_CFG_ECC_TYPE_MASK;
	if (nand->ecc_strength)
		regval |= nand->reg.fmc_cfg_ecc_type;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_CFG);

	/* set address cycle and chip select */
	regval = reg->op_cfg;
	if (lotus_fmc->chipselect)
		regval |= LOTUS_FMC100_OP_CFG_FM_CS;
	regval |= LOTUS_FMC100_OP_CFG_OEN_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_OP_CFG);

	/* set randomizer */
	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_GLOBAL_CFG);
	if (nand->randomizer_en)
		regval |= LOTUS_FMC100_GLOBAL_CFG_RANDOMIZER_EN;
	else
		regval &= ~LOTUS_FMC100_GLOBAL_CFG_RANDOMIZER_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_GLOBAL_CFG);

	/* set address */
	lotus_fmc_write(lotus_fmc, page_addr << 16, LOTUS_FMC100_ADDRL);
	lotus_fmc_write(lotus_fmc, page_addr >> 16, LOTUS_FMC100_ADDRH);

	regval = (LOTUS_FMC100_FMC_CACHE_PAGE_NUM_MASK & nr_pages) |
		LOTUS_FMC100_FMC_CACHE_EXIT_OP_EN;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_FMC_CACHE_CTRL);

	lotus_fmc->irq_enable(lotus_fmc);

	regval = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
		LOTUS_FMC100_OP_CTRL_RD_OP_SEL_CACHE;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_OP_CTRL);

	lotus_fmc->wait_dma_finish(lotus_fmc);

	/* disable dma done interrupt */
	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_INT_EN);
	regval &= ~LOTUS_FMC100_INT_EN_OP_DONE;
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_INT_EN);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_FMC_ECC_INVALID_ADDRL);
	fail_addr = ((regval & 0xFFFF0000) >> 16);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_FMC_ECC_INVALID_ADDRH);
	fail_addr |= ((regval & 0xFF) << 16);

	return fail_addr;
}
/******************************************************************************/

static int lotus_fmc100_nand_read_mp_prepare(struct lotus_fmc_xnand *nand,
					 int page_addr, struct page_info *pages)
{
	int ix;
	struct flash_cache *cache = nand->cache;

	for (ix = 0; ix < 8; ix++) {
		int ret;
		int reg_addr;
		struct page_info *page = &pages[ix];

		page->page_addr = page_addr++;

		if (page->page_addr >= cache->max_pages) {
			page->status = FLASHCACHE_PAGE_UNKNOWN;
			break;
		}

		page->status = cache->get_status_lock_read_page(cache,
			page->page_addr);
		if (page->status != FLASHCACHE_PAGE_UNKNOWN) {
			cache->unlock_read_page(cache, page->page_addr);
			break;
		}

		ret = cache->new_cache(cache, page->page_addr, &page->pagebuf,
			&page->oobbuf);
		if (ret) {
			cache->unlock_read_page(cache, page->page_addr);
			break;
		}

		if (!ix)
			reg_addr = LOTUS_FMC100_DMA_SADDR_D0;
		else
			reg_addr = LOTUS_FMC100_FMC_DMA_SADDR_D0_P1 +
				(ix - 1) * 0x14;

		page->pagesize = nand->pagesize;
		page->oobsize = 32;

		ret = lotus_fmc100_xnand_dma_map(nand, page, reg_addr,
			DMA_FROM_DEVICE);
		if (ret) {
			cache->discard_cache(cache, page->page_addr, 1,
				FLASHCACHE_PAGE_UNKNOWN);
			cache->unlock_read_page(cache, page->page_addr);
			break;
		}
	}

	if (ix == 8) {
		pages[8].status = FLASHCACHE_PAGE_UNKNOWN;
		pages[8].page_addr = page_addr;
	}

	return ix;
}
/******************************************************************************/

static int lotus_fmc100_nand_read_mp_finish(struct lotus_fmc_xnand *nand,
					int fail_addr, struct page_info *pages,
					int count)
{
	int ix;
	int discard;
	struct page_info *page;
	struct flash_cache *cache = nand->cache;
	u32 blockmask = cache->pages_per_block - 1;

	discard = nand->host->intr_status & LOTUS_FMC100_INT_ERR_INVALID;

	for (ix = 0; ix < count; ix++) {
		page = &pages[ix];

		dma_unmap_single(nand->dev, page->dma_pagebuf, page->pagesize,
			DMA_FROM_DEVICE);
		dma_unmap_single(nand->dev, page->dma_oobbuf, page->oobsize,
			DMA_FROM_DEVICE);
	}

	for (ix = 0; ix < count; ix++) {
		page = &pages[ix];

		if (!(page->page_addr & blockmask) &&
		    BBM(page->oobbuf) == 0x00) {
			cache->discard_cache(cache, page->page_addr, count - ix,
				FLASHCACHE_PAGE_BADBLOCK);

			pages[count].status = FLASHCACHE_PAGE_BADBLOCK;

			break;
		}

		if (EPM(page->oobbuf, nand->epmoffset) == 0xFFFF) {
			int remainder = cache->pages_per_block -
				(page->page_addr & blockmask);

			if (remainder > (count - ix))
				remainder = count - ix;

			cache->discard_cache(cache, page->page_addr, remainder,
				FLASHCACHE_PAGE_EMPTY);

			if (remainder <= 1)
				break;

			ix += remainder - 1;

			pages[ix].status = FLASHCACHE_PAGE_EMPTY;

			continue;
		}

		if (discard && page->page_addr <= fail_addr) {
			int num = fail_addr - page->page_addr + 1;

			cache->discard_cache(cache, page->page_addr,
				num, FLASHCACHE_PAGE_UNKNOWN);

			if (num <= 1)
				break;
			ix += num - 1;

			continue;
		}
	}

	for (ix = 0; ix < count; ix++) {
		page = &pages[ix];
		cache->unlock_read_page(cache, page->page_addr);
	}

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_nand_read_ahead(void *arg, int pageindex, int *skip_pages)
{
	int count;
	int status;
	struct page_info pages[9];

	struct lotus_fmc_xnand *nand = (struct lotus_fmc_xnand *)arg;
	struct lotus_fmc_host *lotus_fmc = nand->host;
	struct flash_cache *cache = nand->cache;

	mutex_lock(&lotus_fmc->lock);
	lotus_fmc->set_ifmode(lotus_fmc, nand->ifmode);
	nand->chip->legacy.select_chip(nand->chip, 0);

	count = lotus_fmc100_nand_read_mp_prepare(nand, pageindex, pages);
	if (count) {
		int fail_addr = lotus_fmc100_nand_read_mp_start(nand, pageindex,
			count);
		lotus_fmc100_nand_read_mp_finish(nand, fail_addr, pages, count);
	}

	mutex_unlock(&lotus_fmc->lock);

	status = pages[count].status;

	if (status == FLASHCACHE_PAGE_EMPTY ||
	    status == FLASHCACHE_PAGE_BADBLOCK) {
		u32 blockmask = cache->pages_per_block - 1;
		int next_block_start = (pages[count].page_addr +
			cache->pages_per_block) & ~blockmask;

		*skip_pages = next_block_start - pageindex;
	} else {
		*skip_pages = count;

		if (!*skip_pages)
			*skip_pages = 1;

		while (status == FLASHCACHE_PAGE_CACHE &&
		       (pageindex + (*skip_pages) + 1) < cache->max_pages)
			status = cache->peek_status(cache,
				pageindex + (++(*skip_pages)));
	}

	return 0;
}
/******************************************************************************/

static struct nand_flash_dev lotus_fmc100_spinand_generic[2];

static u8 lotus_fmc100_spinand_feature(struct lotus_fmc_xnand *xnand, bool set, u8 value)
{
	struct flash_regop_info info = {0};

	info.priv = xnand->host;
	info.cmd = set ? SPINAND_OP_WRSR : SPINAND_OP_RDSR;
	info.nr_cmd = 1;
	info.addrl = 0xb0;
	info.addr_cycle = 1;
	info.buf = &value;
	info.sz_buf = 1;
	if (set)
		xnand->regop->write_reg(&info);
	else
		xnand->regop->read_reg(&info);

	return value;
}

static int lotus_fmc100_spinand_onfi(struct lotus_fmc_xnand *xnand,
				     struct openipc_spinand *g)
{
	struct flash_regop_info info = {0};
	u8 buf[3 * 256];
	u8 feature;
	int ret = -1;

	feature = lotus_fmc100_spinand_feature(xnand, false, 0);
	lotus_fmc100_spinand_feature(xnand, true, (feature | 0x40) & ~0x10);
	if (xnand->regop->wait_device_ready(xnand->regop))
		goto out;

	info.priv = xnand->host;
	info.cmd = SPINAND_OP_PGRD;
	info.nr_cmd = 1;
	info.addrl = 1;
	info.addr_cycle = 3;
	xnand->regop->read_reg(&info);
	if (xnand->regop->wait_device_ready(xnand->regop))
		goto out;

	info.cmd = SPINAND_OP_READ;
	info.addrl = 0;
	info.addr_cycle = 2;
	info.dummy = 1;
	info.buf = buf;
	info.sz_buf = sizeof(buf);
	xnand->regop->read_reg(&info);
	if (info.sz_buf == sizeof(buf))
		ret = openipc_spinand_onfi(buf, sizeof(buf), g);
out:
	lotus_fmc100_spinand_feature(xnand, true, feature);
	xnand->regop->wait_device_ready(xnand->regop);

	return ret;
}

static int lotus_fmc100_spinand_generic_dev(struct lotus_fmc_xnand *xnand)
{
	static struct openipc_spinand onfi;
	struct nand_flash_dev *d = lotus_fmc100_spinand_generic;
	const struct openipc_spinand *g;
	u8 *id = xnand->id;

	g = openipc_spinand_find(id, sizeof(xnand->id), 0);
	if (!g && !lotus_fmc100_spinand_onfi(xnand, &onfi))
		g = &onfi;
	if (!g) {
		pr_err(DEVNAME ": SPI NAND 0x%02X 0x%02X is not in any table and no ONFI parameter page\n",
			id[0], id[1]);
		return -ENODEV;
	}
	if (g->planes > 1) {
		pr_err(DEVNAME ": %s (0x%02X 0x%02X) has two planes, which this driver cannot address\n",
			g->name, id[0], id[1]);
		return -ENODEV;
	}
	if (g->page != xnand->pagesize || (g->page != SZ_2K && g->page != SZ_4K) ||
	    g->ppb != 64 || g->oob < g->page / 32 || !is_power_of_2(g->blocks)) {
		pr_err(DEVNAME ": %s (0x%02X 0x%02X): %u-byte pages, %u a block, %u blocks, %u-byte OOB, which this driver cannot drive with its %u-byte page\n",
			g->name, id[0], id[1], g->page, g->ppb, g->blocks, g->oob, xnand->pagesize);
		return -ENODEV;
	}

	d->name = (char *)g->name;
	memcpy(d->id, id, g == &onfi ? 2 : g->id_len);
	d->id_len = g == &onfi ? 2 : g->id_len;
	d->pagesize = g->page;
	d->erasesize = g->page * g->ppb;
	d->chipsize = ((u64)g->page * g->ppb * g->blocks) >> 20;
	d->oobsize = g->page / 32;
	pr_info(DEVNAME ": %s (0x%02X 0x%02X) is not in the table, from %s\n", g->name,
		id[0], id[1], g == &onfi ? "its ONFI parameter page" : "the shared one");

	return 0;
}

static void lotus_fmc100_spinand_set_xfer(struct lotus_fmc_xnand *xnand)
{
	struct spinand_chip_xfer *xfer;
	struct lotus_fmc_reg *read, *write;
	int rdatapin, wdatapin;

	xfer = spinand_get_xfer(g_fmc100_spinand_chip_xfer,
		xnand->id, sizeof(xnand->id));

	xnand->clk_rate = xfer->clock  * 2000000;
	xnand->clk_rate = min_t(ulong, xnand->clk_rate, 2 * CONFIG_OPENIPC_FLASH_READ_HZ);

	read = &xnand->reg.read;

	rdatapin = (xfer->datapin >> 0) & 0xf;
	if (lotus_fmc100_spinand_generic[0].name) {
		xnand->clk_rate = min_t(ulong, xnand->clk_rate, 2 * CONFIG_OPENIPC_FLASH_WRITE_HZ);
		rdatapin = 1;
	}
	if (CONFIG_OPENIPC_FLASH_WIDTH < 4 && (rdatapin < 1 || rdatapin > 2 ||
	    rdatapin > CONFIG_OPENIPC_FLASH_WIDTH))
		rdatapin = CONFIG_OPENIPC_FLASH_WIDTH >= 2 ? 2 : 1;
	if (rdatapin == 1) {
		read->op_cfg = LOTUS_FMC100_OP_CFG_MEM_IFTYPE_STD |
			LOTUS_FMC100_OP_CFG_DUMMY_NUM(1);
		read->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
			LOTUS_FMC100_OP_CTRL_RD_OPCODE(SPINAND_OP_READ);
	} else if (rdatapin == 2) {
		read->op_cfg = LOTUS_FMC100_OP_CFG_MEM_IFTYPE_DUAL |
			LOTUS_FMC100_OP_CFG_DUMMY_NUM(1);
		read->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
			LOTUS_FMC100_OP_CTRL_RD_OPCODE(SPINAND_OP_READ_2);
	} else { /* default rdatapin == 4 */
		read->op_cfg = LOTUS_FMC100_OP_CFG_MEM_IFTYPE_QUAD |
			LOTUS_FMC100_OP_CFG_DUMMY_NUM(1);
		read->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
			LOTUS_FMC100_OP_CTRL_RD_OPCODE(SPINAND_OP_READ_4);
	}

	write = &xnand->reg.write;

	wdatapin = (xfer->datapin >> 4) & 0xf;
	if (CONFIG_OPENIPC_FLASH_WIDTH < 4 || lotus_fmc100_spinand_generic[0].name)
		wdatapin = 1;
	if (wdatapin == 1) {
		write->op_cfg = LOTUS_FMC100_OP_CFG_MEM_IFTYPE_STD;
		write->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
			LOTUS_FMC100_OP_CTRL_RW_OP_WRITE |
			LOTUS_FMC100_OP_CTRL_WR_OPCODE(SPINAND_OP_PLD);
	} else if (wdatapin == 2) {
		write->op_cfg = LOTUS_FMC100_OP_CFG_MEM_IFTYPE_DUAL;
		write->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
			LOTUS_FMC100_OP_CTRL_RW_OP_WRITE |
			LOTUS_FMC100_OP_CTRL_WR_OPCODE(SPINAND_OP_PLD);
	} else { /* default wdatapin == 4 */
		write->op_cfg = LOTUS_FMC100_OP_CFG_MEM_IFTYPE_QUAD;
		write->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
			LOTUS_FMC100_OP_CTRL_RW_OP_WRITE |
			LOTUS_FMC100_OP_CTRL_WR_OPCODE(SPINAND_OP_PLD_4);
	}
}
/******************************************************************************/

static int lotus_fmc100_host_set_syncmode(struct lotus_fmc_xnand *xnand,
		struct nand_sync_timing *timing, unsigned int enable)
{
	u32 regval;
	char sync_mode = 0;
	unsigned int sync_clk;
	unsigned int sync_timming;

	struct lotus_fmc_host *host = xnand->host;

	regval = lotus_fmc_read(host, LOTUS_FMC100_CFG);
	regval &= ~LOTUS_FMC100_CFG_NFMODE_MASK;

	if (!enable) {
		lotus_fmc_write(host, regval, LOTUS_FMC100_CFG);
		xnand->clk_rate = (unsigned long)-1;
		host->flags &= ~(NAND_MODE_SYNC_TYPE_MASK);
		return 0;
	}

	if (timing) {
		sync_mode = timing->syncmode;
		sync_clk = timing->clock;
		sync_timming = timing->timing;
	}

	switch (sync_mode) {
	case NAND_MODE_SYNC_ONFI23:
		regval |= LOTUS_FMC100_CFG_NFMODE_ONFI23;
		break;
	case NAND_MODE_SYNC_ONFI30:
		regval |= LOTUS_FMC100_CFG_NFMODE_ONFI30;
		break;
	case NAND_MODE_SYNC_TOGGLE10:
		regval |= LOTUS_FMC100_CFG_NFMODE_TOGGLE10;
		break;
	case NAND_MODE_SYNC_TOGGLE20:
		regval |= LOTUS_FMC100_CFG_NFMODE_TOGGLE20;
		break;
	default:
		break;
	}

	lotus_fmc_write(host, regval, LOTUS_FMC100_CFG);

	lotus_fmc_write(host, sync_timming, LOTUS_FMC100_SYNC_TIMING);

	xnand->clk_rate = sync_clk * 1000000;

	host->flags &= ~(NAND_MODE_SYNC_TYPE_MASK);
	host->flags |= sync_mode;

	clk_set_rate(host->clk, xnand->clk_rate);

	host->fmc_crg_value = readl(host->fmc_crg_addr);

	return 0;
}
/******************************************************************************/

static int lotus_fmc100_xnand_set_syncmode(struct lotus_fmc_xnand *xnand)
{
	struct lotus_fmc_host *host = xnand->host;

	struct nand_sync *nand_sync;
	struct nand_sync_timing *nand_sync_timing;

	if (!((host->caps)&NAND_MODE_SYNC)) {
		return 0;
	}

	nand_sync_timing = nand_get_sync_timing(lotus_fmc100_nand_sync_timing,
				xnand->id, sizeof(xnand->id));
	if (!nand_sync_timing)
		return 0;

	/* check if nand chip support sync mode only. */
	if (nand_sync_timing->syncmode & NAND_MODE_SYNC_ONLY)
		host->flags |= NAND_MODE_SYNC_ONLY;

	if (!IS_NANDC_SYNCMODE(host) && !IS_NAND_SYNCMODE_ONLY(host)) {
		nand_sync = nand_get_sync(nand_sync_timing->syncmode);
		if (!nand_sync || !nand_sync->enable_sync)
			panic(DEVNAME "Driver not support this sync type.\n");
		nand_sync->enable_sync(xnand->regop);
	}

	lotus_fmc100_set_sync_timing(nand_sync_timing);
	lotus_fmc100_host_set_syncmode(xnand, nand_sync_timing, 1);

	return 0;
}
/******************************************************************************/

static int xm_attach_chip(struct nand_chip *chip)
{
	struct mtd_info *mtd = nand_to_mtd(chip);
	struct lotus_fmc_xnand *xnand = chip->priv;
	struct nand_ecc_ctrl *ecc = &chip->ecc;

	ecc->engine_type = NAND_ECC_ENGINE_TYPE_ON_HOST;
	mtd_set_ooblayout(mtd, xnand->ctrl_info->ooblayout);

	/* nothing. only eliminate kernel ecc check warning */
	ecc->size = xnand->ctrl_info->ecc.step;
	ecc->strength = 60;

	ecc->read_page_raw = lotus_fmc100_xnand_read_page;
	ecc->read_page = lotus_fmc100_xnand_read_page;
	ecc->write_page = lotus_fmc100_xnand_write_page;
	ecc->write_page_raw = lotus_fmc100_xnand_write_page;

	return 0;
}

static const struct nand_controller_ops xm_controller_ops = {
        .attach_chip = xm_attach_chip,
};
/*****************************************************************************/
static int lotus_fmc100_xnand_probe_device(struct platform_device *pdev,
				       struct lotus_fmc_xnand *xnand)
{
	int ret;
	int devid = xnand->id[1];
	struct mtd_info *mtd = xnand->mtd;
	struct nand_chip *chip = xnand->chip;
	struct nand_flash_dev *nand_id_table;
	struct nand_flash_dev *nand_dev;

	chip->options = NAND_SKIP_BBTSCAN | NAND_NO_SUBPAGE_WRITE;
	chip->legacy.cmdfunc = lotus_fmc100_xnand_cmdfunc;
	chip->legacy.dev_ready = lotus_fmc100_xnand_dev_ready;
	chip->legacy.select_chip = lotus_fmc100_xnand_select_chip;
	chip->legacy.read_byte = lotus_fmc100_xnand_read_byte;
	chip->legacy.read_buf = lotus_fmc100_xnand_read_buf;
	chip->legacy.write_buf = lotus_fmc100_xnand_write_buf;
	chip->legacy.IO_ADDR_R = chip->legacy.IO_ADDR_W = xnand->host->iobase;

	if (xnand->ifmode == LOTUS_FMC_IFMODE_NAND) {
		lotus_fmc100_xnand_set_syncmode(xnand);
		nand_id_table = nand_flash_ids_xm;
	} else
		nand_id_table = spinand_flash_ids_xm;

	for (nand_dev = nand_id_table; nand_dev->name; nand_dev++) {
		if (nand_dev->id_len) {
			if (memcmp(xnand->id, nand_dev->id, nand_dev->id_len))
				continue;
		} else {
			if (nand_dev->dev_id != devid)
				continue;
		}

		break;
	}

	if (!nand_dev->name && xnand->ifmode == LOTUS_FMC_IFMODE_SPINAND &&
	    !lotus_fmc100_spinand_generic_dev(xnand))
		nand_dev = nand_id_table = lotus_fmc100_spinand_generic;

	if (!nand_dev->name)
		return -ENODEV;

	chip->legacy.dummy_controller.ops = &xm_controller_ops;
	ret = nand_scan_with_ids(chip, LOTUS_FMC100_OP_CFG_NUM_CS, nand_id_table);
	if (ret)
		return ret;

	if (xnand->ifmode == LOTUS_FMC_IFMODE_SPINAND) {
		lotus_fmc100_spinand_set_xfer(xnand);
	} else {
		xnand->reg.fmc_pnd_pwidth_cfg = nand_get_clock(
			g_fmc100_nand_rwlatch,
			xnand->id, sizeof(xnand->id));

		lotus_fmc100_set_nand_fast_timing(xnand);
	}

	if (chip->read_retry_type) {
		xnand->read_retry = nand_get_read_retry(chip->read_retry_type);
		if (!xnand->read_retry)
			panic(DEVNAME ": not support read retry type: %d\n", chip->read_retry_type);
	}

	if (xnand->ifmode == LOTUS_FMC_IFMODE_SPINAND) {
		xnand->spinand_drv = spinand_get_drvier(xnand->id,
			sizeof(xnand->id));
		chip->legacy.select_chip(chip, 0);
		xnand->spinand_drv->chip_prepare(xnand->regop);
		chip->legacy.select_chip(chip, -1);
	}

	xnand->blocksize = mtd->erasesize;
	xnand->page_per_block = (xnand->blocksize >> chip->page_shift);

	lotus_fmc100_xnand_sanely_check(mtd, chip, xnand);

	if (xnand->ecc_strength && xnand->pagesize >= SZ_8K)
		xnand->randomizer_en = true;
	else
		xnand->randomizer_en = false;

	/* One more address cycle for devices > 128MiB */
	if (chip->options & NAND_ROW_ADDR_3)
		xnand->erase_addr_cycle = 3;
	else
		xnand->erase_addr_cycle = 2;

	xnand->read_addr_cycle = xnand->erase_addr_cycle + 2;
	xnand->pagebuf = devm_kmalloc(&pdev->dev, mtd->writesize, GFP_KERNEL);
	if (!xnand->pagebuf) {
		pr_err(DEVNAME"out of memory.\n");
		return -EIO;
	}
	xnand->org_pagebuf = xnand->pagebuf;

	xnand->oobbuf = devm_kmalloc(&pdev->dev, mtd->oobsize, GFP_KERNEL);
	if (!xnand->oobbuf) {
		devm_kfree(&pdev->dev, xnand->pagebuf);
		pr_err(DEVNAME"out of memory.\n");
		return -EIO;
	}

	xnand->dev = &pdev->dev;
	xnand->oobsize = mtd->oobsize;
	memset(xnand->oobbuf, 0xFF, xnand->oobsize);

	/* EB bytes locate in the bottom two of CTRL(30) */
	xnand->epmoffset = 30;

#ifdef CONFIG_LOTUS_NAND_FS_MAY_NO_YAFFS2
	if (xnand->ecc_strength == 16) {
		if (xnand->pagesize == SZ_2K) {
			/* EB bits locate in the bottom two of CTRL(6) */
			xnand->epmoffset = 6;
		} else if (xnand->pagesize == SZ_4K) {
			/* EB bit locate in the bottom two of CTRL(14) */
			xnand->epmoffset = 14;
		}
	}
#endif


#define _SET_FUNC(_func)  \
	xnand->mtd_func->_func = mtd->_func, \
	mtd->_func = lotus_fmc100_xnand_mtd##_func;

	/*
	 * mtd->_erase = nand_erase; {
	 *     nand_erase_nand(); {
	 *         nand_check_wp();
	 *         nand_block_checkbad();
	 *         chip->erase() = single_erase(); {
	 *             chip->cmdfunc(mtd, NAND_CMD_ERASE1, -1, page);
	 *             chip->cmdfunc(mtd, NAND_CMD_ERASE2, -1, -1);
	 *             chip->waitfunc(mtd, chip);
	 *         }
	 *     }
	 * }
	 */
	_SET_FUNC(_erase);

	/*
	 * mtd->_read = nand_read(); {
	 *     nand_do_read_ops(); {
	 *         chip->cmdfunc(mtd, NAND_CMD_READ0, 0x00, page) = lotus_fmc100_xnand_cmdfunc();
	 *         chip->ecc.read_page = lotus_fmc100_xnand_read_page();
	 *         nand_wait_ready(); {
	 *             chip->dev_ready = lotus_fmc100_xnand_dev_ready();
	 *         }
	 *     }
	 * }
	 */
//	_SET_FUNC(_read);

	/*
	 * mtd->_write = nand_write(); {
	 *     nand_do_write_ops(); {
	 *         nand_check_wp();
	 *         chip->write_page = nand_write_page(); {
	 *             chip->cmdfunc(mtd, NAND_CMD_SEQIN, 0x00, page);
	 *             chip->ecc.write_page = lotus_fmc100_xnand_write_page();
	 *             chip->cmdfunc(mtd, NAND_CMD_PAGEPROG, -1, -1);
	 *             chip->waitfunc(mtd, chip) = nand_wait(); {
	 *                 chip->dev_ready();
	 *                 chip->read_byte() = lotus_fmc100_xnand_read_byte();
	 *             }
	 *         }
	 *     }
	 * }
	 */
//	_SET_FUNC(_write);
	_SET_FUNC(_panic_write);

	/*
	 * mtd->_read_oob = nand_read_oob() {
	 *     nand_do_read_oob(); {
	 *         chip->ecc.read_oob() = nand_read_oob_std(); {
	 *             chip->cmdfunc(mtd, NAND_CMD_READOOB, 0, page);
	 *             chip->read_buf(mtd, chip->oob_poi, mtd->oobsize) = lotus_fmc100_xnand_read_buf();
	 *         }
	 *         nand_transfer_oob();
	 *         nand_wait_ready();
	 *     }
	 * }
	 */
	_SET_FUNC(_read_oob);


	/*
	 * mtd->_write_oob = nand_write_oob(); {
	 *     nand_do_write_oob(); {
	 *         chip->cmdfunc(mtd, NAND_CMD_RESET, -1, -1);
	 *         nand_fill_oob();
	 *         chip->ecc.write_oob() = nand_write_oob_std(); {
	 *             chip->cmdfunc(mtd, NAND_CMD_SEQIN, mtd->writesize, page);
	 *             chip->write_buf(mtd, buf, length);
	 *             chip->cmdfunc(mtd, NAND_CMD_PAGEPROG, -1, -1);
	 *             chip->waitfunc(mtd, chip);
	 *         }
	 *     }
	 * }
	 */
	_SET_FUNC(_write_oob);

	/*
	 * mtd->_block_isbad = nand_block_isbad(); {
	 *     nand_block_checkbad(); {
	 *         chip->block_bad() = nand_block_bad(); {
	 *             chip->cmdfunc(mtd, NAND_CMD_READOOB, chip->badblockpos, page);
	 *             chip->read_byte();
	 *         }
	 *     }
	 * }
	 */
	_SET_FUNC(_block_isbad);

	/*
	 * mtd->_block_markbad = nand_block_markbad(); {
	 *     nand_block_isbad(); {
	 *         nand_block_checkbad();
	 *     }
	 *     nand_block_markbad_lowlevel(); {
	 *         nand_erase_nand();
	 *         chip->block_markbad = nand_default_block_markbad(); {
	 *             nand_do_write_oob();
	 *         }
	 *     }
	 * }
	 */
	_SET_FUNC(_block_markbad);

#undef _SET_FUNC

	return 0;
}
/******************************************************************************/

static void lotus_fmc100_spinand_resume(struct lotus_fmc_xnand *xnand)
{
	u32 regval;
	struct lotus_fmc_host *lotus_fmc = xnand->host;
	struct nand_chip *chip = xnand->chip;

	mutex_lock(&lotus_fmc->lock);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_CFG);
	regval |= LOTUS_FMC100_CFG_OP_MODE_NORMAL;
	if (xnand->pagesize) {
		regval &= ~LOTUS_FMC100_CFG_PAGE_SIZE_MASK;
		regval |= xnand->reg.fmc_cfg_page_size;
	}
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_CFG);

	lotus_fmc_write(lotus_fmc, LOTUS_FMC100_TIMING_SPI_CFG_DEF, LOTUS_FMC100_TIMING_SPI_CFG);

	lotus_fmc->set_ifmode(lotus_fmc, LOTUS_FMC_IFMODE_SPINAND);
	clk_set_rate(lotus_fmc->clk, lotus_fmc->spinand->clk_rate);

	chip->legacy.select_chip(chip, 0);
	xnand->cmd_reset(xnand);
	xnand->spinand_drv->chip_prepare(xnand->regop);

	writel(lotus_fmc->fmc_crg_value, lotus_fmc->fmc_crg_addr);
	mutex_unlock(&lotus_fmc->lock);
}

static void lotus_fmc100_nand_suspend(struct lotus_fmc_xnand *xnand)
{
	struct lotus_fmc_host *lotus_fmc = xnand->host;

	mutex_lock(&lotus_fmc->lock);

	/* controler disable sync mode. */
	lotus_fmc100_host_set_syncmode(xnand, NULL, 0);

	mutex_unlock(&lotus_fmc->lock);
}

static void lotus_fmc100_nand_resume(struct lotus_fmc_xnand *xnand)
{
	u32 regval;
	struct lotus_fmc_host *lotus_fmc = xnand->host;
	struct nand_chip *chip = xnand->chip;

	mutex_lock(&lotus_fmc->lock);

	regval = lotus_fmc_read(lotus_fmc, LOTUS_FMC100_CFG);
	regval |= LOTUS_FMC100_CFG_OP_MODE_NORMAL;
	if (xnand->pagesize) {
		regval &= ~LOTUS_FMC100_CFG_PAGE_SIZE_MASK;
		regval |= xnand->reg.fmc_cfg_page_size;
	}
	lotus_fmc_write(lotus_fmc, regval, LOTUS_FMC100_CFG);

	lotus_fmc_write(lotus_fmc, xnand->reg.fmc_pnd_pwidth_cfg,
		LOTUS_FMC100_PND_PWIDTH_CFG);

	lotus_fmc->set_ifmode(lotus_fmc, LOTUS_FMC_IFMODE_NAND);
	clk_set_rate(lotus_fmc->clk, lotus_fmc->nand->clk_rate);

	chip->legacy.select_chip(chip, 0);
	lotus_fmc100_xnand_set_syncmode(xnand);
	xnand->cmd_reset(xnand);

	writel(lotus_fmc->fmc_crg_value, lotus_fmc->fmc_crg_addr);
	lotus_fmc100_set_nand_fast_timing(xnand);

	mutex_unlock(&lotus_fmc->lock);
}
/******************************************************************************/

static void lotus_fmc100_spinand_setup(struct lotus_fmc_xnand *xnand)
{
	xnand->regop->read_sr = lotus_fmc100_spinand_read_sr;
	xnand->read_raw_bbm = lotus_fmc100_spinand_read_raw_bbm;
	xnand->cmd_readid = lotus_fmc100_spinand_cmd_readid;
	xnand->cmd_reset = lotus_fmc100_spinand_cmd_reset;
	xnand->cmd_erase = lotus_fmc100_spinand_cmd_erase;

	xnand->resume = lotus_fmc100_spinand_resume;

	xnand->clk_rate = 0; /* min clock do read id, reset.*/
}
/******************************************************************************/

static void lotus_fmc100_nand_setup(struct lotus_fmc_xnand *xnand)
{
	struct lotus_fmc_reg *reg;

	reg = &xnand->reg.read;

	reg->op_cfg = LOTUS_FMC100_OP_CFG_ADDR_NUM(xnand->read_addr_cycle);

	reg->cmd = (NAND_CMD_READSTART << 8) | NAND_CMD_READ0;

	reg->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY;

	reg = &xnand->reg.write;

	reg->op_cfg = LOTUS_FMC100_OP_CFG_ADDR_NUM(xnand->read_addr_cycle);

	reg->cmd = (NAND_CMD_PAGEPROG << 8) | NAND_CMD_SEQIN;

	reg->op_ctrl = LOTUS_FMC100_OP_CTRL_DMA_OP_READY |
		LOTUS_FMC100_OP_CTRL_RW_OP_WRITE;

	xnand->regop->read_sr = lotus_fmc100_nand_read_sr;
	xnand->read_raw_bbm = lotus_fmc100_nand_read_raw_bbm;
	xnand->cmd_readid = lotus_fmc100_nand_cmd_readid;
	xnand->cmd_reset = lotus_fmc100_nand_cmd_reset;
	xnand->cmd_erase = lotus_fmc100_nand_cmd_erase;

	xnand->resume = lotus_fmc100_nand_resume;
	xnand->suspend = lotus_fmc100_nand_suspend;

	xnand->clk_rate = (ulong)(-1); /* max clock do read id, reset */
}
/******************************************************************************/

int lotus_fmc100_xnand_probe(struct platform_device *pdev, struct lotus_fmc_host *host,
			 int ifmode)
{
	int ret;
	struct lotus_fmc_xnand *xnand;
	struct nand_ctrl_info *ctrl_info;
	struct flash_regop_intf *regop_intf;
	int (*read_ahead)(void *, int, int *) = NULL;
	struct flash_cache_create_arg cache_arg = { 0 };

	xnand = devm_kzalloc(&pdev->dev, sizeof(struct lotus_fmc_xnand), GFP_KERNEL);
	if (!xnand) {
		pr_err(DEVNAME"failed to allocate lotus_fmc_xnand structure.\n");
		return -ENOMEM;
	}

	xnand->host = host;
	xnand->chip->priv = xnand;
	xnand->mtd = nand_to_mtd(xnand->chip);
	xnand->mtd->priv = xnand->chip;
	xnand->mtd->name = "nand";
	xnand->mtd->owner = THIS_MODULE;

	xnand->ifmode = ifmode;
	xnand->regop->priv = host;
	xnand->regop->read_reg = lotus_fmc100_read_reg;
	xnand->regop->write_reg = lotus_fmc100_write_reg;
	xnand->regop->wait_device_ready = lotus_fmc100_xnand_wait_device_ready;

	if (ifmode == LOTUS_FMC_IFMODE_NAND) {
		ctrl_info = lotus_fmc100_nand_ctrl_info;

		host->nand = xnand;
		xnand->name = "nand";

		lotus_fmc100_nand_setup(xnand);
	} else if (ifmode == LOTUS_FMC_IFMODE_SPINAND) {
		ctrl_info = lotus_fmc100_spinand_ctrl_info;

		host->spinand = xnand;
		xnand->name = "spinand";

		lotus_fmc100_spinand_setup(xnand);
	} else
		panic(DEVNAME": invalid ifmode:%d\n", ifmode);

	host->set_ifmode(host, ifmode);

	/* force change clock rate when it call set_ifmode next time. */
	host->set_ifmode(host, LOTUS_FMC_IFMODE_INVALID);

	lotus_fmc100_xnand_select_chip(xnand->chip, 0);
	xnand->cmd_reset(xnand);
	xnand->cmd_readid(xnand);
	if (!xnand->id[0] || (xnand->id[0] == 0xff) || (xnand->id[0] == xnand->id[1]))
		goto fail;

	xnand->ecc_strength =
		lotus_fmc100_ecc_strength_reg(host->reg.fmc_cfg_ecc_type, false);
	xnand->pagesize = lotus_fmc100_pagesize_reg(host->reg.fmc_cfg_page_size, false);

	xnand->reg.fmc_cfg_ecc_type = host->reg.fmc_cfg_ecc_type;
	xnand->reg.fmc_cfg_page_size = host->reg.fmc_cfg_page_size;

	xnand->ctrl_info = nand_get_ctrl_info(ctrl_info, xnand->pagesize,
		xnand->ecc_strength);
	if (!xnand->ctrl_info) {
		/*
		 * when spi-nor on board, host will find a invalid spi-nand, and goto here
		 * we ignore this error.
		  */
		printk(DEVNAME": invalid pagesize(%d) or ecc_strength(%d).\n",
			xnand->pagesize, xnand->ecc_strength);
		goto fail;
	}

	if (lotus_fmc100_xnand_probe_device(pdev, xnand))
		goto fail;

	if (ifmode == LOTUS_FMC_IFMODE_NAND && xnand->manuf != NAND_MFR_AMD)
		read_ahead = lotus_fmc100_nand_read_ahead;

	cache_arg.name = xnand->name;
	cache_arg.totalsize = xnand->mtd->size;
	cache_arg.blocksize = xnand->blocksize;
	cache_arg.pagesize = xnand->pagesize;
	cache_arg.nr_cache = 32; /* 32 */
	cache_arg.read_ahead = read_ahead;
	cache_arg.read_ahead_args = (void*)xnand;
	xnand->cache = flash_cache_create(&cache_arg);
	if (!xnand->cache)
		goto fail;

	xnand->stats = flash_stats_create(xnand->name, xnand->pagesize,
					xnand->mtd->erasesize, xnand->mtd->size,
					xnand->ctrl_info->nr_ecc_sect,
					(xnand->read_retry ? xnand->read_retry->count : 0));
	if (xnand->stats == NULL) {
		flash_cache_destory(xnand->cache);
		goto fail;
	}

	ret = mtd_device_parse_register(xnand->mtd, NULL, NULL, NULL, 0);
	if (ret) {
		flash_cache_destory(xnand->cache);
		goto fail;
	}

	regop_intf = &xnand->regop_intf;

	strncpy(regop_intf->name, xnand->name, sizeof(regop_intf->name) - 1);

	regop_intf->sz_buf  = host->sz_iobase;
	regop_intf->args    = xnand;
	regop_intf->regop   = xnand->regop;
	regop_intf->open    = lotus_fmc100_xnand_regop_open;
	regop_intf->release = lotus_fmc100_xnand_regop_release;
	regop_intf_create(regop_intf);

	return 0;

fail:
	devm_kfree(&pdev->dev, xnand);

	if (ifmode == LOTUS_FMC_IFMODE_NAND)
		host->nand = NULL;
	else if (ifmode == LOTUS_FMC_IFMODE_SPINAND)
		host->spinand = NULL;

	return -ENODEV;
}

int lotus_fmc100_spinand_read_reg(struct nand_chip *chip, u8 reg, u8 *val)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct flash_regop *regop = xnand->regop;
	struct flash_regop_info info = {0};

	lotus_fmc100_xnand_select_chip(chip, 0);

	info.priv = regop ->priv;
	info.cmd = SPINAND_OP_RDSR;
	info.nr_cmd = 1;
	info.addr_cycle = 1;
	info.buf = val;
	info.sz_buf = 1;
	info.addrl = reg;
	regop->read_reg(&info);

	return 0;
}
EXPORT_SYMBOL_GPL(lotus_fmc100_spinand_read_reg);

int lotus_fmc100_spinand_wrtie_reg(struct nand_chip *chip, u8 reg, u8 val)
{
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct flash_regop *regop = xnand->regop;
	struct flash_regop_info info = {0};

	lotus_fmc100_xnand_select_chip(chip, 0);

	info.priv = regop ->priv;
	info.cmd = SPINAND_OP_WRSR;
	info.nr_cmd = 1;
	info.addr_cycle = 1;
	info.buf = &val;
	info.sz_buf = 1;
	info.addrl = reg;
	regop->write_reg(&info);

	return 0;
}
EXPORT_SYMBOL_GPL(lotus_fmc100_spinand_wrtie_reg);


int lotus_fmc100_spinand_cmd_opt(struct mtd_info *mtd, struct mtd_cmd_opt *cmd_opt)
{
	struct flash_regop_info info = {0};

	struct nand_chip *chip = (struct nand_chip *)mtd->priv;
	struct lotus_fmc_xnand *xnand = (struct lotus_fmc_xnand *)chip->priv;
	struct flash_regop *regop = xnand->regop;

	nand_get_device(chip);
	nand_select_target(chip, 0);

	info.priv = regop->priv;
	info.cmd = cmd_opt->cmd;
	info.nr_cmd = 1;
	info.addrl = cmd_opt->addr;
	info.addr_cycle = cmd_opt->addr_cycle;
	info.dummy = cmd_opt->dummy;
	info.buf = cmd_opt->data;
	info.sz_buf = cmd_opt->data_len;

	if (cmd_opt->op)
		regop->write_reg(&info);
	else
		regop->read_reg(&info);

	nand_deselect_target(chip);
	nand_release_device(chip);

	return 0;
}
EXPORT_SYMBOL_GPL(lotus_fmc100_spinand_cmd_opt);


