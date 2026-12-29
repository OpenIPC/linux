/*
 * AKXX uart driver
 *
 * Copyright (C) 2018 Anyka(Guangzhou) Microelectronics Technology Co., Ltd.
 *
 * Author: Zhipeng Zhang <zhang_zhipeng@anyka.com>
 * 		   Feilong_Dong   <dong_feilong@anyka.com>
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
 */

#include <linux/module.h>
#include <linux/ioport.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>

#if defined(CONFIG_SERIAL_AK_CONSOLE) && defined(CONFIG_MAGIC_SYSRQ)
#define SUPPORT_SYSRQ
#endif

#include <linux/console.h>
#include <linux/tty.h>
#include <linux/tty_flip.h>
#include <linux/serial_core.h>
#include <linux/serial.h>
#include <linux/delay.h>
#include <linux/clk.h>
#include <linux/major.h>

#include <mach/irqs.h>
#include <mach/map.h>
#include "ak_uart.h"

struct ak_uart_port {
	char			name[24];
	struct uart_port	port;
    unsigned long baud;
	int rts_active_low;
	int cts_active_low;
	unsigned char __iomem   *rxfifo_base;
	unsigned char __iomem   *txfifo_base;

	unsigned int		rxfifo_offset;
	unsigned int		nbr_to_read;
	unsigned int		timeout_cnt;

	unsigned char		claimed;
	unsigned long		rx_err_pending_until;
	unsigned int		rx_err_undecided;	/* R_ERRs awaiting a NUL */
	struct clk		*clk;
};

static struct ak_uart_port *ak_serial_ports[NR_PORTS];
static struct uart_driver ak_uart_drv;

/* macros to change one thing to another */
#define tx_enabled(port)	((port)->unused[0])
#define rx_enabled(port)	((port)->unused[1])

static int uart_intevent_decode(unsigned long status, unsigned int maskbit, unsigned int statusbit)
{
	if ((status & 1<<maskbit) && (status & 1<<statusbit))
		return 1;
	else
		return 0;
}

static inline void uart_subint_disable(struct ak_uart_port *ourport, unsigned long mask)
{
	unsigned long uart_reg;
	
	/* disable tx_end interrupt */
	uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
	uart_reg &= ~mask;
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);
}

static inline void uart_subint_enable(struct ak_uart_port *ourport, unsigned long unmask)
{
	unsigned long uart_reg;

	/* enable tx_end interrupt */
	uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
	uart_reg |= unmask;
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);
}

static void uart_subint_clear(struct ak_uart_port *ourport, unsigned int subint)
{
	unsigned long uart_reg;

	switch (subint) {

	case TX_THR_INT:
		uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
		uart_reg |= (1<<subint);
		__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);
	break;

	case RX_THR_INT:
		uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
		uart_reg &= AKUART_INT_MASK;
		uart_reg |= (1<<subint);
		__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);
		break;
	
	case RECVDATA_ERR_INT:
		uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
		uart_reg &= AKUART_INT_MASK;
		uart_reg |= (0x1 << subint);
		__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);
		break;

	case RX_TIMEOUT:
		uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
		uart_reg |= (0x1 << subint);
		uart_reg &= ~( 0x1<<3 );
		__raw_writel(uart_reg, ourport->port.membase + UART_CONF2); 
		
		/* start to receive data */
		uart_reg = __raw_readl(ourport->port.membase + BUF_THRESHOLD);
		uart_reg |= (1 << 31);
		__raw_writel(uart_reg, ourport->port.membase + BUF_THRESHOLD);	
		break;

	default:
		printk(KERN_ERR "akxx 9xx 9xx 9xx 9xx 9xx 9xx 9xx 9xx kown subint type: %d\n", subint);
		break;
	}

	return;
}

static inline struct ak_uart_port *to_ourport(struct uart_port *port)
{
	return container_of(port, struct ak_uart_port, port);
}

static inline void uart_txend_interrupt(struct ak_uart_port *ourport, unsigned short status)
{
	unsigned long uart_reg;

	/*handle Tx_end end interrupt */
	uart_reg = __raw_readl(ourport->port.membase + UART_CONF2);
	switch(status)
	{
		case ENABLE:
			uart_reg |= (UARTN_CONFIG2_TX_END_INT_EN);
			break;
			
		case DISABLE:
			uart_reg &= ~(UARTN_CONFIG2_TX_END_INT_EN);
			break;
			
		default:
			break;
	}
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);
}

/* clear a UARTn buffer status flag */
static inline void clear_uart_buf_status(struct ak_uart_port *ourport, unsigned short status)
{
    unsigned long regval;
	unsigned long flags;

	local_irq_save(flags);
	
	regval = __raw_readl(AK_VA_L2CTRL + 0x8C);
	switch(status)
	{
		case RX_STATUS: 
			regval |= (0x1 << (17 + ourport->port.line * 2));
			break;
			
		case TX_STATUS:
			regval |= (0x1 << (16 + ourport->port.line * 2));
			break;
				
		default:
			break;
    }
	__raw_writel(regval,  AK_VA_L2CTRL + 0x8C);

	local_irq_restore(flags);
}

/* clear TX and RX internal status */
static inline void clear_internal_status(struct ak_uart_port *ourport, unsigned short status)
{
    unsigned long regval;
	unsigned long flags;

	local_irq_save(flags);
	
	regval = __raw_readl(ourport->port.membase + UART_CONF1);
    switch(status)
	{
		case RX_STATUS:  
			__raw_writel(regval | (0x1 << 29), ourport->port.membase + UART_CONF1);
			break;

		case TX_STATUS:
			__raw_writel(regval | (0x1 << 28), ourport->port.membase + UART_CONF1);
    		break;			
			
		default:
			break;
    }

	local_irq_restore(flags);
}

/* clear TX_th and RX_th count interrupt */
static inline void clear_Int_status(struct ak_uart_port *ourport, unsigned short status)
{
    unsigned long regval;
	unsigned long flags;

	local_irq_save(flags);
	
	regval = __raw_readl(ourport->port.membase + BUF_THRESHOLD);
    switch(status)
	{
		case RX_STATUS:  
			__raw_writel(regval | (0x1 << 5), ourport->port.membase + BUF_THRESHOLD);
			break;

		case TX_STATUS:
			__raw_writel(regval | (0x1 << 11), ourport->port.membase + BUF_THRESHOLD);
    		break;			
			
		default:
			break;
    }

	local_irq_restore(flags);
}

#define AK_UART_RX_INT_MASK (UARTN_CONFIG2_RX_TH_INT_EN | \
			     UARTN_CONFIG2_RX_BUF_FULL_INT_EN | \
			     UARTN_CONFIG2_TIMEOUT_INT_EN | \
			     UARTN_CONFIG2_R_ERR_INT_EN)

static inline unsigned long ak_uart_break_deadline(void)
{
	unsigned long until = jiffies + max_t(unsigned long, 2, msecs_to_jiffies(100));

	return until ? until : 1;
}

static inline void ak_uart_reset_break_state(struct ak_uart_port *ourport)
{
#ifdef SUPPORT_SYSRQ
	ourport->port.sysrq = 0;
#endif
	ourport->rx_err_pending_until = 0;
	ourport->rx_err_undecided = 0;
}

/* enable/disable RX interrupts */
static inline void uart_Rx_interrupt(struct ak_uart_port *ourport, unsigned short status)
{
	unsigned long regval;
	unsigned long flags;

	local_irq_save(flags);

	regval = __raw_readl(ourport->port.membase + UART_CONF2) & AKUART_INT_MASK;
	if (status)
		__raw_writel(regval | AK_UART_RX_INT_MASK, ourport->port.membase + UART_CONF2);
	else
		__raw_writel(regval & ~AK_UART_RX_INT_MASK, ourport->port.membase + UART_CONF2);

	local_irq_restore(flags);
}

/* power management control */
static void ak_serial_pm(struct uart_port *port, unsigned int level, unsigned int old)
{
	switch (level) {
	case 3: /* disable */	
		//pr_debug("%s: enterring pm level: %d\n", __FUNCTION__, level);
		break;

	case 0:	/* enable  */
		//pr_debug("%s: enterring pm level: %d\n", __FUNCTION__, level);
		break;

	default:
		pr_debug(KERN_ERR "akxx serial: unknown pm %d\n", level);
		break;
	}
}

/* is tx fifo empty */
static unsigned int ak_serial_tx_empty(struct uart_port *port)
{
	unsigned long uart_reg;

	uart_reg = __raw_readl(port->membase + UART_CONF2);

	if (uart_reg & (1 << TXFIFO_EMPTY))
		return 1;

	return 0;
}

/* no modem control lines */
static unsigned int ak_serial_get_mctrl(struct uart_port *port)
{
	/* FIXME */
	pr_debug("%s\n", __FUNCTION__);
	return 0;
}

static void ak_serial_set_mctrl(struct uart_port *port, unsigned int mctrl)
{
	/* todo - possibly remove AFC and do manual CTS */
	pr_debug("%s\n", __FUNCTION__);
}

static void ak_serial_stop_tx(struct uart_port *port)
{
	struct ak_uart_port *ourport = to_ourport(port);

	pr_debug("%s\n", __FUNCTION__); 

	if (tx_enabled(port))
   	{
   		uart_txend_interrupt(ourport, DISABLE);
		tx_enabled(port) = 0;
	}

}

static void ak_serial_stop_rx(struct uart_port *port)
{
	struct ak_uart_port *ourport = to_ourport(port);

	pr_debug("%s\n", __FUNCTION__);

	if (rx_enabled(port))
	{
		uart_Rx_interrupt(ourport, DISABLE);
		rx_enabled(port) = 0;
	}
	ak_uart_reset_break_state(ourport);

}

static void ak_serial_enable_ms(struct uart_port *port)
{
	pr_debug("%s\n", __FUNCTION__);
}

static void ak_serial_break_ctl(struct uart_port *port, int break_state)
{
	pr_debug("%s\n", __FUNCTION__);
}


static void ak_handle_tx(struct ak_uart_port *ourport)
{
    struct uart_port *port = &ourport->port;
    struct circ_buf *xmit = &port->state->xmit;
    
 	unsigned char __iomem   *pbuf;
	unsigned char *pxmitbuf;

	unsigned int i;
	int txcount , tx_tail;
	unsigned int l2_offset = 0;
	unsigned long regval;
    
	/* if there is not anything more to transmit, or the uart is now
	 * stopped, disable the uart and exit
	 */
	if (uart_circ_empty(xmit) || uart_tx_stopped(port))
	{
		ak_serial_stop_tx(port);
        return;
	}

	txcount = uart_circ_chars_pending(xmit);
	if(txcount > 64)
		txcount = 64;

	pbuf = ourport->txfifo_base;
	pxmitbuf = xmit->buf;

	/* clear a uartx buffer status */
	clear_uart_buf_status(ourport, TX_STATUS);

	/* clear the tx internal status */
	clear_internal_status(ourport, TX_STATUS);

	__raw_writel(0x0, ourport->txfifo_base + 0x3C);

	l2_offset = 0;
	tx_tail = xmit->tail;
	regval = 0;
	for(i = 0; i < txcount; i++)
	{
		regval |= pxmitbuf[tx_tail]<<((i & 3) * 8 );
		if((i & 3) == 3)
		{
			__raw_writel(regval, pbuf + l2_offset);
			l2_offset = l2_offset + 4;
			regval = 0;
		}
		tx_tail = (tx_tail + 1) & (UART_XMIT_SIZE - 1);
		port->icount.tx += 1;
	}
	if(i & 3)
	{
		__raw_writel(regval, pbuf + l2_offset);
	}

    xmit->tail = tx_tail;
    /* set sending data count */
	regval = (__raw_readl(ourport->port.membase + UART_CONF2)&(~UARTN_CONFIG2_TX_BYT_CNT_MASK)) | (UARTN_CONFIG2_TX_BYT_CNT(txcount))  | (UARTN_CONFIG2_TX_BYT_CNT_VLD);
	__raw_writel(regval, ourport->port.membase + UART_CONF2);
    /* enable tx_end_int */
    uart_txend_interrupt(ourport, ENABLE);

    while((__raw_readl(ourport->port.membase+DATA_CONF) & 0x1fff) != 0);
    
	if (uart_circ_chars_pending(xmit) < WAKEUP_CHARS)
		uart_write_wakeup(port);

	if (uart_circ_empty(xmit))
		ak_serial_stop_tx(port);
}


static void ak_serial_start_tx(struct uart_port *port)
{
	struct ak_uart_port *ourport = to_ourport(port);


	pr_debug("%s\n", __FUNCTION__); 

	if (!tx_enabled(port))
	{
		tx_enabled(port) = 1;
        ak_handle_tx(ourport);
	}

}

static void ak_uart_handle_break(struct ak_uart_port *ourport)
{
	struct uart_port *port = &ourport->port;

	port->icount.brk++;
	if (!uart_handle_break(port))
		uart_insert_char(port, UARTN_CONFIG2_R_ERR, 0, 0, TTY_BREAK);
}

static inline void ak_uart_rx_char(struct ak_uart_port *ourport, unsigned char ch)
{
	struct uart_port *port = &ourport->port;

	if (uart_handle_sysrq_char(port, ch))
		return;
	uart_insert_char(port, 0, 0, ch, TTY_NORMAL);
}

/*
 * Copy what the L2 ring holds into the tty. While R_ERRs are undecided
 * (*@want of them), each NUL is taken as a BREAK's, one per R_ERR, and the
 * BREAK is handled there, in its place in the stream: what came before it is
 * input, and what follows (the SysRq key) comes after the BREAK, as it did on
 * the line. The ring carries no per-byte status, so a data NUL that comes in
 * while an R_ERR is undecided cannot be told from the BREAK's.
 */
static unsigned int ak_uart_rx_drain(struct ak_uart_port *ourport,
				     unsigned int *want)
{
	unsigned int l2_offset = ourport->rxfifo_offset;
	unsigned int nbr = ourport->nbr_to_read;
	unsigned int total = (nbr > l2_offset) ? (nbr - l2_offset) :
			     (UART_RX_FIFO_SIZE - l2_offset + nbr);
	unsigned int pos = l2_offset;
	unsigned int i;

	for (i = 0; i < total; i++) {
		unsigned char ch = __raw_readb(ourport->rxfifo_base + pos);
		pos = (pos + 1) & (UART_RX_FIFO_SIZE - 1);
		if (*want && ch == 0) {
			(*want)--;
			ak_uart_handle_break(ourport);
			continue;
		}
		ak_uart_rx_char(ourport, ch);
	}
	ourport->rxfifo_offset = nbr;
	return total;
}

static irqreturn_t ak_uart_irqhandler(int irq, void *dev_id)
{
	struct ak_uart_port	*ourport = dev_id;
	struct uart_port *port = &ourport->port;
	struct tty_port *tty = &(port->state->port);
	unsigned long uart_status;
	bool rx_err = false;
	bool rx_timeout_irq = false;
	bool need_push = false;
	unsigned int want = 0;		/* BREAK NULs this drain may carry */
	unsigned int drained = 0;

	uart_status = __raw_readl(ourport->port.membase + UART_CONF2);

	/*
	 * R_ERRs still undecided from earlier interrupts: if they were
	 * BREAKs, their NULs come in behind whatever the BFIFO held when they
	 * were raised, so they may be anywhere in what is drained now. Past
	 * their deadline no NUL came: they were framing errors.
	 */
	if (ourport->rx_err_undecided) {
		if (time_before(jiffies, ourport->rx_err_pending_until)) {
			want = ourport->rx_err_undecided;
		} else {
			port->icount.frame += ourport->rx_err_undecided;
			ourport->rx_err_undecided = 0;
			ourport->rx_err_pending_until = 0;
		}
	}

	/* clear R_err interrupt; handle after draining buffered RX bytes */
	if ( uart_intevent_decode(uart_status, RECVDATA_ERR_INT_ENABLE, RECVDATA_ERR_INT) ) {
		uart_subint_clear(ourport, RECVDATA_ERR_INT);
		rx_err = true;
		want++;
	}

	if ( uart_intevent_decode(uart_status, TX_END_INTERRUPT, TX_END_STATUS) )
	    ak_handle_tx(ourport);

	/* rx threshold interrupt */
	if ( uart_intevent_decode(uart_status, RX_THR_INT_ENABLE, RX_THR_INT) ||
		uart_intevent_decode(uart_status, RX_TIMEOUT_INT_ENABLE, RX_TIMEOUT))
	{
		if ( uart_intevent_decode(uart_status, RX_THR_INT_ENABLE, RX_THR_INT)) {
			uart_subint_clear(ourport, RX_THR_INT);
		} else {
			uart_subint_clear(ourport, RX_TIMEOUT);
			rx_timeout_irq = true;
		}

		ourport->nbr_to_read = (__raw_readl(ourport->port.membase + DATA_CONF)>>13) & 0x7f;

		if (ourport->nbr_to_read != ourport->rxfifo_offset) {
			drained = ak_uart_rx_drain(ourport, &want);
			need_push = true;
		}
	} else if (uart_intevent_decode(uart_status, MEM_RDY_INT_ENABLE, MEM_RDY_INT)) {
		ourport->nbr_to_read = (__raw_readl(ourport->port.membase + DATA_CONF)>>13) & 0x7f;
		drained = ak_uart_rx_drain(ourport, &want);
		need_push = true;
	} else if (rx_err) {
		/* Drain buffered pre-BREAK bytes before arming SysRq */
		ourport->nbr_to_read = (__raw_readl(ourport->port.membase + DATA_CONF)>>13) & 0x7f;
		if (ourport->nbr_to_read != ourport->rxfifo_offset) {
			drained = ak_uart_rx_drain(ourport, &want);
			need_push = true;
		}
	}

	if (rx_err || ourport->rx_err_undecided) {
		/* Anyka UART exposes only a single R_ERR bit (no separate LSR_BI)
		 * and stages incoming bytes in a 4-byte BFIFO before flushing to L2.
		 * A NUL among what is drained was a BREAK's, handled in place, one
		 * per R_ERR. For an R_ERR still without one, an RX_TIMEOUT that
		 * brought bytes says the BFIFO has flushed and it was a framing
		 * error; until then it stays undecided, for a later drain, and is
		 * counted as a framing error if its deadline passes first.
		 */
		if (!want) {
			ourport->rx_err_undecided = 0;
			ourport->rx_err_pending_until = 0;
		} else if (rx_timeout_irq && drained > 0) {
			port->icount.frame += want;
			ourport->rx_err_undecided = 0;
			ourport->rx_err_pending_until = 0;
		} else {
			if (rx_err)
				ourport->rx_err_pending_until = ak_uart_break_deadline();
			ourport->rx_err_undecided = want;
		}
	}

	if (need_push)
		tty_flip_buffer_push(tty);

	return IRQ_HANDLED;
}

static void ak_serial_shutdown(struct uart_port *port)
{
	struct ak_uart_port *ourport = to_ourport(port);
	unsigned int uart_reg = 0;
	u32 regval;

	/*
	 * 1st, free irq.
	 * 2nd, disable/mask hw uart setting.
	 * 3rd, close uart clock.
	 */

	/* mask all interrupt */
	__raw_writel(0, ourport->port.membase + UART_CONF2);

	/*
	 * printk() keeps writing to the console after its last user is gone,
	 * and a disabled UART never reports the end of a transfer: the next
	 * message would spin for good with interrupts off. Leave it running.
	 */
	if (uart_console(port)) {
		free_irq(port->irq, ourport);
		ak_uart_reset_break_state(ourport);
		clk_disable_unprepare(ourport->clk);
		return;
	}

	uart_reg = __raw_readl(ourport->port.membase + 0xc);
	uart_reg  &= (~(1<<5));
	__raw_writel(uart_reg, ourport->port.membase + 0xc);
	uart_reg = __raw_readl(ourport->port.membase + UART_CONF1);
	uart_reg  &= (~(1<<29));
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF1);
	/* clear uartx interrupt */
	uart_reg  &= (~1<<21);
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF1);

	/* clear uartn TX/RX buf status flag and call ak_setpin_as_gpio() */
	switch(ourport->port.line) {
		case 0:
			regval = __raw_readl(rL2_CONBUF8_15);
			regval |= (0x3<<16);
			__raw_writel(regval, rL2_CONBUF8_15);
			break;
		case 1:
			regval = __raw_readl(rL2_CONBUF8_15);
			regval |= (0x3<<18);
			__raw_writel(regval, rL2_CONBUF8_15);
			break;
	}	

	free_irq(port->irq, ourport);

	ak_uart_reset_break_state(ourport);

	clk_disable_unprepare(ourport->clk);

}

/*
 * 1, setup gpio.
 * 2, enable clock.
 * 3, request irq and setting up uart control.
 * 4, enable subirq.
 */
static int ak_serial_startup(struct uart_port *port)
{
	struct ak_uart_port *ourport = to_ourport(port);
	unsigned long uart_reg;
	int ret;

	if ( rx_enabled(port) && tx_enabled(port))
		return 0;

	/* enable uart clock */
    ret = clk_prepare_enable(ourport->clk);
	if (ret) {
		pr_err( "failed to enable uart clock source.\n");
		goto startup_err;
	}

	ourport->port.uartclk = clk_get_rate(ourport->clk);

	//clear L2 Buffer
	clear_uart_buf_status(ourport, RX_STATUS);
	

	uart_reg = __raw_readl(ourport->port.membase + UART_CONF1);
	uart_reg |= (UARTN_CONFIG1_RTS_EN_BY_CIRCUIT | UARTN_CONFIG1_EN |UARTN_CONFIG1_RX_STA_CLR|UARTN_CONFIG1_TX_STA_CLR|UARTN_CONFIG1_TIMEOUT_EN);
	
	if(port->flags & UPF_HARD_FLOW)
	{
			pr_debug("%s: support Hardware flow control, cts_active_low=%d, rts_active_low=%d\n",
				  __func__,ourport->cts_active_low, ourport->rts_active_low);	
			/* 
			 * Configuration Register 1 of UART
			 * 0x00
			 * bit[18] 
			 * 0 = CTS active high
			 * 1 = CTS active low
			 * */
			if(!!ourport->cts_active_low)
				uart_reg |=  (1<<18);
			else
				uart_reg &=  ~(1<<18);

			/* 
			 * Configuration Register 1 of UART
			 * 0x00
			 * bit[19] 
			 * 0 = RTS active high
			 * 1 = RTS active low
			 * */
			if(!!ourport->rts_active_low)
				uart_reg |=  (1<<19);
			else
				uart_reg &=  ~(1<<19);	
	}else
	{
		pr_info("%s: Not support Hardware flow control",__func__);	
		#ifdef CONFIG_MACH_AK37E
			/*
			 * if not use RTS/CTS, AK37E should set bit 18 and bit 19 to 1
			 */
			uart_reg |= (1<<18|1<<19);
		#else 
			uart_reg &= ~(1<<18|1<<19);
				
		#endif
	}
	
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF1);

	/* mask all interrupt */
	__raw_writel(0, ourport->port.membase + UART_CONF2);

	/*
	 * config stop bit and timeout value
	 * set timeout = 32, stop bit = 1;
	 */
	uart_reg = (0x1f << 16);
	__raw_writel(uart_reg, ourport->port.membase + UART_STOPBIT_TIMEOUT);	


   /* 
      * set threshold to 32bytes 
      * set RX_th_cfg_h = 0, set RX_th_cfg_l = 31
      */
	uart_reg = __raw_readl(ourport->port.membase + DATA_CONF);
	uart_reg &= ~UARTN_RX_TH_CFG_H_MASK;
	__raw_writel(uart_reg, ourport->port.membase + DATA_CONF);	
	uart_reg = __raw_readl(ourport->port.membase + BUF_THRESHOLD);
    uart_reg &= ~(UARTN_RX_TH_CFG_L_MASK);
	uart_reg |= UARTN_RX_TH_CFG_L(0x1F);	/* 32 Bytes */
	//uart_reg |= (1 << 11);
	__raw_writel(uart_reg, ourport->port.membase + BUF_THRESHOLD);
	
	clear_internal_status(ourport, RX_STATUS);

	/* ourport->rxfifo_offset = 0; */
	ourport->rxfifo_offset = 0;
	ak_uart_reset_break_state(ourport);

   	/* to clear  RX_th count interrupt */
	uart_reg = __raw_readl(ourport->port.membase + BUF_THRESHOLD);
	uart_reg |= (UARTN_RX_TH_CLR);
	__raw_writel(uart_reg, ourport->port.membase + BUF_THRESHOLD);
	udelay(10);
	uart_reg = __raw_readl(ourport->port.membase + BUF_THRESHOLD);
	uart_reg &= ~(UARTN_RX_TH_CLR);
	__raw_writel(uart_reg, ourport->port.membase + BUF_THRESHOLD);
		udelay(10);
	uart_reg = __raw_readl(ourport->port.membase + BUF_THRESHOLD);
	uart_reg |= (UARTN_RX_START);
	__raw_writel(uart_reg, ourport->port.membase + BUF_THRESHOLD);
	

    /*
	 *  enable timeout, rx mem_rdy and rx_th tx_end interrupt 
	 */
	uart_reg = AK_UART_RX_INT_MASK;
	__raw_writel(uart_reg, ourport->port.membase + UART_CONF2);

	rx_enabled(port) = 1;
	tx_enabled(port) = 0;

	/* register interrupt */
	ret = request_irq(port->irq, ak_uart_irqhandler, 0/*IRQF_DISABLED*/, ourport->name, ourport);
	if (ret) {
		printk(KERN_ERR "can't request irq %d for %s\n", port->irq, ourport->name);
		goto startup_err;
	}
	return 0;

startup_err:
	ak_serial_shutdown(port);
	return ret;
}

static void ak_serial_set_termios(struct uart_port *port, 
				struct ktermios *termios, struct ktermios *old)
{
	struct ak_uart_port *ourport = to_ourport(port);
	unsigned int baud;
	unsigned long flags;
	unsigned long regval;
    unsigned long asic_clk = ourport->port.uartclk;

	termios->c_cflag &= ~(HUPCL | CMSPAR);
	termios->c_cflag |= CLOCAL;

	/*
	 * Ask the core to calculate the divisor for us.
	 * min: 2.4kbps, max: 2.4Mbps
	 */
#ifdef CONFIG_AEC_DUMP_DEBUG
            baud = 921600;
#else
    baud = uart_get_baud_rate(port, termios, old, 0, port->uartclk/32);
#endif

	spin_lock_irqsave(&port->lock, flags);

	/* baudrate setting */
	regval = __raw_readl(port->membase + UART_CONF1);
	regval &= ~(0xffff);
	regval &= ~(0x1 << 22);
	regval |= ((asic_clk / baud - 1) & 0xffff);
	regval |= (1 << 28) | (1 << 29);

	if (asic_clk % baud)
		regval |= (0x1 << 22);

	ourport->rxfifo_offset = 0;

	pr_debug("port->line =%d ,termios->c_cflag =%x. port->status =%x\n", port->line, termios->c_cflag,port->status);

	port->status &= ~UPSTAT_AUTOCTS;

	/* flow control setting */
	if((termios->c_cflag & CRTSCTS) &&  (port->flags & UPF_HARD_FLOW))
	{
		pr_debug("%s: UPSTAT_AUTOCTS set\n",__func__);
		port->status |= UPSTAT_AUTOCTS;
	}
	else  
	{
		pr_debug("%s: UPSTAT_AUTOCTS not set,\n",__func__);
	}
	
	/* parity setting */
	if (termios->c_cflag & PARENB) {
		if (termios->c_cflag & PARODD)
			regval |= (0x2 << 25);  /* odd parity */
		else
			regval |= (0x3 << 25);  /* evnt parity*/
	}

    __raw_writel(regval, port->membase + UART_CONF1);

	/*
	 * Update the per-port timeout.
	 */
	uart_update_timeout(port, termios->c_cflag, baud);

	/*
	 * Which character status flags should we ignore?
	 */
	port->ignore_status_mask = 0;
	if (termios->c_iflag & IGNBRK)
		port->ignore_status_mask |= UARTN_CONFIG2_R_ERR;

	spin_unlock_irqrestore(&port->lock, flags);
}

static const char *ak_serial_type(struct uart_port *port)
{
	switch (port->type) 
	{
		case PORT_AK:
			return "AK";
		default:
			return NULL;
	}
}

static void ak_serial_release_port(struct uart_port *port)
{
	pr_debug("%s\n", __FUNCTION__);
}

static int ak_serial_request_port(struct uart_port *port)
{
	pr_debug("%s\n", __FUNCTION__);
	return 0;
}

static void ak_serial_config_port(struct uart_port *port, int flags)
{
	struct ak_uart_port *ourport = to_ourport(port);

	port->type = PORT_AK;
	ourport->rxfifo_offset = 0;

	if(of_property_read_bool(port->dev->of_node, "cap_hw_flow_control"))
		port->flags |=  UPF_HARD_FLOW;
	
}

/*
 * verify the new serial_struct (for TIOCSSERIAL).
 */
static int
ak_serial_verify_port(struct uart_port *port, struct serial_struct *ser)
{
	pr_debug("%s\n", __FUNCTION__);

	return 0;
}

static struct uart_ops ak_serial_ops = {
	.pm             = ak_serial_pm,
	.tx_empty       = ak_serial_tx_empty,
	.get_mctrl      = ak_serial_get_mctrl,
	.set_mctrl      = ak_serial_set_mctrl,
	.stop_tx        = ak_serial_stop_tx,
	.start_tx       = ak_serial_start_tx,
	.stop_rx        = ak_serial_stop_rx,
	.enable_ms      = ak_serial_enable_ms,
	.break_ctl      = ak_serial_break_ctl,
	.startup        = ak_serial_startup,
	.shutdown       = ak_serial_shutdown,
	.set_termios    = ak_serial_set_termios,
	.type           = ak_serial_type,
	.release_port   = ak_serial_release_port,
	.request_port   = ak_serial_request_port,
	.config_port    = ak_serial_config_port,
	.verify_port    = ak_serial_verify_port,
};

static void ak_uart_add_console_port(struct ak_uart_port *up)
{
	ak_serial_ports[up->port.line] = up;
}

static int ak_serial_probe(struct platform_device *dev)
{
	struct ak_uart_port *ourport;
    struct resource *resource;
	struct device_node *np = dev->dev.of_node;
	int ret = 0;
    unsigned int speed;
    
    dev->id = of_alias_get_id(np, "uart");
    ourport = devm_kzalloc(&dev->dev, sizeof(*ourport), GFP_KERNEL);
	if (!ourport) {
		dev_err(&dev->dev, "Failed to allocate memory for tup\n");
		return -ENOMEM;
	}

    resource = platform_get_resource(dev, IORESOURCE_MEM, 0);
	if (!resource) {
		dev_err(&dev->dev, "No IO memory resource\n");
		return -ENODEV;
	}
    
    strcpy(ourport->name,dev->name);
    
    ourport->rxfifo_base	= AK_UART0_RXBUF_BASE + (dev->id)*AK_UART_REG_OFFSET;
	ourport->txfifo_base	= AK_UART0_TXBUF_BASE + (dev->id)*AK_UART_REG_OFFSET;
		
    
	ourport->port.ops = &ak_serial_ops;
	ourport->port.iotype	= UPIO_MEM;
	ourport->port.mapbase	= resource->start;
	ourport->port.membase	= devm_ioremap_resource(&(dev->dev), resource);
	ourport->port.irq		= platform_get_irq(dev, 0);

	ourport->port.flags		= UPF_BOOT_AUTOCONF;
	ourport->port.line      = dev->id;
    ourport->port.dev       = &dev->dev;

    ourport->clk = devm_clk_get(&dev->dev, NULL);
	if (IS_ERR(ourport->clk)) {
		dev_err(&dev->dev, "failed to find clock source.\n");
		ret = PTR_ERR(ourport->clk);
		goto probe_err;
	}
    /* uart clock is divided by asic clock */
    ourport->port.uartclk = clk_get_rate(ourport->clk);
    
    if (of_property_read_u32(dev->dev.of_node,
			"fifosize",&ourport->port.fifosize)) {
		dev_err(&dev->dev,"Unable to find fifosize in uart node.\n");
		ret = -EFAULT;
		goto probe_err;
	}
	/* If current-speed was set, then try not to change it. */
	if (of_property_read_u32(dev->dev.of_node, "current-speed", &speed)){
		dev_err(&dev->dev, "current-speed property NOT set\n");
		return -EINVAL;
	}

	/* rts_active_low =  1 */
	if (of_property_read_u32(dev->dev.of_node, "rts_active_low",
					 &ourport->rts_active_low))
		ourport->rts_active_low = 1;

	/* cts_active_low =  1 */
	if (of_property_read_u32(dev->dev.of_node, "cts_active_low",
					 &ourport->cts_active_low))
		ourport->cts_active_low = 1;

	ourport->baud = speed;

    ak_uart_add_console_port(ourport);

	uart_add_one_port(&ak_uart_drv, &ourport->port);
	
	platform_set_drvdata(dev, &ourport->port);
	
	return 0;

probe_err:
	return ret;
}

static int ak_serial_remove(struct platform_device *dev)
{
	struct uart_port *port = (struct uart_port *)dev_get_drvdata(&dev->dev);

	if (port) {		
		uart_remove_one_port(&ak_uart_drv, port);
	}
	return 0;
}

/* UART power management code */

#ifdef CONFIG_PM

static void ak_serial_dump(struct uart_port *uport)
{
    struct ak_uart_port *ourport = to_ourport(uport);
    pr_info("line %d membase %p\n", uport->line, ourport->port.membase);
    pr_info("UART_CONF1(%d):0x%x\n", UART_CONF1, __raw_readl(ourport->port.membase + UART_CONF1));
    pr_info("UART_CONF2(%d):0x%x\n", UART_CONF2, __raw_readl(ourport->port.membase + UART_CONF2));
    pr_info("DATA_CONF(%d):0x%x\n", DATA_CONF, __raw_readl(ourport->port.membase + DATA_CONF));
    pr_info("BUF_THRESHOLD(%d):0x%x\n", BUF_THRESHOLD, __raw_readl(ourport->port.membase + BUF_THRESHOLD));
    pr_info("UART_RXBUF(%d):0x%x\n", UART_RXBUF, __raw_readl(ourport->port.membase + UART_RXBUF));
    pr_info("UART_STOPBIT_TIMEOUT(%d):0x%x\n", UART_STOPBIT_TIMEOUT, __raw_readl(ourport->port.membase + UART_STOPBIT_TIMEOUT));
}

static int ak_serial_suspend(struct platform_device *dev, pm_message_t state)
{
	struct uart_port *uport = (struct uart_port *)dev_get_drvdata(&dev->dev);
    const struct uart_ops *ops = uport->ops;
    int tries;

    uport->suspended = 1;

    uport->unused1 = 0;
	if (tx_enabled(uport)) {
        /*
         * Wait for the transmitter to empty.
         */
        for (tries = 3; !ops->tx_empty(uport) && tries; tries--)
            msleep(5);
        if (!tries) {
            dev_err(uport->dev, "Unable to drain transmitter\n");
        }
        uport->unused1 = 1;
    }

    if (tx_enabled(uport) | rx_enabled(uport)) {
        spin_lock_irq(&uport->lock);
        if (tx_enabled(uport)) {
            ops->stop_tx(uport);
        }
        ops->stop_rx(uport);
        spin_unlock_irq(&uport->lock);

        ops->shutdown(uport);
    }

	/*
	 * Disable the console device before suspending.
	 */
	if (uart_console(uport))
		console_stop(uport->cons);

    pinctrl_pm_select_sleep_state(&dev->dev);

	return 0;
}

static int ak_serial_resume(struct platform_device *dev)
{
	struct uart_port *uport = (struct uart_port *)dev_get_drvdata(&dev->dev);
    const struct uart_ops *ops = uport->ops;
    struct ktermios termios;
	struct uart_state *state = ak_uart_drv.state + uport->line;
    struct tty_port *port = &state->port;

	pinctrl_pm_select_default_state(&dev->dev);

    spin_lock_irq(&uport->lock);
    ops->startup(uport);
    if (uport->unused1) {
        ops->start_tx(uport);
    }
    spin_unlock_irq(&uport->lock);

    if (uart_console(uport)) {
        /*
         * First try to use the console cflag setting.
         */
        memset(&termios, 0, sizeof(struct ktermios));
        termios.c_cflag = uport->cons->cflag;
        /*
         * If that's unset, use the tty termios setting.
         */
        if (port->tty && termios.c_cflag == 0)
            termios = port->tty->termios;
        uport->ops->set_termios(uport, &termios, NULL);

        console_start(uport->cons);
    }

    uport->suspended = 0;

	return 0;
}
#else
#define ak_serial_suspend NULL
#define ak_serial_resume	NULL
#endif

static const struct of_device_id ak_uart_of_ids[] = {
	{ .compatible = "anyka,ak37d-uart0" },
	{ .compatible = "anyka,ak37d-uart1" },
	{ .compatible = "anyka,ak37d-uart2" },
	{ .compatible = "anyka,ak37d-uart3" },
	{ .compatible = "anyka,ak39ev330-uart0" },
	{ .compatible = "anyka,ak39ev330-uart1" },
	{ .compatible = "anyka,ak37e-uart0" },
	{ .compatible = "anyka,ak37e-uart1" },
	{ .compatible = "anyka,ak37e-uart2" },
	{ .compatible = "anyka,ak37e-uart3" },
	{},
};
MODULE_DEVICE_TABLE(of, ak_uart_of_ids);

#ifdef CONFIG_SERIAL_AK_CONSOLE
static inline void ak_uart_putchar(struct ak_uart_port *ourport, unsigned char ch)
{
	unsigned long regval;

	/* clear the tx internal status */
	clear_internal_status(ourport, TX_STATUS);

	/* clear a uartx buffer status */
	clear_uart_buf_status(ourport, TX_STATUS);

	/*to inform the buf is full*/	
	__raw_writel(ch, ourport->txfifo_base);
	__raw_writel(0x0, ourport->txfifo_base + 0x3C);

   	/* to clear  TX_th count interrupt */
	clear_Int_status(ourport, TX_STATUS);

	/* start to transmit */
	regval = __raw_readl(ourport->port.membase + UART_CONF2);
	regval &= AKUART_INT_MASK;
	regval |= (0x1<<4) | (0x1<<16);
	__raw_writel(regval, ourport->port.membase + UART_CONF2);
	

	/* wait for tx end */
	while (!(__raw_readl(ourport->port.membase + UART_CONF2) & (1 << TX_END_STATUS)))
		;
}

static inline void ak_uart_send(struct ak_uart_port *ourport, const char *s, unsigned int count)
{
	unsigned long regval;
    unsigned int left, trans_size;
    int offset;
    
	/* clear the tx internal status */
	clear_internal_status(ourport, TX_STATUS);

	/* clear a uartx buffer status */
	clear_uart_buf_status(ourport, TX_STATUS);

    left = count;
    
    while (left)
    {
        trans_size = 128; // L2 buffer for UART is 128 bytes
        if (left < trans_size)
            trans_size = left;

        if ((int)s & 0x3) // this should not happen
            return;

        // copy
        for (offset=0; offset<trans_size; offset+=4)
        {
            __raw_writel(*(int *)(s+offset), ourport->txfifo_base + offset);
        }
        left -= trans_size;
        s += trans_size;
        
        if ((offset&0x3f) != 0)
        {// when an L2 block is not filled, write last dword to inform the buf is full   
            __raw_writel(0x0, ourport->txfifo_base + offset - (offset&0x3f) + 0x3C);
        }
        
        /* to clear  TX_th count interrupt */
        clear_Int_status(ourport, TX_STATUS);
        
        /* start to transmit */
        regval = __raw_readl(ourport->port.membase + UART_CONF2);
        regval &= AKUART_INT_MASK;
        regval |= (trans_size<<4) | (0x1<<16);
        __raw_writel(regval, ourport->port.membase + UART_CONF2);
        
        /* wait for tx end */
        while (!(__raw_readl(ourport->port.membase + UART_CONF2) & (1 << TX_END_STATUS)))
            ;
    }
}

static inline void ak_wait_for_txend(struct ak_uart_port *ourport)
{
	unsigned int timeout = 10000;

	/*
	 * Wait up to 10ms for the character(s) to be sent
	 */
    while (!(__raw_readl(ourport->port.membase + UART_CONF2) & (1 << TX_END_STATUS))) {
        if (--timeout == 0)
            break;
        udelay(1);
    }
}

static void
ak_serial_console_putchar(struct uart_port *port, int ch)
{
	struct ak_uart_port *ourport = to_ourport(port);

	ak_wait_for_txend(ourport);

	ak_uart_putchar(ourport, ch);
}

static void
ak_serial_console_write(struct console *co, const char *s, unsigned int count)
{
    static struct ak_uart_port * up;

    up = ak_serial_ports[co->index];
	uart_console_write(&up->port, s, count, ak_serial_console_putchar);
}

void
ak_serial_console_send(struct uart_port *port, const char *s, unsigned int count)
{
	struct ak_uart_port *ourport = to_ourport(port);

	ak_wait_for_txend(ourport);
    ak_uart_send(ourport, s, count);
}
EXPORT_SYMBOL_GPL(ak_serial_console_send);


static int __init
ak_serial_console_setup(struct console *co, char *options)
{
	struct ak_uart_port *uap;
	int baud = 115200;
	int bits = 8;
	int parity = 'n';
	int flow = 'n';
    int ret;

	uap = ak_serial_ports[co->index];

	/* is this a valid port */

	if (co->index == -1 || co->index >= NR_PORTS)
		co->index = 0;
    
	/* The console's own reference: it outlives startup and shutdown. */
	ret = clk_prepare_enable(uap->clk);
	if (ret)
		return ret;

    uap->port.uartclk = clk_get_rate(uap->clk);
	/*
	 * Check whether an invalid uart number has been specified, and
	 * if so, search for the first available port that does have
	 * console support.
	 */
	if (options)
		uart_parse_options(options, &baud, &parity, &bits, &flow);

	pr_info("ak_serial_console_setup: baud %d, line %d\n", baud, uap->port.line);

	return uart_set_options(&uap->port, co, baud, parity, bits, flow);
}

static struct console ak_serial_console = {
	.name		= AK_SERIAL_NAME,
	.device		= uart_console_device,
	.flags		= CON_PRINTBUFFER,
	.index		= -1,
	.write		= ak_serial_console_write,
	.setup		= ak_serial_console_setup,
	.data = &ak_uart_drv,
};
#endif /* CONFIG_SERIAL_AK_CONSOLE */


static struct uart_driver ak_uart_drv = {
	.owner		= THIS_MODULE,
	.dev_name	= AK_SERIAL_NAME,
	.driver_name	= AK_SERIAL_NAME,
	.nr			= NR_PORTS,
	.major		= AK_SERIAL_MAJOR,
	.minor		= AK_SERIAL_MINOR,
	#ifdef CONFIG_SERIAL_AK_CONSOLE
	.cons		= &ak_serial_console,
	#endif
};

static struct platform_driver ak_serial_drv = {
	.probe          = ak_serial_probe,
	.remove         = ak_serial_remove,
	.suspend        = ak_serial_suspend,
	.resume         = ak_serial_resume,
	.driver         = {
		.name   = "ak-uart",
        .of_match_table = of_match_ptr(ak_uart_of_ids),
		.owner  = THIS_MODULE,
	},
};


/* module initialisation code */
static int __init ak_serial_modinit(void)
{
	int ret;

	printk("AKxx uart driver init, (c) 2013 ANYKA\n");

	ret = uart_register_driver(&ak_uart_drv);
	if (ret < 0) {
		printk(KERN_ERR "failed to register UART driver\n");
		return -1;
	}

	platform_driver_register(&ak_serial_drv);

	return 0;
}

static void __exit ak_serial_modexit(void)
{
	platform_driver_unregister(&ak_serial_drv);
	
	uart_unregister_driver(&ak_uart_drv);
}

module_init(ak_serial_modinit);
module_exit(ak_serial_modexit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("anyka");
MODULE_DESCRIPTION("Anyka Serial port driver");
