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

#ifndef __HAL_TSENSOR_H__
#define __HAL_TSENSOR_H__

#define READ_WORD(_addr)        (*(volatile unsigned short *)(_addr))
#define WRITE_WORD(_addr, _val) ((*((volatile unsigned short *)(_addr))) = (unsigned short)(_val))
#define WRITE_WORD_MASK(_addr, _val, _mask) \
    ((*((volatile unsigned short *)(_addr))) = ((READ_WORD(_addr) & ~(_mask)) | ((unsigned short)(_val) & (_mask))))

struct hal_tsensor_data
{
    unsigned long reg_base_pmsar;
    unsigned long reg_base_pmsleep;
    unsigned long reg_base_otp;
};

int hal_tsensor_get_temp(struct hal_tsensor_data *data);

#endif /*__HAL_TSENSOR_H__ */
