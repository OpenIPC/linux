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

#include <hal_tsensor.h>
#include <drv_types.h>

int hal_tsensor_get_temp(struct hal_tsensor_data *data)
{
    int vbe_code_ft = 0;
    int vbe_code    = 0;

    /* Use CH7 and CH7 reference voltage select to 2.0V */
    WRITE_WORD_MASK(data->reg_base_pmsar + (0x19 << 2), 0x0, BIT6);
    WRITE_WORD(data->reg_base_pmsar + (0x10 << 2), 0x0);
    WRITE_WORD_MASK(data->reg_base_pmsleep + (0x64 << 2), BIT10, BIT10);
    WRITE_WORD_MASK(data->reg_base_pmsleep + (0x2F << 2), BIT2, BIT2);
    WRITE_WORD(data->reg_base_pmsar + (0x00 << 2), 0x0A20);
    WRITE_WORD_MASK(data->reg_base_pmsar + (0x00 << 2), BIT14, BIT14);

    /* Get SAR data */
    vbe_code = READ_WORD(data->reg_base_pmsar + (0x46 << 2));

    vbe_code_ft = ((READ_WORD(data->reg_base_otp + (0x40 << 2)) & 0xFFC0) >> 6);
    /* Set default value if no trim info */
    if (vbe_code_ft == 0)
    {
        vbe_code_ft = 399;
    }

    /* Calculate temperature */
    return (1550 * (vbe_code_ft - vbe_code)) / 1000 + 26;
}
