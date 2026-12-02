/*
 * spi_nvt.c - Novatek SPI controller driver.
 *
 * Based on linux/drivers/spi/spi_nvt.c
 *
 * Copyright (C) 2021 Novatek
 *
 */
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/spi/spi.h>
#include <linux/err.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/io.h>
#include <linux/module.h>
#include <asm/cacheflush.h>
#include <linux/dma-mapping.h>
#include <plat/top.h>
#include <plat/spi_int.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/soc/nvt/nvt-info.h>

#ifdef CONFIG_OF
#include <linux/of_device.h>
#endif

static bool guiSupportFullDuplex = FALSE;

#define SPI_DMA_DIR_DISABLE          (0) // disable
#define SPI_DMA_DIR_SPITX            (1) // tx
#define SPI_DMA_DIR_SPIRX            (2) // rx
#define SPI_DMA_DIR_SPITXRX          (3) // both
//for backward compatible
#define SPI_DMA_DIR_SPI2RAM          (0)
#define SPI_DMA_DIR_RAM2SPI          (1)

#define SPI_ACTIVE_CS                (0)
#define SPI_INACTIVE_CS              (1)

#define SPI_DMA_MAX_LENGTH           ((1<<24)-1)

#define SPI_INT_MSK_DMAED            (1<<3)

/*
 * HAL IO macros.
 */
#define HAL_READ_UINT32( _register_, _value_ ) \
        ((_value_) = *((volatile unsigned int *)(_register_)))

#define HAL_WRITE_UINT32( _register_, _value_ ) \
        (*((volatile unsigned int *)(_register_)) = (_value_))

struct nvt_spi {
	struct device *dev;
	struct workqueue_struct	*workqueue;
	struct work_struct work;
	#ifdef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	spinlock_t lock;	/* protect 'queue' */
	#else
	struct mutex m_lock;
	#endif
	struct list_head queue;
	void __iomem *base;
	int baseclk;
	struct clk *clk;
	int irq;
	u32 max_speed_hz, min_speed_hz;
	int last_chipselect;
	int last_chipselect_val;
	atomic_t event;
	struct completion done;
	int dma_support;
	int dma_fullduplex;
	int latch_clk_delay;
	int sample_edge;
	int word_size;
	u32 record_frequency;
};

static u32 spi_getreg(struct nvt_spi* spi_bus, u32 offset)
{
	u32 reg_value;

	reg_value = readl(spi_bus->base + offset);

	return reg_value;
}

/*
	Set SPI controller register.

	@param[in] spiID        SPI controller ID
	@param[in] offset       register offset in SPI controller (word alignment)
	@param[in] value        register value

	@return void
*/
static void spi_setreg(struct nvt_spi* spi_bus, u32 offset, u32 value)
{
	writel(value, spi_bus->base+offset);
}

static void nvt_spi_set_npcs(struct nvt_spi* spi_bus, int val)
{
	union SPI_CTRL_REG ctrl_reg;
	ctrl_reg.reg = spi_getreg(spi_bus, SPI_CTRL_REG_OFS);
	unsigned long retryTimes = 1000000;

	if (val == SPI_ACTIVE_CS) {
		ctrl_reg.bit.spics_value = 0;
	} else {
		ctrl_reg.bit.spics_value = 1;
	}
		
	spi_setreg(spi_bus, SPI_CTRL_REG_OFS, ctrl_reg.reg);

	// Due to outstanding feature
	// Polling to ensure register write is passed to controller
	while (retryTimes) {
		union SPI_CTRL_REG read_reg;
		read_reg.reg = spi_getreg(spi_bus, SPI_CTRL_REG_OFS);
		if (read_reg.bit.spics_value == ctrl_reg.bit.spics_value) {
			break;
		}
		retryTimes--;
	}
	if (retryTimes == 0) {
		printk("ERR %s: wait cs to target state failed\r\n", __func__);
	}
}

static int nvt_spi_setup(struct spi_device *spi)
{
	struct spi_master *master = spi->master;
	struct nvt_spi *c = spi_master_get_devdata(master);

	union SPI_IO_REG io_reg = {0};
	union SPI_CTRL_REG ctrl_reg = {0};
	union SPI_DLY_CHAIN_REG dly_reg = {0};
	union SPI_CONFIG_REG config_reg = {0};
	unsigned int bits_per_word = spi->bits_per_word;
	unsigned long retryTimes = 1000000;

	if (spi->max_speed_hz < 100000) {
		printk("ERR: %s force %d Hz to 100 KHz\r\n", __func__, spi->max_speed_hz);
		spi->max_speed_hz = 100000;
	} else if (spi->max_speed_hz > 48000000) {
		printk("ERR: %s force %d Hz to 48 MHz\r\n", __func__, spi->max_speed_hz);
		spi->max_speed_hz = 48000000;
	}

	if ((!IS_ERR(c->clk)) && (c->record_frequency != spi->max_speed_hz)) {
		clk_set_rate(c->clk, spi->max_speed_hz);
		c->record_frequency = spi->max_speed_hz;
	}

	switch (spi->mode & (SPI_CPOL | SPI_CPHA)) {
		case SPI_MODE_0:
			dly_reg.bit.latch_clk_edge = 1;
			break;
		case SPI_MODE_1:
			io_reg.bit.spi_cpha = 1;
			dly_reg.bit.latch_clk_shift = 1;
			break;
		case SPI_MODE_2:
			io_reg.bit.spi_cpol = 1;
			dly_reg.bit.latch_clk_edge = 1;
			break;
		default:
			io_reg.bit.spi_cpol = 1;
			io_reg.bit.spi_cpha = 1;
			dly_reg.bit.latch_clk_shift = 1;
			break;
	}

    /* latch clk delay */
	if (c->latch_clk_delay == 1) {
		//1T
		dly_reg.bit.latch_clk_shift = 1;
	} else if (c->latch_clk_delay == 2) {
		//2T
		dly_reg.bit.latch_clk_shift = 2;
	}

	/* sample edge */
	if (c->sample_edge == 1) {
		//rising edge sampling
		dly_reg.bit.latch_clk_edge = 0;
	} else if (c->sample_edge == 2) {
		//falling edge sampling
		dly_reg.bit.latch_clk_edge = 1;
	}

	io_reg.bit.spi_io_out_en = 1;
	io_reg.bit.spi_auto_io_out_en = 1;
	io_reg.bit.spi_io_order = 1;

	spi_setreg(c, SPI_IO_REG_OFS, io_reg.reg);

	spi_setreg(c, SPI_DLY_CHAIN_REG_OFS, dly_reg.reg);

	config_reg.reg = spi_getreg(c,SPI_CONFIG_REG_OFS);
	if (spi->mode & SPI_LSB_FIRST) {
		config_reg.bit.spi_pkt_lsb_mode = 0x1;
	} else {
		config_reg.bit.spi_pkt_lsb_mode = 0x0;
	}
	
    //pr_err("bits_per_word: 0x%d\n", (uint32_t)bits_per_word);
	if (bits_per_word == 16) {
		config_reg.bit.spi_pktlen = SPI_PKT_LEN_ENUM_2BYTES;
        c->word_size = 16;
	} else {
		config_reg.bit.spi_pktlen = SPI_PKT_LEN_ENUM_1BYTE;
        c->word_size = 8;
	}
	spi_setreg(c, SPI_CONFIG_REG_OFS, config_reg.reg);

	ctrl_reg.reg = spi_getreg(c, SPI_CTRL_REG_OFS);
	if (ctrl_reg.bit.spi_en != 1) {
		ctrl_reg.bit.spi_en = 1;
		spi_setreg(c, SPI_CTRL_REG_OFS, ctrl_reg.reg);
		
		while (retryTimes) {
			ctrl_reg.reg = spi_getreg(c, SPI_CTRL_REG_OFS);
			if (ctrl_reg.bit.spi_en == 1) {
				break;
			}
			retryTimes--;
		}
	}
	if (retryTimes == 0) {
		printk("ERR %s: wait spi_en == 1 failed\r\n", __func__);
	}

	/* deselect chip */
	nvt_spi_set_npcs(c,SPI_INACTIVE_CS);

	return 0;
}

static void spi_set_packet_count(struct nvt_spi* spi_bus, u32 packets)
{
	union SPI_CONFIG_REG config_reg;

	config_reg.reg = spi_getreg(spi_bus, SPI_CONFIG_REG_OFS);

	switch (packets) {
		case 1:
			config_reg.bit.spi_pkt_cnt = SPI_PKT_CNT_ENUM_1PKT;
			break;
		case 2:
			config_reg.bit.spi_pkt_cnt = SPI_PKT_CNT_ENUM_2PKT;
			break;
		default:
			config_reg.bit.spi_pkt_cnt = SPI_PKT_CNT_ENUM_4PKT;
			break;
	}

	spi_setreg(spi_bus, SPI_CONFIG_REG_OFS, config_reg.reg);
}

static void spi_wait_tdre(struct nvt_spi* spi_bus)
{
	union SPI_STATUS_REG status_reg;

	while (1) {
		status_reg.reg = spi_getreg(spi_bus, SPI_STATUS_REG_OFS);
		if (status_reg.bit.spi_tdr_empty) {
			break;
		}
	}
}

static void spi_set_buffer(struct nvt_spi* spi_bus, u32 spi_buffer)
{
	union SPI_TDR_REG tdr_reg;

	tdr_reg.reg = spi_buffer;
	spi_setreg(spi_bus, SPI_TDR_REG_OFS, tdr_reg.reg);
}

static u32 spi_get_buffer(struct nvt_spi* spi_bus)
{
	return spi_getreg(spi_bus, SPI_RDR_REG_OFS);
}

static void spi_wait_rdrf(struct nvt_spi* spi_bus)
{
	union SPI_STATUS_REG status_reg;

	while (1) {
		status_reg.reg = spi_getreg(spi_bus, SPI_STATUS_REG_OFS);
		if (status_reg.bit.spi_rdr_full) {
			break;
		}
	}
}

/*
	Enable SPI DMA transfer

	This function can enable/disable SPI DMA function

	@param[in] dma_en   DMA mode selection
			- @b TRUE: enable DMA
			- @b FALSE: disable DMA

	@return void
*/
static void spi_enable_dma(struct nvt_spi *spi_bus, bool dma_en)
{
	union SPI_CTRL_REG ctrl_reg;
	union SPI_CONFIG_REG config_reg;
	union SPI_STATUS_REG status_reg = {0};

	config_reg.reg = spi_getreg(spi_bus, SPI_CONFIG_REG_OFS);

	if (dma_en) {
		union SPI_TIMING_REG timing_reg;

		timing_reg.reg = spi_getreg(spi_bus, SPI_TIMING_REG_OFS);

		if (timing_reg.bit.spi_post_cond_dly) {
			config_reg.bit.spi_pkt_burst_post_cond = 1;
			config_reg.bit.spi_pkt_burst_handshake_en = 1;
			spi_setreg(spi_bus, SPI_CONFIG_REG_OFS, config_reg.reg);
		}
	} else {
		config_reg.bit.spi_pkt_burst_post_cond = 0;
		config_reg.bit.spi_pkt_burst_handshake_en = 0;
		spi_setreg(spi_bus, SPI_CONFIG_REG_OFS, config_reg.reg);
	}

	//clear dma abort sts
	if (guiSupportFullDuplex) {
		status_reg.reg |= (0x1 << 2);  //tx abort
		status_reg.reg |= (0x1 << 16); //rx abort
	} else {
		status_reg.bit.dma_abort_sts = 1;
	}
	spi_setreg(spi_bus, SPI_STATUS_REG_OFS, status_reg.reg);

	ctrl_reg.reg = spi_getreg(spi_bus, SPI_CTRL_REG_OFS);

	if (dma_en) {
		ctrl_reg.bit.spi_dma_en = 1;
	} else {
		ctrl_reg.bit.spi_dma_dis = 1;
	}	

	spi_setreg(spi_bus, SPI_CTRL_REG_OFS, ctrl_reg.reg);
}

/*
	Set SPI DMA transfer count

	This function can set DMA transfer count.
	Count means needing to write SPI_TDR how many times.

	@param[in] count      transfer count. (unit: word)

	@return void
*/
static void spi_set_transfer_count(struct nvt_spi *spi_bus, u32 count)
{
	union SPI_DMA_BUFSIZE_REG dma_size_reg = {0};

	count <<= 2;
	dma_size_reg.bit.spi_dma_bufsize = count;
	spi_setreg(spi_bus, SPI_DMA_BUFSIZE_REG_OFS, dma_size_reg.reg);
}

/*
	Set SPI DMA starting address

	This function can set DMA starting address.

	@param[in] addr       DMA starting address

	@return void
*/
static void spi_set_dma_rx_address(struct nvt_spi *spi_bus, dma_addr_t addr)
{
	if (guiSupportFullDuplex) {
		spi_setreg(spi_bus, 0x28, addr & 0xFFFFFFFF);
	}
}

static void spi_set_dma_tx_address(struct nvt_spi *spi_bus, dma_addr_t addr)
{
	if (guiSupportFullDuplex) {
		union SPI_DMA_STARTADDR_REG dma_addr_reg = {0};
		dma_addr_reg.bit.spi_dma_start_addr = addr & 0xFFFFFFFF;
		spi_setreg(spi_bus, SPI_DMA_STARTADDR_REG_OFS, dma_addr_reg.reg);
	}
}

static void spi_set_dma_address(struct nvt_spi *spi_bus, dma_addr_t addr)
{
	union SPI_DMA_STARTADDR_REG dma_addr_reg = {0};
	#ifdef SPI_DMA_STARTADDR_H_REG_OFS
	union SPI_DMA_STARTADDR_H_REG dma_addr_h_reg = {0};
	#endif
		
	dma_addr_reg.bit.spi_dma_start_addr = addr & 0xFFFFFFFF;
	spi_setreg(spi_bus, SPI_DMA_STARTADDR_REG_OFS, dma_addr_reg.reg);

	#ifdef SPI_DMA_STARTADDR_H_REG_OFS
	dma_addr_h_reg.bit.spi_dma_start_addr_h = (addr >> 32) & 0xF;
	spi_setreg(spi_bus, SPI_DMA_STARTADDR_H_REG_OFS, dma_addr_h_reg.reg);
	#endif
}

/*
	Set SPI DMA transfer direction

	This function can set DMA transfer direction (SPI->DRAM or DRAM->SPI).

	@param[in] dma_dir     DMA direction setting.
				- @b SPI_DMA_DIR_SPI2RAM
				- @b SPI_DMA_DIR_RAM2SPI
	@return void
*/
static void spi_set_dma_direction(struct nvt_spi *spi_bus, u32 dma_dir)
{
	union SPI_DMA_CTRL_REG dma_ctrl_reg = {0};
	if (guiSupportFullDuplex) {
		if (dma_dir == SPI_DMA_DIR_DISABLE) {
			dma_ctrl_reg.reg = 0;
		} else if (dma_dir == SPI_DMA_DIR_SPITX) {
			dma_ctrl_reg.reg = 1;
		} else if (dma_dir == SPI_DMA_DIR_SPIRX) {
			dma_ctrl_reg.reg = 2;
		} else {
			dma_ctrl_reg.reg = 3;
		}
	} else {
		dma_ctrl_reg.bit.dma_dir = dma_dir;
	}
	spi_setreg(spi_bus, SPI_DMA_CTRL_REG_OFS, dma_ctrl_reg.reg);
}

/*
	Write data to dma

	@param[in] buffer    the dma buffer address
	@param[in] word_cnt  the transfer word count

	@return void
*/
static void spi_set_dma_write(struct nvt_spi *dev, u8 *buffer, u32 word_cnt)
{
	// Write-back cache to DRAM
	dma_addr_t dma_handle;

	dma_handle = dma_map_single(dev->dev, buffer, word_cnt*4, DMA_TO_DEVICE);
	if (dma_mapping_error(dev->dev, dma_handle)) {
		pr_err("Error: map tx dma buffer failed\r\n");
		return;
	}
	dma_sync_single_for_device(dev->dev, dma_handle, word_cnt*4, DMA_TO_DEVICE);
	dma_unmap_single(dev->dev, dma_handle, word_cnt*4, DMA_TO_DEVICE);
	
	spi_enable_dma(dev, false);                   // disable DMA
	spi_set_transfer_count(dev, word_cnt);
	if (guiSupportFullDuplex) {
		spi_set_dma_tx_address(dev, dma_handle);
		spi_set_dma_direction(dev, SPI_DMA_DIR_SPITX);
	} else {
		spi_set_dma_address(dev, dma_handle);
		spi_set_dma_direction(dev, SPI_DMA_DIR_RAM2SPI); // DRAM to SPI
	}
	spi_enable_dma(dev, true);
}

/*
	Read data from dma

	@param[in] spiID        SPI controller ID
	@param[in] buffer    the dma buffer address
	@param[in] word_cnt  the transfer word count

	@return void
*/
static void spi_set_dma_read(struct nvt_spi *dev, u8 *buffer, u32 word_cnt)
{
	// Invalidate cache
	dma_addr_t dma_handle;
	
	dma_handle = dma_map_single(dev->dev, buffer, word_cnt*4, DMA_FROM_DEVICE);
	if (dma_mapping_error(dev->dev, dma_handle)) {
		pr_err("Error: map rx dma buffer failed\r\n");
		return;
	}
	dma_sync_single_for_device(dev->dev, dma_handle, word_cnt*4, DMA_FROM_DEVICE);
	dma_unmap_single(dev->dev, dma_handle, word_cnt*4, DMA_FROM_DEVICE);
	
	spi_enable_dma(dev, false);                   // disable DMA
	spi_set_transfer_count(dev, word_cnt);
	if (guiSupportFullDuplex) {
		spi_set_dma_rx_address(dev, dma_handle);
		spi_set_dma_direction(dev, SPI_DMA_DIR_SPIRX);
	} else {
		spi_set_dma_address(dev, dma_handle);
		spi_set_dma_direction(dev, SPI_DMA_DIR_SPI2RAM); // SPI to DRAM
	}
	spi_enable_dma(dev, true);
}


static void spi_set_dma_read_write(struct nvt_spi *dev, u8 *rx_buffer, u8 *tx_buffer, u32 word_cnt)
{
	// Invalidate cache
	dma_addr_t dma_rx_handle, dma_tx_handle;
	if (guiSupportFullDuplex) {
		dma_rx_handle = dma_map_single(dev->dev, rx_buffer, word_cnt*4, DMA_FROM_DEVICE);
		if (dma_mapping_error(dev->dev, dma_rx_handle)) {
			pr_err("Error: map rx dma buffer failed\r\n");
			return;
		}
		dma_sync_single_for_device(dev->dev, dma_rx_handle, word_cnt*4, DMA_FROM_DEVICE);
		dma_unmap_single(dev->dev, dma_rx_handle, word_cnt*4, DMA_FROM_DEVICE);

		dma_tx_handle = dma_map_single(dev->dev, tx_buffer, word_cnt*4, DMA_TO_DEVICE);
		if (dma_mapping_error(dev->dev, dma_tx_handle)) {
			pr_err("Error: map tx dma buffer failed\r\n");
			return;
		}
		dma_sync_single_for_device(dev->dev, dma_tx_handle, word_cnt*4, DMA_TO_DEVICE);
		dma_unmap_single(dev->dev, dma_tx_handle, word_cnt*4, DMA_TO_DEVICE);

		
		spi_enable_dma(dev, false);                   // disable DMA
		spi_set_transfer_count(dev, word_cnt);
		spi_set_dma_rx_address(dev, dma_rx_handle);
		spi_set_dma_tx_address(dev, dma_tx_handle);
		spi_set_dma_direction(dev, SPI_DMA_DIR_SPITXRX);
		spi_enable_dma(dev, true);
	} else {
		pr_err("Fullduplex dma not support in this platform\r\n");
	}
}

static void nvt_spi_transfer_polled(struct nvt_spi *dev,u32 count, const u8* tx_data, u8* rx_data)
{
	u32 val, packet_cnt;

	if (dev->word_size == 16) {
        packet_cnt = 2;
	} else {
        packet_cnt = 4;
	}

	spi_set_packet_count(dev, packet_cnt);

	for (; count >= packet_cnt; count -= packet_cnt) {
		// Wait for transmit data register empty
		spi_wait_tdre(dev);

		// Send next word over the wire
		if (NULL != tx_data) {
            val = (tx_data[3]<<24) | (tx_data[2]<<16) | (tx_data[1]<<8)  | (tx_data[0]<<0);
			tx_data += 4;
		} else {
			val = 0;
		}

		spi_set_buffer(dev, val);

		// Wait for reveive data register full
		spi_wait_rdrf(dev);

		// Store received byte
		val = spi_get_buffer(dev);

		if (NULL != rx_data) {
			rx_data[0] = (val>>0) & 0xFF;
			rx_data[1] = (val>>8) & 0xFF;
			rx_data[2] = (val>>16) & 0xFF;
			rx_data[3] = (val>>24) & 0xFF;
			rx_data += 4;
		}
	}

	spi_set_packet_count(dev, 1);

	for (; count != 0; count--) {
		// Wait for transmit data register empty
		spi_wait_tdre(dev);

		// Send next word over the wire
		if (NULL != tx_data) {
			if (dev->word_size == 16) {
				val = (tx_data[1]<<8) | (tx_data[0]<<0);
			} else {
				val = *tx_data++;
			}
		} else {
			val = 0;
		}
			
		spi_set_buffer(dev, val);

		// Wait for reveive data register full
		spi_wait_rdrf(dev);

		// Store received byte
		val = spi_get_buffer(dev);

		if (NULL != rx_data) {
            if (dev->word_size == 16) {
				rx_data[0] = (val>>0) & 0xFF;
				rx_data[1] = (val>>8) & 0xFF;
				rx_data += 2;
            } else {
			    *rx_data++ = val;
            }
		}
	}
}

static irqreturn_t nvt_spi_irq(int irq, void *dev_id)
{
	struct nvt_spi *c = dev_id;

	u32 status_reg, inten_reg;

	/*Read the status register and check for transfer completition */
	HAL_READ_UINT32(c->base + SPI_STATUS_REG_OFS, status_reg);
	HAL_READ_UINT32(c->base + SPI_INTEN_REG_OFS, inten_reg);

	status_reg &= inten_reg;
	if (status_reg != 0) {
		/*Write 1 to clear interrupt status*/
		HAL_WRITE_UINT32(c->base + SPI_STATUS_REG_OFS, status_reg);
		HAL_READ_UINT32(c->base + SPI_STATUS_REG_OFS, status_reg);
		complete(&c->done);
		return IRQ_HANDLED;
	} else
		return IRQ_NONE;
}

static void nvt_spi_transfer_dma(struct nvt_spi *dev, u32 count, const u8 *tx_data, u8 *rx_data)
{
	u32 packet_cnt;

	if (dev->dma_support == 0) {
		nvt_spi_transfer_polled(dev, count, tx_data, rx_data);
		return;
	}

	/* 1. Handle heading non-word align parts */
	if (NULL != tx_data) {
		u32 byte_offset = ((uintptr_t)tx_data) & 0x03;
		if (byte_offset) {
			u32 length = sizeof(u32) - byte_offset;
			length = (length > count) ? count : length;

			nvt_spi_transfer_polled(dev, length, tx_data, rx_data);
			tx_data += length;
			count -= length;
		}
	} else {
		u32 byte_offset = ((uintptr_t)rx_data) & 0x03;
		if (byte_offset) {
			u32 length = sizeof(u32) - byte_offset;
			length = (length > count) ? count : length;

			nvt_spi_transfer_polled(dev, length, tx_data, rx_data);
			rx_data += length;
			count -= length;
		}
	}

	/* 2. Transfer (Address) Word align parts */
	#ifndef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	spi_setreg(dev, SPI_INTEN_REG_OFS, SPI_INT_MSK_DMAED);
	#endif

	if (dev->word_size == 16) {
		packet_cnt = 2;
	} else {
		packet_cnt = 4;
	}
	spi_set_packet_count(dev, packet_cnt);

	while (count >= 4* packet_cnt) {
		u32 tr_count = count > (SPI_DMA_MAX_LENGTH&(~0x03)) ?  (SPI_DMA_MAX_LENGTH&(~0x03)) : (count&(~0x03));

		atomic_set(&dev->event, 1);
		if (guiSupportFullDuplex) {
			if (dev->dma_fullduplex) {
				if (NULL != tx_data && NULL != rx_data) {
					spi_set_dma_read_write(dev, (u8*)rx_data, (u8*)tx_data, tr_count/4);
				} else {
					pr_err("Enable fullduplex but given invalid tx or rx buffer!\r\n");
				}
			} else {
				if (NULL != tx_data)  {
					spi_set_dma_write(dev, (u8*)tx_data, tr_count/4);
				} else {
					spi_set_dma_read(dev, (u8*)rx_data, tr_count/4);
				}
			}
		} else {
			if (NULL != tx_data)  {
				spi_set_dma_write(dev, (u8*)tx_data, tr_count/4);
			} else {
				spi_set_dma_read(dev, (u8*)rx_data, tr_count/4);
			}
		}
        /* Enable the SPI int events we are interested in*/
		#ifdef CONFIG_NVT_SPI_DMA_BUSY_WAIT
        while (1) {
            u32 sts;
            HAL_READ_UINT32(dev->base + SPI_STATUS_REG_OFS, sts);
            if (sts & SPI_INT_MSK_DMAED) {
                HAL_WRITE_UINT32(dev->base + SPI_STATUS_REG_OFS,
                SPI_INT_MSK_DMAED);
                break;
            }
        }
		#else
		wait_for_completion(&dev->done);
		#endif

		if (guiSupportFullDuplex) {
			spi_set_dma_direction(dev, SPI_DMA_DIR_DISABLE);
		}

		if (NULL != tx_data) {
			dma_addr_t dma_handle;
			dma_handle = dma_map_single(dev->dev, (void*)tx_data, tr_count, DMA_TO_DEVICE);
			if (dma_mapping_error(dev->dev, dma_handle)) {
				pr_err("Error: map tx dma buffer failed\r\n");
				return;
			}
			dma_sync_single_for_cpu(dev->dev, dma_handle, tr_count, DMA_TO_DEVICE);
			dma_unmap_single(dev->dev, dma_handle, tr_count, DMA_TO_DEVICE);
			tx_data += tr_count;
		}

		if (NULL != rx_data) {
			dma_addr_t dma_handle;
			dma_handle = dma_map_single(dev->dev, rx_data, tr_count, DMA_FROM_DEVICE);
			if (dma_mapping_error(dev->dev, dma_handle)) {
				pr_err("Error: map rx dma buffer failed\r\n");
				return;
			}
			dma_sync_single_for_cpu(dev->dev, dma_handle, tr_count, DMA_FROM_DEVICE);
			dma_unmap_single(dev->dev, dma_handle, tr_count, DMA_FROM_DEVICE);
			rx_data += tr_count;
		}

		count -= tr_count;
	}

	/* 3. Handle tailing non-word align parts */
	nvt_spi_transfer_polled(dev, count, tx_data, rx_data);
}

static int nvt_spi_work_one(struct spi_master *master, struct spi_device *spi, struct spi_transfer *t)
{
	struct nvt_spi *dev = spi_master_get_devdata(master);
	const u8 *tx_data = (const u8*)t->tx_buf;
	u8 *rx_data = t->rx_buf;
	unsigned int count = t->len;
	u8 bits_per_word = t->bits_per_word;
	u8 w_size;
	union SPI_CONFIG_REG config_reg = {0};
	#ifdef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	unsigned long flags;
	#endif

	if (!t->tx_buf && !t->rx_buf && t->len) {
		return -EINVAL;
	}
		
	config_reg.reg = spi_getreg(dev, SPI_CONFIG_REG_OFS);
	if (bits_per_word != 8 && bits_per_word != 16) {
		return -EINVAL;
	} else if (bits_per_word == 16) {
		config_reg.bit.spi_pktlen = SPI_PKT_LEN_ENUM_2BYTES;
        dev->word_size = 16;
        w_size = 2;
	} else if (bits_per_word == 8) {
		config_reg.bit.spi_pktlen = SPI_PKT_LEN_ENUM_1BYTE;
        dev->word_size = 8;
        w_size= 1;
	}
	spi_setreg(dev, SPI_CONFIG_REG_OFS, config_reg.reg);

	count = count / w_size;

	if (t->len & ((bits_per_word >> 3) - 1)) {
		return -EINVAL;
	}

	#ifdef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	spin_lock_irqsave(&dev->lock, flags);
	nvt_spi_transfer_dma(dev, count, tx_data, rx_data);
	spin_unlock_irqrestore(&dev->lock, flags);
	#else
	mutex_lock(&dev->m_lock);
	nvt_spi_transfer_dma(dev, count, tx_data, rx_data);
	mutex_unlock(&dev->m_lock);
	#endif

	spi_finalize_current_transfer(master);

	return 0;
}

static void nvt_spi_set_cs(struct spi_device *spi, bool enable)
{
	struct spi_master *master = spi->master;
	struct nvt_spi *dev = spi_master_get_devdata(master);

	if (!enable) {
		nvt_spi_set_npcs(dev, SPI_ACTIVE_CS);
	} else {
		nvt_spi_set_npcs(dev, SPI_INACTIVE_CS);
	}
}

#ifdef CONFIG_OF
static const struct of_device_id nvt_spi_of_dt_ids[] = {
	{ .compatible = "nvt,nvt_spi"},
	{},
};
MODULE_DEVICE_TABLE(of, nvt_spi_of_dt_ids);
#endif

static int nvt_spi_probe(struct platform_device *dev)
{
	struct spi_master *master;
	struct nvt_spi *c;
	int ret = -ENODEV;
	struct resource *res;
	#ifdef CONFIG_OF
	u32 dma = 0;
	u32 fullduplex = 0;
	u32 latch_delay = 0;
	u32 sample_edge = 0;
	u32 dev_id = 0;
	int cs_gpio;
	int num_cs, i;
	int bus_num;
	#endif

	pr_info("%s probe \n", dev->name);

	master = spi_alloc_master(&dev->dev, sizeof(*c));
	if (!master) {
		return -ENOMEM;
	}

	dev->dev.init_name = dev->name;
	c = spi_master_get_devdata(master);
	if (!c) {
		return ret;
	}

	//add dev pointer in nvt_spi sturcture
	c->dev = &(dev->dev);
	platform_set_drvdata(dev, master);

	#ifdef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	spin_lock_init(&c->lock);
	#else
	mutex_init(&c->m_lock);
	#endif

	init_completion(&c->done);

	#ifdef CONFIG_OF
	if (of_property_read_u32(dev->dev.of_node, "nvt-devname", &dev_id) == 0) {
		bus_num = dev_id;
	} else {
		pr_err("Get SPI_BUS num failed\n");
	}
	#if 0
	if (nvt_get_chip_id() == CHIP_NA51055) {    //52x
		if (bus_num > 2) {
			pr_err("Chip NA51055 unsupported spi_bus(%d)\n", bus_num);
			return -ENXIO;
		}
	}
	#endif
	#endif

	res = platform_get_resource(dev, IORESOURCE_MEM, 0);
	if (!res) {
		goto exit;
	}
	c->base = devm_ioremap_resource(&dev->dev, res);
	if (IS_ERR(c->base)) {
		ret = PTR_ERR(c->base);
		goto exit;
	}

	c->clk = devm_clk_get(&dev->dev, dev_name(&dev->dev));
	if (!IS_ERR(c->clk)) {
		if (!__clk_is_enabled(c->clk)) {
			clk_prepare_enable(c->clk);
		}
	} else {
		dev_err(&dev->dev, "%s: spi%d clk not found\n", __func__, dev->id);
	}

	c->record_frequency = 0;

	c->irq = platform_get_irq(dev, 0);
	if (c->irq < 0)
		goto exit_busy;

	ret = devm_request_irq(&dev->dev, c->irq, nvt_spi_irq, 0, dev->name, c);

	c->last_chipselect = -1;
	c->dma_support = 0;
	c->dma_fullduplex = 0;

	/* the spi->mode bits understood by this driver: */
	master->mode_bits = SPI_CS_HIGH | SPI_CPOL | SPI_CPHA | SPI_LSB_FIRST;
	#ifdef CONFIG_OF
	if (!of_property_read_u32(dev->dev.of_node, "nvt-devname", &dev_id)) {
		master->bus_num = dev_id;
	}

	if (nvt_get_chip_id() == CHIP_NS02401 || nvt_get_chip_id() == CHIP_NS02402 || nvt_get_chip_id() == CHIP_NS02501 || nvt_get_chip_id() == CHIP_NS02502) {
		guiSupportFullDuplex = TRUE;
	}

	if (!of_property_read_u32(dev->dev.of_node, "dma-support", &dma)) {
		c->dma_support = dma;
		if (guiSupportFullDuplex) {
			if (!of_property_read_u32(dev->dev.of_node, "dma-fullduplex", &fullduplex)) {
				c->dma_fullduplex = fullduplex;
			}
		}
	}

	if (!of_property_read_u32(dev->dev.of_node, "latch-delay", &latch_delay)) {
		if (latch_delay == 1) {
			printk("spi%d latch delay 1T\r\n", master->bus_num);
		} else if (latch_delay == 2) {
			printk("spi%d latch delay 2T\r\n", master->bus_num);
		}
		c->latch_clk_delay = latch_delay;
	}

	if (!of_property_read_u32(dev->dev.of_node, "sample-edge", &sample_edge)) {
		if (sample_edge == 1) {
			printk("spi%d sample edge rising edge\r\n", master->bus_num);
		} else if (sample_edge == 2) {
			printk("spi%d sample edge falling edge\r\n", master->bus_num);
		}
		c->sample_edge = sample_edge;
	}

	num_cs = of_gpio_named_count(dev->dev.of_node, "cs-gpios");

	if (num_cs) {
		for (i = 0; i < num_cs; i++) {
			cs_gpio = of_get_named_gpio(dev->dev.of_node, "cs-gpios", i);

			if (cs_gpio >= 0) {
				gpio_direction_output(cs_gpio, 1);
			}
		}
	}
	#else
	master->bus_num = dev->id;
	#endif

	master->setup = nvt_spi_setup;
	master->transfer_one = nvt_spi_work_one;
	master->set_cs = nvt_spi_set_cs;
	master->num_chipselect = (u16)UINT_MAX; /* any GPIO numbers */
	#ifdef CONFIG_OF
	master->dev.of_node = dev->dev.of_node;
	#endif

	if (c->dma_support == 0) {
		disable_irq(c->irq);
	}

	ret = spi_register_master(master);

	if (ret) {
		goto exit;
	}

	pr_info("%s: SPI bus driver %s is registered successfully \n", __func__, dev->name);
	return 0;

exit_busy:
	ret = -EBUSY;
exit:
	//TODO: DISABLE CLOCK
	platform_set_drvdata(dev, NULL);
	spi_master_put(master);

	return ret;
}

static int __exit nvt_spi_remove(struct platform_device *dev)
{
	struct spi_master *master;
	#ifndef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	struct nvt_spi *c;
	#endif

	master = spi_master_get(platform_get_drvdata(dev));

	if (master == NULL) {
		pr_err("Cannot find spi master\n");
		return -ENODEV;
	}

	#ifndef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	c = spi_master_get_devdata(master);

	if (c == NULL) {
		pr_err("Cannot find spi data\n");
		return -ENODEV;
	}
	#endif

#ifndef CONFIG_NVT_SPI_DMA_BUSY_WAIT
	mutex_destroy(&c->m_lock);
#endif

	spi_unregister_master(master);
	platform_set_drvdata(dev, NULL);

	//TODO: DISABLE CLOCK
	spi_master_put(master);

	return 0;
}

#ifdef CONFIG_PM
static int nvt_spi_suspend(struct device *dev)
{	
	int ret;
	struct spi_master *master = dev_get_drvdata(dev);
	struct nvt_spi *c = spi_master_get_devdata(master);
	
	//pr_info("%s %s enter\n", __func__, dev->init_name);

	if (!nvt_get_suspend_mode()){
		return 0;
	}

	ret = spi_master_suspend(master);
	if (ret) {
		pr_err("spi: cannot stop workqueue\r\n");
		return -1;
	}

	if (!IS_ERR(c->clk)) {
		if (__clk_is_enabled(c->clk)) {
			clk_disable_unprepare(c->clk);
		}
	}

	//pr_info("%s done\n", __func__);

	return 0;
}
static int nvt_spi_resume(struct device *dev)
{
	int ret;
	struct spi_master *master = dev_get_drvdata(dev);
	struct nvt_spi *c = spi_master_get_devdata(master);

	//pr_info("%s enter\n", __func__);

	if (!nvt_get_suspend_mode()){
		return 0;
	}

	if (!IS_ERR(c->clk)) {
		if (!__clk_is_enabled(c->clk)) {
			clk_prepare_enable(c->clk);
		}
	}
	
	//pr_info("%s done\n", __func__);

	ret = spi_master_resume(master);
	if (ret) {
		pr_err("spi: cannot resume workqueue\r\n");
		return -1;
	}

	return 0;
}
static const struct dev_pm_ops nvt_spi_pmops = {
	.suspend	= nvt_spi_suspend,
	.resume		= nvt_spi_resume,
};
#define NVTSPI_PMOPS &nvt_spi_pmops
#else
#define NVTSPI_PMOPS NULL
#endif /* CONFIG_PM */



/* work with hotplug and coldplug */
MODULE_ALIAS("spi:nvt_spi");

static struct platform_driver nvt_spi_driver = {
	.probe = nvt_spi_probe,
	.remove = __exit_p(nvt_spi_remove),
	.driver = {
		.name = "nvt_spi",
		.owner = THIS_MODULE,
		.pm = NVTSPI_PMOPS,
		#ifdef CONFIG_OF
		.of_match_table = nvt_spi_of_dt_ids,
		#endif
	},
};

static int __init nvt_spi_init(void)
{
	int ret;

	ret = platform_driver_register(&nvt_spi_driver);
	if (ret < 0) {
		return ret;
	}

	return 0;
}
module_init(nvt_spi_init);

static void __exit nvt_spi_exit(void)
{
	platform_driver_unregister(&nvt_spi_driver);
}
module_exit(nvt_spi_exit);

MODULE_DESCRIPTION("NVT SPI Driver");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.00.017");
