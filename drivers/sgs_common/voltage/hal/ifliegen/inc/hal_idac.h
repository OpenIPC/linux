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

#ifndef __HAL_IDAC_H__
#define __HAL_IDAC_H__

struct hal_idac
{
    u8  pad;
    u32 base_volt_mv;
    u32 resistor_ohm;
};

u8   hal_idac_get_n_volt(struct hal_idac *idac);
void hal_idac_get_volts(struct hal_idac *idac, u32 *mv);
void hal_idac_init(struct hal_idac *hal);
u32  hal_idac_get(struct hal_idac *hal);
void hal_idac_set(struct hal_idac *hal, u32 mv);

#endif
