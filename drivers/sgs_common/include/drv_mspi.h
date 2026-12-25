/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
 *
 */

#ifndef _DRV_MSPI_H_
#define _DRV_MSPI_H_

typedef struct
{
    u8 *tx_buf;
    u8 *rx_buf;

    u32 len;
    u32 speed_hz;

    u16 delay_usecs;
    u8  bits_per_word;
    u8  cs_change;
    u8  tx_nbits;
    u8  rx_nbits;
    u16 pad;
} mspi_tfr;

typedef struct
{
    u32   nr;
    void *data;
} mspi_handle;

typedef struct
{
    u8  bus_num;
    u8  chip_select;
    u32 mode;
    u8  bits_per_word;
    u32 max_speed_hz;
} mspidev_cfg;

#ifdef CAM_OS_RTK
#define MSPI_SETUP_CPHA      0x01    /* clock phase */
#define MSPI_SETUP_CPOL      0x02    /* clock polarity */
#define MSPI_SETUP_MODE0     (0 | 0) /* (original MicroWire) */
#define MSPI_SETUP_MODE1     (0 | MSPI_SETUP_CPHA)
#define MSPI_SETUP_MODE2     (MSPI_SETUP_CPOL | 0)
#define MSPI_SETUP_MODE3     (MSPI_SETUP_CPOL | MSPI_SETUP_CPHA)
#define MSPI_SETUP_CS_HIGH   0x04   /* chipselect active high? */
#define MSPI_SETUP_LSB       0x08   /* per-word bits-on-wire */
#define MSPI_SETUP_3WIRE     0x10   /* SI/SO signals shared */
#define MSPI_SETUP_LOOP      0x20   /* loopback mode */
#define MSPI_SETUP_NO_CS     0x40   /* 1 dev/bus, no chipselect */
#define MSPI_SETUP_READY     0x80   /* slave pulls low to pause */
#define MSPI_SETUP_TX_DUAL   0x100  /* transmit with 2 wires */
#define MSPI_SETUP_TX_QUAD   0x200  /* transmit with 4 wires */
#define MSPI_SETUP_RX_DUAL   0x400  /* receive with 2 wires */
#define MSPI_SETUP_RX_QUAD   0x800  /* receive with 4 wires */
#define MSPI_SETUP_CS_WORD   0x1000 /* toggle cs after each word */
#define MSPI_SETUP_TX_OCTAL  0x2000 /* transmit with 8 wires */
#define MSPI_SETUP_RX_OCTAL  0x4000 /* receive with 8 wires */
#define MSPI_SETUP_3WIRE_HIZ 0x8000 /* high impedance turnaround */
#endif

int drv_mspi_open(mspi_handle *handle, u32 nr);
int drv_mspi_rel(mspi_handle *handle);
int drv_mspi_set(mspi_handle *handle, mspidev_cfg *cfg);
int drv_mspi_write(mspi_handle *handle, u8 *buf, u32 count);
int drv_mspi_read(mspi_handle *handle, u8 *buf, u32 count);
int drv_mspi_transfer(mspi_handle *handle, mspi_tfr *xfer, u32 n_xfers);

#endif
