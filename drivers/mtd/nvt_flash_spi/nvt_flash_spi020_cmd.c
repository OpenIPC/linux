#include <linux/module.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/nand.h>
#include <linux/mtd/partitions.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/slab.h>
#include <mach/drvdump.h>
#include <plat/pad.h>
#include "nvt_flash_spi020_reg.h"
#include "nvt_flash_spi020_int.h"
#ifndef CONFIG_OPENIPC_FLASH_WIDTH
#define CONFIG_OPENIPC_FLASH_WIDTH 1
#endif
/* OPENIPC_FLASH_WIDTH below 4 is the vendor's FLASH_ONLY_DUAL, and 1 narrows that to one line */
#if CONFIG_OPENIPC_FLASH_WIDTH < 4 && !defined(CONFIG_FLASH_ONLY_DUAL)
#define CONFIG_FLASH_ONLY_DUAL 1
#endif
#if CONFIG_OPENIPC_FLASH_WIDTH >= 2
#define OPENIPC_NARROW_CACHE_READ	SPINAND_CMD_CACHE_READX2
#define OPENIPC_NARROW_SPI_IO		NAND_SPI_DUAL_MODE
#define OPENIPC_NARROW_FCTRL_IO		FCTRL_IO_DUAL
#define OPENIPC_NARROW_NOR_READ		SPI_NOR_DUAL_READ
#else
#define OPENIPC_NARROW_CACHE_READ	SPINAND_CMD_CACHE_READ
#define OPENIPC_NARROW_SPI_IO		NAND_SPI_NORMAL_DUPLEX_MODE
#define OPENIPC_NARROW_FCTRL_IO		FCTRL_IO_SERIAL
#define OPENIPC_NARROW_NOR_READ		SPI_NOR_NORMAL_READ
#endif

static struct drv_nand_dev_info drvdump_info;
u32 gSPINOR_DTR_TYPE = NANDCTRL_SDR_TYPE;

typedef enum {
	FLASH_ADDR_SIZE_3BYTES,
	FLASH_ADDR_SIZE_4BYTES,

	FLASH_ADDR_SIZE_COUNT,

	ENUM_DUMMY4WORD(FLASH_ADDR_SIZE_ENUM)

} FLASH_ADDR_SIZE_ENUM;

typedef enum {
	FLASH_WIDTH_1BIT,
	FLASH_WIDTH_2BITS,
	FLASH_WIDTH_4BITS,

	FLASH_WIDTH_COUNT,

	ENUM_DUMMY4WORD(FLASH_WIDTH_ENUM)

} FLASH_WIDTH_ENUM;

#if defined(CONFIG_MTD_SPI020NAND) && defined(CONFIG_MTD_SPI020NOR)
struct nvt_flash *store_dev;
struct drv_nand_dev_info *store_info;
static int log_cs = 0;

static irqreturn_t common_flash_irq(int irq, void *dev_id)
{
	struct drv_nand_dev_info *info;
	union CMD_QUEUE_4TH_REG q4th_reg;

	if (log_cs)
		info = store_info;
	else
		info = store_dev->info;

	q4th_reg.reg = NAND_GETREG(info, CMD_QUEUE_4TH_REG_OFS);

	if (q4th_reg.bit.CS_SEL)
		info = store_info;
	else
		info = store_dev->info;

	info->nand_int_status = NAND_GETREG(info, INT_STS_REG_OFS);
	if (info->nand_int_status) {
		NAND_SETREG(info, INT_STS_REG_OFS, info->nand_int_status);
		complete(&info->cmd_complete);
		return IRQ_HANDLED;
	} else
		return IRQ_NONE;
}
#endif

int request_common_irq(unsigned int irq, irq_handler_t handler, unsigned long flags,
	    const char *name, void *dev, u32 cs)
{
#if defined(CONFIG_MTD_SPI020NAND) && defined(CONFIG_MTD_SPI020NOR)
	static int block = 0;

	if (cs)
		store_info = dev;
	else
		store_dev = dev;

	if (!block) {
		block = 1;
		log_cs = cs;
		return request_irq(irq, common_flash_irq, flags, name, dev);
	}

	return 0;
#else
	return request_irq(irq, handler, flags, name, dev);
#endif
}

/*
	Unlock SPI NAND block protect
*/
static ER spi_nand_unlock_BP(struct drv_nand_dev_info *info)
{
        FTSPI_TRANS_T trans = {0};
        UINT8 buffer[1];

	ER ret = E_OK;

	if (info->flash_info->spi_nand_status.block_unlocked == FALSE) {
		/*
		___|cmd(0x1F)|___|SR(0x01)(row byte0)|___|SR(0x0)(row byte1)|____
		*/
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_SET_FEATURE;
		trans.flash_addr = SPINAND_FEATURE_BLOCK_LOCK;
		trans.flash_addr_count = 1;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_WRITE;
		trans.data_len = 1;
		ret = nand_host_issue_transfer(info, &trans);

		if (ret == E_OK)
			info->flash_info->spi_nand_status.block_unlocked = TRUE;
	}

	return ret;
}

static ER spiNand_wait_status(struct drv_nand_dev_info *info, UINT32 feature, UINT32 sts_reg, UINT8 *p_status)
{
	ER ret = E_OK;
	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_POLLING_STATUS;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = feature;
		trans.flash_addr = sts_reg;
		trans.flash_addr_count = 1;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_READ;
		trans.data_len = 0;     // must be 0 when read status
		trans.p_status = p_status;
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}


/*
	SPI NAND read page(SPI Single page read)

	@return
		- @b E_OK: success
		- @b E_OACV: already closed
		- @b E_NOMEM: read range exceed flash page
		- @b Else: fail
*/
static ER spiNand_readPage(struct drv_nand_dev_info *info, uint32_t uiRowAddr,
			uint32_t uiColAddr, uint8_t* pBuf, uint32_t uiBufSize)
{
	FTSPI_TRANS_T trans = {0};
	UINT8 buffer[1];
	UINT8 ucStatus;
	UINT32 uiPageCnt;
	UINT32 *pulBuf = (UINT32 *)pBuf;
	ER ret = E_OK;

	do {
		uiPageCnt = uiBufSize / info->flash_info->page_size;

		if (uiPageCnt == 1 && ((uiColAddr+uiBufSize) > (info->flash_info->page_size + info->flash_info->oob_size))) {
			pr_err("col addr 0x%08x, buf size 0x%08x exceed 0x%08x + 0x%08x\r\n",
				(int32_t)uiColAddr, (int32_t)uiBufSize, info->flash_info->page_size, info->flash_info->oob_size);
			ret = E_NOMEM;
			break;
		} else {
			if(uiBufSize % info->flash_info->page_size != 0 && uiColAddr != info->flash_info->page_size) {
				pr_err("uiBufSize[0x%08x] not multiple of page size[0x%08x]\r\n",
				uiBufSize, info->flash_info->page_size);
				ret = E_SYS;
				break;
			}
		}

		// Issue page read command
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_PAGE_READ;
		trans.flash_addr  = uiRowAddr;
		trans.flash_addr_count = 3;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_len = 0;
		trans.data_dir = FIFO_DIR_WRITE;
		trans.data_buf = (UINT32)buffer;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}

		ret = spiNand_wait_status(info, SPINAND_CMD_GET_FEATURE, SPINAND_FEATURE_STATUS, &ucStatus);

		if (ret != E_OK) {
			pr_err("%s: wait status fail\r\n", __func__);

			do {
				ER ret2 = E_OK;

				memset(&trans, 0, sizeof(trans));
				trans.cs_sel = info->flash_info->chip_sel;
				trans.ctrl_mode = FCTRL_OP_READ_STATUS;
				trans.io_mode = FCTRL_IO_SERIAL;
				trans.command = SPINAND_CMD_GET_FEATURE;
				trans.flash_addr = SPINAND_FEATURE_STATUS;
				trans.flash_addr_count = 1;
				buffer[0] = 0x00;       // write 0 to flash register
				trans.data_buf = (UINT32)buffer;
				trans.data_dir = FIFO_DIR_READ;
				trans.data_len = 0;     // must be 0 when read status
				trans.p_status = (void*)&ucStatus;
				ret2 = nand_host_issue_transfer(info, &trans);
			} while (0);

			printk("%s: retry status 0x%x\r\n", __func__, (int)ucStatus);
			if (ucStatus & 0x01)
				return ret;
		}

		// Issue read from cache command
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
#ifndef CONFIG_FLASH_ONLY_DUAL
		trans.io_mode = FCTRL_IO_QUAD;
		trans.command = SPINAND_CMD_CACHE_READX4;
#else
		trans.io_mode = OPENIPC_NARROW_FCTRL_IO;
		trans.command = OPENIPC_NARROW_CACHE_READ;
#endif
		trans.dummy_cyles = 8;
		if(info->flash_info->plane_flags) {
			if((uiRowAddr & 0x40) == 0x40) {
				trans.flash_addr  = (uiColAddr | (1<<12));
			} else {
				trans.flash_addr  = uiColAddr;
			}
		} else {
			trans.flash_addr  = uiColAddr;
		}
		trans.flash_addr_count = 2;
		trans.data_len = uiBufSize;
		trans.data_dir = FIFO_DIR_READ;
		trans.data_buf = (UINT32)pulBuf;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}
	} while (0);

	return ret;
}

/*
	SPI NAND program page

	@param[in] uiRowAddr        row address
	@param[in] uiColAddr        column address
	@param[in] pBuf             buffer to be programmed
	@param[in] uiBufSize        buffer size
	@param[in] pSpareBuf        buffer to be programmed on spare
	@param[in] uiSpareSize      buffer size of pSpareBuf

	@return
		- @b E_OK: success
		- @b E_OACV: already closed
		- @b E_NOMEM: program range exceed flash page
		- @b Else: fail
*/
static ER spiNand_programPage(struct drv_nand_dev_info *info, UINT32 uiRowAddr, UINT32 uiColAddr, UINT32 uiBufSize, UINT8* pSpareBuf, UINT32 uiSpareSize)
{
	FTSPI_TRANS_T trans = {0};
	UINT8 buffer[1];
	UINT8 ucStatus;
	UINT32 *pulBuf = (UINT32 *)(info->data_buff + uiColAddr);
	ER ret = E_OK;

	do {
		ret = spi_nand_unlock_BP(info);
		if (ret != E_OK)
			break;

		// write enable
		// ___|cmd|___ = 0x07 command cycle only
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_WEN;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_WRITE;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}

		// Issue program load command
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
#ifndef CONFIG_FLASH_ONLY_DUAL
		if (info->flash_info->spi_nand_status.quad_program) {
			trans.io_mode = FCTRL_IO_QUAD;
			trans.command = SPINAND_CMD_PROGRAM_LOADX4;
		} else {
			trans.io_mode = FCTRL_IO_SERIAL;
			trans.command = SPINAND_CMD_PROGRAM_LOAD;
		}
#else
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_PROGRAM_LOAD;
#endif
		if(info->flash_info->plane_flags) {
			if((uiRowAddr & 0x40) == 0x40) {
				trans.flash_addr  = (uiColAddr | (1<<12));
			} else {
				trans.flash_addr  = uiColAddr;
			}
		} else {
			trans.flash_addr  = uiColAddr;
		}
		trans.flash_addr_count = 2;
		trans.data_len = uiBufSize;
		trans.data_dir = FIFO_DIR_WRITE;
		trans.data_buf = (UINT32)pulBuf;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}

		// Issue program execute command
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_PROGRAM_EXE;
		trans.flash_addr = uiRowAddr;
		trans.flash_addr_count = 3;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}

		spiNand_wait_status(info, SPINAND_CMD_GET_FEATURE, SPINAND_FEATURE_STATUS, &ucStatus);

		if (ucStatus & SPINAND_FEATURE_STATUS_ERASE_FAIL) {
			pr_err("erase/program block fail 0x%x\r\n", uiRowAddr);
			ret = E_SYS;
		}
	} while (0);

	return ret;
}
/*
	Reset NAND flash

	Send reset command to NAND flash

	@return
		- @b E_SYS      Status fail
		- @b E_TMOUT    Controller timeout
		- @b E_OK       Operation success

	@note for nand_CmdComplete()
*/
int nand_cmd_reset(struct drv_nand_dev_info *info)
{
	FTSPI_TRANS_T trans = {0};

	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = FCTRL_IO_SERIAL;
	trans.command = SPINAND_CMD_RESET;
	trans.data_len = 0;
	trans.data_dir = FIFO_DIR_WRITE;

	return nand_host_issue_transfer(info, &trans);
}


/*
	Read status command

	Send read status command to NAND flash

	@return
		- @b E_SYS      Status fail
		- @b E_TMOUT    Controller timeout
		- @b E_OK       Operation success

	@note for nand_CmdComplete()
*/
int nand_cmd_read_status(struct drv_nand_dev_info *info, uint32_t set)
{
	int ret;
	uint32_t status = 0;
	uint32_t spi_cmd = 0;

	if (set == NAND_SPI_STS_FEATURE_1)
		spi_cmd = SPINAND_FEATURE_BLOCK_LOCK;
	else if (set == NAND_SPI_STS_FEATURE_2)
		spi_cmd = SPINAND_FEATURE_OPT;
	else if (set == NAND_SPI_STS_FEATURE_4)
		spi_cmd = SPINAND_FEATURE_STATUS_ECC_UNCORR_ERR;
	else
		spi_cmd = SPINAND_FEATURE_STATUS;

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_READ_STATUS;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_GET_FEATURE;
		trans.flash_addr = spi_cmd;
		trans.flash_addr_count = 1;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_READ;
		trans.data_len = 0;     // must be 0 when read status
		trans.p_status = (void*)&status;
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	if(ret == E_OK)
		memcpy(info->data_buff + info->buf_start, &status, 1);

	return status;
}


/*
	Write status command

	Send write status command to NAND flash

	@return
		- @b E_SYS      Status fail
		- @b E_TMOUT    Controller timeout
		- @b E_OK       Operation success

	@note for nand_CmdComplete()
*/
int nand_cmd_write_status(struct drv_nand_dev_info *info, u32 set, u32 status)
{
	int ret;
	uint32_t spi_cmd = 0;

	if (set == NAND_SPI_STS_FEATURE_1)
		spi_cmd = SPINAND_FEATURE_BLOCK_LOCK;
	else if (set == NAND_SPI_STS_FEATURE_2)
		spi_cmd = SPINAND_FEATURE_OPT;
	else
		spi_cmd = SPINAND_FEATURE_STATUS;

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_SET_FEATURE;
		// combine 1 byte address + 1 byte status to pesudo 2 byte address
		trans.flash_addr = (spi_cmd<<8) | status;
		trans.flash_addr_count = 2;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_WRITE;
		trans.data_len = 0;     // must be 0 when read status
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}

/*
	Erase block command.

	Issue erase block command of NAND controller
	@note block_num is the physical block number instead of the address.

	@param[in] block_num   which physical block number want to erase
	@return success or fail
		- @b E_OK:     Erase operation success
		- @b E_TMOUT   Time out
		- @b E_SYS:    Erase operation fail
*/
int nand_cmd_erase_block(struct drv_nand_dev_info *info, uint32_t block_address)
{
	FTSPI_TRANS_T trans = {0};
	UINT8 buffer[1];
	UINT8 ucStatus;
	ER ret = E_OK;

	do {
		ret = spi_nand_unlock_BP(info);
		if (ret != E_OK)
			break;

		// write enable
		// ___|cmd|___ = 0x07 command cycle only
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_WEN;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_WRITE;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}

		// Issue erase command
		memset(&trans, 0, sizeof(trans));
		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = SPINAND_CMD_BLK_ERASE;
		trans.flash_addr = block_address;
		trans.flash_addr_count = 3;
		trans.data_dir = FIFO_DIR_WRITE;
		ret = nand_host_issue_transfer(info, &trans);
		if (ret != E_OK) {
			break;
		}

		spiNand_wait_status(info, SPINAND_CMD_GET_FEATURE, SPINAND_FEATURE_STATUS, &ucStatus);

		if (ucStatus & SPINAND_FEATURE_STATUS_ERASE_FAIL) {
			pr_debug("Erase block fail 0x%08x\r\n", block_address);
			ret = E_SYS;
		}

		if(ucStatus & SPINAND_FEATURE_STATUS_ERASE_FAIL) {
			ret = E_SYS;
			break;
		}

	} while (0);

	return ret;
}
/*
	Read device ID.

	@return Device ID
*/
int nand_cmd_read_id(uint8_t * card_id, struct drv_nand_dev_info *info)
{
	FTSPI_TRANS_T trans = {0};

	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = FCTRL_IO_SERIAL;
	trans.command = SPINAND_CMD_JEDECID;
	if (info->flash_type == NANDCTRL_SPI_NAND_TYPE) {
		trans.flash_addr = 0;
		trans.flash_addr_count = 1;
	}
	trans.data_buf = (UINT32)card_id;
	trans.data_dir = FIFO_DIR_READ;
	trans.data_len = 4;

	return nand_host_issue_transfer(info, &trans);
}

/*
    Read ECC corrected bits

    @return correct bits
*/

int nand_cmd_read_flash_ecc_corrected(struct drv_nand_dev_info *info)
{
#if 0
    	struct smc_setup_trans transParam;
	uint8_t  ecc_bits[4];

	transParam.colAddr = 0;
	transParam.rowAddr = 0;
	transParam.fifoDir = _FIFO_READ;
	transParam.transMode = _PIO_MODE;
	transParam.type = _READ_ID;
	transParam.uiCS	= 0;

	nand_host_setup_transfer(info, &transParam, 0, 4, _SINGLE_PAGE);

	nand_host_send_command(info, SPINAND_CMD_MXIC_READ_ECC, FALSE);

	nand_host_receive_data(info, &ecc_bits[0], 4, _PIO_MODE);

	return ecc_bits[0] & 0xF;
#else
	return 0;
#endif
}

/*
	Wait SPI flash ready

	Wait SPI flash returned to ready state

	@param[in] uiWaitMs     Timeout setting. (Unit: ms)

	@return
		- @b E_OK: success
		- @b Else: fail. Maybe timeout.
*/
static ER spiflash_waitReady(struct drv_nand_dev_info *info, u8 * ucStatus)
{
	ER              ret = E_OK;

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_POLLING_STATUS;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = FLASH_CMD_RDSR;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_READ;
		trans.data_len = 0;     // must be 0 when read status
		trans.p_status = ucStatus;
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}

static ER spi_nor_send_cmd(struct drv_nand_dev_info *info, UINT8 cmd)
{
	FTSPI_TRANS_T trans = {0};

	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = FCTRL_IO_SERIAL;
	trans.command = cmd;
	trans.data_len = 0;
	trans.data_dir = FIFO_DIR_WRITE;

	return nand_host_issue_transfer(info, &trans);
}

static ER spiNor_getStatus(struct drv_nand_dev_info *info, UINT32 uiSet, UINT8 *p_status)
{
	UINT32          spi_cmd = 0;
	ER              ret = E_OK;

	if (uiSet == NAND_SPI_NOR_STS_RDSR_1) {
		spi_cmd = FLASH_CMD_RDSR;
	} else if (uiSet == NAND_SPI_NOR_STS_RDSR_2) {
		spi_cmd = FLASH_CMD_RDSR2;
	} else if (uiSet == NAND_SPI_NOR_STS_RDSR_3) {
		spi_cmd = FLASH_CMD_RDSR3;
	} else {
		pr_err("%s: unknow cmd set %d\r\n", __func__, (int)(uiSet));
		return E_SYS;
	}

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_READ_STATUS;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = spi_cmd;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_READ;
		trans.data_len = 0;     // must be 0 when read status
		trans.p_status = p_status;
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}

static ER spiNor_setStatus(struct drv_nand_dev_info *info, UINT32 uiSet, UINT8 ucStatus)
{
	UINT32              spi_cmd = 0;
	ER                  ret = E_OK;

	if (uiSet == NAND_SPI_NOR_STS_WRSR_1) {
		spi_cmd = FLASH_CMD_WRSR;
	} else {
		spi_cmd = FLASH_CMD_WRSR2;
	}

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = spi_cmd;
		trans.flash_addr = ucStatus;
		trans.flash_addr_count = 1;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_WRITE;
		trans.data_len = 0;     // must be 0 when read status
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}


static ER spiflash_disableWriteLatch(struct drv_nand_dev_info *info)
{
	return spi_nor_send_cmd(info, FLASH_CMD_WRDI);
}

static ER spiflash_enableWriteLatch(struct drv_nand_dev_info *info)
{
	UINT8 uiWord = 0;
	ER  ret;

	do {
		spiNor_getStatus(info, NAND_SPI_NOR_STS_RDSR_1, &uiWord);

		uiWord &= ~(FLASH_STATUS_WP_BITS | FLASH_STATUS_WEL_BITS);

		ret = spi_nor_send_cmd(info, FLASH_CMD_EWSR);
		if (ret != E_OK) {
			pr_err("%s: EWSR fail\r\n", __func__);
			return ret;
		}

		ret = spiNor_setStatus(info, NAND_SPI_NOR_STS_WRSR_1, uiWord);

		if (ret != E_OK) {
			break;
		}

		spiNor_getStatus(info, NAND_SPI_NOR_STS_RDSR_1, &uiWord);

		ret = spi_nor_send_cmd(info, FLASH_CMD_WREN);
		if (ret != E_OK) {
			pr_err("%s: WREN fail\r\n", __func__);
			break;
		}
	} while (0);
	return ret;
}
/*
	Read pages.

	@param[out] buffer Buffer address
	@param pageAddress The address of the page. Only (n * g_pNandInfo->uiBytesPerPageData) will be valid.
			Beware that the max accessible size is 4GB.  One should use nand_readOperation2() instead.
	@param numPage How many pages
	@return
		- @b E_OK       read operation success
		- @b E_PAR      parameter error
		- @b E_SYS
*/
int nand_cmd_read_operation(struct drv_nand_dev_info *info, int8_t * buffer, uint32_t pageAddress, uint32_t numPage)
{
	const struct nvt_nand_flash *f = info->flash_info;

	return spiNand_readPage(info, pageAddress / f->page_size, 0, (uint8_t *)buffer, numPage*f->page_size);
}


/*
	Write pages.(single page operation)

	@param buffer      Buffer address
	@param pageAddress The address of the page. Only (n * g_pNandInfo->uiBytesPerPageData) will be valid.
		Beware that the max accessible size is 4GB.  One should use write_readOperation2() instead.
	@param numPage     How many pages
	@return E_OK or E_SYS
*/
int nand_cmd_write_operation_single(struct drv_nand_dev_info *info, uint32_t pageAddress, uint32_t column)
{
	const struct nvt_nand_flash *f = info->flash_info;
	uint32_t buf_len = info->buf_count - column;

	return spiNand_programPage(info, pageAddress / f->page_size, column, buf_len, 0, 0);
}

/*
	Read the spare data from a page for debug.

	@param[out] spare0  The value of Spare Area Read Data Register 0
	@param[out] spare1  The value of Spare Area Read Data Register 1
	@param[out] spare2  The value of Spare Area Read Data Register 2
	@param[out] spare3  The value of Spare Area Read Data Register 3
	@param pageAddress The address of the page
	@return
		- @b E_OK       read spare success
		- @b E_SYS      read spare operation fail(status fail)
		- @b E_CTX      read spare encounter ecc uncorrect error(Only if Reed solomon ecc usage)
*/
int nand_cmd_read_page_spare_data(struct drv_nand_dev_info *info, int8_t *buffer, uint32_t page_address)
{
	const struct nvt_nand_flash *f = info->flash_info;

	return spiNand_readPage(info, page_address / f->page_size, f->page_size, (uint8_t *)buffer, f->oob_size);
}

/*
    Read the largest number of ecc corrected bits
*/
int nand_cmd_read_ecc_corrected(struct drv_nand_dev_info *info)
{
#if 0
	union T_NAND_RSERR_STS0_REG reg_correct = {0};
	u8 correct_count = 0;

	reg_correct.Reg = NAND_GETREG(info, NAND_RSERR_STS0_REG_OFS);

	/*Read the largest number of correct bits*/
	correct_count = reg_correct.Bit.SEC0_ERR_STS;
	if (reg_correct.Bit.SEC1_ERR_STS > correct_count)
		correct_count = reg_correct.Bit.SEC1_ERR_STS;

	if (reg_correct.Bit.SEC2_ERR_STS > correct_count)
		correct_count = reg_correct.Bit.SEC2_ERR_STS;

	if (reg_correct.Bit.SEC3_ERR_STS > correct_count)
		correct_count = reg_correct.Bit.SEC3_ERR_STS;

	return correct_count;
#else
	return 0;
#endif
}

/*
	Dummy read command

	Dummy read command

	@return
		- @b E_SYS      Status fail
		- @b E_TMOUT    Controller timeout
		- @b E_OK       Operation success

	@note for nand_cmd_wait_complete()
*/
int nand_cmd_dummy_read(struct drv_nand_dev_info *info)
{
	return 0;
}

int spinor_erase_sector(struct drv_nand_dev_info *info, u8 cmd, u32 addr)
{
	FTSPI_TRANS_T trans = {0};
	UINT8 ucSts;
	ER  ret;

	ret = spiflash_waitReady(info, &ucSts);
	if (ret != E_OK) {
		pr_err("%s: wait ready before erase fail\r\n", __func__);
		return ret;
	}

	ret = spiflash_enableWriteLatch(info);
	if (ret != E_OK) {
		pr_err("%s: enable write latch fail\r\n", __func__);
		return ret;
	}

	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = FCTRL_IO_SERIAL;
	if (info->flash_info->device_size > SPI_FLASH_16MB_BOUN) {
		trans.flash_addr_count = 4;
	} else {
		trans.flash_addr_count = 3;
	}

	trans.command = cmd;
	trans.flash_addr = addr;
	trans.data_dir = FIFO_DIR_WRITE;

	ret = nand_host_issue_transfer(info, &trans);

	spiflash_waitReady(info, &ucSts);

	spiflash_disableWriteLatch(info);

	return ret;
}


/*
	Read SPI flash data

	Read data from SPI flash.

	@param[in] byte_addr   Byte address of flash.
	@param[in] byte_size   Byte size of read data.
	@param[out] pbuf        Pointer point to store read data

	@return
		- @b E_OK: erase success
		- @b E_CTX: driver not opened
		- @b Else: read fail
*/
int spinor_pio_operation(struct drv_nand_dev_info *info, u32 byte_addr, u32 byte_size, u8 *pbuf)
{
	FTSPI_TRANS_T trans = {0};
	FLASH_ADDR_SIZE_ENUM idx_addr_bytes = 0;
	FLASH_WIDTH_ENUM idx_bus_width = 0;
	DTR_TYPE_SEL idx_xdr = 0;
	ER ret = E_OK;
	//    const UINT32 FLASH_ADDR_3BYTES = 0;
	//    const UINT32 FLASH_ADDR_4BYTES = 1;
	//    const UINT32 FLASH_WIDTH_1BIT = 0;
	//    const UINT32 FLASH_WIDTH_2BITS = 1;
	//    const UINT32 FLASH_WIDTH_4BITS = 2;
	const UINT32 v_flash_read_cmd[DTR_TYPE_NUM][FLASH_WIDTH_COUNT][FLASH_ADDR_SIZE_COUNT] = {
		// SDR
		{
			// 1 bit
			{   FLASH_CMD_READ,             FLASH_CMD_READ_4BYTE},
			// 2 bit (dual)
			{   FLASH_CMD_DUAL_READ,        FLASH_CMD_DUAL_READ_4BYTE},
			// 4 bit (quad)
			{   FLASH_CMD_QUAD_READ_NORMAL, FLASH_CMD_QUAD_READ_NORMAL_4BYTE},
		},
		// DTR
		{
			// 1 bit
			{   FLASH_CMD_DTR_FASTREAD,     FLASH_CMD_DTR_FASTREAD},
			// 2 bit (dual)
			{   FLASH_CMD_DTR_DUAL_READ,    FLASH_CMD_DTR_DUAL_READ},
			// 4 bit (quad)
			{   FLASH_CMD_DTR_QUAD_READ,    FLASH_CMD_DTR_QUAD_READ},
		},
	};
	const FCTRL_IO_MODE v_io_mode[DTR_TYPE_NUM][FLASH_WIDTH_COUNT] = {
		// SDR
		{
			FCTRL_IO_SERIAL,
			FCTRL_IO_DUAL,
			FCTRL_IO_QUAD
		},
		// DTR
		{
			FCTRL_IO_SERIAL,
			FCTRL_IO_DUAL_IO,
			FCTRL_IO_QUAD_IO
		}
	};
	const UINT32 v_dummy_cycles[DTR_TYPE_NUM][FLASH_WIDTH_COUNT] = {
		// SDR
		{
			0,
			8,
			8
		},
		// DTR
		{
			6,
			4,
			7
		},
	};
	const INT32 v_conti_mode[DTR_TYPE_NUM][FLASH_WIDTH_COUNT] = {
		// SDR
		{
			-1,     // -1 stands for no continous mode
			-1,
			-1
		},
		// DTR
		{
			-1,
			0xFF,
			0xFF
		},
	};

	if (gSPINOR_DTR_TYPE == NANDCTRL_SDR_TYPE) {
		idx_xdr = NANDCTRL_SDR_TYPE;
	} else {
		idx_xdr = NANDCTRL_DTR_TYPE;
	}


	//
	// Generate host/flash bus width capabilities
	//
	if (info->flash_info->nor_read_mode == SPI_NOR_QUAD_READ) {
		idx_bus_width = FLASH_WIDTH_4BITS;
	} else if (info->flash_info->nor_read_mode == SPI_NOR_DUAL_READ) {
		idx_bus_width = FLASH_WIDTH_2BITS;
	} else {
		idx_bus_width = FLASH_WIDTH_1BIT;
	}

	if (info->flash_info->device_size > SPI_FLASH_16MB_BOUN) {
		idx_addr_bytes = FLASH_ADDR_SIZE_4BYTES;
	} else {
		idx_addr_bytes = FLASH_ADDR_SIZE_3BYTES;
	}

	// Issue read from cache command
	memset(&trans, 0, sizeof(trans));
	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = v_io_mode[idx_xdr][idx_bus_width];
	trans.command = v_flash_read_cmd[idx_xdr][idx_bus_width][idx_addr_bytes];
	if (gSPINOR_DTR_TYPE == NANDCTRL_DTR_TYPE) {
		trans.flash_addr_count = 3;	// still not implement, force 3 byte addr
	} else {
		trans.flash_addr_count = (idx_addr_bytes==FLASH_ADDR_SIZE_4BYTES)?4:3;
	}
	trans.dummy_cyles = v_dummy_cycles[idx_xdr][idx_bus_width];
	trans.flash_addr  = byte_addr;
	trans.data_len = byte_size;
	trans.data_dir = FIFO_DIR_READ;
	trans.data_buf = (UINT32)pbuf;
	if (v_conti_mode[idx_xdr][idx_bus_width] != -1) {
		trans.is_conti_mode = TRUE;
		trans.conti_mode = (UINT32)v_conti_mode[idx_xdr][idx_bus_width];
	}

	if (gSPINOR_DTR_TYPE == NANDCTRL_DTR_TYPE) {
		trans.xdr_sel = FCTRL_DDR;
	}
	ret = nand_host_issue_transfer(info, &trans);

	return ret;
}

/*
	Program a sector

	Program a sector of SPI flash.

	@param[in] byte_addr   Byte address of programed sector. Should be sector size alignment.
	@param[in] sector_size Byte size of one secotr. Should be sector size.
	@param[in] pbuf         pointer point to written data

	@return
		- @b E_OK: erase success
		- @b E_CTX: driver not opened
		- @b E_MACV: byte_addr is set into s/w write protect detect region
		- @b E_TMOUT: flash ready timeout
		- @b E_PAR: byte_addr is not sector size alignment
		- @b Else: program fail
*/
int spiflash_page_program(struct drv_nand_dev_info *info, u32 byte_addr, u32 sector_size, u8* pbuf)
{
	FTSPI_TRANS_T trans = {0};
	UINT8   ucSts;
	FLASH_ADDR_SIZE_ENUM idx_addr_bytes = 0;
	FLASH_WIDTH_ENUM idx_bus_width = 0;
	ER ret = E_OK;
	//    const UINT32 FLASH_ADDR_3BYTES = 0;
	//    const UINT32 FLASH_ADDR_4BYTES = 1;
	//    const UINT32 FLASH_WIDTH_1BIT = 0;
	//    const UINT32 FLASH_WIDTH_2BITS = 1;
	//    const UINT32 FLASH_WIDTH_4BITS = 2;
	const UINT32 v_flash_write_cmd[FLASH_WIDTH_COUNT][FLASH_ADDR_SIZE_COUNT] = {
		// 1 bit
		{   FLASH_CMD_PAGEPROG,         FLASH_CMD_PAGEPROG_4BYTE},
		// 2 bit (dual) (most flash not support 2 bit program, use 1 bit here)
		{   FLASH_CMD_PAGEPROG,         FLASH_CMD_PAGEPROG_4BYTE},
		// 4 bit (quad)
		{   FLASH_CMD_PAGEPROG_4X,      FLASH_CMD_PAGEPROG_4X_4BYTE},
	};
	const FCTRL_IO_MODE v_io_mode[FLASH_WIDTH_4BITS+1] = {
		FCTRL_IO_SERIAL,
		FCTRL_IO_DUAL,
		FCTRL_IO_QUAD
	};

	//
	// Check bus width/flash address size
	//
	if (info->flash_info->nor_quad_support) {
		idx_bus_width = FLASH_WIDTH_4BITS;
	} else {
		idx_bus_width = FLASH_WIDTH_1BIT;
	}
	if (info->flash_info->device_size > SPI_FLASH_16MB_BOUN) {
		idx_addr_bytes = FLASH_ADDR_SIZE_4BYTES;
	} else {
		idx_addr_bytes = FLASH_ADDR_SIZE_3BYTES;
	}

	spiflash_enableWriteLatch(info);

	// Issue program command
	memset(&trans, 0, sizeof(trans));
	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = v_io_mode[idx_bus_width];
	trans.command = v_flash_write_cmd[idx_bus_width][idx_addr_bytes];
	trans.flash_addr_count = (idx_addr_bytes==FLASH_ADDR_SIZE_4BYTES)?4:3;
	trans.flash_addr  = byte_addr;
	//    trans.flash_addr_count = 2;
	trans.data_len = sector_size;
	trans.data_dir = FIFO_DIR_WRITE;
	trans.data_buf = (UINT32)pbuf;
	ret = nand_host_issue_transfer(info, &trans);
	if (ret != E_OK) {
		return ret;
	}

	ret = spiflash_waitReady(info, &ucSts);

	spiflash_disableWriteLatch(info);

	return ret;
}

static int spiflash_read_data(struct drv_nand_dev_info *info, u32 addr, u32 byte_size, u8 *pbuf)
{
	return spinor_pio_operation(info, addr , byte_size, pbuf);
}


/*
	Read SPI flash data

	Read data from SPI flash.

	@param[in] byte_addr   Byte address of flash.
	@param[in] byte_size   Byte size of read data.
	@param[out] pbuf        Pointer point to store read data

	@return
		- @b E_OK: erase success
		- @b E_CTX: driver not opened
		- @b Else: read fail
*/
int spinor_read_operation(struct drv_nand_dev_info *info, u32 byte_addr, u32 byte_size, u8 *pbuf)
{
	u32 remain_byte;
	u32 read_cycle;
	u32 addr_index;
	u32 cycle_index;
	int ret = E_CTX;

	read_cycle = byte_size / SPIFLASH_MAX_READ_BYTE_AT_ONCE;
	addr_index = byte_addr;
	remain_byte = byte_size % SPIFLASH_MAX_READ_BYTE_AT_ONCE;

	for(cycle_index = 0; cycle_index < read_cycle; cycle_index++, addr_index += SPIFLASH_MAX_READ_BYTE_AT_ONCE) {
		ret = spiflash_read_data(info, addr_index, SPIFLASH_MAX_READ_BYTE_AT_ONCE, (pbuf + (cycle_index * SPIFLASH_MAX_READ_BYTE_AT_ONCE)));
		if (ret != E_OK) {
			dev_err(&info->pdev->dev,"fail at flash address 0x%x\n", addr_index);
			break;
		} else
			pr_debug("R");
	}

	if(remain_byte)
	{
		ret = spiflash_read_data(info, addr_index, remain_byte, (pbuf + (cycle_index * SPIFLASH_MAX_READ_BYTE_AT_ONCE)));
		if (ret != E_OK)
			dev_err(&info->pdev->dev,"fail at flash address 0x%x\r\n", addr_index);
		else
			pr_debug("r");
	}

	return ret;
}

/*
	Program a sector

	Program a sector of SPI flash.

	@param[in] byte_addr   Byte address of programed sector. Should be sector size alignment.
	@param[in] sector_size Byte size of one secotr. Should be sector size.
	@param[in] pbuf         pointer point to written data

	@return
		- @b E_OK: erase success
		- @b E_CTX: driver not opened
		- @b E_MACV: byte_addr is set into s/w write protect detect region
		- @b E_TMOUT: flash ready timeout
		- @b E_PAR: byte_addr is not sector size alignment
		- @b Else: program fail
*/
int spinor_program_operation(struct drv_nand_dev_info *info, u32 byte_addr, u32 sector_size, u8* pbuf)
{
	u32 program_cycle;
	u32 addr_index;
	u32 cycle_index;
	int ret = E_CTX;

	program_cycle = sector_size / SPIFLASH_MAX_PROGRAM_BYTE_AT_ONCE;

	addr_index = byte_addr;

	for(cycle_index = 0; cycle_index < program_cycle; cycle_index++, addr_index += SPIFLASH_MAX_PROGRAM_BYTE_AT_ONCE) {
		ret = spiflash_page_program(info, addr_index, SPIFLASH_MAX_PROGRAM_BYTE_AT_ONCE, (pbuf + (cycle_index * SPIFLASH_MAX_PROGRAM_BYTE_AT_ONCE)));

		if (ret != E_OK) {
			dev_err(&info->pdev->dev, "fail at flash address 0x%x\r\n", addr_index);
			break;
		} else
			pr_debug("W");

		sector_size -= SPIFLASH_MAX_PROGRAM_BYTE_AT_ONCE;
	}

	if (sector_size) {

		/*Minimal transmitting size should be word align*/
		if (sector_size % WORD_ALIGN_OFFSET)
			sector_size += WORD_ALIGN_OFFSET - (sector_size % WORD_ALIGN_OFFSET);

		ret = spiflash_page_program(info, addr_index, sector_size, (pbuf + (cycle_index * SPIFLASH_MAX_PROGRAM_BYTE_AT_ONCE)));
	}

	return ret;
}


int spinor_read_status(struct drv_nand_dev_info *info, u8 status_set, u8* status)
{
	UINT32          spi_cmd = 0;
	ER              ret = E_OK;

	if (status_set == NAND_SPI_NOR_STS_RDSR_1) {
		spi_cmd = FLASH_CMD_RDSR;
	} else if (status_set == NAND_SPI_NOR_STS_RDSR_2) {
		spi_cmd = FLASH_CMD_RDSR2;
	} else if (status_set == NAND_SPI_NOR_STS_RDSR_3) {
		spi_cmd = FLASH_CMD_RDSR3;
	} else {
		pr_err("%s: unknow cmd set %d\r\n", __func__, (int)(status_set));
		return E_SYS;
	}

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_READ_STATUS;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = spi_cmd;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_READ;
		trans.data_len = 0;     // must be 0 when read status
		trans.p_status = status;
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}

int spinor_write_status(struct drv_nand_dev_info *info, u8 status_set, u8 status)
{
	UINT32              spi_cmd = 0;
	ER                  ret = E_OK;

	if (status_set == NAND_SPI_NOR_STS_WRSR_1) {
		spi_cmd = FLASH_CMD_WRSR;
	} else {
		spi_cmd = FLASH_CMD_WRSR2;
	}

	spiflash_enableWriteLatch(info);

	do {
		FTSPI_TRANS_T trans = {0};
		UINT8 buffer[1];

		trans.cs_sel = info->flash_info->chip_sel;
		trans.ctrl_mode = FCTRL_OP_NORMAL;
		trans.io_mode = FCTRL_IO_SERIAL;
		trans.command = spi_cmd;
		trans.flash_addr = status;
		trans.flash_addr_count = 1;
		buffer[0] = 0x00;       // write 0 to flash register
		trans.data_buf = (UINT32)buffer;
		trans.data_dir = FIFO_DIR_WRITE;
		trans.data_len = 0;     // must be 0 when read status
		ret = nand_host_issue_transfer(info, &trans);
	} while (0);

	return ret;
}

void flash_copy_info(struct drv_nand_dev_info *info)
{
	drvdump_info = *info;
}

/* One register of the SPI NOR, read by @cmd, or a negative error */
static int spinor_unlock_read(struct drv_nand_dev_info *info, u8 cmd)
{
	FTSPI_TRANS_T trans = {0};
	UINT8 buffer[1] = {0};
	UINT8 val = 0xff;

	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_READ_STATUS;
	trans.io_mode = FCTRL_IO_SERIAL;
	trans.command = cmd;
	trans.data_buf = (UINT32)buffer;
	trans.data_dir = FIFO_DIR_READ;
	trans.data_len = 0;
	trans.p_status = &val;
	if (nand_host_issue_transfer(info, &trans) != E_OK)
		return -EIO;
	return val;
}

static int spinor_unlock_cmd(struct drv_nand_dev_info *info, u8 cmd)
{
	return spi_nor_send_cmd(info, cmd) != E_OK ? -EIO : 0;
}

/*
 * WREN (not spiflash_enableWriteLatch(), whose EWSR + WRSR would rewrite
 * SR1 first), then @cmd with @len (0 to 2) bytes of @data, MSB first, sent
 * in the address phase the way spinor_write_status() sends a status byte,
 * and the wait for the part to be ready.
 */
static int spinor_unlock_write(struct drv_nand_dev_info *info, u8 cmd,
			       u32 data, int len)
{
	FTSPI_TRANS_T trans = {0};
	UINT8 buffer[1] = {0};
	u8 status;
	int ret;

	ret = spi_nor_send_cmd(info, FLASH_CMD_WREN);
	if (ret != E_OK)
		return -EIO;
	trans.cs_sel = info->flash_info->chip_sel;
	trans.ctrl_mode = FCTRL_OP_NORMAL;
	trans.io_mode = FCTRL_IO_SERIAL;
	trans.command = cmd;
	trans.flash_addr = data;
	trans.flash_addr_count = len;
	trans.data_buf = (UINT32)buffer;
	trans.data_dir = FIFO_DIR_WRITE;
	trans.data_len = 0;
	if (nand_host_issue_transfer(info, &trans) != E_OK ||
	    spiflash_waitReady(info, &status) != E_OK)
		return -EIO;
	return 0;
}

/*
 * Lift the write protection a vendor bootloader left on the SPI NOR, as
 * OpenIPC's other spi-nor kernels do (hifmc100 on hisilicon-hi3521a, fmc100
 * on goke-gk7206v100): a part the bootloader locked takes every erase and
 * program of a protected block and drops it, so a "saved" jffs2 overlay is
 * gone on the next boot. In order: Global Block Unlock (98h), for the
 * volatile per-block locks of Winbond's WPS and Macronix's WPSEL modes (it
 * must come while WPS is still set); SR1's BP/TB/SEC and SRP0 (on parts
 * without SR2 -- Macronix and the rest -- BP3..0 and SRWD, bit 6 being QE
 * there), with SR2's CMP and SRP1 cleared in the same two-byte WRSR, QE and
 * the one-time LB bits written back as read (WRSR2 as well for a part whose
 * WRSR takes SR1 alone); then SR3's WPS on Winbond and XMC. Macronix keeps
 * its own opcodes: 15h is its RDCR and 2Bh RDSCUR, and 35h/31h/11h are never
 * sent to it. A WRDI ends it, so an opcode the part lacks does not leave
 * WEL set. Nothing is written to the status registers of a part that has
 * no protection set, nor to any whose registers could not all be read. The
 * registers are logged before and after, and a part that keeps a
 * protection bit (WP# held low, a status register locked for good) or WEL
 * is reported as still protected. Macronix's individual block locks are
 * cleared by the Global Block Unlock but not read back.
 */
#define UNLOCK_MID_WINBOND	0xef
#define UNLOCK_MID_GD		0xc8
#define UNLOCK_MID_XMC		0x20	/* ST and Micron too: told by the type */
#define UNLOCK_MID_ZBIT		0x5e
#define UNLOCK_MID_BOYA		0x68
#define UNLOCK_MID_PUYA		0x85
#define UNLOCK_MID_XTX		0x0b
#define UNLOCK_MID_FM		0xa1
#define UNLOCK_MID_PARAGON	0xe0
#define UNLOCK_MID_ZETTA	0xba
#define UNLOCK_MID_DQ		0x54
#define UNLOCK_MID_XD		0xd8
#define UNLOCK_MID_FIDELIX	0xf8
#define UNLOCK_MID_DOSILICON	0xe5
#define UNLOCK_MID_MXIC		0xc2

#define UNLOCK_CMD_GBULK	0x98
#define UNLOCK_CMD_RDSR3	0x15	/* Macronix: RDCR */
#define UNLOCK_CMD_WRSR3	0x11
#define UNLOCK_CMD_RDSCUR	0x2b	/* Macronix */

void spinor_global_unlock(struct drv_nand_dev_info *info)
{
	u8 id[8] = {0}, mid, clear, bp;
	int sr1, sr2 = 0, sr3 = 0, err = 0;
	bool sr2f, wps, mx, xmc;

	if (nand_cmd_read_id(id, info))
		return;
	mid = id[0];
	mx = mid == UNLOCK_MID_MXIC;
	/* XMC's memory types; ST's M25P (0x20) and Micron's (0xba, 0xbb) differ */
	xmc = mid == UNLOCK_MID_XMC && (id[1] == 0x40 || id[1] == 0x41 ||
					id[1] == 0x50);
	/* SR2 (35h/31h): QE, CMP, SRP1; SR1 bit 6 is BP4 or SEC */
	sr2f = mid == UNLOCK_MID_WINBOND || mid == UNLOCK_MID_GD || xmc ||
	       mid == UNLOCK_MID_ZBIT || mid == UNLOCK_MID_BOYA ||
	       mid == UNLOCK_MID_PUYA ||
	       mid == UNLOCK_MID_XTX || mid == UNLOCK_MID_FM ||
	       mid == UNLOCK_MID_PARAGON || mid == UNLOCK_MID_ZETTA ||
	       mid == UNLOCK_MID_DQ || mid == UNLOCK_MID_XD ||
	       mid == UNLOCK_MID_FIDELIX || mid == UNLOCK_MID_DOSILICON;
	/* SR3 (15h/11h) with WPS */
	wps = mid == UNLOCK_MID_WINBOND || xmc;
	clear = sr2f ? 0xfc : 0xbc;
	bp = sr2f ? 0x7c : 0x3c;
	/* GD25Q256: SR1 bit 6 is its QE */
	if (mid == UNLOCK_MID_GD && id[1] == 0x40 && id[2] == 0x19) {
		clear = 0xbc;
		bp = 0x3c;
	}

	sr1 = spinor_unlock_read(info, FLASH_CMD_RDSR);
	if (sr1 >= 0 && (sr2f || mx))
		sr2 = spinor_unlock_read(info, mx ? UNLOCK_CMD_RDSR3 :
					 FLASH_CMD_RDSR2);
	if (sr1 >= 0 && sr2 >= 0 && (wps || mx))
		sr3 = spinor_unlock_read(info, mx ? UNLOCK_CMD_RDSCUR :
					 UNLOCK_CMD_RDSR3);
	if (sr1 < 0 || sr1 == 0xff || sr2 < 0 || sr3 < 0) {
		pr_warn("nvt_flash: flash %#x status unreadable, left as it is\n",
			mid);
		return;
	}
	pr_info("nvt_flash: flash %#x status SR1 %#x SR2/CR %#x SR3/SCUR %#x\n",
		mid, sr1, sr2, sr3);

	err |= spinor_unlock_write(info, UNLOCK_CMD_GBULK, 0, 0);
	if ((sr1 & clear) || (sr2f && (sr2 & 0x41))) {
		u8 s1 = sr1 & ~clear & ~0x03;	/* WIP, WEL: read only */
		int now;

		if (sr2f)
			err |= spinor_unlock_write(info, FLASH_CMD_WRSR,
						   s1 << 8 | (sr2 & ~0x41), 2);
		else
			err |= spinor_unlock_write(info, FLASH_CMD_WRSR, s1, 1);
		now = sr2f ? spinor_unlock_read(info, FLASH_CMD_RDSR) : 0;
		if (now > 0 && (now & clear))
			err |= spinor_unlock_write(info, FLASH_CMD_WRSR, s1, 1);
		now = sr2f ? spinor_unlock_read(info, FLASH_CMD_RDSR2) : 0;
		if (now > 0 && (now & 0x41))
			err |= spinor_unlock_write(info, FLASH_CMD_WRSR2,
						   sr2 & ~0x41, 1);
	}
	if (wps && (sr3 & 0x04))
		err |= spinor_unlock_write(info, UNLOCK_CMD_WRSR3,
					   sr3 & ~0x04, 1);
	err |= spinor_unlock_cmd(info, FLASH_CMD_WRDI);

	sr1 = spinor_unlock_read(info, FLASH_CMD_RDSR);
	if (sr2f || mx)
		sr2 = spinor_unlock_read(info, mx ? UNLOCK_CMD_RDSR3 :
					 FLASH_CMD_RDSR2);
	if (wps || mx)
		sr3 = spinor_unlock_read(info, mx ? UNLOCK_CMD_RDSCUR :
					 UNLOCK_CMD_RDSR3);
	if (sr1 < 0 || sr2 < 0 || sr3 < 0)
		pr_warn("nvt_flash: status unreadable after the unlock\n");
	else if (err || (sr1 & (bp | 0x02)) || (sr2f && (sr2 & 0x40)) ||
		 (wps && (sr3 & 0x04)))
		pr_warn("nvt_flash: still protected%s, SR1 %#x SR2/CR %#x SR3/SCUR %#x\n",
			err ? " (a command failed)" : "", sr1, sr2, sr3);
	else
		pr_info("nvt_flash: unlocked, SR1 %#x SR2/CR %#x SR3/SCUR %#x\n",
			sr1, sr2, sr3);
}
