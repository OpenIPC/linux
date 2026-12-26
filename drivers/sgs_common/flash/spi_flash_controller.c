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

#include <drv_flash_os_impl.h>
#include <spi_flash_controller.h>

#define SPIFLASH_CTRL_MAX_CNT 16

static struct spiflash_control *ctrl_list[SPIFLASH_CTRL_MAX_CNT] = {0};

u8 spiflash_get_boot_storage_master(void)
{
    u8 id = 0;

    while ((id < SPIFLASH_CTRL_MAX_CNT) && ctrl_list[id])
    {
        if (ctrl_list[id]->boot_storage)
        {
            break;
        }

        id++;
    }

    if ((id >= SPIFLASH_CTRL_MAX_CNT) || !ctrl_list[id])
    {
        return 0xFF;
    }

    return id;
}

u8 spiflash_get_master(u8 bus)
{
    u8 id = 0;

    while ((id < SPIFLASH_CTRL_MAX_CNT) && ctrl_list[id])
    {
        if (ctrl_list[id]->engine == bus)
        {
            break;
        }

        id++;
    }

    if ((id >= SPIFLASH_CTRL_MAX_CNT) || !ctrl_list[id])
    {
        return 0xFF;
    }

    return id;
}

s8 spiflash_transfer(u8 id, struct spiflash_msg *msg)
{
    if (id >= SPIFLASH_CTRL_MAX_CNT)
    {
        return -1;
    }

    return ctrl_list[id]->transfer(ctrl_list[id], msg);
}

s8 spiflash_setup(u8 id, struct spiflash_config *config)
{
    if (id >= SPIFLASH_CTRL_MAX_CNT)
    {
        return -1;
    }

    return ctrl_list[id]->setup(ctrl_list[id], config);
}

void spiflash_hw_wait_done(u8 id)
{
    if (id >= SPIFLASH_CTRL_MAX_CNT)
        return;

    ctrl_list[id]->hw_wait_done(ctrl_list[id]);
}

void spiflash_register_master(struct spiflash_control *flash_ctrl)
{
    u8 id = 0;

    while ((id < SPIFLASH_CTRL_MAX_CNT) && ctrl_list[id])
    {
        id++;
    }

    if (id >= SPIFLASH_CTRL_MAX_CNT)
    {
        return;
    }

    ctrl_list[id] = flash_ctrl;
}

void spiflash_unregister_master(struct spiflash_control *flash_ctrl)
{
    u8 id = 0;

    while ((id < SPIFLASH_CTRL_MAX_CNT) && (ctrl_list[id] != flash_ctrl))
    {
        id++;
    }

    if (id >= SPIFLASH_CTRL_MAX_CNT)
    {
        return;
    }

    ctrl_list[id] = NULL;
}

struct spiflash_control *spiflash_get_ctrl(u8 bus)
{
    u8 id = 0;

    while ((id < SPIFLASH_CTRL_MAX_CNT) && ctrl_list[id])
    {
        if (ctrl_list[id]->engine == bus)
        {
            break;
        }

        id++;
    }

    if ((id >= SPIFLASH_CTRL_MAX_CNT) || !ctrl_list[id])
    {
        return NULL;
    }

    return ctrl_list[id];
}

EXPORT_SYMBOL_GPL(spiflash_get_master);
EXPORT_SYMBOL_GPL(spiflash_hw_wait_done);
EXPORT_SYMBOL_GPL(spiflash_get_ctrl);
EXPORT_SYMBOL_GPL(spiflash_transfer);
EXPORT_SYMBOL_GPL(spiflash_setup);
EXPORT_SYMBOL_GPL(spiflash_get_boot_storage_master);
EXPORT_SYMBOL_GPL(spiflash_register_master);
EXPORT_SYMBOL_GPL(spiflash_unregister_master);
