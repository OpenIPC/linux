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

#ifndef _DRV_IIC_H_
#define _DRV_IIC_H_

#include "drv_types.h"

typedef struct
{
    s32   port_num;
    void *para_adapter;
} i2c_handle;

struct iic_msg
{
    u16 addr; /* slave address */
    u16 flags;
#define I2C_M_RD                  0x0001
#define I2C_M_STOP_BEFORE_RESTART 0x0002
#define I2C_M_TEN                 0x0010
#define I2C_M_DMA_SAFE            0x0200
#define I2C_M_RECV_LEN            0x0400
#define I2C_M_NO_RD_ACK           0x0800
#define I2C_M_IGNORE_NAK          0x1000
#define I2C_M_REV_DIR_ADDR        0x2000
#define I2C_M_NOSTART             0x4000
#define I2C_M_STOP                0x8000
    u16 len;
    u8 *buf;
};

typedef s32 (*drv_i2c_async_calbck)(u8 para_msg_done, void *reserved);

s32 drv_i2c_open(i2c_handle *para_handler, u8 para_port_num);
s32 drv_i2c_set_clk(i2c_handle *para_handler, u32 para_clk);
s32 drv_i2c_transfer(i2c_handle *para_handler, struct iic_msg *para_msg, u32 msg_num);
s32 drv_i2c_async_transfer(i2c_handle *para_handler, struct iic_msg *para_msg, u32 msg_num);
s32 drv_i2c_async_cb_set(i2c_handle *para_handler, drv_i2c_async_calbck call_back, void *reserved);
s32 drv_i2c_wnwrite(i2c_handle *para_handler, struct iic_msg *para_msg, u32 msg_num, u32 wn_len, u16 wait_cnt);
s32 drv_i2c_async_wnwrite(i2c_handle *para_handler, struct iic_msg *para_msg, u32 msg_num, u32 wn_len, u16 wait_cnt);
s32 drv_i2c_close(i2c_handle *para_handler);
#endif
