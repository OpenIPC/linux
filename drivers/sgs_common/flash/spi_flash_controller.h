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

#ifndef _SPI_FLASH_CONTROLLER_H_
#define _SPI_FLASH_CONTROLLER_H_

typedef enum
{
    SPIFLASH_COMMAND_WRITE_STATUS,
    SPIFLASH_COMMAND_READ_STATUS,
    SPIFLASH_COMMAND_CHECK_STATUS,
    SPIFLASH_COMMAND_PROGRAM,
    SPIFLASH_COMMAND_READ,
    SPIFLASH_COMMAND_READ_TO_SZDEC
} spiflash_command;

struct spiflash_msg_cmd
{
    u8  cmd;
    u32 address;
    u8  addr_bytes;
    u8  dummy;
    u16 data_bytes;
    u16 value;
};

struct spiflash_msg
{
    u8                      bdma_en;
    u8                      polling_mode;
    u8                      cs_select;
    u8 *                    buffer;
    u32                     size;
    u32                     timeout;
    spiflash_command        command;
    struct spiflash_msg_cmd cmd;
};

struct spiflash_config
{
    u8  cmd;
    u8  rate;
    u8  have_phase;
    u8  phase;
    u8  cs_select;
    u32 dma_size;
};

struct spiflash_control
{
    u8 engine;
    u8 cs_num;
    u8 boot_storage;
    s8 (*transfer)(struct spiflash_control *, struct spiflash_msg *);
    s8 (*setup)(struct spiflash_control *, struct spiflash_config *);
    void (*hw_wait_done)(struct spiflash_control *);
    void *priv;
};

u8 spiflash_get_boot_storage_master(void);
u8 spiflash_get_master(u8 bus);
s8 spiflash_transfer(u8 id, struct spiflash_msg *msg);
s8 spiflash_setup(u8 id, struct spiflash_config *config);

void                     spiflash_hw_wait_done(u8 id);
void                     spiflash_register_master(struct spiflash_control *flash_ctrl);
void                     spiflash_unregister_master(struct spiflash_control *flash_ctrl);
struct spiflash_control *spiflash_get_ctrl(u8 bus);

#endif /* _SPI_FLASH_CONTROLLER_H_ */
