/*
 * drv_remote_os_ctrl.h- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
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
 */

#ifndef __DRV_REMOTE_OS_CTRL_H__
#define __DRV_REMOTE_OS_CTRL_H__

#include "cam_os_wrapper.h"

typedef enum
{
    E_REMOTE_OS_CTRL_CB_ID_MI_SNR,
    E_REMOTE_OS_CTRL_CB_ID_MI_VIF,
    E_REMOTE_OS_CTRL_CB_ID_MI_ISP,
    E_REMOTE_OS_CTRL_CB_ID_MI_SYS,
    E_REMOTE_OS_CTRL_CB_ID_MAX
} E_REMOTE_OS_CTRL_CB_ID;

u8   drv_remote_os_ctrl_cb_reg(E_REMOTE_OS_CTRL_CB_ID id, void (*func)(bool isRtosShutdownDone), const char *name);
u8   drv_remote_os_ctrl_cb_dereg(E_REMOTE_OS_CTRL_CB_ID id);
void drv_remote_os_ctrl_handle_shutdowned_rtos(u32 wait_rtos_timeout_ms);

#endif //__DRV_REMOTE_OS_CTRL_H__
