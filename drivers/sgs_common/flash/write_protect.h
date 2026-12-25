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

#ifndef _WP_TABLE_H_
#define _WP_TABLE_H_
#define SPI_FLASH_WPT_MAGIC_SIZE 4
#define SPI_FLASH_WPT_HDER_SIZE  16

typedef struct
{
    u32 magic;
    u32 crc32;
    u8  id[4];
    u16 table_len;
    u8  reserved[2];
} spinand_wp_table_header;

typedef struct
{
    u32 start_addr;
    u32 end_addr;
    u8  BPs_enable;
    u8  TB_enable;
    u8  CMP_enable;
    u8  reserved[5];
} spinand_wp_table_t;

typedef struct
{
    u32 magic;
    u32 crc32;
    u8  id[4];
    u16 table_len;
    u8  reserved[2];
} spinor_wp_table_header;

typedef struct
{
    u32 start_addr;
    u32 end_addr;
    u8  BPs_enable;
    u8  TB_enable;
    u8  CMP_enable;
    u8  SEC_enable;
    u32 reserved;
} spinor_wp_table_t;

u8 sgs_spinand_get_protect_table(void *handle, u8 *buff);
u8 sgs_spinor_get_protect_table(void *handle, u8 *buff);
#endif /* _WP_TABLE_H_ */
