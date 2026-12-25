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

#ifndef __HAL_BDMA_H__
#define __HAL_BDMA_H__

typedef enum
{
    HAL_BDMA_PROC_DONE  = 0,
    HAL_BDMA_ERROR      = -1,
    HAL_BDMA_NO_SUPPORT = -2,
} hal_bdma_err;

struct hal_bdma
{
    u8    channel;
    void *base;
};

struct bdma_debug
{
    u8 init;
    u8 src_sel;
    u8 dst_sel;
    u8 status;
};

void         hal_bdma_get_msg(struct hal_bdma *hal, struct bdma_debug *debug_msg);
void         hal_bdma_clear_int(struct hal_bdma *hal);
u8           hal_bdma_check_int(struct hal_bdma *hal);
void         hal_bdma_clear_done(struct hal_bdma *hal);
void         hal_bdma_stop(struct hal_bdma *hal);
u8           hal_bdma_check_state(struct hal_bdma *hal);
u8           hal_bdma_check_done(struct hal_bdma *hal);
void         hal_bdma_set_irq(struct hal_bdma *hal, u8 enable);
hal_bdma_err hal_bdma_transfer(struct hal_bdma *hal, bdma_param *param);
u32          hal_bdma_get_search_result(struct hal_bdma *hal);
u32          hal_bdma_get_crc_result(struct hal_bdma *hal);
void         hal_bdma_reset(void);

#endif // __HAL_BDMA_H__
