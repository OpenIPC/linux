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

#ifndef _DRV_FSP_QSPI_H_
#define _DRV_FSP_QSPI_H_

typedef enum
{
    FSP_QSPI_SUCCESSFUL = 0,
    FSP_QSPI_ERROR      = -1,
    FSP_QSPI_NO_DEVICE  = -2,
} fsp_qspi_err;

s8 drv_fsp_qspi_register(u8 bus);
s8 drv_fsp_qspi_unregister(u8 bus);
s8 drv_fsp_qspi_init(u8 bus);
s8 drv_fsp_qspi_deinit(u8 bus);
s8 drv_fsp_qspi_suspend(u8 bus);

#endif /* _DRV_FSP_QSPI_H_ */
