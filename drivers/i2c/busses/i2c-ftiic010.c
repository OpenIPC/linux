/*
 * Faraday FTIIC010 I2C Controller
 *
 * (C) Copyright 2010 Faraday Technology
 * Po-Yu Chuang <ratbert@faraday-tech.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/platform_device.h>
#include <linux/i2c.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/version.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/ratelimit.h>
#include <linux/clk.h>
#include "i2c-ftiic010.h"

#ifdef CONFIG_I2C_NVT_POLLING_MODE
#define I2C_INTERRUPT_MODE 0
#define I2C_INIT_BC 0 // 1 : bus clear mode (send 9 clk on SCL)
#else
#define I2C_INTERRUPT_MODE 1
#define I2C_INIT_BC 1 // 1 : bus clear mode (send 9 clk on SCL)
#endif

#ifdef CONFIG_OF
#include <linux/of_irq.h>
#endif

#define NVT_I2C_VERSION     "1.0.0"

static int i2c_get_max_tsr(int clock_hz);

#define MAX_RETRY	1000
#define SCL_SPEED	(100 * 1000)
#define TIMEOUT     (HZ/10)	/* 100 ms */

#define GSR_DEF	    0xF
//#define TSR_DEF	    0x27
#define I2C_SOURCE_CLOCK_DFT 150000000
#define I2C_CLC_DEFAULT_TSR(source_clock_hz, clock_hz) ((source_clock_hz / 3) / (clock_hz * 2)) // TSR = SCL_LOW / 3 = ((i2c source clock (Hz) / i2c speed (Hz) * 2)) / 3
#define I2C_GET_DEFAULT_TSR(source_clock_hz, clock_hz) (I2C_CLC_DEFAULT_TSR(source_clock_hz, clock_hz) < i2c_get_max_tsr(clock_hz)) ? I2C_CLC_DEFAULT_TSR(source_clock_hz, clock_hz) : i2c_get_max_tsr(clock_hz)

// based on I2C_bus_specifications_V2_0.pdf
static int i2c_get_max_tsr(int clock_hz)
{
	int max_tsr_ns, max_tsr;

	if (clock_hz <= 100000) {
		// 100KHz
		max_tsr_ns = 5000;
	} else if (clock_hz <= 400000) {
		// 400KHz
		max_tsr_ns = 900;
	} else if (clock_hz <= 1000000) {
		// 1000KHz
		max_tsr_ns = 450;
	} else {
		max_tsr_ns = 49; // SCL_LOW / 4 base on 3.4MHz.
	}

	max_tsr = (max_tsr_ns * (I2C_SOURCE_CLOCK_DFT / 1000000)) / 1000;

	return max_tsr;
}

struct ftiic010 {
	struct resource *res;
	void __iomem *base;
	struct completion   cmd_complete;
	struct clk          *clk;
	int irq;
	struct i2c_adapter adapter;

	int bal; // i2c bus arbitration lost
	int bscltimeout;
	int nack;
	volatile u8 send_nack;

	/* Default I2C bus speed in HZ */
	int default_bus_speed;
	/* Semaphore lock for dynamically adjusting the bus speed */
	struct semaphore sem_lock;
	int	hdmi_i2c;	/* Is a HDMI device? */
	int tsr;
	int gsr;
	u8 dtsi_set_tsr; // 0: dtsi not set tsr, 1: dtsi set tsr
	u8 dtsi_set_gsr; // 0: dtsi not set gsr, 1: dtsi set gsr
};

/* Keep a record of all I2C platform device instances */
static struct platform_device *i2c_pdev_array[I2C_FTI2C010_COUNT] = {
	[0 ... (I2C_FTI2C010_COUNT - 1)] = NULL
};

#ifdef CONFIG_OF
/* Count the I2C host number descripted in device tree script */
static int i2c_of_probe_count;
#endif

/* Add a proc node for adjusting default bus speed */
static struct proc_dir_entry *ftiic010_proc_root;
static struct proc_dir_entry *ftiic010_proc_bus_speed;

int ftiic010_set_default_bus_speed(int bus_id, int hz, int proc);

/******************************************************************************
 * internal functions
 *****************************************************************************/
static void ftiic010_reset(struct ftiic010 *ftiic010)
{
	int cr = FTIIC010_CR_I2C_RST;

	dev_dbg(&ftiic010->adapter.dev, "rst i2c module\r\n");

	iowrite32(cr, ftiic010->base + FTIIC010_OFFSET_CR);

	/* Wait until reset bit cleared by hw */
	while (ioread32(ftiic010->base + FTIIC010_OFFSET_CR) &
	       FTIIC010_CR_I2C_RST)
		;
}

void ftiic010_set_clock_speed(struct ftiic010 *ftiic010, int hz)
{
#if 1
	if (ftiic010 == NULL) {
		printk("%s input error\r\n", __func__);
		return;
	}
	ftiic010_set_default_bus_speed(ftiic010->adapter.nr, hz, 1);
#else
	int cdr, gsr;
	u32 clk_rate;

	if (unlikely(hz < 50 * 1000)) {
		dev_err(&ftiic010->adapter.dev,
			"Speed smaller than 50 KHz, set %d hz fail\n", hz);
		return;
	}

	if (unlikely(hz > 400 * 1000)) {
		dev_err(&ftiic010->adapter.dev,
			"Speed greater than 400 KHz, set %d hz fail\n", hz);
		return;
	}

	/* Read bit field [13:10] -> bit mask: 0x3C00 */
	gsr = (ioread32(ftiic010->base + FTIIC010_OFFSET_TGSR) & 0x3C00) >> 10;
	clk_rate = clk_get_rate(ftiic010->clk);
	cdr = (clk_rate / hz - gsr) / 2 - 2;
	cdr &= FTIIC010_CDR_MASK;

	dev_dbg(&ftiic010->adapter.dev, "  [CDR] = %08x\n", cdr);
	iowrite32(cdr, ftiic010->base + FTIIC010_OFFSET_CDR);
#endif
}
EXPORT_SYMBOL(ftiic010_set_clock_speed);

static void ftiic010_set_tgsr(struct ftiic010 *ftiic010, int tsr, int gsr)
{
	int tgsr;

	tgsr = FTIIC010_TGSR_TSR(tsr);
	tgsr |= FTIIC010_TGSR_GSR(gsr);

	dev_dbg(&ftiic010->adapter.dev, "%s  [TGSR] = %08x\n", __func__, tgsr);
	iowrite32(tgsr, ftiic010->base + FTIIC010_OFFSET_TGSR);
}

static void ftiic010_hw_init(struct ftiic010 *ftiic010, bool sen_9clk)
{
#if I2C_INIT_BC
	int timeout;


	if (sen_9clk) {
		// bus clear
		printk("Output extra 9 SCL clocks to release device hang!\n");
		iowrite32(FTIIC010_CR_BC | ioread32(ftiic010->base + FTIIC010_OFFSET_CR), ftiic010->base + FTIIC010_OFFSET_CR);
		timeout = 10000;
		while (1) {
			if ((ioread32(ftiic010->base + FTIIC010_OFFSET_CR) & FTIIC010_CR_BC) == 0) {
				break;
			}
			timeout--;
			if (timeout == 0) {
				printk("wait FTIIC010_CR_BC timeout\n");
				break;
			}
		}
	}

	// reset i2c controller
	ftiic010_reset(ftiic010);
	ftiic010_set_tgsr(ftiic010, ftiic010->tsr, ftiic010->gsr);
	ftiic010_set_default_bus_speed(ftiic010->adapter.nr, ftiic010->default_bus_speed, 0);

	// enable interrupts
	iowrite32(FTIIC010_INTR_EN | ioread32(ftiic010->base + FTIIC010_OFFSET_CR), ftiic010->base + FTIIC010_OFFSET_CR);

#else
	int cr, sda, i;

	/* Reset FTIIC010 first for arbitration lost */
	ftiic010_reset(ftiic010);
	ftiic010_set_tgsr(ftiic010, ftiic010->tsr, ftiic010->gsr);
	ftiic010_set_default_bus_speed(ftiic010, ftiic010->default_bus_speed, 0);
	dev_dbg(&ftiic010->adapter.dev, "Hardware init!\n");
	/* Wait some time to make sure I2C host is ready */
	udelay(100);

	cr = ioread32(ftiic010->base + FTIIC010_OFFSET_CR);

	/* Device I2C hangs detection & recovery */
	for (i = 0; i < 9; i++) {
		sda =
		    ioread32(ftiic010->base +
			     FTIIC010_OFFSET_BMR) & FTIIC010_BMR_SDA_IN;
		if (sda == 0) {
			iowrite32(cr | FTIIC010_CR_SCL_LOW,
				  ftiic010->base + FTIIC010_OFFSET_CR);
			udelay(50);
			iowrite32((cr & ~(FTIIC010_CR_SCL_LOW)),
				  ftiic010->base + FTIIC010_OFFSET_CR);
			udelay(50);
		} else {
			break;
		}
	}

	if (i != 0)
		printk("Output extra %d SCL clocks to release device hang!\n", i);

	/* Issue a stop condition */
	iowrite32(cr | FTIIC010_CR_SCL_LOW,
		  ftiic010->base + FTIIC010_OFFSET_CR);
	udelay(10);
	iowrite32(cr | FTIIC010_CR_SDA_LOW,
		  ftiic010->base + FTIIC010_OFFSET_CR);
	udelay(10);
	iowrite32((cr & ~(FTIIC010_CR_SCL_LOW)),
		  ftiic010->base + FTIIC010_OFFSET_CR);
	udelay(10);
	iowrite32((cr & ~(FTIIC010_CR_SDA_LOW)),
		  ftiic010->base + FTIIC010_OFFSET_CR);
	dev_dbg(&ftiic010->adapter.dev, "Issue a stop condition!\n");

	/* Reset FTIIC010 again */
	ftiic010_reset(ftiic010);
	ftiic010_set_tgsr(ftiic010, ftiic010->tsr, ftiic010->gsr);
	ftiic010_set_default_bus_speed(ftiic010, ftiic010->default_bus_speed, 0);
	/* Wait some time to make sure I2C host is ready */
	udelay(100);
#endif
}

int ftiic010_get_default_bus_speed(int bus_id)
{
	struct platform_device *pdev;
	struct ftiic010 *ftiic010;
	int hz;

	if ((bus_id >= I2C_FTI2C010_COUNT) || (i2c_pdev_array[bus_id] == NULL)) {
		printk("%s bus_id %d out of range\n", __func__, bus_id);
		return -1;
	}

	pdev = i2c_pdev_array[bus_id];
	ftiic010 = platform_get_drvdata(pdev);

	down(&ftiic010->sem_lock);

	hz = ftiic010->default_bus_speed;

	up(&ftiic010->sem_lock);

	return hz;
}

int ftiic010_set_default_bus_speed(int bus_id, int hz, int proc)
{
	struct platform_device *pdev;
	struct ftiic010 *ftiic010;
	int cdr, gsr;
	u32 clk_rate;

	if ((bus_id >= I2C_FTI2C010_COUNT) || (i2c_pdev_array[bus_id] == NULL)) {
		printk("%s bus_id %d out of range\n", __func__, bus_id);
		return -1;
	}

	/* Valid bus speed value: from 50 to 400 KHz */
	if ((hz < 50000) || (hz > 400000)) {
		printk("%s %d hz out of range\n", __func__, hz);
		return -1;
	}

	pdev = i2c_pdev_array[bus_id];
	ftiic010 = platform_get_drvdata(pdev);

	if (proc) {
		down(&ftiic010->sem_lock);
	}

	ftiic010->default_bus_speed = hz;

	if (ftiic010->dtsi_set_tsr == 0) {
		// modify tsr value, accroding to bus speed
		ftiic010->tsr = I2C_GET_DEFAULT_TSR(clk_get_rate(ftiic010->clk), ftiic010->default_bus_speed);
	}

	ftiic010_set_tgsr(ftiic010, ftiic010->tsr, ftiic010->gsr);


	/* Read bit field [13:10] -> bit mask: 0x3C00 */
	clk_rate = clk_get_rate(ftiic010->clk);
	gsr = ftiic010->gsr;
	cdr = ((clk_rate / ftiic010->default_bus_speed) - gsr - 4) >> 1;
	cdr &= FTIIC010_CDR_MASK;

	iowrite32(cdr, ftiic010->base + FTIIC010_OFFSET_CDR);
	dev_dbg(&ftiic010->adapter.dev, "%s(%d) [CDR]=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_CDR));

	if (proc) {
		up(&ftiic010->sem_lock);
	}

	return 0;
}

static inline void ftiic010_set_cr(struct ftiic010 *ftiic010, int start,
				   int stop, int nak)
{
	unsigned int cr;

	cr = FTIIC010_CR_I2C_EN | FTIIC010_CR_SCL_EN | FTIIC010_CR_TB_EN
#ifdef I2C_INTERRUPT_MODE
	    | FTIIC010_CR_DRI_EN
#endif
	    | FTIIC010_CR_BERRI_EN | FTIIC010_CR_ALI_EN;

	if (start)
		cr |= FTIIC010_CR_START;

	if (stop)
		cr |= FTIIC010_CR_STOP;

	if (nak) {
		cr |= FTIIC010_CR_NAK;
		ftiic010->send_nack = 1;
	}

	iowrite32(cr, ftiic010->base + FTIIC010_OFFSET_CR);
}

static void ftiic010_hdl_nack(struct ftiic010 *ftiic010)
{
	u32  timeout, reg;

	/*Configure controller to send STOP condition*/
	iowrite32((FTIIC010_CR_TB_EN | FTIIC010_CR_STOP | ioread32(ftiic010->base + FTIIC010_OFFSET_CR)) & ~(FTIIC010_CR_NAK|FTIIC010_CR_START), ftiic010->base + FTIIC010_OFFSET_CR);

	/*Wait for STOP condition sent, controller back to idle*/
	timeout = TIMEOUT;
	do {
		timeout--;
		reg = ioread32(ftiic010->base + FTIIC010_OFFSET_SR);
		reg = reg & FTIIC010_SR_BUSBUSY;
	} while ((reg == 1) && timeout);


	if (timeout == 0) {
		dev_err(&ftiic010->adapter.dev, "Receive NACK, send STOP, wait for ready timeout! sts=0x%.8x\r\n", (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
	}
}

static int ftiic010_tx_byte(struct ftiic010 *ftiic010, __u8 data, int start, int stop, int rw)
{
#ifdef I2C_INTERRUPT_MODE
	int rt;
#else
	int i = 0;
	unsigned int status;
#endif

	iowrite32(data, ftiic010->base + FTIIC010_OFFSET_DR);

	ftiic010->nack = 0;
	ftiic010->bal = 0;
	ftiic010->bscltimeout = 0;
	ftiic010->send_nack = 0;
	reinit_completion(&ftiic010->cmd_complete);

	ftiic010_set_cr(ftiic010, start, stop, 0);

#ifdef I2C_INTERRUPT_MODE
	rt = wait_for_completion_timeout(&ftiic010->cmd_complete, TIMEOUT);

	if (rt == 0) {
		dev_err(&ftiic010->adapter.dev, "%d jiffies timeout sts=0x%.8x\n", TIMEOUT, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		return -ETIMEDOUT;
	}

	if (ftiic010->nack) {
		dev_err(&ftiic010->adapter.dev, "%s(%d) nack! sts=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		ftiic010_hdl_nack(ftiic010);
		return -EREMOTEIO;
	}

	if (ftiic010->bal) {
		dev_err(&ftiic010->adapter.dev, "%s(%d) arbitration lost! sts=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		return -EREMOTEIO;
	}

	if (ftiic010->bscltimeout) {
		dev_err(&ftiic010->adapter.dev, "%s(%d) scl low timeout! sts=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		return -EREMOTEIO;
	}

	return 0;
#else
	for (i = 0; i < MAX_RETRY; i++) {
		status = ioread32(ftiic010->base + FTIIC010_OFFSET_SR);
		if (status & FTIIC010_SR_DR) {
			///< Clear status, write 1 to clear
			iowrite32(status, ftiic010->base + FTIIC010_OFFSET_SR);
			return 0;
		}

		udelay(1);
	}
	return -EIO;
#endif
}

static int ftiic010_rx_byte(struct ftiic010 *ftiic010, int stop, int nak)
{
#ifdef I2C_INTERRUPT_MODE
	int rt;
#else
	int i = 0;
	unsigned int status;
#endif

	ftiic010->nack = 0;
	ftiic010->bal = 0;
	ftiic010->bscltimeout = 0;
	ftiic010->send_nack = 0;
	reinit_completion(&ftiic010->cmd_complete);

	ftiic010_set_cr(ftiic010, 0, stop, nak);

#ifdef I2C_INTERRUPT_MODE
	rt = wait_for_completion_timeout(&ftiic010->cmd_complete, TIMEOUT);

	if (rt == 0) {
		dev_err(&ftiic010->adapter.dev, "%d jiffies timeout sts=0x%.8x\n", TIMEOUT, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		return -ETIMEDOUT;
	}

	if (ftiic010->nack) {
		dev_err(&ftiic010->adapter.dev, "%s(%d) nack! sts=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		ftiic010_hdl_nack(ftiic010);
		return -EREMOTEIO;
	}

	if (ftiic010->bal) {
		dev_err(&ftiic010->adapter.dev, "%s(%d) arbitration lost! sts=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		return -EREMOTEIO;
	}

	if (ftiic010->bscltimeout) {
		dev_err(&ftiic010->adapter.dev, "%s(%d) scl low timeout! sts=0x%.8x\n", __func__, __LINE__, (int)ioread32(ftiic010->base + FTIIC010_OFFSET_SR));
		return -EREMOTEIO;
	}

	return ioread32(ftiic010->base + FTIIC010_OFFSET_DR) & FTIIC010_DR_MASK;
#else
	for (i = 0; i < MAX_RETRY; i++) {
		status = ioread32(ftiic010->base + FTIIC010_OFFSET_SR);
		if (status & FTIIC010_SR_DR) {
			///< Clear status, write 1 to clear
			iowrite32(status, ftiic010->base + FTIIC010_OFFSET_SR);

			return ioread32(ftiic010->base + FTIIC010_OFFSET_DR) & FTIIC010_DR_MASK;
		}
		udelay(1);
	}

	dev_err(&ftiic010->adapter.dev, "I2C: Failed to receive!\n");
	return -EIO;
#endif
}

static int ftiic010_tx_msg(struct ftiic010 *ftiic010,
			   struct i2c_msg *msg, int last)
{
	__u8 data;
	int i, ret, stop;

	data = (msg->addr & 0x7f) << 1 | 0;	/* write */
	ret = ftiic010_tx_byte(ftiic010, data, 1, 0, 0);
	if (unlikely(ret < 0)) {
		dev_err(&ftiic010->adapter.dev, "ftiic010_tx_msg addr 0x%.2x data 0x%.2x fail (%d)\r\n", (int)msg->addr, (int)data, ret);
		return ret;
	}

	for (i = 0; i < msg->len; i++) {
		stop = 0;

		if (last && (i + 1 == msg->len))
			stop = 1;

		ret = ftiic010_tx_byte(ftiic010, msg->buf[i], 0, stop, 0);
		if (unlikely(ret < 0)) {
			dev_err(&ftiic010->adapter.dev, "ftiic010_tx_msg addr 0x%.2x data 0x%.2x fail (%d)\r\n", (int)msg->addr, (int)data, ret);
			return ret;
		}
	}

	return 0;
}

static int ftiic010_rx_msg(struct ftiic010 *ftiic010,
			   struct i2c_msg *msg, int last)
{
	__u8 data;
	int i, ret, nak, stop;

	data = (msg->addr & 0x7f) << 1 | 1;	/* read */
	ret = ftiic010_tx_byte(ftiic010, data, 1, 0, 1);
	if (unlikely(ret < 0)) {
		pr_err("ftiic010_rx_msg addr 0x%.2x data 0x%.2x fail (%d)\r\n", (int)msg->addr, (int)data, ret);
		return ret;
	}

	for (i = 0; i < msg->len; i++) {
		nak = 0;
		stop = 0;

		if (i + 1 == msg->len) {
			if (last)
				stop = 1;
			nak = 1;
		}

		ret = ftiic010_rx_byte(ftiic010, stop, nak);
		if (unlikely(ret < 0)) {
			pr_err("ftiic010_rx_msg addr 0x%.2x fail (%d)\r\n", (int)msg->addr, ret);
			return ret;
		}

		msg->buf[i] = ret;
	}

	return 0;
}

static int ftiic010_do_msg(struct ftiic010 *ftiic010,
			   struct i2c_msg *msg, int last)
{
	if (msg->flags & I2C_M_RD)
		return ftiic010_rx_msg(ftiic010, msg, last);
	else
		return ftiic010_tx_msg(ftiic010, msg, last);
}

/******************************************************************************
 * interrupt handler
 *****************************************************************************/
#ifdef I2C_INTERRUPT_MODE
static irqreturn_t ftiic010_interrupt(int irq, void *dev_id)
{
	struct ftiic010 *ftiic010 = dev_id;
	u32 cr_reg, sr_reg;


	cr_reg = ioread32(ftiic010->base + FTIIC010_OFFSET_CR);
	sr_reg = ioread32(ftiic010->base + FTIIC010_OFFSET_SR);

	sr_reg &= (FTIIC010_INTR_CHK);
	if (sr_reg == 0) {
		return IRQ_HANDLED;
	}

	/* check enable interrupt */
	if ((cr_reg & FTIIC010_CR_DRI_EN) == 0) {
		sr_reg &= ~(FTIIC010_SR_DR);
	}

	if ((cr_reg & FTIIC010_CR_BERRI_EN) == 0) {
		sr_reg &= ~(FTIIC010_SR_BERR);
	}

	if ((cr_reg & FTIIC010_CR_STOPI_EN) == 0) {
		sr_reg &= ~(FTIIC010_SR_STOP);
		if ((cr_reg & FTIIC010_CR_GC_EN) == 0) {
			sr_reg &= ~(FTIIC010_SR_GC);
		}
	}

	if ((cr_reg & FTIIC010_CR_SAMI_EN) == 0) {
		sr_reg &= ~(FTIIC010_SR_SAM);
	}

	if ((cr_reg & FTIIC010_CR_ALI_EN) == 0) {
		sr_reg &= ~(FTIIC010_SR_AL);
	}

	if ((cr_reg & FTIIC010_CR_SCLTIMEOUTI_EN) == 0) {
		sr_reg &= ~(FTIIC010_SR_SCLTIMEOUT);
	}

	/* handle enabled interrupt status */
	if (sr_reg) {
		/* clear interrupt status */
		iowrite32(sr_reg, ftiic010->base + FTIIC010_OFFSET_SR);

		/* check interrupt status */
		if (sr_reg & FTIIC010_SR_DR) {
			complete(&ftiic010->cmd_complete);
		}

		if (sr_reg & FTIIC010_SR_AL) {
			ftiic010->bal = 1;
			complete(&ftiic010->cmd_complete);
		}

		if (sr_reg & FTIIC010_SR_BERR) {
			if (ftiic010->send_nack == 1) {
				ftiic010->send_nack = 0;
			} else {
				ftiic010->nack = 1;
			}
			complete(&ftiic010->cmd_complete);
		}

		if (sr_reg & FTIIC010_SR_SCLTIMEOUT) {
			ftiic010->bscltimeout = 1;
			complete(&ftiic010->cmd_complete);
		}
	}

	return IRQ_HANDLED;
}
#endif

/******************************************************************************
 * struct i2c_algorithm functions
 *****************************************************************************/
static int ftiic010_master_xfer(struct i2c_adapter *adapter,
				struct i2c_msg *msgs, int num)
{
	struct ftiic010 *ftiic010 = i2c_get_adapdata(adapter);
	int i, ret, last = 0;

#ifdef I2C_INTERRUPT_MODE
	if (irqs_disabled()) {
		printk_ratelimited(KERN_ERR
				   "Please don't disable interrupt during I2C transfers (in I2C interrupt mode)!\n");
		return -EIO;
	}
#endif

	down(&ftiic010->sem_lock);

	for (i = 0; i < num; i++) {

		if (i == num - 1)
			last = 1;

		ret = ftiic010_do_msg(ftiic010, &msgs[i], last);
		if (unlikely(ret < 0)) {
			ftiic010_hw_init(ftiic010, 1);
			up(&ftiic010->sem_lock);
			return ret;
		}
	}

	up(&ftiic010->sem_lock);
	return num;
}

static u32 ftiic010_functionality(struct i2c_adapter *adapter)
{
	return I2C_FUNC_I2C | I2C_FUNC_SMBUS_EMUL;
}

static struct i2c_algorithm ftiic010_algorithm = {
	.master_xfer = ftiic010_master_xfer,
	.functionality = ftiic010_functionality,
};

#ifdef CONFIG_OF
static int ftiic010_i2c_of_probe(struct platform_device *pdev,
				 struct ftiic010 *i2c)
{
	struct device_node *np = pdev->dev.of_node;
	u32 clock_frequency;
	u32 irq;
	u32 gsr, tsr;

	if (of_property_read_u32(np, "clock-frequency", &clock_frequency)) {
		dev_err(&pdev->dev, "Missing parameter 'clock-frequency'\n");
		clock_frequency = SCL_SPEED;
	}
	i2c->default_bus_speed = clock_frequency;

	irq = irq_of_parse_and_map(np, 0);
	if (irq == 0) {
		dev_err(&pdev->dev,
			"Missing required parameter 'IRQ number'\n");
		return -ENODEV;
	}

	i2c->irq = irq;

	/* gsr [option]*/
	if(of_property_read_u32(np, "gsr", &gsr) == 0) {
		i2c->gsr = gsr;
		i2c->dtsi_set_gsr = 1;
	} else {
		i2c->gsr = GSR_DEF;
		i2c->dtsi_set_gsr = 0;
	}

	/* tsr [option]*/
	if(of_property_read_u32(np, "tsr", &tsr) == 0) {
		i2c->tsr = tsr;
		i2c->dtsi_set_tsr = 1;
	} else {
		i2c->tsr = I2C_GET_DEFAULT_TSR(I2C_SOURCE_CLOCK_DFT, i2c->default_bus_speed);
		i2c->dtsi_set_tsr = 0;
	}

	if (i2c_of_probe_count < I2C_FTI2C010_COUNT) {
		pdev->id = i2c_of_probe_count;
		i2c_of_probe_count++;
	} else
		dev_err(&pdev->dev,
			"Only %d FTIIC010 hosts are available, please check the device tree script!\n",
			I2C_FTI2C010_COUNT);
	return 0;
}
#else
#define ftiic010_i2c_of_probe(pdev, i2c) -ENODEV
#endif

/******************************************************************************
 * proc node functions
 *****************************************************************************/
/*
	proc fuction - bus speed
*/
static int ftiic010_proc_bus_speed_show(struct seq_file *sfile, void *v)
{
	int i, hz;

	seq_puts(sfile, "\nCommands to set the I2C bus speed: ");
	seq_printf(sfile,
		   "\necho [bus id] [speed in KHz, 50~400 KHz] > /proc/ftiic010/bus_speed");
	seq_printf(sfile,
		   "\ne.g. \"echo 0 50 > /proc/ftiic010/bus_speed\" -> set bus speed of I2C#0 to 50 KHz.");
	seq_printf(sfile,
		   "\n-------------------------------------------------------------------------------\n");
	seq_puts(sfile, "Current I2C bus default speed:\n");

	for (i = 0; i < I2C_FTI2C010_COUNT; i++) {
		hz = ftiic010_get_default_bus_speed(i);
		if (hz != -1)
			seq_printf(sfile, "I2C#%d: %d (KHz)\n", i, hz / 1000);
	}
	return 0;
}

static ssize_t ftiic010_proc_bus_speed_write(struct file *file,
					     const char __user *buffer,
					     size_t count, loff_t *ppos)
{
	int ret, bus_id, speed;
	char value_str[32] = { '\0' };

	if (copy_from_user(value_str, buffer, count))
		return -EFAULT;

	ret = sscanf(value_str, "%d %d\n", &bus_id, &speed);

	ret = ftiic010_set_default_bus_speed(bus_id, speed * 1000, 1);
	if (ret == 0) {
		printk_ratelimited(KERN_NOTICE
				   "Set the bus speed of I2C#%d to %d KHz!\n",
				   bus_id, speed);
	}

	return count;
}

static int ftiic010_proc_bus_speed_open(struct inode *inode, struct file *file)
{
	return single_open(file, ftiic010_proc_bus_speed_show, PDE_DATA(inode));
}

static const struct file_operations ftiic010_proc_bus_speed_ops = {
	.owner = THIS_MODULE,
	.open = ftiic010_proc_bus_speed_open,
	.write = ftiic010_proc_bus_speed_write,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

/*
	proc fuction - common
*/
static void ftiic010_proc_remove(void)
{
	if (ftiic010_proc_root) {
		if (ftiic010_proc_bus_speed)
			remove_proc_entry("bus_speed", ftiic010_proc_root);
	}
	remove_proc_entry("ftiic010", NULL);
	ftiic010_proc_root = NULL;
}

static int ftiic010_proc_init(void)
{
	int ret = 0;

	/* root */
	ftiic010_proc_root = proc_mkdir("ftiic010", NULL);
	if (!ftiic010_proc_root) {
		pr_err("[I2C] create proc node 'ftiic010' failed!\n");
		ret = -EINVAL;
		goto end;
	}

	/* bus_speed */
	ftiic010_proc_bus_speed =
	    proc_create_data("bus_speed", S_IRUGO | S_IXUGO, ftiic010_proc_root,
			     &ftiic010_proc_bus_speed_ops, NULL);
	if (!ftiic010_proc_bus_speed) {
		pr_err("[I2C] create proc node 'ftiic010/bus_speed' failed!\n");
		ret = -EINVAL;
		goto err;
	}

end:
	return ret;

err:
	ftiic010_proc_remove();
	return ret;
}

/******************************************************************************
 * struct platform_driver functions
 *****************************************************************************/
static int ftiic010_probe(struct platform_device *pdev)
{
	struct ftiic010 *ftiic010;
	struct resource *res;
	int irq;
	int ret;
	char name[32];
#ifdef CONFIG_OF
    const char *status;
     int statlen;
	u32 *pID;
#endif

#ifdef CONFIG_OF
    status = (char *)of_get_property(pdev->dev.of_node, "status", &statlen);
    if (status) {
	    if (statlen > 0) {
			if (!strcmp(status, "disabled"))
				return -ENXIO;
		}
	}
#endif

	/*
	 * This function will be called several times
	 * and pass different pdev structure
	 */
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res)
		return -ENXIO;

	ftiic010 = kzalloc(sizeof(*ftiic010), GFP_KERNEL);
	if (!ftiic010) {
		ret = -ENOMEM;
		dev_err(&pdev->dev, "Could not allocate private data\n");
		goto err_alloc;
	}

	init_completion(&ftiic010->cmd_complete);
	sema_init(&ftiic010->sem_lock, 1);

	/* Mark the region is occupied */
	ftiic010->res = request_mem_region(res->start,
					   res->end - res->start,
					   dev_name(&pdev->dev));
	if (ftiic010->res == NULL) {
		dev_err(&pdev->dev, "Could not reserve memory region\n");
		ret = -ENOMEM;
		goto err_req_mem;
	}

	ftiic010->base = ioremap(res->start, res->end - res->start);
	if (ftiic010->base == NULL) {
		dev_err(&pdev->dev, "Failed to ioremap\n");
		ret = -ENOMEM;
		goto err_ioremap;
	}

	/* initialize i2c adapter */
	ftiic010->adapter.owner = THIS_MODULE;
	ftiic010->adapter.algo = &ftiic010_algorithm;
	ftiic010->adapter.timeout = 1;
	ftiic010->adapter.dev.parent = &pdev->dev;
#ifdef CONFIG_OF
	ftiic010->adapter.dev.of_node = pdev->dev.of_node;
	if (ftiic010_i2c_of_probe(pdev, ftiic010) != 0)
		ftiic010->default_bus_speed = SCL_SPEED;
	irq = platform_get_irq(pdev, 0);

	pID = (u32 *)of_get_property(pdev->dev.of_node, "id", NULL);
	if (pID)
		pdev->id = __be32_to_cpu(*pID);

	ftiic010->adapter.nr = pdev->id;

	if ((u32 *)of_get_property(pdev->dev.of_node, "hdmi", NULL))
		ftiic010->hdmi_i2c = 1;
#else
	ftiic010->default_bus_speed = SCL_SPEED;
	irq = platform_get_irq(pdev, 0);
#endif
	snprintf(name, 32, "ftiic010 adapter#%d", pdev->id);
	strcpy(ftiic010->adapter.name, name);

	if (i2c_pdev_array[pdev->id] == NULL)
		i2c_pdev_array[pdev->id] = pdev;

	i2c_set_adapdata(&ftiic010->adapter, ftiic010);

#ifdef I2C_INTERRUPT_MODE
	ret = devm_request_irq(&pdev->dev, ftiic010->irq, ftiic010_interrupt, 0,
						 pdev->name, ftiic010);
	if (ret) {
		dev_err(&pdev->dev, "Failed to request irq %d\n", irq);
		goto err_req_irq;
	}
	ftiic010->irq = irq;
#endif

	/* Create the proc node for adjusting default bus speed */
	if (ftiic010_proc_root == NULL) {
		ret = ftiic010_proc_init();
		if (ret < 0)
			ftiic010_proc_remove();
	}
#ifdef I2C_INTERRUPT_MODE
	pr_info("NVT I2C%d Driver Version: %s(hdmi:%s) irq %d, mapped at %p\n", pdev->id, NVT_I2C_VERSION, ftiic010->hdmi_i2c ? "yes":"no", irq, ftiic010->base);
#else
	pr_info("NVT I2C%d Driver Version: %s(hdmi:%s) \n", pdev->id, NVT_I2C_VERSION, ftiic010->hdmi_i2c ? "yes":"no");
#endif

	platform_set_drvdata(pdev, ftiic010);

	/* config clk */
	ftiic010->clk = devm_clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (IS_ERR(ftiic010->clk)) {
		dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
		ftiic010->clk = NULL;
	}
	else {
		clk_prepare(ftiic010->clk);
		clk_enable(ftiic010->clk);
	}

	ftiic010_hw_init(ftiic010, 0);

//#define I2C_DYNAMIC_BUS_NUM
#ifndef I2C_DYNAMIC_BUS_NUM
	/* "pdev->id" was defined in platform.c */
	ftiic010->adapter.nr = pdev->id;
	ret = i2c_add_numbered_adapter(&ftiic010->adapter);
#else
	ret = i2c_add_adapter(&ftiic010->adapter);
#endif
	if (ret) {
		dev_err(&pdev->dev, "Failed to add i2c adapter\n");
		goto err_add_adapter;
	}
	return 0;

err_add_adapter:
#ifdef I2C_INTERRUPT_MODE
	free_irq(ftiic010->irq, ftiic010);
err_req_irq:
#endif
	iounmap(ftiic010->base);
err_ioremap:
	release_resource(ftiic010->res);
err_req_mem:
	kfree(ftiic010);
err_alloc:
	return ret;
};

static int ftiic010_remove(struct platform_device *pdev)
{
	struct ftiic010 *ftiic010 = platform_get_drvdata(pdev);

	platform_set_drvdata(pdev, NULL);
	i2c_del_adapter(&ftiic010->adapter);
#ifdef I2C_INTERRUPT_MODE
	free_irq(ftiic010->irq, ftiic010);
#endif

	clk_disable_unprepare(ftiic010->clk);
	ftiic010->clk = NULL;

	iounmap(ftiic010->base);
	release_resource(ftiic010->res);
	kfree(ftiic010);
	return 0;
};

#ifdef CONFIG_OF
static const struct of_device_id ftiic_of_ids[] = {
	{.compatible = "nvt,ftiic010"},
	{},
};

MODULE_DEVICE_TABLE(of, ftiic_of_ids);
#else
#define ftiic_of_ids     NULL
#endif

static struct platform_driver ftiic010_driver = {
	.probe = ftiic010_probe,
	.remove = ftiic010_remove,
	.driver = {
		   .name = "nvt,ftiic010",
		   .owner = THIS_MODULE,
		   .of_match_table = of_match_ptr(ftiic_of_ids),
		   },
};

/******************************************************************************
 * initialization / finalization
 *****************************************************************************/
static int __init ftiic010_init(void)
{
	return platform_driver_register(&ftiic010_driver);
}

static void __exit ftiic010_exit(void)
{
	platform_driver_unregister(&ftiic010_driver);
}

module_init(ftiic010_init);
module_exit(ftiic010_exit);

MODULE_AUTHOR("Po-Yu Chuang <ratbert@faraday-tech.com>");
MODULE_DESCRIPTION("FTIIC010 I2C bus adapter");
MODULE_LICENSE("GPL");
MODULE_VERSION(NVT_I2C_VERSION);
