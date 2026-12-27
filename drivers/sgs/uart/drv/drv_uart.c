/*
 * drv_uart.c- Sgs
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
#include <linux/module.h>
#include <linux/ioport.h>
#include <linux/init.h>
#include <linux/console.h>
#include <linux/sysrq.h>
#include <linux/delay.h>
#include <linux/platform_device.h>
#include <linux/tty.h>
#include <linux/tty_flip.h>
#include <linux/serial_core.h>
#include <linux/serial.h>
#include <linux/nmi.h>
#include <linux/mutex.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/dma-mapping.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_address.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/gpio.h>
#include <linux/timer.h>
#include <linux/sched.h>
#include <linux/kthread.h>
#include <linux/reboot.h>
#include <cam_os_wrapper.h>
#include <drv_uart_ioctl.h>
#include <drv_padmux.h>
#include <padmux.h>
#include <drv_puse.h>
#include <hal_uart.h>
#define UART_DEBUG 0

#if UART_DEBUG
#define uart_dbg(fmt, arg...) printk(KERN_INFO fmt, ##arg)
#else
#define uart_dbg(fmt, arg...)
#endif
#define uart_err(fmt, arg...) printk(KERN_ERR fmt, ##arg)

#define SGS_URDMA_TXBUF_LENGTH 0x1000 // must be 8 byte aligned, linux should better be PAGE_ALIGN
#define SGS_URDMA_RXBUF_LENGTH 0x1000 // must be 8 byte aligned, linux should better be PAGE_ALIGN

struct sgs_uart
{
    struct uart_port port;
    struct uart_hal  hal;
    struct clk *     clk;

    CamOsTimer_t       timer; /* "no irq" timer */
    CamOsTsem_t        task_stop_sem;
    char               rs485_task_name[32];
    CamOsThread        rs485_task;
    CamOsThreadAttrb_t rs485_attrb;
    CamOsTsem_t        rs485_sem;
    volatile bool      rs485_stop;
    char               urdma_task_name[32];
    CamOsThread        urdma_task;
    CamOsThreadAttrb_t urdma_attrb;
    CamOsTsem_t        urdma_sem;
    volatile bool      urdma_stop;

    char uart_irq_name[32];
    char urdma_irq_name[32];
    char tx_empty_irq_name[32];
    u32  uart_irq;
    u32  urdma_irq;
    u32  tx_empty_irq;
    u32  clk_mcu_rate;

    u32 sctp_en;
    u32 urdma_en;

    u32 rx_guard;
    u32 rx_silent;
    u32 rx_disable;
    u32 tx_silent;
    u32 tx_disable;
    u32 pad_disable;
    u32 bug_thre;
    u8  is_suspend;
};

static struct console sgs_uart_cons;
static int            console_disable = 0;

static struct uart_driver sgs_uart_driver = {
    .owner       = THIS_MODULE,
    .driver_name = "ss_uart",
    .dev_name    = "ttyS",
    .nr          = 1,
    .cons        = &sgs_uart_cons,
};

static struct sgs_uart *sgs_uart_console = NULL;

static int sgs_uart_rs485_gpio(struct serial_rs485 *rs485, bool send)
{
    if ((rs485->flags & SER_RS485_ENABLED) && send)
    {
        if (rs485->delay_rts_before_send)
            udelay(rs485->delay_rts_before_send);
        if (rs485->flags & SER_RS485_RTS_ON_SEND)
        {
            gpio_set_value(rs485->padding[0], 1);
            uart_dbg("start send data, rs485 gpio set high\n");
        }
        else
        {
            gpio_set_value(rs485->padding[0], 0);
            uart_dbg("start send data, rs485 gpio low\n");
        }
    }
    else if ((rs485->flags & SER_RS485_ENABLED) && !send)
    {
        if (rs485->delay_rts_after_send)
            udelay(rs485->delay_rts_after_send);
        if (rs485->flags & SER_RS485_RTS_AFTER_SEND)
        {
            gpio_set_value(rs485->padding[0], 1);
            uart_dbg("end data send, rs485 gpio set high\n");
        }
        else
        {
            gpio_set_value(rs485->padding[0], 0);
            uart_dbg("end data send, rs485 gpio set low\n");
        }
    }
    return 0;
}

static int sgs_uart_rs485_config(struct uart_port *port, struct serial_rs485 *rs485)
{
    if (rs485->flags & SER_RS485_ENABLED)
    {
        if (gpio_request(rs485->padding[0], "gpio_irq_test") < 0)
        {
            uart_dbg("request gpio[%d] failed...\n", rs485->padding[0]);
            return -EFAULT;
        }
        if (rs485->flags & SER_RS485_RTS_ON_SEND)
        {
            if (gpio_direction_output(rs485->padding[0], 0) < 0)
            {
                uart_dbg("gpio_direction_output low[%d] failed...\n", rs485->padding[0]);
                return -EFAULT;
            }
        }
        else
        {
            if (gpio_direction_output(rs485->padding[0], 1) < 0)
            {
                uart_dbg("gpio_direction_output high[%d] failed...\n", rs485->padding[0]);
                return -EFAULT;
            }
        }
        uart_dbg("rs485->flags=0x%x\n", rs485->flags);
    }
    else
    {
        gpio_free(rs485->padding[0]);
    }

    memcpy(&port->rs485, rs485, sizeof(*rs485));
    return 0;
}

static void *sgs_uart_rs485_task(void *data)
{
    struct uart_port *p        = (struct uart_port *)data;
    struct sgs_uart * sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    while (1)
    {
        if (CamOsTsemTimedDown(&sgs_uart->rs485_sem, 5000) != CAM_OS_OK)
        {
            continue;
        }

        if (sgs_uart->rs485_stop)
        {
            break;
        }

        if (CAM_OS_OK == CamOsThreadShouldStop())
        {
            break;
        }

        while (!(HAL_UART_FIFO_TX_SHIFT_EMPTY & hal_uart_get_status(&sgs_uart->hal)))
            ;

        sgs_uart_rs485_gpio(&p->rs485, false);
    }

    CamOsTsemUp(&sgs_uart->task_stop_sem);

    return NULL;
}

#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
static irqreturn_t sgs_uart_tx_empty_interrupt(int irq, void *dev_id)
{
    struct uart_port *p        = dev_id;
    struct sgs_uart * sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    struct circ_buf * xmit     = &p->state->xmit;
    u32               irq_type = 0;
    unsigned long     flags;

    spin_lock_irqsave(&p->lock, flags);

    irq_type = hal_uart_get_irq_type(&sgs_uart->hal, HAL_UART_IRQ_TX_EMPTY);

    if (irq_type == HAL_UART_IRQ_TX_EMPTY_INT)
    {
        if (uart_circ_empty(xmit) || uart_tx_stopped(p))
        {
            sgs_uart_rs485_gpio(&p->rs485, false);
        }
    }

    spin_unlock_irqrestore(&p->lock, flags);

    return IRQ_HANDLED;
}
#endif

static void sgs_uart_check_rx_disable(struct uart_port *p, u8 *buf, int count)
{
    int              i;
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    if (!uart_console(p))
        return;

    for (i = 0; i < count; i++)
    {
        if ('1' == buf[i])
        {
            sgs_uart->rx_disable++;
        }
        else
        {
            sgs_uart->rx_disable = 0;
        }

        if ('2' == buf[i])
        {
            sgs_uart->tx_disable++;
        }
        else
        {
            sgs_uart->tx_disable = 0;
        }

        if (5 == sgs_uart->rx_disable)
        {
            if (1 - sgs_uart->rx_silent)
            {
                hal_uart_write(&sgs_uart->hal, "disable uart\r\n", 14);
            }

            sgs_uart->rx_silent = 1 - sgs_uart->rx_silent;

            if (0 == sgs_uart->rx_silent)
            {
                hal_uart_write(&sgs_uart->hal, "enable uart\r\n", 13);
            }

            sgs_uart->rx_disable = 0;
        }

        if (5 == sgs_uart->tx_disable)
        {
            if (1 - sgs_uart->tx_silent)
            {
                hal_uart_write(&sgs_uart->hal, "disable uart tx\r\n", 17);
            }

            sgs_uart->tx_silent = 1 - sgs_uart->tx_silent;

            if (0 == sgs_uart->tx_silent)
            {
                hal_uart_write(&sgs_uart->hal, "enable uart tx\r\n", 16);
            }

            sgs_uart->tx_disable = 0;
        }

        if ('3' == buf[i])
        {
            sgs_uart->pad_disable++;
        }
        else
        {
            sgs_uart->pad_disable = 0;
        }

        if (5 == sgs_uart->pad_disable)
        {
            hal_uart_deinit(&sgs_uart->hal);
        }
    }
}

static u16 sgs_uart_set_clk(struct uart_port *p, u32 request_baud)
{
    unsigned int     num_parents     = 0;
    unsigned int     tolerance       = 0;
    unsigned int     rate            = 0;
    unsigned int     closest_rate    = 0;
    unsigned int     divisor         = 0;
    unsigned int     real_baud       = 0;
    unsigned int     closest_divisor = 0;
    unsigned int     clk_index       = 0xFF;
    unsigned int     i               = 0;
    unsigned int     baudtolerance   = 0;
    unsigned int     baudcalc        = 0;
    unsigned int     min_baudcalc    = 0xffffffff;
    unsigned int     min_time        = 0;
    unsigned int     cycle_time      = 0;
    struct sgs_uart *sgs_uart        = NULL;
    struct clk **    clk_parents;

    if (!p->dev)
    {
        sgs_uart = (struct sgs_uart *)p->private_data;
    }
    else
    {
        sgs_uart = (struct sgs_uart *)p->dev->driver_data;

        if (of_property_read_u32(p->dev->of_node, "tolerance", &tolerance))
        {
            tolerance = 3;
        }
    }

    if (IS_ERR(sgs_uart->clk))
    {
        p->uartclk                 = 172800000;
        sgs_uart->hal.src_clk_rate = p->uartclk;
        return 0;
    }

    num_parents = clk_hw_get_num_parents(__clk_get_hw(sgs_uart->clk));

    if (!num_parents)
    {
        rate      = clk_get_rate(sgs_uart->clk);
        divisor   = (rate + (8 * request_baud)) / (16 * request_baud);
        real_baud = rate / (16 * divisor);

        if ((abs(real_baud - request_baud) * 100 / request_baud) < tolerance)
        {
            p->uartclk                 = rate;
            sgs_uart->hal.src_clk_rate = p->uartclk;
        }
    }
    else
    {
        clk_parents = kzalloc((sizeof(*clk_parents) * num_parents), GFP_KERNEL);
        if (!clk_parents)
        {
            p->uartclk                 = clk_get_rate(sgs_uart->clk);
            sgs_uart->hal.src_clk_rate = p->uartclk;
            return 0;
        }

        for (i = 0; i < num_parents; i++)
        {
            clk_parents[i] = clk_hw_get_parent_by_index(__clk_get_hw(sgs_uart->clk), i)->clk;
            rate           = clk_get_rate(clk_parents[i]);
            clk_set_parent(sgs_uart->clk, clk_parents[i]);
            divisor   = (rate + (8 * request_baud)) / (16 * request_baud);
            real_baud = rate / (16 * divisor);

            baudcalc      = abs(real_baud - request_baud);
            baudtolerance = (request_baud * 3) / 100;
            if ((baudcalc < baudtolerance) && (baudcalc < min_baudcalc))
            {
                clk_index       = i;
                closest_rate    = rate;
                min_baudcalc    = baudcalc;
                closest_divisor = divisor;
            }
        }

        if (clk_index != 0xFF)
        {
            clk_set_parent(sgs_uart->clk, clk_parents[clk_index]);
            p->uartclk                 = closest_rate;
            divisor                    = closest_divisor;
            sgs_uart->hal.src_clk_rate = p->uartclk;
        }
        kfree(clk_parents);
    }

    /* Setting urdma rx_timeout_value dynamically */
    if (sgs_uart->clk_mcu_rate)
    {
        min_time   = 1000000000 / request_baud * 10;
        cycle_time = 1000000000 / sgs_uart->clk_mcu_rate;

        for (i = 0; i < 0xFF; i++)
        {
            if ((cycle_time * (1 << i)) > min_time)
            {
                sgs_uart->hal.rx_timeout = i;
                break;
            }
        }
    }

    return divisor;
}

static void sgs_uart_getchar(struct uart_port *p)
{
    u32              fifo_status;
    u32              flag     = 0;
    u32              ch       = 0; /* Character read from UART port */
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    fifo_status = hal_uart_get_status(&sgs_uart->hal);

    /* check if Receiver Data Ready */
    if ((fifo_status & HAL_UART_FIFO_RX_READY) != HAL_UART_FIFO_RX_READY)
    {
        sgs_uart->rx_guard++;
        if (unlikely(sgs_uart->rx_guard > 2000))
        {
            hal_uart_deinit(&sgs_uart->hal);
            hal_uart_init(&sgs_uart->hal);
            sgs_uart->rx_guard = 0;
        }
        return;
    }
    sgs_uart->rx_guard = 0;

    /* while data ready, start to read data from UART FIFO */
    do
    {
        flag = TTY_NORMAL;
        /* read data from UART IP */
        hal_uart_read(&sgs_uart->hal, (u8 *)&ch, 1);
        p->icount.rx++;

        if (unlikely(fifo_status
                     & (HAL_UART_FIFO_BI | HAL_UART_FIFO_RX_PE | HAL_UART_FIFO_RX_FE | HAL_UART_FIFO_RX_OE)))
        {
            if (fifo_status & HAL_UART_FIFO_BI)
            {
                fifo_status &= ~(HAL_UART_FIFO_RX_FE | HAL_UART_FIFO_RX_PE);
                p->icount.brk++;
                /*
                 * We do the SysRQ and SAK checking
                 * here because otherwise the break
                 * may get masked by ignore_status_mask
                 * or read_status_mask.
                 */
                if (uart_handle_break(p))
                    goto IGNORE_CHAR;
            }
            else if (fifo_status & HAL_UART_FIFO_RX_PE)
            {
                p->icount.parity++;
            }
            else if (fifo_status & HAL_UART_FIFO_RX_FE)
            {
                p->icount.frame++;
            }
            else if (fifo_status & HAL_UART_FIFO_RX_OE)
            {
                p->icount.overrun++;
            }

            /*
             * Mask off conditions which should be ingored.
             */
            fifo_status &= p->read_status_mask;

            if (fifo_status & HAL_UART_FIFO_BI)
            {
                flag = TTY_BREAK;
            }
            else if (fifo_status & HAL_UART_FIFO_RX_PE)
            {
                flag = TTY_PARITY;
            }
            else if (fifo_status & HAL_UART_FIFO_RX_FE)
            {
                flag = TTY_FRAME;
            }
        }
        if (sgs_uart->rx_silent == 0)
        {
#ifdef CONFIG_MAGIC_SYSRQ_SERIAL
            if (uart_handle_sysrq_char(p, ch))
            {
                goto IGNORE_CHAR;
            }
#endif
            uart_insert_char(p, fifo_status, HAL_UART_FIFO_RX_OE, ch, flag);
        }

        sgs_uart_check_rx_disable(p, (u8 *)(&ch), 1);

        fifo_status = hal_uart_get_status(&sgs_uart->hal);
    } while (fifo_status & HAL_UART_FIFO_RX_READY);

IGNORE_CHAR:
    tty_flip_buffer_push(&p->state->port);
}

static void sgs_uart_putchar(struct uart_port *p)
{
    int              count;
    u32              fifo_status;
    struct circ_buf *xmit;
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    /* Parameter out-of-bound check */
    if (!p)
    {
        return;
    }

    xmit = &p->state->xmit;

    if (p->x_char)
    {
        while (!(hal_uart_get_status(&sgs_uart->hal) & HAL_UART_FIFO_TX_SHIFT_EMPTY))
        {
            // nothing to do
        }

        hal_uart_write(&sgs_uart->hal, &(p->x_char), 1);
        p->icount.tx++;
        p->x_char = 0;
        return;
    }

    if (uart_circ_empty(xmit) || uart_tx_stopped(p))
    {
        if ((p->rs485.flags & SER_RS485_ENABLED) && !(sgs_uart->tx_empty_irq))
        {
            CamOsTsemUp(&sgs_uart->rs485_sem);
        }

        hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_TX : HAL_UART_IRQ_TX, 0);
        return;
    }

    fifo_status = hal_uart_get_status(&sgs_uart->hal);

    if (HAL_UART_FIFO_TX_EMPTY == (fifo_status & (HAL_UART_FIFO_TX_EMPTY)))
    {
        count = p->fifosize;
    }
    else if (HAL_UART_FIFO_TX_NOT_FULL == (fifo_status & (HAL_UART_FIFO_TX_NOT_FULL)))
    {
        count = 1;
    }
    else
    {
        count = 1;
    }

    do
    {
        if (sgs_uart->tx_silent == 0)
            hal_uart_write(&sgs_uart->hal, &(xmit->buf[xmit->tail]), 1);

        xmit->tail = (xmit->tail + 1) & (UART_XMIT_SIZE - 1);
        p->icount.tx++;

        if (uart_circ_empty(xmit))
        {
            break;
        }
    } while (--count > 0);

    if (uart_circ_chars_pending(xmit) < WAKEUP_CHARS)
        uart_write_wakeup(p);
}

static void sgs_urdma_putchar(struct uart_port *p)
{
    struct sgs_uart *sgs_uart          = (struct sgs_uart *)p->dev->driver_data;
    struct circ_buf *xmit              = &p->state->xmit;
    u16              circ_buf_out_size = CIRC_CNT_TO_END(xmit->head, xmit->tail, UART_XMIT_SIZE);
    int              count             = 0;

    if (circ_buf_out_size)
    {
        if (sgs_uart->tx_silent == 0)
            count = hal_uart_write(&sgs_uart->hal, &xmit->buf[xmit->tail], circ_buf_out_size);
        else
            count = circ_buf_out_size;
        p->icount.tx += count;
        xmit->tail = (xmit->tail + count) & (UART_XMIT_SIZE - 1);
    }

    return;
}

static void sgs_urdma_getchar(struct uart_port *p)
{
    u32              cnt      = 0;
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    hal_uart_read(&sgs_uart->hal, NULL, 0);

    while (p)
    {
        cnt = CIRC_CNT_TO_END(sgs_uart->hal.rx_buf_wptr, sgs_uart->hal.rx_buf_rptr, sgs_uart->hal.rx_urdma_size);

        if (cnt <= 0)
            break;

        if (sgs_uart->rx_silent == 0)
        {
            tty_insert_flip_string(&p->state->port, &sgs_uart->hal.rx_buf[sgs_uart->hal.rx_buf_rptr], cnt);
        }

        sgs_uart_check_rx_disable(p, &sgs_uart->hal.rx_buf[sgs_uart->hal.rx_buf_rptr], cnt);

        sgs_uart->hal.rx_buf_rptr = (sgs_uart->hal.rx_buf_rptr + cnt) & (sgs_uart->hal.rx_urdma_size - 1);
        p->icount.rx += cnt;
    }

    tty_flip_buffer_push(&p->state->port);

    return;
}

static irqreturn_t sgs_uart_interrupt(int irq, void *dev_id)
{
    struct uart_port *p        = dev_id;
    struct sgs_uart * sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    u32               irq_type;
    unsigned long     flags;

    local_fiq_disable();

    spin_lock_irqsave(&p->lock, flags);

    irq_type = hal_uart_get_irq_type(&sgs_uart->hal, HAL_UART_IRQ);

    if (irq_type == HAL_UART_IRQ_RX)
    {
        sgs_uart_getchar(p);
    }
    else if (irq_type == HAL_UART_IRQ_TX)
    {
        if (sgs_uart->tx_silent == 0)
            sgs_uart_putchar(p);
    }

    spin_unlock_irqrestore(&p->lock, flags);

    local_fiq_enable();
    return IRQ_HANDLED;
}

static void *sgs_urdma_task(void *user_data)
{
    struct uart_port *p        = (struct uart_port *)user_data;
    struct sgs_uart * sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    struct circ_buf * xmit;
    unsigned long     flags;

    while (1)
    {
        if (CamOsTsemTimedDown(&sgs_uart->urdma_sem, 5000) != CAM_OS_OK)
        {
            continue;
        }

        if (sgs_uart->urdma_stop)
        {
            break;
        }

        spin_lock_irqsave(&p->lock, flags);
        xmit = &p->state->xmit;
        if (uart_circ_empty(xmit) || uart_tx_stopped(p))
        {
            if ((p->rs485.flags & SER_RS485_ENABLED) && !(sgs_uart->tx_empty_irq))
            {
                CamOsTsemUp(&sgs_uart->rs485_sem);
            }

            hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_TX : HAL_UART_IRQ_TX, 0);
        }
        else
        {
            hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_URDMA_TX, 1);
        }

        if (uart_circ_chars_pending(xmit))
        {
            sgs_urdma_putchar(p);
        }

        if (uart_circ_chars_pending(xmit) < WAKEUP_CHARS)
            uart_write_wakeup(p);

        spin_unlock_irqrestore(&p->lock, flags);
    }

    CamOsTsemUp(&sgs_uart->task_stop_sem);

    return NULL;
}

static irqreturn_t sgs_urdma_interrupt(int irq, void *dev_id)
{
    struct uart_port *p        = dev_id;
    struct sgs_uart * sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    u32               irq_type;
    unsigned long     flags;

    spin_lock_irqsave(&sgs_uart->port.lock, flags);

    irq_type = hal_uart_get_irq_type(&sgs_uart->hal, HAL_UART_IRQ_URDMA);

    if (irq_type & HAL_UART_IRQ_URDMA_RX)
    {
        sgs_urdma_getchar(p);
    }
    else if (irq_type & HAL_UART_IRQ_URDMA_TX)
    {
        CamOsTsemUp(&sgs_uart->urdma_sem);
    }

    spin_unlock_irqrestore(&sgs_uart->port.lock, flags);

    return IRQ_HANDLED;
}

static void sgs_uart_serial8250_backup_timeout(void *data)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)data;
    unsigned long    flags;
    struct circ_buf *xmit;
    u32              status = 0x00;

    xmit = &sgs_uart->port.state->xmit;

    spin_lock_irqsave(&sgs_uart->port.lock, flags);

    if (!uart_circ_empty(xmit) && !uart_tx_stopped(&sgs_uart->port))
    {
        status = hal_uart_get_status(&sgs_uart->hal);

        /*
         * This should be a safe test for anyone who doesn't trust the
         * IIR bits on their UART, but it's specifically designed for
         * the "Diva" UART used on the management processor on many HP
         * ia64 and parisc boxes.
         */
        if ((sgs_uart->hal.tx_int_en) && (status & HAL_UART_FIFO_TX_SHIFT_EMPTY) && (status & HAL_UART_FIFO_TX_EMPTY))
        {
            hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX, 0);
            hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX, 1);
        }
    }
    spin_unlock_irqrestore(&sgs_uart->port.lock, flags);

    CamOsTimerModify(&sgs_uart->timer, CamOsJiffiesToMs(HZ / 5));
}

static void sgs_uart_set_mctrl(struct uart_port *p, u32 mctrl) {}
static void sgs_uart_enable_ms(struct uart_port *p) {}
static void sgs_uart_break_ctl(struct uart_port *p, int ctl)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    unsigned long    flags;

    spin_lock_irqsave(&p->lock, flags);
    hal_uart_break(&sgs_uart->hal, ctl ? 1 : 0);
    spin_unlock_irqrestore(&p->lock, flags);
}

static void sgs_uart_release_port(struct uart_port *p) {}
static void sgs_uart_config_port(struct uart_port *p, s32 flags) {}
static u32  sgs_uart_get_mctrl(struct uart_port *p)
{
    return (TIOCM_CAR | TIOCM_CTS | TIOCM_DSR);
}
static s32 sgs_uart_request_port(struct uart_port *p)
{
    return 0;
}
static s32 sgs_uart_verify_port(struct uart_port *p, struct serial_struct *ser)
{
    return 0;
}
static const char *sgs_uart_type(struct uart_port *p)
{
    return NULL;
}

static u32 sgs_uart_tx_empty(struct uart_port *p)
{
    u32              status;
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    unsigned long    flags;
    u32              ret = 0;

    spin_lock_irqsave(&p->lock, flags);
    status = hal_uart_get_status(&sgs_uart->hal);

    if (sgs_uart->hal.urdma_en)
    {
        ret = (status & HAL_UART_URDMA_TX_EMPTY) ? TIOCSER_TEMT : 0;
    }
    else
    {
        ret = ((status & HAL_UART_FIFO_TX_EMPTY) && (status & HAL_UART_FIFO_TX_SHIFT_EMPTY)) ? TIOCSER_TEMT : 0;
    }
    spin_unlock_irqrestore(&p->lock, flags);

    return ret;
}

static void sgs_uart_stop_rx(struct uart_port *p)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_RX : HAL_UART_IRQ_RX, 0);
}

static void sgs_uart_stop_tx(struct uart_port *p)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    if ((p->rs485.flags & SER_RS485_ENABLED) && !(sgs_uart->tx_empty_irq))
    {
        CamOsTsemUp(&sgs_uart->rs485_sem);
    }

    hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_TX : HAL_UART_IRQ_TX, 0);
}

static void sgs_uart_start_tx(struct uart_port *p)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    if (p->rs485.flags & SER_RS485_ENABLED)
    {
        sgs_uart_rs485_gpio(&p->rs485, true);
    }

    if (sgs_uart->urdma_en)
    {
        CamOsTsemUp(&sgs_uart->urdma_sem);
    }
    else
    {
        hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX, 1);
    }
}

static s32 sgs_uart_startup(struct uart_port *p)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    struct circ_buf *xmit;
    unsigned long    flags;
    int              ret = 0;

    clk_prepare_enable(sgs_uart->clk);
    sgs_uart->port.uartclk = clk_get_rate(sgs_uart->clk);

    /* we do not support CTS now
     * FIXME: p->flags &= ~ASYNC_CTS_FLOW;
     * ASYNC_CTS_FLOW is uapi definition, counld't use in kernel
     */
    p->flags &= ~(1U << 26);

    spin_lock_irqsave(&p->lock, flags);

    sgs_uart->hal.urdma_en = sgs_uart->urdma_en;

    xmit = &p->state->xmit;
    if (uart_circ_chars_pending(xmit))
        uart_circ_clear(xmit);

    spin_unlock_irqrestore(&p->lock, flags);

    if (!sgs_uart->is_suspend && uart_console(p))
    {
        console_lock();
        hal_uart_tx_flush(&sgs_uart_console->hal);
        if (sgs_uart_console && sgs_uart_console != sgs_uart)
        {
            sgs_uart->hal.digmux   = sgs_uart_console->hal.digmux;
            sgs_uart->hal.select   = sgs_uart_console->hal.select;
            sgs_uart->tx_silent    = sgs_uart_console->tx_silent;
            sgs_uart->rx_silent    = sgs_uart_console->rx_silent;
            sgs_uart->hal.urdma_en = sgs_uart->urdma_en;
#ifdef CONFIG_SGS_URDMA_TXFIFO
            sgs_uart->hal.urdma_txfifo_en = sgs_uart_console->hal.urdma_txfifo_en;
#endif
            kfree((void *)sgs_uart_console);
            sgs_uart_console = sgs_uart;
        }
    }

    hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_RX : HAL_UART_IRQ_RX, 0);
    hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_TX : HAL_UART_IRQ_TX, 0);

    if (sgs_uart->urdma_en)
    {
        if (!sgs_uart->is_suspend)
        {
            memset((void *)(sgs_uart->urdma_task_name), 0, sizeof(sgs_uart->urdma_task_name));
            if ((sprintf(sgs_uart->urdma_task_name, "sgs_urdma_task%d", p->line)) < 0)
                uart_err("sprintf fail:urdma_task_name\n");

            sgs_uart->urdma_attrb.szName     = sgs_uart->urdma_task_name;
            sgs_uart->urdma_attrb.nPriority  = 71;
            sgs_uart->urdma_attrb.nStackSize = 0;
            CamOsTsemInit(&sgs_uart->urdma_sem, 0);

            if (CAM_OS_OK
                != CamOsThreadCreate(&sgs_uart->urdma_task, &sgs_uart->urdma_attrb, (void *)sgs_urdma_task, (void *)p))
            {
                uart_err("failed to create the %s thread\n", sgs_uart->urdma_task_name);
                ret = -EAGAIN;
                goto out;
            }
        }

        memset((void *)(sgs_uart->urdma_irq_name), 0, sizeof(sgs_uart->urdma_irq_name));
        if ((sprintf(sgs_uart->urdma_irq_name, "sgs_urdma%d", p->line)) < 0)
            uart_err("sprintf fail:urdma_irq_name\n");

        if (0
            != request_irq(sgs_uart->urdma_irq, sgs_urdma_interrupt, IRQF_SHARED, sgs_uart->urdma_irq_name, (void *)p))
        {
            uart_err("failed to register the %s interrupt service program\n", sgs_uart->urdma_irq_name);
            ret = -EAGAIN;
            goto out;
        }
    }
    else
    {
        memset((void *)(sgs_uart->uart_irq_name), 0, sizeof(sgs_uart->uart_irq_name));
        if ((sprintf(sgs_uart->uart_irq_name, "sgs_uart%d", p->line)) < 0)
            uart_err("sprintf fail:uart_irq_name\n");

        if (0 != request_irq(sgs_uart->uart_irq, sgs_uart_interrupt, IRQF_SHARED, sgs_uart->uart_irq_name, (void *)p))
        {
            uart_err("failed to register the %s interrupt service program\n", sgs_uart->uart_irq_name);
            ret = -EAGAIN;
            goto out;
        }
    }

#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
    if (sgs_uart->tx_empty_irq)
    {
        memset((void *)(sgs_uart->tx_empty_irq_name), 0, sizeof(sgs_uart->tx_empty_irq_name));
        if ((sprintf(sgs_uart->tx_empty_irq_name, "sgs_tx_empty_int%d", p->line)) < 0)
            uart_err("sprintf fail:sgs_tx_empty_int\n");

        if (0
            != request_irq(sgs_uart->tx_empty_irq, sgs_uart_tx_empty_interrupt, IRQF_SHARED,
                           sgs_uart->tx_empty_irq_name, (void *)p))
        {
            uart_err("failed to register the %s interrupt service program\n", sgs_uart->tx_empty_irq_name);
            ret = -EAGAIN;
            goto out;
        }

        hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX_EMPTY, 1);
    }
    else if (!sgs_uart->is_suspend)
#else
    if (!sgs_uart->is_suspend)
#endif
    {
        memset((void *)(sgs_uart->rs485_task_name), 0, sizeof(sgs_uart->rs485_task_name));
        if ((sprintf(sgs_uart->rs485_task_name, "sgs_rs485_task%d", p->line)) < 0)
            uart_err("sprintf fail:rs485_task_name\n");

        sgs_uart->rs485_attrb.szName     = sgs_uart->rs485_task_name;
        sgs_uart->rs485_attrb.nPriority  = 71;
        sgs_uart->rs485_attrb.nStackSize = 0;
        CamOsTsemInit(&sgs_uart->rs485_sem, 0);

        if (CAM_OS_OK
            != CamOsThreadCreate(&sgs_uart->rs485_task, &sgs_uart->rs485_attrb, (void *)sgs_uart_rs485_task, (void *)p))
        {
            uart_err("failed to create the %s thread\n", sgs_uart->rs485_task_name);
            ret = -EAGAIN;
            goto out;
        }
    }

    sgs_uart->rx_guard = 0;

    hal_uart_init(&sgs_uart->hal);

    hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_RX : HAL_UART_IRQ_RX, 1);

out:
    if (uart_console(p))
    {
        console_unlock();
    }

    if (ret)
    {
        return ret;
    }

    sgs_uart->bug_thre = sgs_uart->urdma_en ? 0 : 1;

    /*
     * [PATCH] from drivers/tty/serial/8250/8250_core.c
     * The above check will only give an accurate result the first time
     * the port is opened so this value needs to be preserved.
     */
    if (sgs_uart->bug_thre)
    {
        CamOsTimerInit(&sgs_uart->timer);
        CamOsTimerAdd(&sgs_uart->timer, CamOsJiffiesToMs(uart_poll_timeout(&sgs_uart->port) + HZ / 5), (void *)sgs_uart,
                      sgs_uart_serial8250_backup_timeout);
    }

    return 0;
}

static void sgs_uart_shutdown(struct uart_port *p)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    if (uart_console(p))
    {
        console_lock();
    }

    hal_uart_deinit(&sgs_uart->hal);

    if (uart_console(p))
    {
        sgs_uart->hal.urdma_en = 0;
        console_unlock();
    }

#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
    hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX_EMPTY, 0);

    if (sgs_uart->tx_empty_irq)
    {
        free_irq(sgs_uart->tx_empty_irq, (void *)p);
    }
    else if (!sgs_uart->is_suspend)
#else
    if (!sgs_uart->is_suspend)
#endif
    {
        sgs_uart->rs485_stop = true;
        CamOsTsemUp(&sgs_uart->rs485_sem);
        CamOsTsemDown(&sgs_uart->task_stop_sem);
        CamOsThreadStop(sgs_uart->rs485_task);
        sgs_uart->rs485_stop = false;
        CamOsTsemDeinit(&sgs_uart->rs485_sem);
    }

    hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_RX : HAL_UART_IRQ_RX, 0);

    if (sgs_uart->urdma_en)
    {
        free_irq(sgs_uart->urdma_irq, (void *)p);
        if (!sgs_uart->is_suspend)
        {
            sgs_uart->urdma_stop = true;
            CamOsTsemUp(&sgs_uart->urdma_sem);
            CamOsTsemDown(&sgs_uart->task_stop_sem);
            CamOsThreadStop(sgs_uart->urdma_task);
            sgs_uart->urdma_stop = false;
            CamOsTsemDeinit(&sgs_uart->urdma_sem);
        }
    }
    else
    {
        free_irq(sgs_uart->uart_irq, (void *)p);
    }

    if (sgs_uart->bug_thre)
    {
        CamOsTimerDeleteSync(&sgs_uart->timer);
        CamOsTimerDeinit(&sgs_uart->timer);
    }

    if (!IS_ERR(sgs_uart->clk))
    {
        clk_disable_unprepare(sgs_uart->clk);
    }
}

static void sgs_uart_set_termios(struct uart_port *p, struct ktermios *termios, struct ktermios *old)
{
    /* Define Local Variables */
    struct sgs_uart *sgs_uart = NULL;
    u16              divisor  = 0;
    u32              baudrate = 0;
    unsigned long    flags;

    if (p->dev)
    {
        sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    }
    else
    {
        sgs_uart = (struct sgs_uart *)p->private_data;
    }

    switch (termios->c_cflag & CSIZE)
    {
        case CS5:
            sgs_uart->hal.char_bits = 5;
            break;
        case CS6:
            sgs_uart->hal.char_bits = 6;
            break;
        case CS7:
            sgs_uart->hal.char_bits = 7;
            break;
        case CS8:
            sgs_uart->hal.char_bits = 8;
            break;
        default:
            uart_err("uart%d unsupported bits:%d\n", p->line, termios->c_cflag & CSIZE);
            break;
    }

    if (termios->c_cflag & CSTOPB)
    {
        sgs_uart->hal.stop_bits = 2;
    }
    else
    {
        sgs_uart->hal.stop_bits = 1;
    }

    if (termios->c_cflag & PARENB)
    {
        sgs_uart->hal.parity_en = 1;

        if (termios->c_cflag & PARODD)
        {
            sgs_uart->hal.even_parity_sel = 0;
        }
        else
        {
            sgs_uart->hal.even_parity_sel = 1;
        }
    }
    else
    {
        sgs_uart->hal.parity_en = 0;
    }

    if (sgs_uart && sgs_uart->sctp_en == 1)
    {
        if (termios->c_cflag & CRTSCTS)
        {
            sgs_uart->hal.rtscts_en = 1;
        }
        else
        {
            sgs_uart->hal.rtscts_en = 0;
        }
    }

    if (uart_console(p))
    {
        console_lock();
        hal_uart_tx_flush(&sgs_uart->hal);
        hal_uart_deinit(&sgs_uart->hal);
    }

    // NOTE: we are going to set LCR, be carefully here
    if ((sgs_uart->is_suspend) || !old || (tty_termios_baud_rate(old) != tty_termios_baud_rate(termios)))
    {
        baudrate               = uart_get_baud_rate(p, termios, old, 0, 115200 * 30);
        divisor                = sgs_uart_set_clk(p, baudrate);
        sgs_uart->hal.divisor  = divisor ? divisor : sgs_uart->hal.divisor;
        sgs_uart->hal.baudrate = baudrate;
    }

    if (uart_console(p))
    {
        hal_uart_init(&sgs_uart->hal);
    }

    spin_lock_irqsave(&p->lock, flags);
    hal_uart_config(&sgs_uart->hal);
    spin_unlock_irqrestore(&p->lock, flags);

    if (uart_console(p))
    {
        console_unlock();
    }
}

static int sgs_uart_ioctl(struct uart_port *p, unsigned int cmd, unsigned long arg)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    switch (cmd)
    {
        case UART_CMD_DISABLE_RX:
            sgs_uart->rx_silent = 1;
            break;
        case UART_CMD_ENABLE_RX:
            sgs_uart->rx_silent = 0;
            break;
        case UART_CMD_DISABLE_TX:
            sgs_uart->tx_silent = 1;
            break;
        case UART_CMD_ENABLE_TX:
            sgs_uart->tx_silent = 0;
            break;
        default:
            return -ENOIOCTLCMD;
    }

    return 0;
}

#ifdef CONFIG_CONSOLE_POLL
/*
 * Console polling routines for writing and reading from the uart while
 * in an interrupt or debug context.
 */

static int sgs_uart_get_poll_char(struct uart_port *p)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;
    int              status   = -1;
    unsigned char    fifo_status;
    u8               ch;

    fifo_status = hal_uart_get_status(&sgs_uart->hal);

    if ((fifo_status & HAL_UART_FIFO_RX_READY) != HAL_UART_FIFO_RX_READY)
    {
        status = NO_POLL_CHAR;
        goto out;
    }

    if (1 == hal_uart_read(&sgs_uart->hal, &ch, 1))
    {
        status = ch;
    }

out:
    return status;
}

static void sgs_uart_put_poll_char(struct uart_port *p, unsigned char c)
{
    struct sgs_uart *sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    while (1 != hal_uart_write(&sgs_uart->hal, &c, 1))
    {
    }
}

#endif /* CONFIG_CONSOLE_POLL */

/* UART Operations */
static struct uart_ops sgs_uart_ops = {
    .tx_empty     = sgs_uart_tx_empty,
    .set_mctrl    = sgs_uart_set_mctrl, /* Not supported in MSB2501 */
    .get_mctrl    = sgs_uart_get_mctrl, /* Not supported in MSB2501 */
    .stop_tx      = sgs_uart_stop_tx,
    .start_tx     = sgs_uart_start_tx,
    .stop_rx      = sgs_uart_stop_rx,
    .enable_ms    = sgs_uart_enable_ms, /* Not supported in MSB2501 */
    .break_ctl    = sgs_uart_break_ctl, /* Not supported in MSB2501 */
    .startup      = sgs_uart_startup,
    .shutdown     = sgs_uart_shutdown,
    .set_termios  = sgs_uart_set_termios,
    .type         = sgs_uart_type,         /* Not supported in MSB2501 */
    .release_port = sgs_uart_release_port, /* Not supported in MSB2501 */
    .request_port = sgs_uart_request_port, /* Not supported in MSB2501 */
    .config_port  = sgs_uart_config_port,  /* Not supported in MSB2501 */
    .verify_port  = sgs_uart_verify_port,  /* Not supported in MSB2501 */
    .ioctl        = sgs_uart_ioctl,
#ifdef CONFIG_CONSOLE_POLL
    .poll_get_char = sgs_uart_get_poll_char,
    .poll_put_char = sgs_uart_put_poll_char,
#endif

};

ssize_t rx_switch_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct tty_port *  port     = dev_get_drvdata(dev);
    struct uart_state *state    = container_of(port, struct uart_state, port);
    struct uart_port * p        = state->uart_port;
    struct sgs_uart *  sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    if ((count >= 3) && !strncmp(buf, "off", 3))
    {
        sgs_uart->rx_silent = 1;
    }
    else if ((count >= 2) && !strncmp(buf, "on", 2))
    {
        sgs_uart->rx_silent = 0;
    }

    return count;
}

ssize_t tx_switch_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct tty_port *  port     = dev_get_drvdata(dev);
    struct uart_state *state    = container_of(port, struct uart_state, port);
    struct uart_port * p        = state->uart_port;
    struct sgs_uart *  sgs_uart = (struct sgs_uart *)p->dev->driver_data;

    if ((count >= 3) && !strncmp(buf, "off", 3))
    {
        sgs_uart->tx_silent = 1;
    }
    else if ((count >= 2) && !strncmp(buf, "on", 2))
    {
        sgs_uart->tx_silent = 0;
    }

    return count;
}

static DEVICE_ATTR_WO(rx_switch);
static DEVICE_ATTR_WO(tx_switch);

static struct attribute *sgs_uart_dev_attrs[] = {&dev_attr_rx_switch.attr, &dev_attr_tx_switch.attr, NULL};

static struct attribute_group sgs_uart_dev_attr_group = {
    .attrs = sgs_uart_dev_attrs,
};

static s32 sgs_uart_probe(struct platform_device *pdev)
{
    int              ret         = 0;
    u32              dts_value   = 0;
    dma_addr_t       dma_handle  = 0;
    u32              glhrm_value = 0;
    struct resource *res;
    struct sgs_uart *sgs_uart;
    struct clk *     clk_mcu;

    sgs_uart = devm_kzalloc(&pdev->dev, sizeof(struct sgs_uart), GFP_KERNEL);
    if (!sgs_uart)
        return -ENOMEM;

    sgs_uart->clk = of_clk_get(pdev->dev.of_node, 0);
    if (IS_ERR(sgs_uart->clk))
    {
        uart_err("failed to get uart clk\n");
        return -EINVAL;
    }

    clk_mcu = of_clk_get(pdev->dev.of_node, 1);
    if (IS_ERR(clk_mcu))
    {
        uart_err("failed to get uart clk_mcu\n");
    }
    else
    {
        sgs_uart->clk_mcu_rate = clk_get_rate(clk_mcu);
        clk_put(clk_mcu);
    }

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);

    if (res == NULL)
    {
        uart_err("no memory resource defined\n");
        ret = -ENODEV;
        goto out;
    }

    sgs_uart->hal.uart_base = res->start;

    res = platform_get_resource(pdev, IORESOURCE_IRQ, 0);
    if (res == NULL)
    {
        uart_err("no irq resource defined\n");
        ret = -ENODEV;
        goto out;
    }

    sgs_uart->uart_irq = res->start;

    of_property_read_u32(pdev->dev.of_node, "sctp_enable", &sgs_uart->sctp_en);

    sgs_uart->urdma_en = of_property_read_bool(pdev->dev.of_node, "dma-enable");
    if (!sgs_uart->urdma_en)
    {
        of_property_read_u32(pdev->dev.of_node, "dma", &sgs_uart->urdma_en);
    }

    if (!of_property_read_u32(pdev->dev.of_node, "tx_fifo_level", &dts_value))
    {
        sgs_uart->hal.tx_fifo_level = (u8)(dts_value & 0xFF);
    }

    if (!of_property_read_u32(pdev->dev.of_node, "rx_fifo_level", &dts_value))
    {
        sgs_uart->hal.rx_fifo_level = (u8)(dts_value & 0xFF);
    }

#if defined(CONFIG_SGS_PADMUX) && defined(CONFIG_SGS_GPIO)
    if (!of_property_read_u32(pdev->dev.of_node, "puse-channel", &dts_value))
    {
        sgs_uart->hal.rx_pin        = drv_padmux_getpad(drv_padmux_getpuse(PUSE_UART, dts_value, UART_RX)) & 0xFF;
        sgs_uart->hal.break_ctl_pad = drv_padmux_getpad(drv_padmux_getpuse(PUSE_UART, dts_value, UART_TX)) & 0xFF;
        sgs_uart->hal.padmux        = drv_padmux_getmode(drv_padmux_getpuse(PUSE_UART, dts_value, UART_TX));
    }
    else
    {
        sgs_uart->hal.rx_pin        = UART_INVALID_PAD;
        sgs_uart->hal.break_ctl_pad = UART_INVALID_PAD;
        sgs_uart->hal.padmux        = PINMUX_FOR_UNKNOWN_MODE;
    }
#else
    sgs_uart->hal.rx_pin        = UART_INVALID_PAD;
    sgs_uart->hal.break_ctl_pad = UART_INVALID_PAD;
    sgs_uart->hal.padmux        = PINMUX_FOR_UNKNOWN_MODE;
#endif

    if (!of_property_read_u32(pdev->dev.of_node, "rxglhrm", &glhrm_value))
    {
        if (glhrm_value)
        {
            sgs_uart->hal.rx_glhrm_num = glhrm_value;
        }
        else
        {
            sgs_uart->hal.rx_glhrm_num = 0;
        }
    }
    else
    {
        sgs_uart->hal.rx_glhrm_num = 0;
    }

    if (!of_property_read_u32(pdev->dev.of_node, "digmux", &dts_value))
    {
        sgs_uart->hal.digmux = (u8)(dts_value & 0xFF);
        if (sgs_uart->hal.digmux != 0xFF)
            hal_uart_set_digmux(&sgs_uart->hal, 1);
    }
    else
        sgs_uart->hal.digmux = 0xFF;

    if (sgs_uart->urdma_en)
    {
#ifdef CONFIG_PHYS_ADDR_T_64BIT
        /* enable the uart to access DRAM bigger than 4GB when using DMA */
        if (dma_set_mask_and_coherent(&pdev->dev, DMA_BIT_MASK(64)))
        {
            uart_err("no suitable DMA available\n");
        }
#endif

        res = platform_get_resource(pdev, IORESOURCE_MEM, 1);

        if (res == NULL)
        {
            sgs_uart->urdma_en = 0;
            uart_err("no urdma memory resource defined...\n");
            goto dma_err;
        }

        sgs_uart->hal.urdma_base = res->start;

        res = platform_get_resource(pdev, IORESOURCE_IRQ, 1);
        if (res == NULL)
        {
            sgs_uart->urdma_en = 0;
            uart_err("no urdma irq resource defined\n");
            goto dma_err;
        }

        sgs_uart->urdma_irq = res->start;

#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
        res = platform_get_resource(pdev, IORESOURCE_IRQ, 2);
        if (res == NULL)
        {
            uart_err("no tx_empty_irq irq resource defined\n");
        }
        else
        {
            sgs_uart->tx_empty_irq = res->start;
        }
#endif

        sgs_uart->hal.rx_buf =
            dma_alloc_coherent(&pdev->dev, PAGE_ALIGN(SGS_URDMA_RXBUF_LENGTH), &dma_handle, GFP_KERNEL);
        sgs_uart->hal.rx_urdma_base = dma_handle;

        sgs_uart->hal.tx_buf =
            dma_alloc_coherent(&pdev->dev, PAGE_ALIGN(SGS_URDMA_TXBUF_LENGTH), &dma_handle, GFP_KERNEL);
        sgs_uart->hal.tx_urdma_base = dma_handle;

        sgs_uart->hal.tx_backup_buf =
            dma_alloc_coherent(&pdev->dev, PAGE_ALIGN(SGS_URDMA_TXBUF_LENGTH), &dma_handle, GFP_KERNEL);

        if (!sgs_uart->hal.rx_buf || !sgs_uart->hal.tx_buf)
        {
            sgs_uart->urdma_en = 0;
            uart_err("Allocate urdma rx_buffer/tx_buffer failed, use UART mode\n");
            goto dma_err;
        }

        sgs_uart->hal.rx_urdma_base = Chip_Phys_to_MIU(sgs_uart->hal.rx_urdma_base);
        sgs_uart->hal.tx_urdma_base = Chip_Phys_to_MIU(sgs_uart->hal.tx_urdma_base);
        sgs_uart->hal.rx_urdma_size = PAGE_ALIGN(SGS_URDMA_RXBUF_LENGTH);
        sgs_uart->hal.tx_urdma_size = PAGE_ALIGN(SGS_URDMA_TXBUF_LENGTH);
    dma_err:
        sgs_uart->hal.urdma_en = sgs_uart->urdma_en;
    }

    sgs_uart->port.line     = of_alias_get_id(pdev->dev.of_node, "serial");
    sgs_uart->port.type     = PORT_8250;
    sgs_uart->port.dev      = &pdev->dev;
    sgs_uart->port.ops      = &sgs_uart_ops;
    sgs_uart->port.regshift = 0;
    sgs_uart->port.fifosize = 32; // HW FIFO is 32Bytes
    sgs_uart->port.timeout  = HZ;
    sgs_uart->port.iotype   = UPIO_MEM;
    // sgs_uart->port.has_sysrq    = IS_ENABLED(CONFIG_MAGIC_SYSRQ_SERIAL);
    sgs_uart->port.rs485_config = sgs_uart_rs485_config;
    sgs_uart->port.private_data = (void *)sgs_uart;
    sgs_uart->port.attr_group   = &sgs_uart_dev_attr_group;
    spin_lock_init(&sgs_uart->port.lock);
    CamOsTsemInit(&sgs_uart->task_stop_sem, 0);

    uart_dbg("[%s] line=%d name=%s\n", __func__, sgs_uart->port.line, pdev->name);

    platform_set_drvdata(pdev, sgs_uart);

    ret = uart_add_one_port(&sgs_uart_driver, &sgs_uart->port);
    if (ret != 0)
        goto out;

    return 0;
out:
    uart_err("uart%d: driver probe failure\n", sgs_uart->port.line);
    clk_disable_unprepare(sgs_uart->clk);
    clk_put(sgs_uart->clk);

    return ret;
}

static s32 sgs_uart_remove(struct platform_device *pdev)
{
    struct sgs_uart *sgs_uart = platform_get_drvdata(pdev);

    uart_remove_one_port(&sgs_uart_driver, &sgs_uart->port);
    CamOsTsemDeinit(&sgs_uart->task_stop_sem);

    if (sgs_uart->urdma_en)
    {
        dma_free_coherent(&pdev->dev, PAGE_ALIGN(SGS_URDMA_RXBUF_LENGTH), &sgs_uart->hal.rx_urdma_base, GFP_KERNEL);
        dma_free_coherent(&pdev->dev, PAGE_ALIGN(SGS_URDMA_TXBUF_LENGTH), &sgs_uart->hal.tx_urdma_base, GFP_KERNEL);
    }

    if (!IS_ERR(sgs_uart->clk))
    {
        clk_disable_unprepare(sgs_uart->clk);
        clk_put(sgs_uart->clk);
    }

    return 0;
}

static s32 sgs_uart_suspend(struct platform_device *pdev, pm_message_t state)
{
    struct sgs_uart * sgs_uart = platform_get_drvdata(pdev);
    struct uart_port *p        = &sgs_uart->port;

    sgs_uart->is_suspend = 1;
    uart_suspend_port(&sgs_uart_driver, p);
    if ((!console_suspend_enabled) && uart_console(p))
    {
        console_lock();
#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
        hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX_EMPTY, 0);
#endif
        hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_RX : HAL_UART_IRQ_RX, 0);
        hal_uart_deinit(&sgs_uart->hal);
        sgs_uart->hal.urdma_en = 0;
        console_unlock();

        return 0;
    }

    return 0;
}

static s32 sgs_uart_resume(struct platform_device *pdev)
{
    struct sgs_uart * sgs_uart = platform_get_drvdata(pdev);
    struct uart_port *p        = &sgs_uart->port;

    hal_uart_set_digmux(&sgs_uart->hal, 1);
    uart_resume_port(&sgs_uart_driver, &sgs_uart->port);

    if ((!console_suspend_enabled) && uart_console(p))
    {
        console_lock();
        sgs_uart->hal.urdma_en = sgs_uart->urdma_en;
        hal_uart_init(&sgs_uart->hal);
        hal_uart_config(&sgs_uart->hal);
        hal_uart_irq_enable(&sgs_uart->hal, (sgs_uart->urdma_en) ? HAL_UART_IRQ_URDMA_RX : HAL_UART_IRQ_RX, 1);
#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
        hal_uart_irq_enable(&sgs_uart->hal, HAL_UART_IRQ_TX_EMPTY, 1);
#endif
        console_unlock();
    }
    sgs_uart->is_suspend = 0;
    return 0;
}

static const struct of_device_id sgs_uart_of_match_table[] = {{.compatible = "sgs,uart"}, {}};
MODULE_DEVICE_TABLE(of, sgs_uart_of_match_table);

static struct platform_driver sgs_uart_platform_driver = {
    .probe   = sgs_uart_probe,
    .remove  = sgs_uart_remove,
    .suspend = sgs_uart_suspend,
    .resume  = sgs_uart_resume,
    .driver =
        {
            .name           = "ss_uart",
            .owner          = THIS_MODULE,
            .of_match_table = of_match_ptr(sgs_uart_of_match_table),
        },
};

static s32 __init sgs_uart_module_init(void)
{
    int ret;

    sgs_uart_driver.nr = of_alias_get_highest_id("serial") + 1;

    ret = uart_register_driver(&sgs_uart_driver);
    if (ret != 0)
        return ret;
    ret = platform_driver_register(&sgs_uart_platform_driver);
    if (ret != 0)
    {
        uart_err("platform_driver_register failed!!\n");
        uart_unregister_driver(&sgs_uart_driver);
    }
    return ret;
}

static void __exit sgs_uart_module_exit(void)
{
    platform_driver_unregister(&sgs_uart_platform_driver);
    uart_unregister_driver(&sgs_uart_driver);
}

module_init(sgs_uart_module_init);
module_exit(sgs_uart_module_exit);

#if !defined(CONFIG_SGS_URDMA_TXFIFO)
static int sgs_uart_notify_sys(struct notifier_block *this, unsigned long code, void *unused)
{
    unsigned long     flags;
    struct uart_port *p = &sgs_uart_console->port;

    spin_lock_irqsave(&p->lock, flags);
    hal_uart_deinit(&sgs_uart_console->hal);
    sgs_uart_console->hal.urdma_en = 0;
    spin_unlock_irqrestore(&p->lock, flags);

    return NOTIFY_DONE;
}

static struct notifier_block sgs_uart_reboot_notifier = {
    .notifier_call = sgs_uart_notify_sys,
};

static struct notifier_block sgs_uart_restart_notifier = {.notifier_call = sgs_uart_notify_sys, .priority = 256};
#endif

static s32 sgs_uart_console_prepare(struct console *co)
{
    struct device_node *console_np = NULL;
    struct resource     res;
    u32                 dts_value        = 0;
    char                console_name[16] = {0};
    int                 idx              = co->index;
    int                 max_port         = of_alias_get_highest_id("serial") + 1;
    struct uart_driver *drv              = (struct uart_driver *)co->data;
    struct uart_state * state;

    for (state = drv->state; state; state++)
    {
        if (state->uart_port->line == idx)
        {
            sgs_uart_console = (struct sgs_uart *)state->uart_port->private_data;
            return 0;
        }
    }

    sgs_uart_console = kzalloc(sizeof(struct sgs_uart), GFP_KERNEL);

    if (!sgs_uart_console)
        return -ENOMEM;

    if ((0 > idx) || (max_port <= idx))
        return -ENODEV;

    if ((sprintf(console_name, "serial%d", idx)) < 0)
        uart_err("sprintf fail:console_name\n");

    console_np = of_find_node_by_path(console_name);

    if (!console_np)
    {
        console_np = of_find_node_by_path("console");
        idx        = 0;
    }

    if (!console_np)
        return -ENODEV;

    sgs_uart_console->clk = of_clk_get(console_np, 0);
    if (IS_ERR(sgs_uart_console->clk))
    {
        return -EINVAL;
    }

    // enable clk in probe, because if UART no clk, it can not be accessed.
    clk_prepare_enable(sgs_uart_console->clk);
    sgs_uart_console->port.uartclk = clk_get_rate(sgs_uart_console->clk);

    if (!of_property_read_u32(console_np, "digmux", &dts_value))
    {
        sgs_uart_console->hal.digmux = (u8)(dts_value & 0xFF);
    }
    else
    {
        sgs_uart_console->hal.digmux = 0x0;
    }

#ifdef CONFIG_SGS_URDMA_TXFIFO
    if (!of_property_read_u32(console_np, "dma", &dts_value))
    {
        BUG_ON(of_address_to_resource(console_np, 1, &res));
        sgs_uart_console->hal.urdma_base = (unsigned long)res.start;
    }
    sgs_uart_console->hal.urdma_txfifo_en = 1;
#endif

    BUG_ON(of_address_to_resource(console_np, 0, &res));

    sgs_uart_console->hal.uart_base     = (unsigned long)res.start;
    sgs_uart_console->urdma_en          = 0;
    sgs_uart_console->port.type         = PORT_8250;
    sgs_uart_console->port.ops          = &sgs_uart_ops;
    sgs_uart_console->port.regshift     = 0;
    sgs_uart_console->port.fifosize     = 32; // HW FIFO is 32Bytes
    sgs_uart_console->port.cons         = co;
    sgs_uart_console->port.line         = idx;
    sgs_uart_console->port.private_data = (void *)sgs_uart_console;
    sgs_uart_console->tx_silent         = console_disable ? 1 : 0;
    sgs_uart_console->rx_silent         = console_disable ? 1 : 0;

    sgs_uart_console->hal.rx_pin        = UART_INVALID_PAD;
    sgs_uart_console->hal.break_ctl_pad = UART_INVALID_PAD;
    sgs_uart_console->hal.padmux        = PINMUX_FOR_UNKNOWN_MODE;

    sgs_uart_cons.index = sgs_uart_console->port.line;

    hal_uart_set_digmux(&sgs_uart_console->hal, 1);

#ifndef CONFIG_SGS_URDMA_TXFIFO
    if (0 != register_reboot_notifier(&sgs_uart_reboot_notifier))
    {
        return -EINVAL;
    }

    if (0 != register_restart_handler(&sgs_uart_restart_notifier))
    {
        return -EINVAL;
    }
#endif

    return 0;
}

static void sgs_uart_console_putchar(struct uart_port *p, s32 ch)
{
    unsigned char    c        = (unsigned char)(ch & 0xFF);
    struct sgs_uart *sgs_uart = (struct sgs_uart *)(p->private_data);

    static bool      stuck;
    int              retries  = stuck ? 1 : 10000;

    if (sgs_uart_console->tx_silent)
        return;

    while (1 != hal_uart_write(&sgs_uart->hal, &c, 1))
    {
        if (!--retries)
        {
            stuck = true;
            return;
        }
        udelay(10);
    }
    stuck = false;
}

static void sgs_uart_console_write(struct console *co, const char *str, u32 count)
{
    struct uart_port *p;
    unsigned long     flags;
    int               locked = 1;
    unsigned int      step_count;

    p = &sgs_uart_console->port;
    // shorten the time of interrupt closed by console log need verify
    while (count)
    {
        if (count < 16)
        {
            step_count = count;
            count      = 0;
        }
        else
        {
            step_count = 16;
            count -= 16;
        }

        if (p->sysrq)
            locked = 0;
        else if (oops_in_progress)
            locked = spin_trylock_irqsave(&p->lock, flags);
        else
            spin_lock_irqsave(&p->lock, flags);

        uart_console_write(p, str, step_count, sgs_uart_console_putchar);

        if (locked)
            spin_unlock_irqrestore(&p->lock, flags);
        str += step_count;
    }

    return;
}

static s32 sgs_uart_console_setup(struct console *co, char *options)
{
    /* Define Local Variables */
    s32 baud   = 115200;
    s32 bits   = 8;
    s32 parity = 'n';
    s32 flow   = 'n';

    if (!options)
    {
        options = "115200n8r"; /* Set default baudrate for console*/
    }

    /* parsing the command line arguments */
    uart_parse_options(options, &baud, &parity, &bits, &flow);
    sgs_uart_console_prepare(co);

    return uart_set_options(&sgs_uart_console->port, co, baud, parity, bits, flow);
}

/* Serial Console Structure Definition */
static struct console sgs_uart_cons = {
    .name   = "ttyS",
    .write  = sgs_uart_console_write,
    .setup  = sgs_uart_console_setup,
    .flags  = CON_PRINTBUFFER,
    .device = uart_console_device,
    .data   = &sgs_uart_driver,
    .index  = -1,
};

static int __init sgs_uart_setup(char *s)
{
    if (!strncmp(s, "off", 3))
        console_disable = 1;

    return 1;
}

__setup("uart=", sgs_uart_setup);

// Only compiling as build-in ko register early console
#ifndef MODULE
static int __init sgs_early_console_init(void)
{
    register_console(&sgs_uart_cons);
    return 0;
}

console_initcall(sgs_early_console_init);
#endif

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Sgs uart driver");
MODULE_AUTHOR("SGS");
MODULE_ALIAS("platform:sgs_kdrv_uart");
