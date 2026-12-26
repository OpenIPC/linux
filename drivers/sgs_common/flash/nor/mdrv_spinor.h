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

#ifndef _MDRV_SPINOR_H_
#define _MDRV_SPINOR_H_

#include <spi_flash_controller.h>
#include <write_protect.h>
#include <cis.h>

// please refer to the serial flash datasheet
#define SPI_NOR_CMD_READ     (0x03)
#define SPI_NOR_CMD_FASTREAD (0x0B)
#define SPI_NOR_CMD_RDID     (0x9F)
#define SPI_NOR_CMD_WREN     (0x06)
#define SPI_NOR_CMD_WRDIS    (0x04)
#define SPI_NOR_CMD_SE       (0x20)
#define SPI_NOR_CMD_32BE     (0x52)
#define SPI_NOR_CMD_64BE     (0xD8)
#define SPI_NOR_CMD_CE       (0xC7)

#define SPI_NOR_CMD_PP    (0x02)
#define SPI_NOR_CMD_QP    (0x32)
#define SPI_NOR_CMD_4PP   (0x38)
#define SPI_NOR_CMD_QR_6B (0x6B)
#define SPI_NOR_CMD_QR_EB (0xEB)

#define SPI_NOR_CMD_RDSR  (0x05)
#define SPI_NOR_CMD_RDSR2 (0x35)
#define SPI_NOR_CMD_RDSR3 (0x15)
#define SPI_NOR_CMD_WRSR  (0x01)
#define SPI_NOR_CMD_WRSR2 (0x31)
#define SPI_NOR_CMD_WRSR3 (0x11)

// support for 256Mb up MIX flash
#define SPI_NOR_CMD_RDEAR    (0xC8)
#define SPI_NOR_CMD_WREAR    (0xC5)
#define SPI_NOR_CMD_RESET    (0X99)
#define SPI_NOR_CMD_EN_RESET (0X66)

#define SPI_NOR_CMD_RDSFDP     (0x5A)
#define SPI_NOR_CMD_GBULK      (0x98)
#define SPI_NOR_CMD_EXIT_4BYTE (0xE9)

#define SPI_NOR_READ_DUMMY         0x08
#define SPI_NOR_DEFAULT_ERASE_SIZE (4 << 10)
#define SPI_NOR_BUSY               (0x01)
#define SPI_NOR_WEL                (0x02)
#define SPI_NOR_16MB               (1 << 24)
#define SPI_NOR_16MB_MASK          ((1 << 24) - 1)

#define SPI_NOR_ERASE_SIZE_4K  SPI_NOR_CMD_SE
#define SPI_NOR_ERASE_SIZE_32K SPI_NOR_CMD_32BE
#define SPI_NOR_ERASE_SIZE_64K SPI_NOR_CMD_64BE

typedef enum spinor_error_num
{
    ERR_SPINOR_SUCCESS = 0x00,
    ERR_SPINOR_RESET_FAIL,
    ERR_SPINOR_CHECK_FAIL,
    ERR_SPINOR_E_FAIL,
    ERR_SPINOR_P_FAIL,
    ERR_SPINOR_INVALID,
    ERR_SPINOR_TIMEOUT,
    ERR_SPINOR_DEVICE_FAILURE,
    ERR_SPINOR_BDMA_FAILURE,
} spinor_flash_errno;

typedef enum spinor_lock_status
{
    ERR_SPINOR_UNLOKED,
    ERR_SPINOR_LOCKED,
} spinor_flash_lockno;

typedef struct
{
    u32 page_size;
    u32 sector_size;
    u32 block_size;
    u32 capacity;
} flash_nor_info_t;

struct spinor_order
{
    u8  read_data;
    u8  address_byte;
    u8  dummy;
    u8  page_program;
    u32 time_wait;
};

struct spinor_handle
{
    u8 ctrl_id;
    u8 bdma_to_xzdec_en;
    u8 ext_addr;
#ifdef CONFIG_SGS_WRITE_PROTECT
    u8                 spinor_wp_tbl;
    spinor_wp_table_t *spinor_wp_table;
#endif
    spinor_nri_t *      nri;
    struct spinor_order order;
    struct spiflash_msg msg;
};

int  mdrv_spinor_set_bank(void *priv, u8 bank);
int  mdrv_spinor_get_bank(void *priv);
u32  mdrv_spinor_erase_size(struct spinor_handle *handle);
void mdrv_spinor_info(struct spinor_handle *handle, flash_nor_info_t *pst_flash_nor_info);
u8   mdrv_spinor_check_busy(struct spinor_handle *handle);
u8   mdrv_spinor_hw_wait_done(struct spinor_handle *handle);
void mdrv_spinor_set_polling_mode(struct spinor_handle *handle, u8 mode);
void mdrv_spinor_setup_by_default(struct spinor_handle *handle);

u8  mdrv_spinor_write_protect_select_enable(struct spinor_handle *handle, u8 enabled);
int mdrv_spinor_lock(struct spinor_handle *handle, u32 ofs, u32 len);
int mdrv_spinor_unlock(struct spinor_handle *handle, u32 ofs, u32 len);
int mdrv_spinor_is_locked(struct spinor_handle *handle, u32 ofs, u32 len);
int mdrv_spinor_get_current_wp_area(struct spinor_handle *handle, u32 *start_addr, u32 *end_addr);
int mdrv_spinor_unlock_all(struct spinor_handle *handle);
int mdrv_spinor_prelock(struct spinor_handle *handle);

u8 mdrv_spinor_setup_by_nri(struct spinor_handle *handle);
u8 mdrv_spinor_generic_nri(struct spinor_handle *handle);
u8 mdrv_spinor_hardware_init(struct spinor_handle *handle);

u8 mdrv_spinor_reset(struct spinor_handle *handle);
u8 mdrv_spinor_is_nri_match(struct spinor_handle *handle, spinor_info_t *spinor_info);
u8 mdrv_spinor_unlock_whole_flash(struct spinor_handle *handle);

u8 mdrv_spinor_read(struct spinor_handle *handle, u32 address, u8 *data, u32 size);
u8 mdrv_spinor_program(struct spinor_handle *handle, u32 address, u8 *data, u32 size);
u8 mdrv_spinor_erase(struct spinor_handle *handle, u32 address, u32 size);
u8 mdrv_spinor_read_to_xzdec(struct spinor_handle *handle, u32 u32_address, u8 *pu8_data, u32 u32_size);

u8 mdrv_spinor_get_reg_status(struct spinor_handle *handle, flash_cmd_set_t *pst_config);

#endif /* _MDRV_SPINOR_H_ */
