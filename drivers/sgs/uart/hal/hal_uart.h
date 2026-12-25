/*
 * hal_uart.h- Sgs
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

#ifndef __HAL_UART_H__
#define __HAL_UART_H__

#include <ms_platform.h>
#include <asm/pgtable.h>
#include <cam_os_wrapper.h>
#include <drv_gpio.h>
#include <registers.h>

typedef signed char        s8;
typedef unsigned char      u8;
typedef signed short       s16;
typedef unsigned short     u16;
typedef signed int         s32;
typedef unsigned int       u32;
typedef signed long long   s64;
typedef unsigned long long u64;

/* ===== os diff ======= */
#define HAL_UART_IMPL_USDELAY(x) CamOsUsDelay(x)
#define UART_INVALID_PAD         0xFF

enum hal_uart_irq_type
{
    HAL_UART_IRQ_UNKNOWN            = 0x00000000,
    HAL_UART_IRQ_RX                 = 0x00000001,
    HAL_UART_IRQ_TX                 = 0x00000002,
    HAL_UART_IRQ_MODEM              = 0x00000004,
    HAL_UART_IRQ_BUSY               = 0x00000008,
    HAL_UART_IRQ_NO_INT             = 0x00000010,
    HAL_UART_IRQ                    = 0x000000FF,
    HAL_UART_IRQ_URDMA_RX           = 0x00000100,
    HAL_UART_IRQ_URDMA_TX           = 0x00000200,
    HAL_UART_IRQ_URDMA_RX_TIMEOUT   = 0x00000400,
    HAL_UART_IRQ_URDMA_RX_THRESHOLD = 0x00000800,
    HAL_UART_IRQ_URDMA              = 0x0000FF00,
    HAL_UART_IRQ_TX_EMPTY_INT       = 0x00010000,
    HAL_UART_IRQ_TX_EMPTY           = 0x00FF0000,
};

enum hal_uart_status
{
    HAL_UART_FIFO_RX_READY       = 0x00000001,
    HAL_UART_FIFO_RX_OE          = 0x00000002,
    HAL_UART_FIFO_RX_PE          = 0x00000004,
    HAL_UART_FIFO_RX_FE          = 0x00000008,
    HAL_UART_FIFO_BI             = 0x00000010,
    HAL_UART_FIFO_RX_ERROR       = 0x00000020,
    HAL_UART_FIFO_TX_SHIFT_EMPTY = 0x00000040,
    HAL_UART_FIFO_TX_NOT_FULL    = 0x00000080,
    HAL_UART_FIFO_TX_EMPTY       = 0x00000100,
    HAL_UART_FIFO_RX_NOT_EMPTY   = 0x00000200,
    HAL_UART_FIFO_RX_FULL        = 0x00000400,
    HAL_UART_URDMA_TX_EMPTY      = 0x00000800,
};

enum hal_uart_err
{
    HAL_UART_ERR_SUCCESS = 0x00,
    HAL_UART_ERR_TIMEOUT,
    HAL_UART_ERR_FAILURE,
    HAL_UART_ERR_MCTRL
};

struct uart_hal
{
    /* software flag */
    u8 urdma_en;
    u8 tx_int_en;
#ifdef CONFIG_SGS_URDMA_TXFIFO
    u8 urdma_txfifo_en;
#endif
#ifdef CONFIG_SGS_UART_TX_EMPTY_INTERRUPT
    volatile u8 tx_empty;
    volatile u8 tx_empty_int_en;
#endif

    /* gpio disable rx */
    u8 rx_pin;

    /* break ctl, used only by urdma mode */
    u8  break_ctl_pad;
    u32 padmux;

    /* hardware configuration */
    u8  digmux;
    u8  char_bits;
    u8  stop_bits;
    u8  parity_en;
    u8  even_parity_sel;
    u8  rtscts_en;
    u8  tx_fifo_level;
    u8  rx_fifo_level;
    u16 divisor;
    u16 select;
    u32 baudrate;
    u32 rx_glhrm_num;
    u32 src_clk_rate;

    /* urdma */
    u16 tx_first;
    u16 rx_sw_rptr;
    u16 rx_buf_wptr;
    u16 rx_buf_rptr;
    u64 rx_urdma_base;
    u64 tx_urdma_base;
    u32 rx_urdma_size;
    u32 tx_urdma_size;
    u8  rx_timeout;
    u8 *rx_buf;
    u8 *tx_backup_buf;
    u8 *tx_buf;

    /* register bank */
    unsigned long uart_base;
    unsigned long urdma_base;
};

void hal_uart_set_digmux(struct uart_hal *hal, u8 enable);
void hal_uart_init(struct uart_hal *hal);
void hal_uart_deinit(struct uart_hal *hal);
void hal_uart_config(struct uart_hal *hal);
void hal_uart_break(struct uart_hal *hal, u8 ctl);
void hal_uart_tx_flush(struct uart_hal *hal);
void hal_uart_irq_enable(struct uart_hal *hal, enum hal_uart_irq_type type, u8 enable);
u32  hal_uart_get_irq_type(struct uart_hal *hal, enum hal_uart_irq_type type);
u32  hal_uart_get_status(struct uart_hal *hal);
u32  hal_uart_write(struct uart_hal *hal, u8 *buf, u32 size);
u32  hal_uart_read(struct uart_hal *hal, u8 *buf, u32 size);

#endif /* __HAL_UART_H__ */
