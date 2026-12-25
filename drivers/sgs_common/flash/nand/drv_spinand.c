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

#include <cis.h>
#include <drv_flash_os_impl.h>
#include <drv_fcie.h>
#include <drv_spinand.h>
#include <drv_part.h>
#include <drv_fsp_qspi.h>
#include <mdrv_spinand.h>
#include <spi_flash_controller.h>

#define SPINAND_CHIP_MAX_CNT 1

struct sgs_spinand_dev
{
    FLASH_IMPL_MUTEX      mutex;
    struct spinand_handle handle;
    u8 *                  bdma_buf;
};

struct nand_chip
{
    u8                       store_cnt;
    flash_nand_info_t        info;
    struct sgs_spinand_dev dev[SPINAND_CHIP_MAX_CNT];
    struct sgs_part_device part_dev[SPINAND_CHIP_MAX_CNT];
};

static struct nand_chip sgs_nand_config = {
    .store_cnt = 0,
};

#define FLASH_PAGES_PER_BLOCK      (sgs_nand_config.info.blk_page_cnt)
#define FLASH_PAGES_PER_BLOCK_MASK (sgs_nand_config.info.blk_page_cnt - 1)
#define FLASH_PAGE_SIZE            (sgs_nand_config.info.page_size)
#define FLASH_BLOCK_SIZE           (sgs_nand_config.info.block_size)
#define FLASH_PAGE_SIZE_MASK       (sgs_nand_config.info.page_size - 1)
#define FLASH_BLOCK_SIZE_MASK      (sgs_nand_config.info.block_size - 1)

static u32 sgs_spinand_get_bytes_left(u32 u32_bytes, u32 u32_limit)
{
    if (u32_limit > u32_bytes)
    {
        return u32_bytes;
    }

    return u32_limit;
}

static u32 sgs_spinand_get_page_size_left(u32 u32_offset)
{
    return (FLASH_PAGE_SIZE - (u32_offset & FLASH_PAGE_SIZE_MASK));
}

static u32 sgs_spinand_get_block_size_left(u32 u32_page)
{
    return (FLASH_BLOCK_SIZE - ((u32_page & FLASH_PAGES_PER_BLOCK_MASK) * FLASH_PAGE_SIZE));
}

static u32 sgs_spinand_align_block(u32 u32_page)
{
    return (u32_page & ~FLASH_PAGES_PER_BLOCK_MASK);
}

static u32 sgs_spinand_align_next_block(u32 u32_page)
{
    return ((u32_page + FLASH_PAGES_PER_BLOCK) & ~FLASH_PAGES_PER_BLOCK_MASK);
}

static u32 sgs_spinand_offset_to_align_page_size(u32 u32_offset)
{
    return ((u32_offset + FLASH_PAGE_SIZE_MASK) & ~FLASH_PAGE_SIZE_MASK);
}

static u32 sgs_spinand_offset_to_page_address(u32 u32_offset)
{
    return ((u32_offset & ~FLASH_PAGE_SIZE_MASK) >> flash_impl_count_bits(FLASH_PAGE_SIZE));
}

static u32 sgs_spinand_read_skip_bad(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit, u8 *pu8_data)
{
    u8 *                      aline_buf         = NULL;
    u8 *                      read_buf          = NULL;
    u32                       buf_aline_size    = 0;
    u32                       offset_aline      = 0;
    u32                       offset_aline_size = 0;
    u32                       left_aline_size   = 0;
    u32                       aline_end_offset  = 0;
    u32                       read_offset       = 0;
    u32                       u32_bytes_read    = 0;
    u32                       u32_page          = 0;
    u32                       u32_page_end      = 0;
    u32                       u32_page_offset   = 0;
    u32                       u32_bytes_left    = 0;
    struct sgs_spinand_dev *dev               = (struct sgs_spinand_dev *)handle;
    struct spinand_handle *   dev_handle        = &dev->handle;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinand_info(dev_handle, &sgs_nand_config.info);

    u32_page = sgs_spinand_offset_to_page_address(u32_offset);
    u32_page_end =
        sgs_spinand_offset_to_page_address(sgs_spinand_offset_to_align_page_size(u32_offset + u32_limit));
    u32_bytes_read = 0;
    u32_bytes_left = u32_size;

    if ((u32)pu8_data & FLASH_CACHE_SIZE_MASK)
    {
        aline_buf      = (u8 *)((u32)pu8_data & ~FLASH_CACHE_SIZE_MASK) + FLASH_CACHE_SIZE;
        buf_aline_size = aline_buf - pu8_data;
        read_buf       = aline_buf;
    }
    else
    {
        read_buf = pu8_data;
    }

    if (u32_offset & FLASH_CACHE_SIZE_MASK)
    {
        offset_aline      = (u32_offset & ~FLASH_CACHE_SIZE_MASK) + FLASH_CACHE_SIZE;
        offset_aline_size = offset_aline - u32_offset;
        read_offset       = offset_aline;
        u32_page          = sgs_spinand_offset_to_page_address(read_offset);
    }
    else
    {
        read_offset = u32_offset;
    }

    if (u32_bytes_left > buf_aline_size)
    {
        u32_bytes_left -= buf_aline_size;
    }
    else
    {
        u32_bytes_left = 0;
    }
    if (u32_bytes_left > offset_aline_size)
    {
        u32_bytes_left -= offset_aline_size;
    }
    else
    {
        u32_bytes_left = 0;
    }
    left_aline_size = u32_size - u32_bytes_left;
    aline_end_offset = read_offset + u32_bytes_left;

    if (u32_offset & FLASH_PAGE_SIZE_MASK)
    {
        u32_bytes_read = sgs_spinand_get_bytes_left(u32_bytes_left, sgs_spinand_get_page_size_left(read_offset));

        if (u32_bytes_read)
        {
            while (mdrv_spinand_block_isbad(dev_handle, sgs_spinand_align_block(u32_page)))
            {
                u32_page += FLASH_PAGES_PER_BLOCK;

                if (u32_page_end < u32_page)
                {
                    goto err_out;
                }
            }

            if (ERR_SPINAND_ECC_NOT_CORRECTED <= mdrv_spinand_page_read(
                    dev_handle, u32_page++, (u16)(read_offset & FLASH_PAGE_SIZE_MASK), read_buf, u32_bytes_read))
            {
                goto err_out;
            }

            read_buf += u32_bytes_read;
            u32_bytes_left -= u32_bytes_read;
        }
    }

    if (0 != u32_bytes_left)
    {
        u32_page_offset = u32_page;
        u32_bytes_read  = 0;

        while (u32_page_end >= u32_page_offset)
        {
            if ((u32_bytes_left == u32_bytes_read) || (u32_page_end < sgs_spinand_align_next_block(u32_page_offset))
                || mdrv_spinand_block_isbad(dev_handle, sgs_spinand_align_block(u32_page_offset)))
            {
                if (0 != u32_bytes_read)
                {
                    if (u32_bytes_read != mdrv_spinand_pages_read(dev_handle, u32_page, read_buf, u32_bytes_read))
                    {
                        break;
                    }

                    u32_bytes_left -= u32_bytes_read;
                    read_buf += u32_bytes_read;
                    u32_bytes_read = 0;
                }

                if (0 == u32_bytes_left)
                {
                    break;
                }

                u32_page = sgs_spinand_align_next_block(u32_page_offset);
            }
            else
            {
                u32_bytes_read += sgs_spinand_get_bytes_left(u32_bytes_left - u32_bytes_read,
                                                               sgs_spinand_get_block_size_left(u32_page_offset));
            }

            if (u32_bytes_left != u32_bytes_read)
            {
                u32_page_offset = sgs_spinand_align_next_block(u32_page_offset);
            }
        }
    }

    if ((u32)pu8_data & FLASH_CACHE_SIZE_MASK)
    {
        memmove(pu8_data + offset_aline_size, aline_buf, u32_size - left_aline_size);
    }

    if (offset_aline_size)
    {
        while (mdrv_spinand_block_isbad(dev_handle,
                                        sgs_spinand_align_block(sgs_spinand_offset_to_page_address(u32_offset))))
        {
            u32_page = sgs_spinand_offset_to_page_address(u32_offset) + FLASH_PAGES_PER_BLOCK;

            if (u32_page_end < u32_page)
            {
                goto err_out;
            }
        }

        if (ERR_SPINAND_ECC_NOT_CORRECTED <= mdrv_spinand_page_read(
                dev_handle, sgs_spinand_offset_to_page_address(u32_offset), (u16)(u32_offset & FLASH_PAGE_SIZE_MASK),
                dev->bdma_buf, (offset_aline_size & ~FLASH_CACHE_SIZE_MASK) + FLASH_CACHE_SIZE))
        {
            goto err_out;
        }
        memcpy(pu8_data, dev->bdma_buf, offset_aline_size);
    }

    if (left_aline_size - offset_aline_size)
    {
        while (mdrv_spinand_block_isbad(
            dev_handle, sgs_spinand_align_block(sgs_spinand_offset_to_page_address(aline_end_offset))))
        {
            u32_page = sgs_spinand_offset_to_page_address(aline_end_offset) + FLASH_PAGES_PER_BLOCK;
            aline_end_offset += FLASH_BLOCK_SIZE;
            if (u32_page_end < u32_page)
            {
                goto err_out;
            }
        }

        if (ERR_SPINAND_ECC_NOT_CORRECTED <= mdrv_spinand_page_read(
                dev_handle, sgs_spinand_offset_to_page_address(aline_end_offset),
                (u16)(aline_end_offset & FLASH_PAGE_SIZE_MASK), dev->bdma_buf,
                ((left_aline_size - offset_aline_size) & ~FLASH_CACHE_SIZE_MASK) + FLASH_CACHE_SIZE))
        {
            goto err_out;
        }

        memcpy(pu8_data + u32_size - left_aline_size + offset_aline_size, dev->bdma_buf,
               left_aline_size - offset_aline_size);
    }

    u32_size -= u32_bytes_left;

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}

#if defined(CONFIG_FLASH_XZDEC)
static u32 sgs_spinand_read_to_xzdec_skip_bad(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit, u8 *pu8_data)
{
    u32                       u32_bytes_read;
    u32                       u32_page;
    u32                       u32_page_end;
    u32                       u32_page_offset;
    u32                       u32_bytes_left;
    struct sgs_spinand_dev *dev        = (struct sgs_spinand_dev *)handle;
    struct spinand_handle *   dev_handle = &dev->handle;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinand_info(dev_handle, &sgs_nand_config.info);

    u32_page = sgs_spinand_offset_to_page_address(u32_offset);
    u32_page_end =
        sgs_spinand_offset_to_page_address(sgs_spinand_offset_to_align_page_size(u32_offset + u32_limit));
    u32_bytes_read = 0;
    u32_bytes_left = u32_size;

    if (u32_offset & FLASH_PAGE_SIZE_MASK)
    {
        u32_bytes_read = sgs_spinand_get_bytes_left(u32_bytes_left, sgs_spinand_get_page_size_left(u32_offset));

        while (mdrv_spinand_block_isbad(dev_handle, sgs_spinand_align_block(u32_page)))
        {
            u32_page += FLASH_PAGES_PER_BLOCK;

            if (u32_page_end < u32_page)
            {
                goto err_out;
            }
        }

        if (ERR_SPINAND_ECC_NOT_CORRECTED <= mdrv_spinand_page_read_to_xzdec(
                dev_handle, u32_page++, (u16)(u32_offset & FLASH_PAGE_SIZE_MASK), pu8_data, u32_bytes_read))
        {
            goto err_out;
        }

        pu8_data += u32_bytes_read;
        u32_bytes_left -= u32_bytes_read;
    }

    if (0 != u32_bytes_left)
    {
        u32_page_offset = u32_page;
        u32_bytes_read  = 0;

        while (u32_page_end > u32_page_offset)
        {
            if (u32_bytes_left == u32_bytes_read
                || mdrv_spinand_block_isbad(dev_handle, sgs_spinand_align_block(u32_page_offset)))
            {
                if (0 != u32_bytes_read)
                {
                    if (u32_bytes_read
                        != mdrv_spinand_pages_read_to_xzdec(dev_handle, u32_page, pu8_data, u32_bytes_read))
                    {
                        break;
                    }

                    u32_bytes_left -= u32_bytes_read;
                    pu8_data += u32_bytes_read;
                    u32_bytes_read = 0;
                }

                if (0 == u32_bytes_left)
                {
                    break;
                }

                u32_page = sgs_spinand_align_next_block(u32_page_offset);
            }
            else
            {
                u32_bytes_read += sgs_spinand_get_bytes_left(u32_bytes_left - u32_bytes_read,
                                                               sgs_spinand_get_block_size_left(u32_page_offset));
            }

            if (u32_bytes_left != u32_bytes_read)
            {
                u32_page_offset = sgs_spinand_align_next_block(u32_page_offset);
            }
        }
    }

    u32_size -= u32_bytes_left;

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}
#endif

static u32 sgs_spinand_write_skip_bad(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit, u8 *pu8_data)
{
    u32                       block_page_start = 0;
    u32                       block_offset     = 0;
    u32                       page_start       = 0;
    u32                       page_offset      = 0;
    u32                       write_size       = 0;
    u32                       left_to_write    = u32_size;
    struct sgs_spinand_dev *dev              = (struct sgs_spinand_dev *)handle;
    struct spinand_handle *   dev_handle       = &dev->handle;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinand_info(dev_handle, &sgs_nand_config.info);

    while (left_to_write > 0)
    {
        block_page_start = sgs_spinand_align_block(sgs_spinand_offset_to_page_address(u32_offset));
        block_offset     = u32_offset & FLASH_BLOCK_SIZE_MASK;
        page_start       = sgs_spinand_offset_to_page_address(u32_offset);

        if (mdrv_spinand_block_isbad(dev_handle, block_page_start))
        {
            u32_offset += (FLASH_BLOCK_SIZE - block_offset);
            u32_limit -= (FLASH_BLOCK_SIZE - block_offset);

            if (left_to_write > u32_limit)
            {
                u32_size -= left_to_write;
                goto err_out;
            }

            continue;
        }

        while (page_start < (block_page_start + FLASH_PAGES_PER_BLOCK))
        {
            page_offset = u32_offset & FLASH_PAGE_SIZE_MASK;

            if (left_to_write < (FLASH_PAGE_SIZE - page_offset))
                write_size = left_to_write;
            else
                write_size = FLASH_PAGE_SIZE - page_offset;

            if (ERR_SPINAND_SUCCESS
                != mdrv_spinand_page_program(dev_handle, page_start, page_offset, pu8_data, write_size))
            {
                u32_size -= left_to_write;
                goto err_out;
            }

            u32_offset += write_size;
            pu8_data += write_size;
            page_start += 1;
            left_to_write -= write_size;

            if (left_to_write == 0)
                break;
        }
    }

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;
}

static u32 sgs_spinand_erase_skip_bad(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit)
{
    u32                       block_page_start = 0;
    u32                       left_to_erase    = u32_size;
    struct sgs_spinand_dev *dev              = (struct sgs_spinand_dev *)handle;
    struct spinand_handle *   dev_handle       = &dev->handle;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinand_info(dev_handle, &sgs_nand_config.info);

    if ((u32_offset & FLASH_BLOCK_SIZE_MASK) || (u32_size & FLASH_BLOCK_SIZE_MASK))
        goto err_out;

    while (left_to_erase > 0)
    {
        block_page_start = sgs_spinand_align_block(sgs_spinand_offset_to_page_address(u32_offset));

        if (mdrv_spinand_block_isbad(dev_handle, block_page_start))
        {
            u32_offset += FLASH_BLOCK_SIZE;
            u32_limit -= FLASH_BLOCK_SIZE;

            if (left_to_erase > u32_limit)
            {
                break;
            }

            continue;
        }

        if (ERR_SPINAND_SUCCESS != mdrv_spinand_block_erase(dev_handle, block_page_start))
        {
            break;
        }

        u32_offset += FLASH_BLOCK_SIZE;
        u32_limit -= FLASH_BLOCK_SIZE;
        left_to_erase -= FLASH_BLOCK_SIZE;
    }

    u32_size -= left_to_erase;

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}

static u32 sgs_spinand_block_isbad(void *handle, u32 u32_offset)
{
    u32                       isbad            = 0;
    u32                       block_page_start = 0;
    struct sgs_spinand_dev *dev              = (struct sgs_spinand_dev *)handle;
    struct spinand_handle *   dev_handle       = &dev->handle;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinand_info(dev_handle, &sgs_nand_config.info);

    block_page_start = sgs_spinand_align_block(sgs_spinand_offset_to_page_address(u32_offset));

    isbad = mdrv_spinand_block_isbad(dev_handle, block_page_start);

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return isbad;
}

u8 sgs_spinand_init(struct spinand_init *init)
{
    u8                        index;
    struct sgs_spinand_dev *dev      = NULL;
    struct sgs_part_device *part_dev = NULL;
    flash_nand_info_t         info;

    for (index = 0; index < sgs_nand_config.store_cnt; index++)
    {
        dev = &sgs_nand_config.dev[index];

        if ((dev->handle.ctrl_id == spiflash_get_master(init->bus)) && (dev->handle.msg.cs_select == init->cs_select))
            break;
    }

    if (sgs_nand_config.store_cnt >= SPINAND_CHIP_MAX_CNT)
    {
        flash_impl_log_err("sgs_nand_config.store_cnt over max cnt %d\n", sgs_nand_config.store_cnt);
        return 0;
    }

    if (FSP_QSPI_SUCCESSFUL == drv_fsp_qspi_register(init->bus))
    {
        drv_fsp_qspi_init(init->bus);
    }

    dev      = &sgs_nand_config.dev[index];
    part_dev = &sgs_nand_config.part_dev[index];

    dev->handle.msg.cs_select = init->cs_select;
    dev->handle.ctrl_id       = spiflash_get_master(init->bus);

    if (0xFF == dev->handle.ctrl_id)
    {
        flash_impl_log_err("dev->handle.ctrl_id miss match \n");
        return 0;
    }

    FLASH_IMPL_MUTEX_INIT(&dev->mutex);

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinand_setup_by_default(&dev->handle);

    sgs_cis_init(init->cis_map, init->cis_cnt, init->fcie_buf, init->fcie_path, !init->bypass_io);

    if (!sgs_cis_get_sni(&dev->handle))
    {
        flash_impl_log_err("[FLASH] No find match sni!\n");
        goto err_out;
    }

    if (init->bypass_io)
    {
        if (mdrv_spinand_setup_by_sni(&dev->handle))
        {
            flash_impl_log_err("[FLASH] mdrv_spinand_setup_by_sni fail!\n");
            goto err_out;
        }
    }
    else
    {
        if (mdrv_spinand_hardware_init(&dev->handle))
        {
            flash_impl_log_err("[FLASH] mdrv_spinand_hardware_init fail!\n");
            goto err_out;
        }
    }

    mdrv_spinand_info(&dev->handle, &info);

    if (init->dev_name)
    {
        flash_impl_memcpy(sgs_nand_config.part_dev[sgs_nand_config.store_cnt].dev_name, (const u8 *)init->dev_name,
                          6);
        sgs_nand_config.part_dev[sgs_nand_config.store_cnt].dev_name[7] = 0;
    }

    if (!dev->bdma_buf)
    {
        dev->bdma_buf =
            (u8 *)SysMemCallocExtWithAllocatorInfo(CAM_OS_ALIGN_UP(info.page_size, DATA_CACHE_ENTRY_SIZE),
                                                   DATA_CACHE_ENTRY_SIZE_SHIFT, (u32)__builtin_return_address(0));
        if (NULL == dev->bdma_buf)
        {
            flash_impl_log_err("sgs_spinand_init: fail to allocate memory\n");
            goto err_out;
        }
    }

    part_dev->engine        = init->bus;
    part_dev->cs_select     = init->cs_select;
    part_dev->capacity      = info.capacity;
    part_dev->erase_size    = info.block_size;
    part_dev->handle        = (void *)dev;
    part_dev->read_skip_bad = sgs_spinand_read_skip_bad;
#if defined(CONFIG_FLASH_XZDEC)
    part_dev->xzdec_en               = dev->handle.msg.bdma_en && (!dev->handle.soc_ecc_en);
    part_dev->read_to_xzdec_skip_bad = sgs_spinand_read_to_xzdec_skip_bad;
#else
    part_dev->xzdec_en               = 0;
    part_dev->read_to_xzdec_skip_bad = NULL;
#endif
    part_dev->write_skip_bad = sgs_spinand_write_skip_bad;
    part_dev->erase_skip_bad = sgs_spinand_erase_skip_bad;
    part_dev->block_isbad    = sgs_spinand_block_isbad;

    if (!sgs_part_register(part_dev))
    {
        flash_impl_log_err("[FLASH] sgs_part_register fail!\n");
        goto err_out;
    }

    if (index == sgs_nand_config.store_cnt)
        sgs_nand_config.store_cnt++;

    flash_impl_log_debug("[FLASH] spinand init done!\n");

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 1;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    FLASH_IMPL_MUTEX_DEINIT(&dev->mutex);
    return 0;
}

#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>
#include <initcall.h>

#define SYSDESC_DEV_SPINAND_NODEF NULL

static u8 sgs_spinand_get_property(const char *dev_id, u8 *cs_select, u8 *engine)
{
    int ret;

#ifdef SYSDESC_PRO_cs_select_u8
    ret = MDrv_SysDesc_Read_U8(dev_id, SYSDESC_PRO_cs_select_u8, cs_select);
    if (ret != E_SYS_DESC_PASS)
    {
        flash_impl_log_err("spinand: fail to get cs_select_u8 property from sysdesc\n");
        goto out;
    }
#else
    ret = -1;
    goto out;
#endif

#ifdef SYSDESC_PRO_engine_u8
    ret = MDrv_SysDesc_Read_U8(dev_id, SYSDESC_PRO_engine_u8, engine);
    if (ret != E_SYS_DESC_PASS)
    {
        flash_impl_log_err("spinand: fail to get engine_u8 property from sysdesc\n");
        goto out;
    }
#else
    ret = -1;
    goto out;
#endif

out:
    return ret;
}

static const char *sgs_spinand_get_sys_desc_id(u8 id)
{
    switch (id)
    {
#ifdef SYSDESC_DEV_nandflash0
        case 0:
            return SYSDESC_DEV_nandflash0;
#endif
#ifdef SYSDESC_DEV_nandflash1
        case 1:
            return SYSDESC_DEV_nandflash1;
#endif
        default:
            return SYSDESC_DEV_SPINAND_NODEF;
    }
}

void sgs_spinand_probe(void)
{
#ifdef CONFIG_SYSDESC_SUPPORT
    int                 i;
    char                dev_name[8];
    u8 *                cis_mapping_buffer = NULL;
    u8 *                fcie_buffer        = NULL;
    struct spinand_init nand_init;

    for (i = 0; i < SPINAND_CHIP_MAX_CNT; i++)
    {
        if (!cis_mapping_buffer)
        {
            cis_mapping_buffer = (u8 *)SysMemCallocExtWithAllocatorInfo(
                CAM_OS_ALIGN_UP(CIS_PAGE_SIZE * CIS_MAPPING_CNT, DATA_CACHE_ENTRY_SIZE), DATA_CACHE_ENTRY_SIZE_SHIFT,
                (u32)__builtin_return_address(0));
            if (NULL == cis_mapping_buffer)
            {
                flash_impl_log_err("sgs_spinand_probe: fail to allocate memory\n");
                break;
            }
        }

        nand_init.cis_map = cis_mapping_buffer;
        nand_init.cis_cnt = CIS_MAPPING_CNT;

#if defined(CONFIG_FLASH_SOC_ECC)
        if (!fcie_buffer)
        {
            fcie_buffer =
                (u8 *)SysMemCallocExtWithAllocatorInfo(CAM_OS_ALIGN_UP(FCIE_ECC_BUFFER_SIZE, DATA_CACHE_ENTRY_SIZE),
                                                       DATA_CACHE_ENTRY_SIZE_SHIFT, (u32)__builtin_return_address(0));
            if (NULL == fcie_buffer)
            {
                flash_impl_log_err("sgs_spinand_probe: fail to allocate memory\n");
                break;
            }
        }
#endif
        nand_init.fcie_buf  = fcie_buffer;
        nand_init.fcie_path = FCIE_ECC_PATH_MIU;

        if (!sgs_spinand_get_property(sgs_spinand_get_sys_desc_id(i), &nand_init.cs_select, &nand_init.bus))
        {
            strcpy((char *)dev_name, "nand0");
            dev_name[4]         = '0' + (nand_init.bus << 1) + nand_init.cs_select;
            nand_init.dev_name  = dev_name;
            nand_init.bypass_io = (i == 0) ? 0 : 1;

            flash_impl_log_debug("[FLASH] dev: %s probe\n", nand_init.dev_name);
            sgs_spinand_init(&nand_init);
        }
    }
#endif
}

rtos_subsys_initcall(sgs_spinand_probe);
#endif
