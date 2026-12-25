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
#include <cis.h>
#include <spi_flash_controller.h>
#include <mdrv_spinor.h>

#ifndef CONFIG_OPENIPC_FLASH_WIDTH
#define CONFIG_OPENIPC_FLASH_WIDTH 1
#endif

static u8 drv_spinor_complete_check_status(struct spinor_handle *handle, u8 cmd, u8 oip_mask, u8 *pstatus, u8 size,
                                           u32 timeout)
{
    handle->msg.buffer         = pstatus;
    handle->msg.size           = size;
    handle->msg.command        = SPIFLASH_COMMAND_CHECK_STATUS;
    handle->msg.cmd.cmd        = cmd;
    handle->msg.cmd.address    = 0;
    handle->msg.cmd.addr_bytes = 0;
    handle->msg.cmd.dummy      = 0;
    handle->msg.cmd.data_bytes = 1;
    handle->msg.cmd.value      = oip_mask;
    handle->msg.timeout        = timeout;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_complete_read_status(struct spinor_handle *handle, u8 cmd, u8 *pstatus, u8 size)
{
    handle->msg.buffer         = pstatus;
    handle->msg.size           = size;
    handle->msg.command        = SPIFLASH_COMMAND_READ_STATUS;
    handle->msg.cmd.cmd        = cmd;
    handle->msg.cmd.address    = 0;
    handle->msg.cmd.addr_bytes = 0;
    handle->msg.cmd.dummy      = 0;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_complete_write_status(struct spinor_handle *handle, u8 cmd, u8 *pstatus, u8 size)
{
    handle->msg.buffer         = pstatus;
    handle->msg.size           = size;
    handle->msg.command        = SPIFLASH_COMMAND_WRITE_STATUS;
    handle->msg.cmd.cmd        = cmd;
    handle->msg.cmd.address    = 0;
    handle->msg.cmd.addr_bytes = 0;
    handle->msg.cmd.dummy      = 0;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_complete_program_page(struct spinor_handle *handle, u8 cmd, u32 address, u8 *data, u32 size)
{
    handle->msg.buffer         = data;
    handle->msg.size           = size;
    handle->msg.command        = SPIFLASH_COMMAND_PROGRAM;
    handle->msg.cmd.cmd        = cmd;
    handle->msg.cmd.address    = address;
    handle->msg.cmd.addr_bytes = handle->order.address_byte;
    handle->msg.cmd.dummy      = 0;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_complete_read(struct spinor_handle *handle, u32 address, u8 *data, u32 size)
{
    handle->msg.buffer         = data;
    handle->msg.size           = size;
    handle->msg.command        = handle->bdma_to_xzdec_en ? SPIFLASH_COMMAND_READ_TO_SZDEC : SPIFLASH_COMMAND_READ;
    handle->msg.cmd.cmd        = handle->order.read_data;
    handle->msg.cmd.address    = address;
    handle->msg.cmd.addr_bytes = handle->order.address_byte;
    handle->msg.cmd.dummy      = handle->order.dummy;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_complete_erase(struct spinor_handle *handle, u8 command, u32 address)
{
    handle->msg.size           = 0;
    handle->msg.command        = SPIFLASH_COMMAND_WRITE_STATUS;
    handle->msg.cmd.cmd        = command;
    handle->msg.cmd.address    = address;
    handle->msg.cmd.addr_bytes = handle->order.address_byte;
    handle->msg.cmd.dummy      = 0;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

#ifdef CONFIG_SGS_WRITE_PROTECT
static u8 drv_spinor_complete_select_ops(struct spinor_handle *handle, u8 command, u32 address, u8 addr_bytes,
                                         u8 *pstatus, u8 data_bytes)
{
    handle->msg.buffer         = pstatus;
    handle->msg.size           = data_bytes;
    handle->msg.command        = data_bytes ? SPIFLASH_COMMAND_READ_STATUS : SPIFLASH_COMMAND_WRITE_STATUS;
    handle->msg.cmd.cmd        = command;
    handle->msg.cmd.address    = address;
    handle->msg.cmd.addr_bytes = addr_bytes;
    handle->msg.cmd.dummy      = 0;

    if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}
#endif

static u8 drv_spinor_write_enable(struct spinor_handle *handle)
{
    return drv_spinor_complete_write_status(handle, SPI_NOR_CMD_WREN, NULL, 0);
}

static u8 drv_spinor_enable_reset(struct spinor_handle *handle)
{
    return drv_spinor_complete_write_status(handle, SPI_NOR_CMD_EN_RESET, NULL, 0);
}

static u8 drv_spinor_reset_device(struct spinor_handle *handle)
{
    return drv_spinor_complete_write_status(handle, SPI_NOR_CMD_RESET, NULL, 0);
}

static u8 drv_spinor_use_ext(struct spinor_handle *handle, u8 ext)
{
    u8 u8_retry = 5;
    u8 u8_rcmd;

    do
    {
        if (ERR_SPINOR_SUCCESS != drv_spinor_write_enable(handle))
        {
            break;
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_complete_write_status(handle, SPI_NOR_CMD_WREAR, &ext, 1))
        {
            break;
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDEAR, &u8_rcmd, 1))
        {
            break;
        }

        if (ext == u8_rcmd)
        {
            return ERR_SPINOR_SUCCESS;
        }
    } while (u8_retry--);

    if (!u8_retry && (ext != 0xFF))
    {
        flash_impl_log_err("[FLASH] Set ext address register fail, retry 5\n");
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_read_id(struct spinor_handle *handle, u8 *ids, u8 bytes)
{
    return drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDID, ids, bytes);
}

static u8 drv_spinor_check_status(struct spinor_handle *handle)
{
    u8  status;
    u32 timeout = handle->order.time_wait >> 10;

    if (ERR_SPINOR_SUCCESS
        != drv_spinor_complete_check_status(handle, SPI_NOR_CMD_RDSR, SPI_NOR_BUSY, (u8 *)&status, 1, timeout))
    {
        flash_impl_log_err("[SPINOR] check status timeout!\n");
        return ERR_SPINOR_TIMEOUT;
    }

    if (status & SPI_NOR_BUSY)
    {
        flash_impl_log_err("[SPINOR] check status : %02x\n", status);
        flash_impl_log_err("[SPINOR] check status fail\n");
        return ERR_SPINOR_CHECK_FAIL;
    }

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_write_status(struct spinor_handle *handle, u8 cmd, u8 *pstatus, u8 size)
{
    if (ERR_SPINOR_SUCCESS != drv_spinor_write_enable(handle))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    if (ERR_SPINOR_SUCCESS != drv_spinor_complete_write_status(handle, cmd, pstatus, size))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return drv_spinor_check_status(handle);
}

static u8 drv_spinor_erase(struct spinor_handle *handle, u8 command, u32 address)
{
    u8 ext_addr = 0;

    do
    {
        if (handle->order.address_byte != 4)
        {
            ext_addr = (address < SPI_NOR_16MB) ? 0 : 1;

            if (ext_addr != handle->ext_addr)
            {
                if (ERR_SPINOR_SUCCESS != drv_spinor_use_ext(handle, ext_addr))
                {
                    handle->ext_addr = 0xFF;
                    break;
                }

                handle->ext_addr = ext_addr;
            }
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_write_enable(handle)
            || ERR_SPINOR_SUCCESS != drv_spinor_complete_erase(handle, command, address))
        {
            break;
        }

        return drv_spinor_check_status(handle);
    } while (0);

    return ERR_SPINOR_DEVICE_FAILURE;
}

static void drv_spinor_switch_config(struct spinor_handle *handle, flash_cmd_set_t *cmt, u8 enabled)
{
    u8  fn;
    u8  status = 0;
    u8  status_bytes;
    u8  read_reg_cmd[] = {SPI_NOR_CMD_RDSR, SPI_NOR_CMD_RDSR2, SPI_NOR_CMD_RDSR3};
    u32 u32_status;

    u32_status   = 0;
    status_bytes = 0;
    for (fn = 0; sizeof(read_reg_cmd) / sizeof(u8) > fn && cmt->data_bytes > status_bytes; fn++)
    {
        if (0x01 & (cmt->address >> fn))
        {
            if (ERR_SPINOR_SUCCESS != drv_spinor_complete_read_status(handle, read_reg_cmd[fn], &status, 1))
            {
                flash_impl_log_err("[FLASH_ERR] Read status registers fail!\n");
            }
            u32_status |= (status << (status_bytes * 8));
            status_bytes++;
        }
    }

    if (enabled && !(u32_status & cmt->value))
    {
        u32_status |= cmt->value;
    }
    else if (!enabled && (u32_status & cmt->value))
    {
        u32_status &= ~cmt->value;
    }
    else
    {
        return;
    }

    if (ERR_SPINOR_SUCCESS != drv_spinor_write_status(handle, cmt->command, (u8 *)&u32_status, cmt->data_bytes))
    {
        flash_impl_log_err("[FLASH_ERR] drv_spinor_write_status fail!\n");
    }
}

static void drv_spinor_show_protect_status(struct spinor_handle *handle, spinor_info_t *spinor_info)
{
    u8 status_name_index;

    u32 status_size;
    u32 status;

    spinor_info_t *          pspinor_info;
    spinor_protect_status_t *protect_status;
    flash_cmd_set_t *        cmt;

    const char *pastatus_name[] = {"[SPINOR] complement = 0x", "[SPINOR] top/buttom = 0x", "[SPINOR] blocks = 0x",
                                   "[SPINOR] SRP0 = 0x", "[SPINOR] SRP1 = 0x"};

    pspinor_info   = spinor_info;
    protect_status = &pspinor_info->r_protect_status;

    status_size       = sizeof(spinor_protect_status_t);
    cmt               = (flash_cmd_set_t *)&protect_status->block_status.complement;
    status_name_index = 0;

    while (0 != status_size)
    {
        if (0 < cmt->data_bytes)
        {
            status = 0;

            if (ERR_SPINOR_SUCCESS
                != drv_spinor_complete_read_status(handle, cmt->command, (u8 *)&status, cmt->data_bytes))
            {
                flash_impl_log_err("[FLASH_ERR] drv_spinor_complete_read_status fail!\n");
            }
            flash_impl_log_info("%s%x\n", pastatus_name[status_name_index], status & cmt->value);
        }

        cmt++;
        status_size -= sizeof(flash_cmd_set_t);
        status_name_index++;
    }
}

static u8 drv_spinor_block_is_64k(spinor_info_t *info)
{
    return info->blk_bytes_cnt == 0x10000 && info->sector_byte_cnt && !(info->blk_bytes_cnt % info->sector_byte_cnt);
}

u32 mdrv_spinor_erase_size(struct spinor_handle *handle)
{
    spinor_info_t *info;

    if (!handle->nri)
        return 0;

    info = &handle->nri->spinor_info;

    return drv_spinor_block_is_64k(info) ? info->blk_bytes_cnt : info->sector_byte_cnt;
}

void mdrv_spinor_info(struct spinor_handle *handle, flash_nor_info_t *pst_flash_nor_info)
{
    spinor_info_t *pspinor_info = NULL;

    if (!handle->nri)
    {
        return;
    }

    pspinor_info = &handle->nri->spinor_info;

    pst_flash_nor_info->page_size   = 0;
    pst_flash_nor_info->sector_size = 0;
    pst_flash_nor_info->block_size  = 0;
    pst_flash_nor_info->capacity    = 0;

    if (pspinor_info)
    {
        pst_flash_nor_info->page_size   = pspinor_info->page_byte_cnt;
        pst_flash_nor_info->sector_size = pspinor_info->sector_byte_cnt;
        pst_flash_nor_info->block_size  = pspinor_info->blk_bytes_cnt;
        pst_flash_nor_info->capacity    = pspinor_info->capacity;
    }
}

u8 mdrv_spinor_check_busy(struct spinor_handle *handle)
{
    return drv_spinor_check_status(handle);
}

u8 mdrv_spinor_hw_wait_done(struct spinor_handle *handle)
{
    if (!handle->nri)
        return ERR_SPINOR_INVALID;

    spiflash_hw_wait_done(handle->ctrl_id);

    drv_spinor_check_status(handle);

    return ERR_SPINOR_SUCCESS;
}

void mdrv_spinor_set_polling_mode(struct spinor_handle *handle, u8 mode)
{
    handle->msg.polling_mode = mode;
}

void mdrv_spinor_setup_by_default(struct spinor_handle *handle)
{
    handle->msg.bdma_en        = 1;
    handle->bdma_to_xzdec_en   = 0;
    handle->ext_addr           = 0xFF;
    handle->order.read_data    = SPI_NOR_CMD_FASTREAD;
    handle->order.address_byte = 3;
    handle->order.dummy        = 0x08;
    handle->order.page_program = SPI_NOR_CMD_PP;
    handle->order.time_wait    = 0x5000000;
    mdrv_spinor_set_polling_mode(handle, 0);
}

u8 mdrv_spinor_setup_by_nri(struct spinor_handle *handle)
{
    spinor_info_t *        info = NULL;
    struct spiflash_config config;

    if (!handle->nri)
    {
        return ERR_SPINOR_INVALID;
    }

    info = &handle->nri->spinor_info;

    handle->msg.bdma_en        = !(info->reserved[0] & 0x01);
    handle->bdma_to_xzdec_en   = 0;
    handle->ext_addr           = 0xFF;
    handle->order.read_data    = SPI_NOR_CMD_FASTREAD;
    handle->order.dummy        = SPI_NOR_READ_DUMMY;
    handle->order.address_byte = 3;
    handle->order.page_program = SPI_NOR_CMD_PP;
    handle->order.time_wait    = info->max_wait_time;
    mdrv_spinor_set_polling_mode(handle, 0);

    if (info->read_data.address_bytes != 4)
    {
#if CONFIG_OPENIPC_FLASH_WIDTH >= 4
        handle->order.read_data    = info->read_data.command;
        handle->order.dummy        = info->read_data.dummy;
        handle->order.page_program = info->program.command;
#elif CONFIG_OPENIPC_FLASH_WIDTH >= 2
        if (info->read_data.command == 0x3B || info->read_data.command == 0xBB
            || info->read_data.command == SPI_NOR_CMD_QR_6B || info->read_data.command == SPI_NOR_CMD_QR_EB)
            handle->order.read_data = 0x3B;
#endif
    }

    config.cmd        = handle->order.read_data;
    config.rate       = info->max_clk;
    config.have_phase = info->have_phase;
    config.phase      = info->phase;
    config.cs_select  = handle->msg.cs_select;
    spiflash_setup(handle->ctrl_id, &config);

    return ERR_SPINOR_SUCCESS;
}

static u8 drv_spinor_read_sfdp(struct spinor_handle *handle, u32 address, u8 *data, u32 size)
{
    u32 read_size;

    while (size)
    {
        read_size = size < 8 ? size : 8;

        handle->msg.buffer         = data;
        handle->msg.size           = read_size;
        handle->msg.command        = SPIFLASH_COMMAND_READ_STATUS;
        handle->msg.cmd.cmd        = SPI_NOR_CMD_RDSFDP;
        handle->msg.cmd.address    = address;
        handle->msg.cmd.addr_bytes = 3;
        handle->msg.cmd.dummy      = SPI_NOR_READ_DUMMY;

        if (0 != spiflash_transfer(handle->ctrl_id, &handle->msg))
            return ERR_SPINOR_DEVICE_FAILURE;

        address += read_size;
        data += read_size;
        size -= read_size;
    }

    return ERR_SPINOR_SUCCESS;
}

static u64 drv_spinor_sfdp_size(struct spinor_handle *handle)
{
    u8  hdr[8], ph[8], bfpt[8];
    u32 dw2, ptp;
    int i, n;

    if (ERR_SPINOR_SUCCESS != drv_spinor_read_sfdp(handle, 0, hdr, sizeof(hdr)))
        return 0;

    n = memcmp(hdr, "SFDP", 4) ? 0 : hdr[6] + 1;
    for (i = 0; i < n && i < 8; i++)
    {
        if (ERR_SPINOR_SUCCESS != drv_spinor_read_sfdp(handle, 8 + i * 8, ph, sizeof(ph)))
            break;
        if (ph[0] != 0x00 || ph[7] != 0xff || ph[3] < 2)
            continue;
        ptp = ph[4] | ph[5] << 8 | ph[6] << 16;
        if (ERR_SPINOR_SUCCESS != drv_spinor_read_sfdp(handle, ptp, bfpt, sizeof(bfpt)))
            break;
        dw2 = bfpt[4] | bfpt[5] << 8 | bfpt[6] << 16 | (u32)bfpt[7] << 24;
        if (!(dw2 & 0x80000000))
            return ((u64)dw2 + 1) >> 3;
        if ((dw2 & 0x7fffffff) < 64)
            return (1ULL << (dw2 & 0x7fffffff)) >> 3;
        break;
    }

    return 0;
}

u8 mdrv_spinor_generic_nri(struct spinor_handle *handle)
{
    spinor_info_t *info;
    const char *   how = "its SFDP";
    u8             id[3];
    u64            size;

    if (!handle->nri || ERR_SPINOR_SUCCESS != drv_spinor_read_id(handle, id, 3) || id[0] == 0x00 || id[0] == 0xff)
        return 0;

    size = drv_spinor_sfdp_size(handle);
    if (size < 0x100000 || size > 0x10000000 || (size & (size - 1)))
    {
        how  = "its JEDEC id";
        size = 0;
        if (id[2] >= 0x14 && id[2] <= 0x1c)
            size = 1ULL << id[2];
        else if (id[2] >= 0x20 && id[2] <= 0x22)
            size = 1ULL << (id[2] - 6);
    }
    if (!size)
    {
        flash_impl_log_err("[FLASH] JEDEC id %02x%02x%02x: no NRI, no SFDP and no size in the id\n", id[0], id[1], id[2]);
        return 0;
    }

    flash_impl_log_info("[FLASH] JEDEC id %02x%02x%02x has no NRI: %llu KiB from %s\n", id[0], id[1], id[2], size >> 10,
           how);

    memset(handle->nri, 0, sizeof(*handle->nri));
    info                    = &handle->nri->spinor_info;
    info->id_byte_cnt       = 3;
    memcpy(info->id, id, 3);
    info->page_byte_cnt     = 256;
    info->sector_byte_cnt   = 0x1000;
    info->blk_bytes_cnt     = 0x10000;
    info->capacity          = (u32)size;
    info->max_wait_time     = 4000000;
    info->read_data.command = SPI_NOR_CMD_FASTREAD;
    info->read_data.dummy   = SPI_NOR_READ_DUMMY;
    info->program.command   = SPI_NOR_CMD_PP;

    return 1;
}

#ifndef CONFIG_SGS_WRITE_PROTECT
static void drv_spinor_unlock(struct spinor_handle *handle)
{
    u8 id[3], sr[2], r = 0, wps = 0, mfr, dev, mask, xmc, sr2;

    if (ERR_SPINOR_SUCCESS != drv_spinor_read_id(handle, id, 3))
        return;
    mfr = id[0];
    dev = id[1];
    xmc = mfr == 0x20 && (dev == 0x40 || dev == 0x41 || dev == 0x50);
    sr2 = mfr == 0xef || mfr == 0xc8 || xmc || mfr == 0x5e || mfr == 0x68 || mfr == 0x85 || mfr == 0x0b || mfr == 0xa1
          || mfr == 0xe0 || mfr == 0xba || mfr == 0x54 || mfr == 0xd8 || mfr == 0xf8 || mfr == 0xe5;
    mask = sr2 && !(mfr == 0xc8 && dev == 0x40 && id[2] == 0x19) ? 0xfc : 0xbc;

    drv_spinor_write_status(handle, SPI_NOR_CMD_GBULK, NULL, 0);
    if ((mfr == 0xef || xmc) && ERR_SPINOR_SUCCESS == drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR3, &r, 1)
        && r != 0xff && (r & 0x04))
    {
        r &= ~0x04;
        drv_spinor_write_status(handle, SPI_NOR_CMD_WRSR3, &r, 1);
        if (ERR_SPINOR_SUCCESS == drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR3, &r, 1))
            wps = r & 0x04;
    }
    sr[1] = 0;
    if (ERR_SPINOR_SUCCESS != drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR, &sr[0], 1) || sr[0] == 0xff)
        return;
    if (sr2
        && (ERR_SPINOR_SUCCESS != drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR2, &sr[1], 1)
            || sr[1] == 0xff))
    {
        sr2   = 0;
        mask  = 0xbc;
        sr[1] = 0;
    }
    if ((sr[0] & mask) || (sr[1] & 0x41))
    {
        flash_impl_log_info("[FLASH] write protection (SR %02x %02x), clearing\n", sr[0], sr[1]);
        sr[0] &= ~mask;
        sr[1] &= ~0x41;
        drv_spinor_write_status(handle, SPI_NOR_CMD_WRSR, sr, sr2 ? 2 : 1);
        r = sr[1];
        drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR, &sr[0], 1);
        if (sr2)
            drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR2, &sr[1], 1);
        if (sr2 && (sr[0] & mask))
        {
            sr[0] &= ~mask;
            drv_spinor_write_status(handle, SPI_NOR_CMD_WRSR, sr, 1);
            drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR, &sr[0], 1);
            drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR2, &sr[1], 1);
        }
        if (sr[1] & 0x41)
        {
            drv_spinor_write_status(handle, SPI_NOR_CMD_WRSR2, &r, 1);
            drv_spinor_complete_read_status(handle, SPI_NOR_CMD_RDSR2, &sr[1], 1);
        }
    }
    if ((sr[0] & mask & 0x7c) || (sr[1] & 0x41) || wps)
        flash_impl_log_err("[FLASH] still write-protected (SR %02x %02x WPS %d): WP# held low?\n", sr[0], sr[1], !!wps);
}
#endif

u8 mdrv_spinor_hardware_init(struct spinor_handle *handle)
{
    spinor_info_t *    info             = NULL;
    spinor_quad_cfg_t *pst_quad_enabled = NULL;

    if (!handle->nri)
    {
        return ERR_SPINOR_INVALID;
    }

    info             = &handle->nri->spinor_info;
    pst_quad_enabled = &info->qe;

    mdrv_spinor_setup_by_nri(handle);

    flash_impl_log_info("[FLASH] Device id is 0x%02x 0x%02x 0x%02x\n", info->id[0], info->id[1], info->id[2]);
    flash_impl_log_info("[SPINOR] ReadData = 0x%x\n", handle->order.read_data);
    flash_impl_log_info("[SPINOR] Dummy = 0x%x\n", handle->order.dummy);
    flash_impl_log_info("[SPINOR] pageProgram = 0x%x\n", handle->order.page_program);
    if (handle->msg.bdma_en)
    {
        flash_impl_log_info("[FLASH] BDMA mode\n");
    }
    else
    {
        flash_impl_log_info("[FLASH] RIU mode\n");
    }

    if (info->read_data.address_bytes == 4)
        drv_spinor_complete_write_status(handle, SPI_NOR_CMD_EXIT_4BYTE, NULL, 0);

#ifndef CONFIG_SGS_WRITE_PROTECT
    mdrv_spinor_unlock_whole_flash(handle);
    drv_spinor_unlock(handle);
#endif

    if (CONFIG_OPENIPC_FLASH_WIDTH >= 4 && pst_quad_enabled->need_qe)
    {
        drv_spinor_switch_config(handle, &pst_quad_enabled->w_quad_enabled, 1);
    }

    drv_spinor_show_protect_status(handle, info);

    flash_impl_log_debug("[FLASH] End flash init.\r\n");
    return ERR_SPINOR_SUCCESS;
}

u8 mdrv_spinor_reset(struct spinor_handle *handle)
{
    if (ERR_SPINOR_SUCCESS != drv_spinor_enable_reset(handle))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    if (ERR_SPINOR_SUCCESS != drv_spinor_reset_device(handle))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    handle->ext_addr = 0;

    return drv_spinor_check_status(handle);
}

u8 mdrv_spinor_is_nri_match(struct spinor_handle *handle, spinor_info_t *info)
{
    u8 u8_id_matched = 0;
    u8 i;
    u8 device_id[16];

    if (ERR_SPINOR_SUCCESS != drv_spinor_read_id(handle, ((u8 *)&device_id), info->id_byte_cnt))
    {
        return 0;
    }

    if (0 < info->id_byte_cnt)
    {
        u8_id_matched = 1;
        for (i = 0; info->id_byte_cnt > i; i++)
        {
            if (device_id[i] != info->id[i])
            {
                flash_impl_log_info("[SPINOR] ID %02x %02x %02x\n", info->id[0], info->id[1], info->id[2]);
                u8_id_matched = 0;
                break;
            }
        }
    }

    return u8_id_matched;
}

u8 mdrv_spinor_unlock_whole_flash(struct spinor_handle *handle)
{
    spinor_info_t *          info                 = NULL;
    spinor_protect_status_t *pst_w_protect_status = NULL;
    flash_cmd_set_t *        pt_w_cmt             = NULL;
    flash_cmd_set_t *        pt_c_cmt             = NULL;

    if (!handle->nri)
    {
        return ERR_SPINOR_INVALID;
    }

    info                 = &handle->nri->spinor_info;
    pst_w_protect_status = &info->w_protect_status;
    pt_w_cmt             = &pst_w_protect_status->block_status.blocks;
    pt_c_cmt             = &pst_w_protect_status->block_status.complement;

    if (0 < pt_w_cmt->data_bytes)
    {
        drv_spinor_switch_config(handle, pt_w_cmt, 0);
    }

    if (0 < pt_c_cmt->data_bytes)
    {
        drv_spinor_switch_config(handle, pt_c_cmt, 0);
    }

    return ERR_SPINOR_SUCCESS;
}

u8 mdrv_spinor_read(struct spinor_handle *handle, u32 address, u8 *data, u32 size)
{
    u8  ext_addr = 0;
    u32 read_size;

    while (0 != size)
    {
        if (handle->order.address_byte != 4)
        {
            read_size = SPI_NOR_16MB - (address & SPI_NOR_16MB_MASK);

            if (size < read_size)
            {
                read_size = size;
            }

            ext_addr = (address < SPI_NOR_16MB) ? 0 : 1;

            if (ext_addr != handle->ext_addr)
            {
                if (ERR_SPINOR_SUCCESS != drv_spinor_use_ext(handle, ext_addr))
                {
                    handle->ext_addr = 0xFF;
                    break;
                }

                handle->ext_addr = ext_addr;
            }
        }
        else
        {
            read_size = size;
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_complete_read(handle, address, data, read_size))
        {
            break;
        }

        address += read_size;
        data += read_size;
        size -= read_size;
    }

    if (size)
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    return ERR_SPINOR_SUCCESS;
}

u8 mdrv_spinor_program(struct spinor_handle *handle, u32 address, u8 *data, u32 size)
{
    u8             ext_addr   = 0;
    u16            write_size = 0;
    spinor_info_t *info       = NULL;

    if (!handle->nri)
    {
        return ERR_SPINOR_INVALID;
    }

    info = &handle->nri->spinor_info;

    while (0 < size)
    {
        write_size = info->page_byte_cnt - ((info->page_byte_cnt - 1) & address);

        if (write_size > size)
        {
            write_size = size;
        }

        if (handle->order.address_byte != 4)
        {
            ext_addr = (address < SPI_NOR_16MB) ? 0 : 1;

            if (ext_addr != handle->ext_addr)
            {
                if (ERR_SPINOR_SUCCESS != drv_spinor_use_ext(handle, ext_addr))
                {
                    handle->ext_addr = 0xFF;
                    return ERR_SPINOR_DEVICE_FAILURE;
                }

                handle->ext_addr = ext_addr;
            }
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_write_enable(handle))
        {
            return ERR_SPINOR_DEVICE_FAILURE;
        }

        if (ERR_SPINOR_SUCCESS
            != drv_spinor_complete_program_page(handle, handle->order.page_program, address, data, write_size))
        {
            return ERR_SPINOR_DEVICE_FAILURE;
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_check_status(handle))
        {
            return ERR_SPINOR_DEVICE_FAILURE;
        }

        address += write_size;
        data += write_size;
        size -= write_size;
    }

    return ERR_SPINOR_SUCCESS;
}

u8 mdrv_spinor_erase(struct spinor_handle *handle, u32 address, u32 size)
{
    u32            erase_size = 0;
    spinor_info_t *info       = NULL;

    if (!handle->nri)
    {
        return ERR_SPINOR_INVALID;
    }

    info = &handle->nri->spinor_info;

    if (((info->sector_byte_cnt - 1) & address) || ((info->sector_byte_cnt - 1) & size))
    {
        return ERR_SPINOR_INVALID;
    }

    if (info->capacity < address)
    {
        return ERR_SPINOR_INVALID;
    }

    while (0 != size)
    {
        if (drv_spinor_block_is_64k(info) && !(address & (info->blk_bytes_cnt - 1)) && (size >= info->blk_bytes_cnt))
        {
            if (ERR_SPINOR_SUCCESS != drv_spinor_erase(handle, SPI_NOR_CMD_64BE, address))
            {
                return ERR_SPINOR_DEVICE_FAILURE;
            }

            erase_size = info->blk_bytes_cnt;
        }
        else
        {
            if (ERR_SPINOR_SUCCESS != drv_spinor_erase(handle, SPI_NOR_CMD_SE, address))
            {
                return ERR_SPINOR_DEVICE_FAILURE;
            }

            erase_size = info->sector_byte_cnt;
        }

        address += erase_size;
        size -= erase_size;
    }

    return ERR_SPINOR_SUCCESS;
}

#if defined(CONFIG_FLASH_XZDEC)
u8 mdrv_spinor_read_to_xzdec(struct spinor_handle *handle, u32 u32_address, u8 *pu8_data, u32 u32_size)
{
    u8 status;

    handle->bdma_to_xzdec_en = 1;

    status = mdrv_spinor_read(handle, u32_address, pu8_data, u32_size);

    handle->bdma_to_xzdec_en = 0;

    return status;
}
EXPORT_SYMBOL_GPL(mdrv_spinor_read_to_xzdec);
#endif

u8 mdrv_spinor_get_reg_status(struct spinor_handle *handle, flash_cmd_set_t *pst_config)
{
    u8 left_zero = 0;
    u8 status    = 0;
    if (pst_config->data_bytes == 0)
    {
        return 0;
    }

    if (ERR_SPINOR_SUCCESS != drv_spinor_complete_read_status(handle, pst_config->command, &status, 1))
    {
        flash_impl_log_err("[FLASH_ERR] Read registers fail!\n");
        return -1;
    }

    while (!(pst_config->value & (1 << left_zero)))
    {
        left_zero += 1;
    }

    return ((status & pst_config->value) >> left_zero);
}

#ifdef CONFIG_SGS_WRITE_PROTECT
static int mdrv_spinor_read_protect_status(struct spinor_handle *handle, nri_cmd_set_t *cmt, u32 *status)
{
    u8 index;
    u8 data_bytes = 0;
    u8 sub_status = 0;
    *status       = 0;

    for (index = 0; index < SPI_FLASH_ST_NUM; index++)
    {
        if (cmt->read_cmd[index] != 0)
        {
            if (ERR_SPINOR_SUCCESS != drv_spinor_complete_read_status(handle, cmt->read_cmd[index], &sub_status, 1))
            {
                flash_impl_log_err("[FLASH_ERR] Read status registers fail!\r\n");

                return -ERR_SPINOR_DEVICE_FAILURE;
            }

            *status |= (sub_status << (data_bytes * 8));
            data_bytes++;
        }
    }

    if (data_bytes == 0)
    {
        flash_impl_log_err("[FLASH_ERR] Missing command, read status registers fail!\r\n");

        return -ERR_SPINOR_DEVICE_FAILURE;
    }

    return data_bytes;
}

static void mdrv_spinor_switch_protect_status(struct spinor_handle *handle, nri_cmd_set_t *cmt, u8 enabled)
{
    /* data_bytes means nor-flash single write status oepration bytes */
    u8  data_bytes = 0;
    u32 u32_status = 0;

    data_bytes = mdrv_spinor_read_protect_status(handle, cmt, &u32_status);

    if (data_bytes < 0)
        return;

    if (enabled && !(u32_status & cmt->register_mask))
    {
        u32_status |= cmt->register_mask;
    }
    else if (!enabled && (u32_status & cmt->register_mask))
    {
        u32_status &= ~cmt->register_mask;
    }
    else
    {
        return;
    }

    if (ERR_SPINOR_SUCCESS != drv_spinor_write_status(handle, cmt->write_cmd, (u8 *)&u32_status, data_bytes))
    {
        flash_impl_log_err("[FLASH_ERR] drv_spinor_write_status fail!\r\n");
    }
}

int mdrv_spinor_get_current_wp_area(struct spinor_handle *handle, u32 *start_addr, u32 *end_addr)
{
    int                      i, ret;
    u8                       spinor_table_len     = 0;
    u32                      spinor_wp_status_sum = 0;
    u32                      spinor_wp_status[4];
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_normal_protect_t *spinor_normal_protect   = NULL;
    spinor_wp_table_t *      spinor_wp_table         = NULL;
    spinor_memory_protect_t *spinor_block_status     = NULL;

    if (!handle->nri)
        return -ERR_SPINOR_INVALID;

    spinor_wp_table         = handle->spinor_wp_table;
    spinor_table_len        = handle->spinor_wp_tbl;
    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_block_status     = &handle->nri->spinor_info.r_protect_status.block_status;
    spinor_normal_protect   = &spinor_ext_protect_info->protect_mode_profile.normal_protect_mode;

    *start_addr = 0;
    *end_addr   = 0;

    flash_impl_memset((u8 *)&spinor_wp_status, 0, sizeof(spinor_wp_status));

    /* read curren status value to spinor_wp_status */
    ret = drv_spinor_complete_read_status(handle, spinor_block_status->blocks.command, (u8 *)&spinor_wp_status[0], 1);

    if (ret < 0)
        return -ERR_SPINOR_DEVICE_FAILURE;

    spinor_wp_status[0] = (spinor_wp_status[0] & spinor_block_status->blocks.value)
                          >> flash_impl_get_first_bit(spinor_block_status->blocks.value);

    if (spinor_block_status->topBottom.value != 0)
    {
        ret = drv_spinor_complete_read_status(handle, spinor_block_status->topBottom.command,
                                              (u8 *)&spinor_wp_status[1], 1);

        if (ret < 0)
            return -ERR_SPINOR_DEVICE_FAILURE;

        spinor_wp_status[1] = (spinor_wp_status[1] & spinor_block_status->topBottom.value)
                              >> flash_impl_get_first_bit(spinor_block_status->topBottom.value);
    }

    if (spinor_block_status->complement.value != 0)
    {
        ret = drv_spinor_complete_read_status(handle, spinor_block_status->complement.command,
                                              (u8 *)&spinor_wp_status[2], 1);

        if (ret < 0)
            return -ERR_SPINOR_DEVICE_FAILURE;

        spinor_wp_status[2] = (spinor_wp_status[2] & spinor_block_status->complement.value)
                              >> flash_impl_get_first_bit(spinor_block_status->complement.value);
    }

    if (spinor_normal_protect->SEC.register_mask != 0)
    {
        ret = mdrv_spinor_read_protect_status(handle, &spinor_normal_protect->SEC, &spinor_wp_status[3]);

        if (ret < 0)
            return -ERR_SPINOR_DEVICE_FAILURE;

        spinor_wp_status[3] = (spinor_wp_status[3] & spinor_normal_protect->SEC.register_mask)
                              >> flash_impl_get_first_bit(spinor_normal_protect->SEC.register_mask);
    }

    for (i = 0; i < 4; i++)
        spinor_wp_status_sum += spinor_wp_status[i];

    if (!spinor_wp_status_sum)
        return ERR_SPINOR_SUCCESS;

    /* match */
    for (i = 0; i < spinor_table_len; i++)
    {
        if ((spinor_wp_table[i].BPs_enable == spinor_wp_status[0])
            && (spinor_wp_table[i].TB_enable == spinor_wp_status[1])
            && (spinor_wp_table[i].CMP_enable == spinor_wp_status[2])
            && (spinor_wp_table[i].SEC_enable == spinor_wp_status[3]))
        {
            *start_addr = spinor_wp_table[i].start_addr;
            *end_addr   = spinor_wp_table[i].end_addr;

            return i + 1;
        }
    }

    flash_impl_log_err("[FLASH] can't get current protected ranges\r\n");

    return -ERR_SPINOR_DEVICE_FAILURE;
}

static int mdrv_spinor_search_wp_index(struct spinor_handle *handle, u32 ofs, u32 len)
{
    u8                 i, j;
    u8                 spinor_table_len = 0;
    spinor_wp_table_t *spinor_wp_table  = NULL;

    spinor_table_len = handle->spinor_wp_tbl;
    spinor_wp_table  = handle->spinor_wp_table;

    for (i = 0, j = 0; i < spinor_table_len; i++)
    {
        if ((spinor_wp_table[i].start_addr == ofs) && (spinor_wp_table[i].end_addr == (ofs + len)))
        {
            return i;
        }
    }

    flash_impl_log_err("[FLASH] search write protect table failed! please check address range\r\n");

    return -ERR_SPINOR_DEVICE_FAILURE;
}

u8 mdrv_spinor_write_protect_select_enable(struct spinor_handle *handle, u8 enable)
{
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_select_protect_t *spinor_select_protect   = NULL;

    if (!handle->nri)
        return ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_select_protect   = &spinor_ext_protect_info->protect_mode_profile.select_protect_mode;

    if (!(spinor_select_protect->WPS_enable.register_mask))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    mdrv_spinor_switch_protect_status(handle, &spinor_select_protect->WPS_enable, enable);

    return ERR_SPINOR_SUCCESS;
}

static int mdrv_spinor_select_lock_all(struct spinor_handle *handle, u8 enable)
{
    u8                       spinor_cmd              = 0;
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_select_protect_t *spinor_select_protect   = NULL;

    if (!handle->nri)
        return -ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_select_protect   = &spinor_ext_protect_info->protect_mode_profile.select_protect_mode;

    spinor_cmd = enable ? spinor_select_protect->WPS_lock_all : spinor_select_protect->WPS_unlcok_all;

    mdrv_spinor_write_protect_select_enable(handle, 1);

    if (ERR_SPINOR_SUCCESS != drv_spinor_write_enable(handle))
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }

    /* for extention, may be the value of address_bytes will set up by reserved param someday*/
    if (ERR_SPINOR_SUCCESS != drv_spinor_complete_select_ops(handle, spinor_cmd, 0, 0, NULL, 0))
    {
        flash_impl_log_err("[FLASH_ERR] Read status registers fail!\r\n");

        return -ERR_SPINOR_DEVICE_FAILURE;
    }

    return drv_spinor_check_status(handle);
}

static int mdrv_spinor_select_lock(struct spinor_handle *handle, u32 ofs, u32 len, u8 enable)
{
    u8                       spinor_cmd              = 0;
    u16                      spinor_sector_size      = 0;
    u32                      spinor_block_size       = 0;
    u32                      spinor_capacity         = 0;
    u32                      spinor_current_ofs      = 0;
    u32                      spinor_select_size      = 0;
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_select_protect_t *spinor_select_protect   = NULL;

    if (!handle->nri)
        return -ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_select_protect   = &spinor_ext_protect_info->protect_mode_profile.select_protect_mode;
    spinor_sector_size      = handle->nri->spinor_info.sector_byte_cnt;
    spinor_block_size       = handle->nri->spinor_info.blk_bytes_cnt;
    spinor_capacity         = handle->nri->spinor_info.capacity;
    spinor_current_ofs      = ofs;
    spinor_select_size = (ofs >= spinor_block_size && ofs < spinor_capacity - spinor_block_size) ? spinor_block_size
                                                                                                 : spinor_sector_size;
    spinor_cmd         = enable ? spinor_select_protect->WPS_lock : spinor_select_protect->WPS_unlcok;

    if (len % spinor_select_size)
        len += 1;

    if (ofs == 0 && len == spinor_capacity)
    {
        mdrv_spinor_select_lock_all(handle, enable);

        if (enable == 0)
            mdrv_spinor_write_protect_select_enable(handle, 0);

        return drv_spinor_check_status(handle);
    }

    if (ofs % spinor_select_size)
    {
        flash_impl_log_err("[FLASH] offset(0x%x) must alignment with", ofs);
        flash_impl_log_err("0x%x\r\n", spinor_select_size);

        return -ERR_SPINOR_DEVICE_FAILURE;
    }

    mdrv_spinor_write_protect_select_enable(handle, 1);

    while (spinor_current_ofs < (ofs + len))
    {
        spinor_select_size =
            (spinor_current_ofs >= spinor_block_size && spinor_current_ofs < spinor_capacity - spinor_block_size)
                ? spinor_block_size
                : spinor_sector_size;

        if ((spinor_select_size + spinor_current_ofs) > (ofs + len))
        {
            flash_impl_log_err("[FLASH] offset(0x%x) must alignment with", ofs + len - spinor_current_ofs);
            flash_impl_log_err(" 0x%x\r\n", spinor_select_size);

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_write_enable(handle))
        {
            return ERR_SPINOR_DEVICE_FAILURE;
        }

        if (ERR_SPINOR_SUCCESS != drv_spinor_complete_select_ops(handle, spinor_cmd, spinor_current_ofs, 3, NULL, 0))
        {
            flash_impl_log_err("[FLASH_ERR] Read status registers fail!\r\n");

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        if (drv_spinor_check_status(handle))
            return -ERR_SPINOR_DEVICE_FAILURE;

        spinor_current_ofs += spinor_select_size;
    }

    return ERR_SPINOR_SUCCESS;
}

static int mdrv_spinor_select_is_locked(struct spinor_handle *handle, u32 ofs, u32 len)
{
    int                      spinor_lock_ret         = 1;
    u8                       spinor_cmd              = 0;
    u8                       spinor_lock_status      = 1;
    u16                      spinor_sector_size      = 0;
    u32                      spinor_block_size       = 0;
    u32                      spinor_capacity         = 0;
    u32                      spinor_current_ofs      = 0;
    u32                      spinor_select_size      = 0;
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_select_protect_t *spinor_select_protect   = NULL;

    if (!handle->nri)
        return -ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_select_protect   = &spinor_ext_protect_info->protect_mode_profile.select_protect_mode;
    spinor_sector_size      = handle->nri->spinor_info.sector_byte_cnt;
    spinor_block_size       = handle->nri->spinor_info.blk_bytes_cnt;
    spinor_capacity         = handle->nri->spinor_info.capacity;
    spinor_current_ofs      = ofs;
    spinor_select_size = (ofs >= spinor_block_size && ofs < spinor_capacity - spinor_block_size) ? spinor_block_size
                                                                                                 : spinor_sector_size;
    spinor_cmd         = spinor_select_protect->WPS_is_locked;

    if (len % spinor_select_size)
        len += 1;

    if (ofs % spinor_select_size)
    {
        flash_impl_log_err("[FLASH] offset(0x%x) must alignment with", ofs);
        flash_impl_log_err(" 0x%x\r\n", spinor_select_size);

        return -ERR_SPINOR_DEVICE_FAILURE;
    }

    mdrv_spinor_write_protect_select_enable(handle, 1);

    while (spinor_current_ofs < (ofs + len))
    {
        spinor_select_size =
            (spinor_current_ofs >= spinor_block_size && spinor_current_ofs < spinor_capacity - spinor_block_size)
                ? spinor_block_size
                : spinor_sector_size;

        if ((spinor_select_size + spinor_current_ofs) > (ofs + len))
        {
            flash_impl_log_err("[FLASH] offset(0x%x) must alignment with", ofs + len - spinor_current_ofs);
            flash_impl_log_err(" 0x%x\r\n", spinor_select_size);

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        if (ERR_SPINOR_SUCCESS
            != drv_spinor_complete_select_ops(handle, spinor_cmd, spinor_current_ofs, 3, &spinor_lock_status, 1))
        {
            flash_impl_log_err("[FLASH_ERR] Read status registers fail!\r\n");

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        if (spinor_lock_status & 0x1)
        {
            flash_impl_log_err("[FLASH] memory element with offset(0x%x) was locked \r\n", spinor_current_ofs);
        }
        else
        {
            flash_impl_log_err("[FLASH] memory element with offset(0x%x) doesn't locked \r\n", spinor_current_ofs);

            spinor_lock_ret = 0;
        }

        spinor_current_ofs += spinor_select_size;
    }

    return spinor_lock_ret;
}

static int mdrv_spinor_adjust_protect_area(struct spinor_handle *handle, u32 *ofs_set, u32 *len_set, u8 *enable)
{
    int ret;
    u32 ofs, len;
    u32 start = 0;
    u32 end   = 0;

    ret = mdrv_spinor_get_current_wp_area(handle, &start, &end);

    ofs = *ofs_set;
    len = *len_set;

    if (*enable)
    {
        /* when there is none protected */
        if (ret <= 0)
            return ERR_SPINOR_SUCCESS;

        if ((ofs > end || start > (ofs + len)) || ((end >= ofs + len) && (start <= ofs)))
        {
            flash_impl_log_err("[FLASH] lock area conflict with current protected area \r\n");

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        if ((ofs == end) || (((ofs + len) > end) && (end > ofs) && (ofs > start)))
        {
            *ofs_set = start;
            *len_set = ofs + len - start;
        }
        else if (((ofs + len) == start) || ((end > (ofs + len)) && ((ofs + len) > start) && (start > ofs)))
        {
            *ofs_set = ofs;
            *len_set = end - ofs;
        }

        return ERR_SPINOR_SUCCESS;
    }
    else
    {
        if (ret <= 0)
        {
            flash_impl_log_err("[FLASH] There is no protected area , unlock fail \r\n");

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        if (((ofs >= end || start >= (ofs + len))) || (((ofs + len) > end) && (start > ofs))
            || ((end > (ofs + len)) && (ofs > start)))
        {
            flash_impl_log_err("[FLASH] unlock area conflict with current protected area \r\n");

            return -ERR_SPINOR_DEVICE_FAILURE;
        }

        /* when unlock area include current protected area */
        if (((ofs + len) >= end) && (start >= ofs))
            return ERR_SPINOR_SUCCESS;

        /* when there is overlap */
        if ((((ofs + len) > start) && (ofs < end) && (start < ofs)) || ((ofs + len) == end))
        {
            *ofs_set = start;
            *len_set = ofs - start;
            *enable  = 1;
        }
        else if (((end > (ofs + len)) && ((ofs + len) > start) && (start > ofs)) || (start == ofs))
        {
            *ofs_set = ofs + len;
            *len_set = end - (ofs + len);
            *enable  = 1;
        }
        else
        {
            flash_impl_log_err("[FLASH] ERR unlock erea \r\n");

            return -ERR_SPINOR_DEVICE_FAILURE;
        }
    }

    return ERR_SPINOR_SUCCESS;
}

static int mdrv_spinor_normal_lock(struct spinor_handle *handle, u32 ofs, u32 len, u8 enabled)
{
    int                      lock_index;
    u32                      tmp_mask                = 0;
    u32                      tmp_val                 = 0;
    spinor_wp_table_t *      spinor_wp_table         = NULL;
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_normal_protect_t *spinor_normal_protect   = NULL;
    spinor_memory_protect_t *spinor_block_status     = NULL;

    if (!handle->nri)
        return -ERR_SPINOR_INVALID;

    spinor_wp_table         = handle->spinor_wp_table;
    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_block_status     = &handle->nri->spinor_info.w_protect_status.block_status;
    spinor_normal_protect   = &spinor_ext_protect_info->protect_mode_profile.normal_protect_mode;

    /* real lock status */
    if (mdrv_spinor_adjust_protect_area(handle, &ofs, &len, &enabled) < 0)
        return -ERR_SPINOR_INVALID;

    lock_index = mdrv_spinor_search_wp_index(handle, ofs, len);

    if ((lock_index < 0) & enabled)
    {
        return -ERR_SPINOR_DEVICE_FAILURE;
    }

    drv_spinor_switch_config(handle, &spinor_block_status->blocks, 0);

    if (enabled)
    {
        tmp_mask = spinor_block_status->blocks.value;
        tmp_val  = flash_impl_get_first_bit(tmp_mask);

        spinor_block_status->blocks.value = (spinor_wp_table[lock_index].BPs_enable) << tmp_val;

        drv_spinor_switch_config(handle, &spinor_block_status->blocks, enabled);

        spinor_block_status->blocks.value = tmp_mask;
    }

    if (spinor_block_status->topBottom.value)
        drv_spinor_switch_config(handle, &spinor_block_status->topBottom,
                                 (enabled & spinor_wp_table[lock_index].TB_enable));

    if (spinor_block_status->complement.value)
        drv_spinor_switch_config(handle, &spinor_block_status->complement,
                                 (enabled & spinor_wp_table[lock_index].CMP_enable));

    if (spinor_normal_protect->SEC.register_mask)
    {
        mdrv_spinor_switch_protect_status(handle, &spinor_normal_protect->SEC,
                                          (enabled & spinor_wp_table[lock_index].SEC_enable));
    }

    return ERR_SPINOR_SUCCESS;
}

static int mdrv_spinor_normal_is_locked(struct spinor_handle *handle, u32 ofs, u32 len)
{
    int ret;
    u32 start;
    u32 end;

    ret = mdrv_spinor_get_current_wp_area(handle, &start, &end);

    if (ret < 0)
        return ERR_SPINOR_UNLOKED;

    if ((start + end) == 0)
    {
        flash_impl_log_err("[FLASH] There is no protect set, all blocks unlock. \r\n");

        return ERR_SPINOR_UNLOKED;
    }

    if ((ofs >= start) && ((ofs + len) <= end))
    {
        flash_impl_log_err("[FLASH] This erea has been protected. \r\n");

        return ERR_SPINOR_LOCKED;
    }
    else if ((ofs > end || start > (ofs + len)))
    {
        flash_impl_log_err("[FLASH] the area has not been protected \r\n");

        return ERR_SPINOR_UNLOKED;
    }
    else
    {
        flash_impl_log_err("[FLASH] the area has not been protected fully. \r\n");

        return ERR_SPINOR_UNLOKED;
    }
}

int mdrv_spinor_lock(struct spinor_handle *handle, u32 ofs, u32 len)
{
    spinor_ext_protect_t *spinor_ext_protect_info = NULL;

    if (!handle->nri)
        return ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;

    if (spinor_ext_protect_info->protect_mode)
        return (mdrv_spinor_select_lock(handle, ofs, len, 1));
    else
        return (mdrv_spinor_normal_lock(handle, ofs, len, 1));
};

int mdrv_spinor_unlock(struct spinor_handle *handle, u32 ofs, u32 len)
{
    spinor_ext_protect_t *spinor_ext_protect_info = NULL;

    if (!handle->nri)
        return ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;

    if (spinor_ext_protect_info->protect_mode)
        return mdrv_spinor_select_lock(handle, ofs, len, 0);
    else
        return mdrv_spinor_normal_lock(handle, ofs, len, 0);
}

int mdrv_spinor_is_locked(struct spinor_handle *handle, u32 ofs, u32 len)
{
    spinor_ext_protect_t *spinor_ext_protect_info = NULL;

    if (!handle->nri)
        return ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;

    if (spinor_ext_protect_info->protect_mode)
        return mdrv_spinor_select_is_locked(handle, ofs, len);
    else
        return mdrv_spinor_normal_is_locked(handle, ofs, len);
}

int mdrv_spinor_unlock_all(struct spinor_handle *handle)
{
    spinor_ext_protect_t *spinor_ext_protect_info = NULL;
    spinor_info_t *       spinor_info             = NULL;

    spinor_info = &handle->nri->spinor_info;

    if (!handle->nri)
        return -ERR_SPINOR_INVALID;

    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;

    if (spinor_ext_protect_info->protect_mode)
        return mdrv_spinor_select_lock_all(handle, 0);
    else
        return mdrv_spinor_unlock(handle, 0, spinor_info->capacity - 1);
}

int mdrv_spinor_prelock(struct spinor_handle *handle)
{
    spinor_info_t *       spinor_info             = NULL;
    spinor_ext_protect_t *spinor_ext_protect_info = NULL;

    if (!handle->nri)
        return ERR_SPINOR_DEVICE_FAILURE;

    spinor_info             = &handle->nri->spinor_info;
    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;

    if ((spinor_ext_protect_info->protect_start + spinor_ext_protect_info->protect_end) != 0)
    {
        if (spinor_ext_protect_info->protect_mode == 0)
            return mdrv_spinor_normal_lock(
                handle, spinor_ext_protect_info->protect_start * spinor_info->sector_byte_cnt,
                (spinor_ext_protect_info->protect_end - spinor_ext_protect_info->protect_start)
                        * spinor_info->sector_byte_cnt
                    - 1,
                1);
        else if (spinor_ext_protect_info->protect_mode == 1)
            return mdrv_spinor_select_lock(
                handle, spinor_ext_protect_info->protect_start * spinor_info->sector_byte_cnt,
                (spinor_ext_protect_info->protect_end - spinor_ext_protect_info->protect_start)
                    * spinor_info->sector_byte_cnt,
                1);
    }

    return ERR_SPINOR_SUCCESS;
}

EXPORT_SYMBOL_GPL(mdrv_spinor_lock);
EXPORT_SYMBOL_GPL(mdrv_spinor_unlock);
EXPORT_SYMBOL_GPL(mdrv_spinor_is_locked);
EXPORT_SYMBOL_GPL(mdrv_spinor_unlock_all);
EXPORT_SYMBOL_GPL(mdrv_spinor_get_current_wp_area);
#endif

EXPORT_SYMBOL_GPL(mdrv_spinor_erase_size);
EXPORT_SYMBOL_GPL(mdrv_spinor_info);
EXPORT_SYMBOL_GPL(mdrv_spinor_set_polling_mode);
EXPORT_SYMBOL_GPL(mdrv_spinor_hw_wait_done);
EXPORT_SYMBOL_GPL(mdrv_spinor_check_busy);
EXPORT_SYMBOL_GPL(mdrv_spinor_setup_by_default);
EXPORT_SYMBOL_GPL(mdrv_spinor_setup_by_nri);
EXPORT_SYMBOL_GPL(mdrv_spinor_generic_nri);
EXPORT_SYMBOL_GPL(mdrv_spinor_hardware_init);
EXPORT_SYMBOL_GPL(mdrv_spinor_reset);
EXPORT_SYMBOL_GPL(mdrv_spinor_is_nri_match);
EXPORT_SYMBOL_GPL(mdrv_spinor_unlock_whole_flash);
EXPORT_SYMBOL_GPL(mdrv_spinor_read);
EXPORT_SYMBOL_GPL(mdrv_spinor_program);
EXPORT_SYMBOL_GPL(mdrv_spinor_erase);
EXPORT_SYMBOL_GPL(mdrv_spinor_get_reg_status);
