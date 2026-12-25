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
#include <mdrv_spinor.h>
#include <mdrv_spinand.h>
#include <write_protect.h>
#include <cis.h>

static const u32 writeprotect_magic_data = 0x20240801;

#if IS_ENABLED(CONFIG_SGS_NAND)
static u8 sgs_spinand_get_wp_from_pni(struct spinand_handle *handle, u8 *buff)
{
    u8 *                     flash_id;
    u16                      page_size;
    u32                      bounds;
    u32                      ofs;
    spinand_wp_table_header *wp_header = NULL;
    struct parts_info *      part_info = NULL;
    wp_header                          = (spinand_wp_table_header *)buff;
    part_info                          = sgs_cis_get_wp_table();
    if ((!part_info) || (part_info->size < SPI_FLASH_WPT_HDER_SIZE))
    {
        return 0;
    }
    flash_id  = handle->sni->spinand_info.id;
    page_size = handle->sni->spinand_info.page_byte_cnt;
    ofs       = part_info->offset;
    bounds    = part_info->offset + part_info->size;
    do
    {
        if (ERR_SPINAND_SUCCESS != mdrv_spinand_page_read(handle, ofs / page_size, 0, (u8 *)wp_header, page_size))
        {
            flash_impl_log_err("[FLASH] read write protect table failed \r\n");
            return 0;
        }
        /* if there is end of table ,then magic check will invalid and return false */
        if (wp_header->magic != writeprotect_magic_data || (!wp_header->table_len))
        {
            flash_impl_log_err("[FLASH] read write protect table header error\r\n");
            return 0;
        }
        if (flash_impl_memcmp(wp_header->id, flash_id, 4))
        {
            break;
        }
        ofs += page_size;
        if (ofs >= bounds)
        {
            flash_impl_log_err("[FLASH] cannot find matched write protect table\r\n");
            return 0;
        }
    } while ((ofs + SPI_FLASH_WPT_HDER_SIZE) < bounds);
    /* check CRC value of table */
    if (wp_header->crc32
        != FLASH_IMPL_CRC32(0, (void *)((u8 *)wp_header + SPI_FLASH_WPT_HDER_SIZE),
                            (unsigned long)wp_header->table_len))
    {
        {
            flash_impl_log_err("[FLASH] write protect table crc32 check err!\r\n");
            memset(wp_header, 0, wp_header->table_len);
            return 0;
        }
    }
    return wp_header->table_len / sizeof(spinand_wp_table_t);
}

static void sgs_spinand_assemble_protect_records(struct spinand_handle *handle, u8 index, u32 start, u32 end, u8 BPs,
                                                 u8 TB, u8 CMP)
{
    spinand_wp_table_t *spinand_wp_table = NULL;
    spinand_wp_table                     = handle->spinand_wp_table;
    spinand_wp_table[index].start_addr   = start;
    spinand_wp_table[index].end_addr     = end;
    spinand_wp_table[index].BPs_enable   = BPs;
    spinand_wp_table[index].TB_enable    = TB;
    spinand_wp_table[index].CMP_enable   = CMP;
}
u8 sgs_spinand_get_protect_table(void *handle, u8 *buff)
{
    u8                        i, j;
    u8                        index_val         = 0;
    u8 *                      spinand_table_len = NULL;
    u32                       tmp_val;
    u32                       capacity_of_flash;
    u32                       capacity_of_part;
    u32                       capacity_of_blk;
    spinand_info_t *          spinand_info             = NULL;
    spinand_ext_info_t *      spinand_ext_info         = NULL;
    spinand_ext_config_t *    spinand_ext_config       = NULL;
    spinand_memory_protect_t *spinand_block_status     = NULL;
    spinand_ext_protect_t *   spinand_ext_protect_info = NULL;
    struct spinand_handle *   nand_handle              = handle;
    if (!nand_handle->sni)
    {
        flash_impl_log_err("[FLASH] sni null, return !\r\n");
        return ERR_SPINAND_DEVICE_FAILURE;
    }
    spinand_info                  = &nand_handle->sni->spinand_info;
    spinand_ext_info              = &nand_handle->sni->spinand_ext_info;
    spinand_ext_protect_info      = &nand_handle->sni->spinand_ext_configuration.spinand_ext_protect;
    spinand_table_len             = &nand_handle->spinand_wp_tbl;
    spinand_ext_config            = &spinand_ext_info->profile.ext_config;
    spinand_block_status          = &spinand_ext_config->protect_status.blockStatus;
    nand_handle->spinand_wp_table = (spinand_wp_table_t *)buff;
    tmp_val                       = spinand_ext_protect_info->min_div;
    capacity_of_flash             = spinand_info->page_byte_cnt * spinand_info->blk_page_cnt * spinand_info->blk_cnt;
    capacity_of_part              = capacity_of_flash / tmp_val;
    capacity_of_blk               = spinand_info->blk_page_cnt * spinand_info->page_byte_cnt;
    index_val                     = flash_impl_count_bits(tmp_val);
    if (index_val == 0)
    {
        flash_impl_log_err("[FLASH] create write protect table fail \r\n");
        return ERR_SPINAND_DEVICE_FAILURE;
    }
    *spinand_table_len = index_val;
    if (spinand_block_status->topBottom.value != 0)
    {
        *spinand_table_len *= 2;
    }
    if (spinand_block_status->complement.value != 0)
    {
        *spinand_table_len *= 2;
    }
    tmp_val = sgs_spinand_get_wp_from_pni(nand_handle, buff);
    if (tmp_val > 0)
    {
        *spinand_table_len += tmp_val;
    }
    // case of all locked
    *spinand_table_len += 1;
    sgs_spinand_assemble_protect_records(
        nand_handle, 0, 0, (capacity_of_flash - 1),
        (spinand_block_status->blocks.value >> flash_impl_get_first_bit(spinand_block_status->blocks.value)), 1, 1);
    // create default_0 part table for BPs
    for (i = tmp_val + 1, j = 0; j < index_val; i++, j++)
    {
        sgs_spinand_assemble_protect_records(nand_handle, i, capacity_of_flash - (capacity_of_part << j),
                                             capacity_of_flash - 1, (j + 1), 0, 0);
    }
    // create part table for TB bit
    if (spinand_block_status->topBottom.value != 0)
    {
        for (j = 0; j < index_val; i++, j++)
        {
            sgs_spinand_assemble_protect_records(nand_handle, i, 0, (capacity_of_part << j) - 1, (j + 1), 1, 0);
        }
    }
    // create part table for CMP bit
    if (spinand_block_status->complement.value != 0)
    {
        for (j = 0; j < (index_val - 1); i++, j++)
        {
            sgs_spinand_assemble_protect_records(nand_handle, i, 0, capacity_of_flash - (capacity_of_part << j) - 1,
                                                 (j + 1), 0, 1);
        }
        // represent block0
        sgs_spinand_assemble_protect_records(nand_handle, i++, 0, capacity_of_blk - 1, (j + 1), 0, 1);
        if (spinand_block_status->topBottom.value != 0)
        {
            for (j = 0; j < (index_val - 1); i++, j++)
            {
                sgs_spinand_assemble_protect_records(nand_handle, i, capacity_of_part << j, capacity_of_flash - 1,
                                                     (j + 1), 1, 1);
            }
            // block0
            sgs_spinand_assemble_protect_records(nand_handle, i++, 0, capacity_of_blk - 1, (j + 1), 1, 1);
        }
    }
    return ERR_SPINAND_SUCCESS;
}
#endif

#if IS_ENABLED(CONFIG_SGS_NOR)
static u8 sgs_spinor_get_wp_from_pni(struct spinor_handle *handle, u8 *buff)
{
    u8 *                    flash_id;
    u16                     hd_tbl;
    u32                     bounds;
    u32                     ofs;
    u32                     hd_crc;
    spinor_wp_table_t *     wp_table  = NULL;
    spinor_wp_table_header *wp_header = NULL;
    struct parts_info *     part_info = NULL;
    wp_header                         = (spinor_wp_table_header *)buff;
    part_info                         = sgs_cis_get_wp_table();
    if ((!part_info) || (part_info->size < SPI_FLASH_WPT_HDER_SIZE))
    {
        return 0;
    }
    flash_id = handle->nri->spinor_info.id;
    ofs      = part_info->offset;
    bounds   = part_info->offset + part_info->size;
    do
    {
        if (ERR_SPINOR_SUCCESS != mdrv_spinor_read(handle, ofs, (u8 *)wp_header, SPI_FLASH_WPT_HDER_SIZE))
        {
            flash_impl_log_err("[FLASH] read write protect table failed \r\n");
            return 0;
        }
        /* if there is end of table ,then magic check will invalid and return false */
        if (wp_header->magic != writeprotect_magic_data || (!wp_header->table_len))
        {
            flash_impl_log_err("[FLASH] read write protect table header error\r\n");
            return 0;
        }
        if (flash_impl_memcmp(wp_header->id, flash_id, 4))
        {
            break;
        }
        ofs += (SPI_FLASH_WPT_HDER_SIZE + wp_header->table_len);
        if (ofs >= bounds)
        {
            flash_impl_log_err("[FLASH] cannot find matched write protect table\r\n");
            return 0;
        }
    } while ((ofs + SPI_FLASH_WPT_HDER_SIZE) < bounds);
    /* get curren value of header, and read data from buffer head */
    hd_tbl   = wp_header->table_len;
    hd_crc   = wp_header->crc32;
    wp_table = (spinor_wp_table_t *)buff;
    /* flash id matched , now read the value of table */
    if (ERR_SPINOR_SUCCESS != mdrv_spinor_read(handle, ofs + SPI_FLASH_WPT_HDER_SIZE, (u8 *)wp_table, hd_tbl))
    {
        flash_impl_log_err("[FLASH] read write protect table failed \r\n");
        return 0;
    }
    /* check CRC value of table */
    if (hd_crc != FLASH_IMPL_CRC32(0, (void *)wp_table, (unsigned long)hd_tbl))
    {
        {
            flash_impl_log_err("[FLASH] write protect table crc32 check err!\r\n");
            flash_impl_memset((u8 *)&wp_table, 0, hd_tbl);
            return 0;
        }
    }
    /*return real value of len*/
    return hd_tbl / sizeof(spinor_wp_table_t);
}

static void sgs_spinor_assemble_protect_records(struct spinor_handle *handle, u8 index, u32 start, u32 end, u8 BPs,
                                                u8 TB, u8 CMP, u8 SEC)
{
    spinor_wp_table_t *spinor_wp_table = NULL;
    spinor_wp_table                    = handle->spinor_wp_table;
    spinor_wp_table[index].start_addr  = start;
    spinor_wp_table[index].end_addr    = end;
    spinor_wp_table[index].BPs_enable  = BPs;
    spinor_wp_table[index].TB_enable   = TB;
    spinor_wp_table[index].CMP_enable  = CMP;
    spinor_wp_table[index].SEC_enable  = SEC;
}

u8 sgs_spinor_get_protect_table(void *handle, u8 *buff)
{
    u8                       i, j;
    u8                       index_val        = 0;
    u8                       index_val_sec    = 0;
    u8 *                     spinor_table_len = NULL;
    u32                      tmp_val          = 0;
    u32                      capacity_of_flash;
    u32                      capacity_of_part;
    struct spinor_handle *   nor_handle              = handle;
    spinor_info_t *          spinor_info             = NULL;
    spinor_ext_protect_t *   spinor_ext_protect_info = NULL;
    spinor_memory_protect_t *spinor_block_status     = NULL;
    spinor_normal_protect_t *spinor_normal_protect   = NULL;
    if (!nor_handle->nri || !buff)
    {
        flash_impl_log_err("[FLASH] nri null, return !\r\n");
        return ERR_SPINOR_DEVICE_FAILURE;
    }
    spinor_table_len            = &nor_handle->spinor_wp_tbl;
    spinor_info                 = &nor_handle->nri->spinor_info;
    spinor_ext_protect_info     = &nor_handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_block_status         = &spinor_info->w_protect_status.block_status;
    spinor_normal_protect       = &spinor_ext_protect_info->protect_mode_profile.normal_protect_mode;
    nor_handle->spinor_wp_table = (spinor_wp_table_t *)buff;
    if (spinor_ext_protect_info->protect_mode)
    {
        return ERR_SPINOR_DEVICE_FAILURE;
    }
    if (!spinor_ext_protect_info->protect_mode_profile.normal_protect_mode.min_div)
    {
        flash_impl_log_err("[FLASH] nri error, create write protect table failed !\r\n");
        return ERR_SPINOR_DEVICE_FAILURE;
    }
    tmp_val           = spinor_ext_protect_info->protect_mode_profile.normal_protect_mode.min_div;
    capacity_of_flash = spinor_info->capacity;
    capacity_of_part  = capacity_of_flash / tmp_val;
    index_val         = flash_impl_count_bits(tmp_val);
    if (index_val == 0)
    {
        flash_impl_log_err("[FLASH] index_val null, return !\r\n");
        return ERR_SPINOR_DEVICE_FAILURE;
    }
    if (spinor_block_status->blocks.value == 0)
    {
        flash_impl_log_err("[FLASH] BPs register mask null, return ! \r\n");
        return ERR_SPINOR_DEVICE_FAILURE;
    }
    *spinor_table_len = index_val;
    if (spinor_normal_protect->SEC.register_mask != 0)
    {
        tmp_val       = (spinor_normal_protect->sector_ends * 1024) / spinor_info->sector_byte_cnt;
        index_val_sec = flash_impl_count_bits(tmp_val) + 1;
        *spinor_table_len += index_val_sec;
    }
    if (spinor_block_status->topBottom.value != 0)
    {
        *spinor_table_len *= 2;
    }
    if (spinor_block_status->complement.value != 0)
    {
        *spinor_table_len *= 2;
    }
    *spinor_table_len += 1;
    tmp_val = sgs_spinor_get_wp_from_pni(nor_handle, buff);
    if (tmp_val > 0)
    {
        *spinor_table_len += tmp_val;
    }
    for (i = tmp_val, j = 0; j < index_val; i++, j++)
    {
        sgs_spinor_assemble_protect_records(nor_handle, i, (capacity_of_flash - (capacity_of_part << j)),
                                            (capacity_of_flash - 1), (j + 1), 0, 0, 0);
    }
    if (index_val_sec)
    {
        for (j = 0; j < index_val_sec; i++, j++)
        {
            sgs_spinor_assemble_protect_records(nor_handle, i,
                                                (capacity_of_flash - (spinor_info->sector_byte_cnt << j)),
                                                (capacity_of_flash - 1), (j + 1), 0, 0, 1);
        }
    }
    if (spinor_block_status->topBottom.value != 0)
    {
        for (j = 0; j < index_val; i++, j++)
        {
            sgs_spinor_assemble_protect_records(nor_handle, i, 0, ((capacity_of_part << j) - 1), (j + 1), 1, 0, 0);
        }
        if (index_val_sec)
        {
            for (j = 0; j < index_val_sec; i++, j++)
            {
                sgs_spinor_assemble_protect_records(nor_handle, i, 0, ((spinor_info->sector_byte_cnt << j) - 1),
                                                    (j + 1), 1, 0, 1);
            }
        }
    }
    if (spinor_block_status->complement.value != 0)
    {
        for (j = 0; j < index_val; i++, j++)
        {
            sgs_spinor_assemble_protect_records(nor_handle, i, 0, (capacity_of_flash - (capacity_of_part << j) - 1),
                                                (j + 1), 0, 1, 0);
        }
        if (index_val_sec)
        {
            for (j = 0; j < index_val_sec; i++, j++)
            {
                sgs_spinor_assemble_protect_records(
                    nor_handle, i, 0, (capacity_of_flash - (spinor_info->sector_byte_cnt << j) - 1), (j + 1), 0, 1, 1);
            }
        }
        if (spinor_block_status->topBottom.value != 0)
        {
            for (j = 0; j < index_val; i++, j++)
            {
                sgs_spinor_assemble_protect_records(nor_handle, i, (capacity_of_part << j), (capacity_of_flash - 1),
                                                    (j + 1), 1, 1, 0);
            }
            if (index_val_sec)
            {
                for (j = 0; j < index_val_sec; i++, j++)
                {
                    sgs_spinor_assemble_protect_records(nor_handle, i, (spinor_info->sector_byte_cnt << j),
                                                        (capacity_of_flash - 1), (j + 1), 1, 1, 1);
                }
            }
        }
    }
    tmp_val = spinor_block_status->blocks.value >> flash_impl_get_first_bit(spinor_block_status->blocks.value);
    sgs_spinor_assemble_protect_records(nor_handle, i, 0, (capacity_of_flash - 1), tmp_val, 0, 0, 0);
    return ERR_SPINOR_SUCCESS;
}
#endif

#if IS_ENABLED(CONFIG_SGS_NAND)
EXPORT_SYMBOL_GPL(sgs_spinand_get_protect_table);
#endif

#if IS_ENABLED(CONFIG_SGS_NOR)
EXPORT_SYMBOL_GPL(sgs_spinor_get_protect_table);
#endif
