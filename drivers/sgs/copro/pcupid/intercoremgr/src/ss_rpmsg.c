/*
 * ss_rpmsg.c - Sgs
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

#include "ss_rpmsg.h"
#include "cam_os_wrapper.h"
#include <fcntl.h>
#include <poll.h>
#include <sgs_rpmsg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int gCtrlFd;
static int gEptFd1;

int SS_Rpmsg_Init(void)
{
    struct ss_rpmsg_endpoint_info info;
    char                          devPath[256];

    CamOsPrintf("Open rpmsg device\n");
    gCtrlFd = open("/dev/rpmsg_ctrl0", O_RDWR);
    if (gCtrlFd < 0)
    {
        CamOsPrintf("Open /dev/rpmsg_ctrl0 failed, err:%d", gCtrlFd);
        return RPMSG_NG;
    }

    // Create channel 1
    CamOsPrintf("Create a rpmsg channel\n");
    snprintf(info.name, sizeof(info.name), "rpmsg_test_channel");
    info.src = EPT_ADDR_MACRO(EPT_TYPE_CUSTOMER, 5);
    info.dst = EPT_ADDR_MACRO(EPT_TYPE_CUSTOMER, 6);

    info.mode      = RPMSG_MODE_RISCV;
    info.target_id = 0;

    if (ioctl(gCtrlFd, SS_RPMSG_CREATE_EPT_IOCTL, &info) < 0)
    {
        CamOsPrintf("Ioctl Failed\n");
        return RPMSG_NG;
    }

    sleep(2);

    snprintf(devPath, sizeof(devPath), "/dev/rpmsg%d", info.id);
    gEptFd1 = open(devPath, O_RDWR);
    if (gEptFd1 < 0)
    {
        CamOsPrintf("Open /dev/rpmsg%d failed, err:%d", info.id, gEptFd1);
        return RPMSG_NG;
    }

    return RPMSG_OK;
}

int SS_Rpmsg_Deinit(void)
{
    if (ioctl(gEptFd1, SS_RPMSG_DESTROY_EPT_IOCTL) < 0)
    {
        CamOsPrintf("Ioctl Failed\n");
        return RPMSG_NG;
    }

    close(gEptFd1);
    close(gCtrlFd);
    return RPMSG_OK;
}

int SS_Rpmsg_SendMsg(SS_Rpmsg_Msg_t *pstRpmsgMsg, s32 s32WaitMs)
{
    SS_Rpmsg_Msg_t RpmsgMsg;
    u8             i;
    int            len = 0;

    memset(&RpmsgMsg, 0, sizeof(SS_Rpmsg_Msg_t));
    RpmsgMsg.u8Ctrl           = 1; // It should always be 1
    RpmsgMsg.u8Status         = pstRpmsgMsg->u8Status;
    RpmsgMsg.u8MsgClass       = pstRpmsgMsg->u8MsgClass;
    RpmsgMsg.u8ParameterCount = pstRpmsgMsg->u8ParameterCount;
    for (i = 0; i < SS_RPMSG_MAX_PARAM_SIZE; i++)
    {
        RpmsgMsg.u16Parameters[i] = pstRpmsgMsg->u16Parameters[i];
    }

    len = write(gEptFd1, (char *)&RpmsgMsg, sizeof(SS_Rpmsg_Msg_t));
    if (len > 0)
    {
        return RPMSG_OK;
    }
    else
    {
        return RPMSG_NG;
    }
}

int SS_Rpmsg_RecvMsg(u8 u8MsgClass, SS_Rpmsg_Msg_t *pstRpmsgMsg, s32 s32WaitMs)
{
    SS_Rpmsg_Msg_t RpmsgMsg;
    struct pollfd  fds[1];
    u8             i;
    int            len = 0;

    memset(&RpmsgMsg, 0, sizeof(SS_Rpmsg_Msg_t));

    fds[0].fd     = gEptFd1;
    fds[0].events = POLLIN;

    if (poll(fds, sizeof(fds) / sizeof(struct pollfd), s32WaitMs))
    {
        len = read(gEptFd1, (char *)&RpmsgMsg, sizeof(SS_Rpmsg_Msg_t));
    }

    if (len > 0)
    {
        pstRpmsgMsg->u8Ctrl           = RpmsgMsg.u8Ctrl;
        pstRpmsgMsg->u8Status         = RpmsgMsg.u8Status;
        pstRpmsgMsg->u8MsgClass       = RpmsgMsg.u8MsgClass;
        pstRpmsgMsg->u8ParameterCount = RpmsgMsg.u8ParameterCount;
        for (i = 0; i < SS_RPMSG_MAX_PARAM_SIZE; i++)
        {
            pstRpmsgMsg->u16Parameters[i] = RpmsgMsg.u16Parameters[i];
        }
        return RPMSG_OK;
    }
    else
    {
        return RPMSG_NG;
    }
}
