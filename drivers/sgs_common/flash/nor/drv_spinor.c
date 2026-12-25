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
#include <drv_spinor.h>
#include <drv_fsp_qspi.h>
#include <drv_part.h>
#include <mdrv_spinor.h>
#include <spi_flash_controller.h>
#include <string.h>

#define SPINOR_CHIP_MAX_CNT 1

struct sgs_spinor_dev
{
    FLASH_IMPL_MUTEX     mutex;
    struct spinor_handle handle;
    u8 *                 bdma_buf;
};

struct nor_chip
{
    u8                       store_cnt;
    struct sgs_spinor_dev  dev[SPINOR_CHIP_MAX_CNT];
    struct sgs_part_device part_dev[SPINOR_CHIP_MAX_CNT];
};

static struct nor_chip sgs_nor_config = {
    .store_cnt = 0,
};

static u32 sgs_spinor_read(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit, u8 *pu8_data)
{
    u8 *                     aline_buf         = NULL;
    u8 *                     read_buf          = NULL;
    u32                      buf_aline_size    = 0;
    u32                      offset_aline      = 0;
    u32                      offset_aline_size = 0;
    u32                      left_aline_size   = 0;
    u32                      aline_end_offset  = 0;
    u32                      read_offset       = 0;
    u32                      u32_bytes_left    = 0;
    struct sgs_spinor_dev *dev               = (struct sgs_spinor_dev *)handle;
    struct spinor_handle *   dev_handle        = &dev->handle;

    if (u32_limit < u32_size)
    {
        flash_impl_log_err("[FLASH_ERR] Size(0x%x) exceed limit(0x%x)\n", u32_size, u32_limit);
        return 0;
    }

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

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
    }
    else
    {
        read_offset = u32_offset;
    }

    u32_bytes_left = u32_size;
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

    if (ERR_SPINOR_SUCCESS != mdrv_spinor_read(dev_handle, read_offset, read_buf, u32_bytes_left))
    {
        goto err_out;
    }

    if ((u32)pu8_data & FLASH_CACHE_SIZE_MASK)
    {
        memmove(pu8_data + offset_aline_size, aline_buf, u32_size - left_aline_size);
    }

    if (offset_aline_size)
    {
        if (ERR_SPINOR_SUCCESS
            != mdrv_spinor_read(dev_handle, u32_offset, dev->bdma_buf,
                                (offset_aline_size & ~FLASH_CACHE_SIZE_MASK) + FLASH_CACHE_SIZE))
        {
            goto err_out;
        }

        memcpy(pu8_data, dev->bdma_buf, offset_aline_size);
    }

    if (left_aline_size - offset_aline_size)
    {
        if (ERR_SPINOR_SUCCESS
            != mdrv_spinor_read(dev_handle, aline_end_offset, dev->bdma_buf,
                                ((left_aline_size - offset_aline_size) & ~FLASH_CACHE_SIZE_MASK) + FLASH_CACHE_SIZE))
        {
            goto err_out;
        }

        memcpy(pu8_data + u32_size - (left_aline_size - offset_aline_size), dev->bdma_buf,
               left_aline_size - offset_aline_size);
    }

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}

#if defined(CONFIG_FLASH_XZDEC)
u32 sgs_spinor_read_to_xzdec(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit, u8 *pu8_data)
{
    struct sgs_spinor_dev *dev        = (struct sgs_spinor_dev *)handle;
    struct spinor_handle *   dev_handle = &dev->handle;

    if (u32_limit < u32_size)
        return 0;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    if (ERR_SPINOR_SUCCESS != mdrv_spinor_read_to_xzdec(dev_handle, u32_offset, pu8_data, u32_size))
    {
        goto err_out;
    }

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}
#endif

static u32 sgs_spinor_write(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit, u8 *pu8_data)
{
    struct sgs_spinor_dev *dev        = (struct sgs_spinor_dev *)handle;
    struct spinor_handle *   dev_handle = &dev->handle;

    if (u32_limit < u32_size)
        return 0;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    if (ERR_SPINOR_SUCCESS != mdrv_spinor_program(dev_handle, u32_offset, pu8_data, u32_size))
    {
        goto err_out;
    }

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}

static u32 sgs_spinor_erase(void *handle, u32 u32_offset, u32 u32_size, u32 u32_limit)
{
    struct sgs_spinor_dev *dev        = (struct sgs_spinor_dev *)handle;
    struct spinor_handle *   dev_handle = &dev->handle;

    if (u32_limit < u32_size)
        return 0;

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    if (ERR_SPINOR_SUCCESS != mdrv_spinor_erase(dev_handle, u32_offset, u32_size))
    {
        goto err_out;
    }

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return u32_size;

err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}

u8 sgs_spinor_init(struct spinor_init *init)
{
    u8                      index    = 0;
    struct sgs_spinor_dev * dev      = NULL;
    struct sgs_part_device *part_dev = NULL;
    flash_nor_info_t          info;

    for (index = 0; index < sgs_nor_config.store_cnt; index++)
    {
        dev = &sgs_nor_config.dev[index];
        if ((dev->handle.ctrl_id == spiflash_get_master(init->bus)) && (dev->handle.msg.cs_select == init->cs_select))
            break;
    }

    if (sgs_nor_config.store_cnt >= SPINOR_CHIP_MAX_CNT)
    {
        flash_impl_log_err("sgs_nor_config.store_cnt over max cnt %u\r\n", sgs_nor_config.store_cnt);
        return 0;
    }

    if (FSP_QSPI_SUCCESSFUL == drv_fsp_qspi_register(init->bus))
    {
        drv_fsp_qspi_init(init->bus);
    }

    dev      = &sgs_nor_config.dev[index];
    part_dev = &sgs_nor_config.part_dev[index];

    dev->handle.msg.cs_select = init->cs_select;
    dev->handle.ctrl_id       = spiflash_get_master(init->bus);

    if (0xFF == dev->handle.ctrl_id)
    {
        flash_impl_log_err("dev->handle.ctrl_id miss match \n");
        return 0;
    }

    FLASH_IMPL_MUTEX_INIT(&dev->mutex);

    FLASH_IMPL_MUTEX_LOCK(&dev->mutex);

    mdrv_spinor_setup_by_default(&dev->handle);

    if (!init->bypass_io && ERR_SPINOR_SUCCESS != mdrv_spinor_reset(&dev->handle))
    {
        flash_impl_log_err("[FLASH] reset fail\n");
        goto err_out;
    }

    sgs_cis_init(init->cis_map, init->cis_cnt, NULL, 0, !init->bypass_io);

    if (!sgs_cis_get_nri(&dev->handle))
    {
        flash_impl_log_err("[FLASH] No find match nri!\n");
        goto err_out;
    }

    if (init->bypass_io)
    {
        if (mdrv_spinor_setup_by_nri(&dev->handle))
        {
            flash_impl_log_err("mdrv_spinor_setup_by_nri fail\n");
            goto err_out;
        }
    }
    else
    {
        if (mdrv_spinor_hardware_init(&dev->handle))
        {
            flash_impl_log_err("mdrv_spinor_hardware_init fail\n");
            goto err_out;
        }
    }

    if (init->dev_name)
    {
        flash_impl_memcpy(sgs_nor_config.part_dev[sgs_nor_config.store_cnt].dev_name, (const u8 *)init->dev_name,
                          5);
        sgs_nor_config.part_dev[sgs_nor_config.store_cnt].dev_name[7] = 0;
    }

    mdrv_spinor_info(&dev->handle, &info);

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
    part_dev->erase_size    = info.sector_size;
    part_dev->handle        = (void *)dev;
    part_dev->read_skip_bad = sgs_spinor_read;
#if defined(CONFIG_FLASH_XZDEC)
    part_dev->xzdec_en               = dev->handle.msg.bdma_en;
    part_dev->read_to_xzdec_skip_bad = sgs_spinor_read_to_xzdec;
#else
    part_dev->xzdec_en               = 0;
    part_dev->read_to_xzdec_skip_bad = NULL;
#endif
    part_dev->write_skip_bad = sgs_spinor_write;
    part_dev->erase_skip_bad = sgs_spinor_erase;
    part_dev->block_isbad    = NULL;

    if (!sgs_part_register(part_dev))
    {
        flash_impl_log_err("sgs_part_register fail\n");
        goto err_out;
    }

    if (index == sgs_nor_config.store_cnt)
        sgs_nor_config.store_cnt++;

    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 1;
err_out:
    FLASH_IMPL_MUTEX_UNLOCK(&dev->mutex);

    return 0;
}

#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>

#define SYSDESC_DEV_SPINOR_NODEF NULL

static u8 sgs_spinor_get_property(const char *dev_id, u8 *cs_select, u8 *engine)
{
    int ret;

#ifdef SYSDESC_PRO_cs_select_u8
    ret = MDrv_SysDesc_Read_U8(dev_id, SYSDESC_PRO_cs_select_u8, cs_select);
    if (ret != E_SYS_DESC_PASS)
    {
        flash_impl_log_err("fail to get cs_select_u8 property from sysdesc\n");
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
        flash_impl_log_err("fail to get engine_u8 property from sysdesc\n");
        goto out;
    }
#else
    ret = -1;
    goto out;
#endif

out:
    return ret;
}

static const char *sgs_spinor_get_sys_desc_id(u8 id)
{
    switch (id)
    {
#ifdef SYSDESC_DEV_norflash0
        case 0:
            return SYSDESC_DEV_norflash0;
#endif
#ifdef SYSDESC_DEV_norflash1
        case 1:
            return SYSDESC_DEV_norflash1;
#endif
        default:
            return SYSDESC_DEV_SPINOR_NODEF;
    }
}

void sgs_spinor_probe(void)
{
    int                i;
    char               dev_name[8];
    struct spinor_init nor_init;
    u8 *               cis_mapping_buffer = NULL;

    for (i = 0; i < SPINOR_CHIP_MAX_CNT; i++)
    {
        if (!cis_mapping_buffer)
        {
            cis_mapping_buffer = (u8 *)SysMemCallocExtWithAllocatorInfo(
                CAM_OS_ALIGN_UP(CIS_PAGE_SIZE * CIS_MAPPING_CNT, DATA_CACHE_ENTRY_SIZE), DATA_CACHE_ENTRY_SIZE_SHIFT,
                (u32)__builtin_return_address(0));
            if (NULL == cis_mapping_buffer)
            {
                flash_impl_log_err("sgs_spinor_probe: fail to allocate memory\n");
                break;
            }
        }

        nor_init.cis_map = cis_mapping_buffer;
        nor_init.cis_cnt = CIS_MAPPING_CNT;

        if (!sgs_spinor_get_property(sgs_spinor_get_sys_desc_id(i), &nor_init.cs_select, &nor_init.bus))
        {
            strcpy((char *)dev_name, "nor0");
            dev_name[3]        = '0' + (nor_init.bus << 1) + nor_init.cs_select;
            nor_init.dev_name  = dev_name;
            nor_init.bypass_io = (i == 0) ? 0 : 1;

            flash_impl_log_debug("[FLASH] dev: %s probe\n", nor_init.dev_name);
            sgs_spinor_init(&nor_init);
        }
    }
}

rtos_subsys_initcall(sgs_spinor_probe);
#endif
