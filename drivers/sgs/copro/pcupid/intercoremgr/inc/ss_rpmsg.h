/*
 * ss_rpmsg.h - Sgs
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

#ifndef __RPMSG_UTILS_H__
#define __RPMSG_UTILS_H__

#include <stdbool.h>

#ifndef NULL
#define NULL 0
#endif

#ifndef TRUE
#define TRUE  1
#define FALSE 0
#endif

#define SS_RPMSG_MAX_PARAM_SIZE 6
#define SS_RPMSG_USER_MAX_CLASS 200 // 0~199

#define RPMSG_OK (0)
#define RPMSG_NG (1)

#if !defined(u8)
typedef unsigned char      u8;
typedef signed char        s8;
typedef unsigned short     u16;
typedef short              s16;
typedef unsigned int       u32;
typedef int                s32;
typedef unsigned long long u64;
#endif

/* rpmsg direction */
typedef enum
{
    E_SS_RPMSG_DIRECT_RISCV_TO_ARM,
    E_SS_RPMSG_DIRECT_ARM_TO_RISCV,
    E_SS_RPMSG_DIRECT_MAX,
} SS_Rpmsg_Direct_e;

/// Mail Message Define
typedef struct SYS_RpmsgMsg_s
{
    /// message direction
    SS_Rpmsg_Direct_e eDirect;
    /// Ctrl Byte in RPMsg
    u8 u8Ctrl;
    /// Status  byte of RPMsg
    u8 u8Status;
    /// @ref RPMSG_Class
    u8 u8MsgClass;
    /// Parameter Count
    u8 u8ParameterCount;
    /// Parameters, Max Number @ref SS_RPMSG_MAX_PARAM_SIZE
    u16 u16Parameters[SS_RPMSG_MAX_PARAM_SIZE];
} SS_Rpmsg_Msg_t;

typedef enum
{
    E_SS_RPMSG_RET_OK            = 0,
    E_SS_RPMSG_RET_FAIL          = 1,
    E_SS_RPMSG_RET_NOT_INIT      = 2,
    E_SS_RPMSG_RET_NOT_ENABLE    = 3,
    E_SS_RPMSG_RET_INVALID_PARAM = 4,
    E_SS_RPMSG_RET_TIME_OUT      = 5,
    E_SS_RPMSG_RET_NO_MEM        = 6,
    E_SS_RPMSG_RET_MAX,
} SS_Mbx_Ret_e;

int SS_Rpmsg_Init(void);
int SS_Rpmsg_Deinit(void);
int SS_Rpmsg_SendMsg(SS_Rpmsg_Msg_t *pstRpmsgMsg, s32 s32WaitMs);
int SS_Rpmsg_RecvMsg(u8 u8MsgClass, SS_Rpmsg_Msg_t *pstRpmsgMsg, s32 s32WaitMs);

#endif
