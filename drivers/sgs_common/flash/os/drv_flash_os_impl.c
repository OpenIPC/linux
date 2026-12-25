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

u8 flash_impl_count_bits(u32 x)
{
    u8 i = 0;

    while (x)
    {
        i++;
        x >>= 1;
    }

    return (i - 1);
}

u8 flash_impl_get_first_bit(u16 x)
{
    u8 i = 0;

    while (!(x & 0x1))
    {
        x >>= 1;
        i++;
    }

    return i;
}

u32 flash_impl_checksum(u8 *data, u32 size)
{
    u32 checksum = 0;

    while (0 < size)
    {
        checksum += *data;
        data++;
        size--;
    }

    return checksum;
}

u32 flash_impl_get_ipl_size(u8 *buf)
{
    if (0x5F4C5049 == (*(volatile u32 *)(buf + 4)))
    {
        if ((*((volatile u8 *)(buf + 14))) >= 0x05)
        {
            return ((*((volatile u16 *)(buf + 8))) << 4);
        }

        return (*((volatile u16 *)(buf + 8)));
    }

    return 0;
}

u8 flash_impl_get_boot_storage(void)
{
#if defined(__KERNEL__)
    int storage_type = Chip_Get_Storage_Type();

    if (storage_type == MS_STORAGE_SPINAND_ECC)
    {
        return FLASH_BOOT_STORAGE_NAND;
    }

    if (storage_type == MS_STORAGE_NOR)
    {
        return FLASH_BOOT_STORAGE_NOR;
    }

    return FLASH_BOOT_STORAGE_OTHER;
#elif defined(CAM_OS_RTK)
    int storage_type = sys_GetStorageType();

    if (storage_type == MS_STORAGE_SPINAND_ECC)
    {
        return FLASH_BOOT_STORAGE_NAND;
    }

    if (storage_type == MS_STORAGE_NOR)
    {
        return FLASH_BOOT_STORAGE_NOR;
    }

    return FLASH_BOOT_STORAGE_OTHER;
#endif
}

static u8 flash_impl_bit_change(u8 data)
{
    data = (data << 4) | (data >> 4);
    data = ((data << 2) & 0xcc) | ((data >> 2) & 0x33);
    data = ((data << 2) & 0xaa) | ((data >> 2) & 0x55);

    return data;
}

u32 flash_impl_bdma_sw_crc32(u8 flag, u32 crc, u32 poly, u8 *buf, u32 size)
{
    u8  data;
    u32 crc_out;
    u32 crc_poly;
    u32 i, j;

    crc_out  = crc;
    crc_poly = poly;
    for (j = 0; j < size; j = j + 1)
    {
        data = buf[j];
        data = flag ? flash_impl_bit_change(data) : data;
        for (i = 0; i <= 7; i = i + 1)
        {
            if (((crc_out >> 31) ^ ((data >> i) & 0x1)) & 0x1)
            {
                crc_out = ((crc_out << 1) >> 1) ^ (crc_poly >> 1);
                crc_out = (crc_out << 1) | 0x1;
            }
            else
            {
                crc_out = (crc_out << 1);
            }
        }
    }

    return crc_out;
}

int flash_impl_long_print(char *str)
{
    const char *line_start = str;
    const char *line_end;

    while ((line_end = strstr(line_start, "\n")) != NULL)
    {
        flash_impl_log_info("%.*s\n", (int)(line_end - line_start), line_start);
        line_start = line_end + 1;
    }

    if (*line_start != '\0')
    {
        flash_impl_log_info(KERN_INFO "%s\n", line_start);
    }

    return 0;
}

EXPORT_SYMBOL_GPL(flash_impl_count_bits);
EXPORT_SYMBOL_GPL(flash_impl_checksum);
EXPORT_SYMBOL_GPL(flash_impl_get_ipl_size);
EXPORT_SYMBOL_GPL(flash_impl_get_boot_storage);
EXPORT_SYMBOL_GPL(flash_impl_bdma_sw_crc32);
EXPORT_SYMBOL_GPL(flash_impl_long_print);
EXPORT_SYMBOL_GPL(flash_impl_get_first_bit);
