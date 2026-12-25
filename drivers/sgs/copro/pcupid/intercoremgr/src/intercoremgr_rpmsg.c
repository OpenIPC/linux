/*
 * intercoremgr_rpmsg.c - Sgs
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

#include "intercoremgr_rpmsg.h"
#include "cam_os_wrapper.h"
#include "ss_rpmsg.h"

#ifdef CAM_OS_RTK
#define CMR_RPMSG_DIRE     E_SS_RPMSG_DIRECT_RISCV_TO_ARM
#define CMR_RPMSG_CPU      E_COREMGR_CPU_RISCV
#define CMR_RPMSG_PEER_CPU E_COREMGR_CPU_ARM
#elif defined(CAM_OS_LINUX_USER)
#define CMR_RPMSG_DIRE     E_SS_RPMSG_DIRECT_ARM_TO_RISCV
#define CMR_RPMSG_CPU      E_COREMGR_CPU_ARM
#define CMR_RPMSG_PEER_CPU E_COREMGR_CPU_RISCV
#endif

#define CMR_RPMSG_DEF_MS 1000
#define RPMSG_WAIT_MS    (5 * 1000)

static CamOsThread gRpmsgRecvTid = 0;
static u8          gbExit        = 0;

typedef union
{
    SS_InterCoreMgr_ScanInfo_t       scanInfo;
    SS_InterCoreMgr_ScanAckInfo_t    scanAckInfo;
    SS_InterCoreMgr_HbInfo_t         hbInfo;
    SS_InterCoreMgr_stateInfo_t      stateInfo;
    SS_InterCoreMgr_queryStateInfo_t queryStateInfo;
} Cmr_Rpmsg_Cb_u;

// [in]:eAction, arg. [out]:pstMsg.
static void _InterCoreMgr_Rpmsg_Pack(SS_InterCoreMgr_Action_e eAction, void *arg, SS_Rpmsg_Msg_t *pstMsg)
{
    switch (eAction)
    {
        case E_COREMGR_SCAN:
        {
            SS_InterCoreMgr_ScanInfo_t *pScanInfo = (SS_InterCoreMgr_ScanInfo_t *)arg;

            pstMsg->u8MsgClass       = E_CMR_RPMSG_CLASS_HB;
            pstMsg->eDirect          = CMR_RPMSG_DIRE;
            pstMsg->u8ParameterCount = 4;
            pstMsg->u16Parameters[0] = E_CMR_RPMSG_HB_SCAN;
            pstMsg->u16Parameters[1] = pScanInfo->hbPeriodInMs;
            pstMsg->u16Parameters[2] = pScanInfo->timestampInMs & 0xFFFF;
            pstMsg->u16Parameters[3] = pScanInfo->timestampInMs >> 16;
            break;
        }
        case E_COREMGR_SCAN_ACK:
        {
            SS_InterCoreMgr_ScanAckInfo_t *pScanAckInfo = (SS_InterCoreMgr_ScanAckInfo_t *)arg;

            pstMsg->u8MsgClass       = E_CMR_RPMSG_CLASS_HB;
            pstMsg->eDirect          = CMR_RPMSG_DIRE;
            pstMsg->u8ParameterCount = 4;
            pstMsg->u16Parameters[0] = E_CMR_RPMSG_HB_SCAN_ACK;
            pstMsg->u16Parameters[1] = pScanAckInfo->hbPeriodInMs;
            pstMsg->u16Parameters[2] = pScanAckInfo->timestampInMs & 0xFFFF;
            pstMsg->u16Parameters[3] = pScanAckInfo->timestampInMs >> 16;
            break;
        }
        case E_COREMGR_HB:
        {
            SS_InterCoreMgr_HbInfo_t *pHbInfo = (SS_InterCoreMgr_HbInfo_t *)arg;

            pstMsg->u8MsgClass       = E_CMR_RPMSG_CLASS_HB;
            pstMsg->eDirect          = CMR_RPMSG_DIRE;
            pstMsg->u8ParameterCount = 5;
            pstMsg->u16Parameters[0] = E_CMR_RPMSG_HB_TICK;
            pstMsg->u16Parameters[1] = pHbInfo->hbSequenceNum & 0xFFFF;
            pstMsg->u16Parameters[2] = pHbInfo->hbSequenceNum >> 16;
            pstMsg->u16Parameters[3] = pHbInfo->timestampInMs & 0xFFFF;
            pstMsg->u16Parameters[4] = pHbInfo->timestampInMs >> 16;
            break;
        }
        case E_COREMGR_HB_STOP:
        {
            SS_InterCoreMgr_HbInfo_t *pHbInfo = (SS_InterCoreMgr_HbInfo_t *)arg;

            pstMsg->u8MsgClass       = E_CMR_RPMSG_CLASS_HB;
            pstMsg->eDirect          = CMR_RPMSG_DIRE;
            pstMsg->u8ParameterCount = 5;
            pstMsg->u16Parameters[0] = E_CMR_RPMSG_HB_STOP;
            pstMsg->u16Parameters[1] = pHbInfo->hbSequenceNum & 0xFFFF;
            pstMsg->u16Parameters[2] = pHbInfo->hbSequenceNum >> 16;
            pstMsg->u16Parameters[3] = pHbInfo->timestampInMs & 0xFFFF;
            pstMsg->u16Parameters[4] = pHbInfo->timestampInMs >> 16;
            break;
        }
        case E_COREMGR_STATE_QUERY:
        {
            SS_InterCoreMgr_queryStateInfo_t *pQueryStateInfo = (SS_InterCoreMgr_queryStateInfo_t *)arg;

            pstMsg->u8MsgClass       = E_CMR_RPMSG_CLASS_STATE;
            pstMsg->eDirect          = CMR_RPMSG_DIRE;
            pstMsg->u8ParameterCount = 3;
            pstMsg->u16Parameters[0] = E_CMR_RPMSG_STATE_QUERY;
            pstMsg->u16Parameters[1] = pQueryStateInfo->timestampInMs & 0xFFFF;
            pstMsg->u16Parameters[2] = pQueryStateInfo->timestampInMs >> 16;
            break;
        }
        case E_COREMGR_STATE_NOTIFY:
        {
            SS_InterCoreMgr_stateInfo_t *pStateInfo = (SS_InterCoreMgr_stateInfo_t *)arg;

            pstMsg->u8MsgClass       = E_CMR_RPMSG_CLASS_STATE;
            pstMsg->eDirect          = CMR_RPMSG_DIRE;
            pstMsg->u8ParameterCount = 4;
            pstMsg->u16Parameters[0] = E_CMR_RPMSG_STATE_NOTIFY;
            pstMsg->u16Parameters[1] = pStateInfo->newState & 0xFFFF;
            pstMsg->u16Parameters[2] = pStateInfo->timestampInMs & 0xFFFF;
            pstMsg->u16Parameters[3] = pStateInfo->timestampInMs >> 16;
            break;
        }
        default:
        {
            CamOsPrintf("not support this action:%d.\n", eAction);
        }
    }
}

// [in]:pstMsg. [out]:peAction, arg.
static void _InterCoreMgr_Rpmsg_UnPack(SS_Rpmsg_Msg_t *pstMsg, SS_InterCoreMgr_Action_e *peAction, void *arg)
{
    if (pstMsg->u8MsgClass == E_CMR_RPMSG_CLASS_HB)
    {
        switch (pstMsg->u16Parameters[0])
        {
            case E_CMR_RPMSG_HB_SCAN:
            {
                SS_InterCoreMgr_ScanInfo_t *pScanInfo = (SS_InterCoreMgr_ScanInfo_t *)arg;

                *peAction                = E_COREMGR_SCAN;
                pScanInfo->scanCPU       = CMR_RPMSG_CPU;
                pScanInfo->hbPeriodInMs  = pstMsg->u16Parameters[1];
                pScanInfo->timestampInMs = pstMsg->u16Parameters[2] + (pstMsg->u16Parameters[3] << 16);
                break;
            }
            case E_CMR_RPMSG_HB_SCAN_ACK:
            {
                SS_InterCoreMgr_ScanAckInfo_t *pScanAckInfo = (SS_InterCoreMgr_ScanAckInfo_t *)arg;

                *peAction                   = E_COREMGR_SCAN_ACK;
                pScanAckInfo->ackCPU        = CMR_RPMSG_CPU;
                pScanAckInfo->hbPeriodInMs  = pstMsg->u16Parameters[1];
                pScanAckInfo->timestampInMs = pstMsg->u16Parameters[2] + (pstMsg->u16Parameters[3] << 16);
                break;
            }
            case E_CMR_RPMSG_HB_TICK:
            {
                SS_InterCoreMgr_HbInfo_t *pHbInfo = (SS_InterCoreMgr_HbInfo_t *)arg;

                *peAction              = E_COREMGR_HB;
                pHbInfo->hbCPU         = CMR_RPMSG_CPU;
                pHbInfo->hbSequenceNum = pstMsg->u16Parameters[1] + (pstMsg->u16Parameters[2] << 16);
                pHbInfo->timestampInMs = pstMsg->u16Parameters[3] + (pstMsg->u16Parameters[4] << 16);
                break;
            }
            case E_CMR_RPMSG_HB_STOP:
            {
                SS_InterCoreMgr_HbInfo_t *pHbInfo = (SS_InterCoreMgr_HbInfo_t *)arg;

                *peAction              = E_COREMGR_HB_STOP;
                pHbInfo->hbCPU         = CMR_RPMSG_CPU;
                pHbInfo->hbSequenceNum = pstMsg->u16Parameters[1] + (pstMsg->u16Parameters[2] << 16);
                pHbInfo->timestampInMs = pstMsg->u16Parameters[3] + (pstMsg->u16Parameters[4] << 16);
                break;
            }
            default:
            {
                CamOsPrintf("undefined coremgr rpmsg heartbeat type:%d.\n", pstMsg->u16Parameters[0]);
            }
        }
    }
    else if (pstMsg->u8MsgClass == E_CMR_RPMSG_CLASS_STATE)
    {
        switch (pstMsg->u16Parameters[0])
        {
            case E_CMR_RPMSG_STATE_NOTIFY:
            {
                SS_InterCoreMgr_stateInfo_t *pStateInfo = (SS_InterCoreMgr_stateInfo_t *)arg;

                *peAction                 = E_COREMGR_STATE_NOTIFY;
                pStateInfo->notifyCpu     = CMR_RPMSG_CPU;
                pStateInfo->newState      = pstMsg->u16Parameters[1];
                pStateInfo->timestampInMs = pstMsg->u16Parameters[2] + (pstMsg->u16Parameters[3] << 16);
                break;
            }
            case E_CMR_RPMSG_STATE_QUERY:
            {
                SS_InterCoreMgr_queryStateInfo_t *pQueryStateInfo = (SS_InterCoreMgr_queryStateInfo_t *)arg;

                *peAction                      = E_COREMGR_STATE_QUERY;
                pQueryStateInfo->queryCpu      = CMR_RPMSG_CPU;
                pQueryStateInfo->timestampInMs = pstMsg->u16Parameters[1] + (pstMsg->u16Parameters[2] << 16);
                break;
            }
            default:
            {
                CamOsPrintf("undefined coremgr rpmsg state option:%d.\n", pstMsg->u16Parameters[0]);
            }
        }
    }
    else
    {
        CamOsPrintf("undefined coremgr rpmsg class:%d.\n", pstMsg->u8MsgClass);
    }
}

static void *_InterCoreMgr_Rpmsg_Receiver(void *arg)
{
    u8 class                           = 0;
    SS_Rpmsg_Msg_t           stMsg     = {0};
    Cmr_Rpmsg_Cb_u           uRecvCbSt = {0};
    SS_InterCoreMgr_Action_e eAction   = E_COREMGR_MAX;
    ReceiverCallback         pRecvCb   = (ReceiverCallback)arg;

    while (!gbExit)
    {
        if (pRecvCb != NULL)
        {
            if (0 == SS_Rpmsg_RecvMsg(class, &stMsg, RPMSG_WAIT_MS))
            {
                _InterCoreMgr_Rpmsg_UnPack(&stMsg, &eAction, &uRecvCbSt);
                pRecvCb(eAction, &uRecvCbSt);
            }
            else
            {
                pRecvCb(E_COREMGR_MAX, NULL);
            }
        }
        else
        {
            CamOsPrintf("pRecvCb is NULL");
        }
        CamOsMsSleep(10);
    }
    CamOsPrintf("thread exit.\n");
    return NULL;
}

s32 InterCoreMgr_Rpmsg_Init(ReceiverCallback pRecvCb)
{
    gbExit = false;
    if (E_COREMGR_RET_OK != SS_Rpmsg_Init())
    {
        return E_COREMGR_RET_FAIL;
    }
    CamOsThreadCreate(&gRpmsgRecvTid, NULL, _InterCoreMgr_Rpmsg_Receiver, pRecvCb);

    return E_COREMGR_RET_OK;
}

s32 InterCoreMgr_Rpmsg_Deinit(void)
{
    gbExit = true;

    CamOsThreadJoin(gRpmsgRecvTid);
    if (E_COREMGR_RET_OK != SS_Rpmsg_Deinit())
    {
        return E_COREMGR_RET_FAIL;
    }
    return E_COREMGR_RET_OK;
}

s32 InterCoreMgr_Rpmsg_Scan(SS_InterCoreMgr_CPU_e peerCpu, u32 scanTimeoutInMs, SS_InterCoreMgr_ScanInfo_t *pScanInfo)
{
    SS_Rpmsg_Msg_t stMsg = {0};

    _InterCoreMgr_Rpmsg_Pack(E_COREMGR_SCAN, pScanInfo, &stMsg);
    return SS_Rpmsg_SendMsg(&stMsg, scanTimeoutInMs);
}

s32 InterCoreMgr_Rpmsg_ScanAck(SS_InterCoreMgr_CPU_e peerCpu, SS_InterCoreMgr_ScanAckInfo_t *pScanAckInfo)
{
    SS_Rpmsg_Msg_t stMsg = {0};

    _InterCoreMgr_Rpmsg_Pack(E_COREMGR_SCAN_ACK, pScanAckInfo, &stMsg);
    return SS_Rpmsg_SendMsg(&stMsg, CMR_RPMSG_DEF_MS);
}

s32 InterCoreMgr_Rpmsg_HbTick(SS_InterCoreMgr_CPU_e peerCpu, SS_InterCoreMgr_HbInfo_t *pHbInfo)
{
    SS_Rpmsg_Msg_t stMsg = {0};

    _InterCoreMgr_Rpmsg_Pack(E_COREMGR_HB, pHbInfo, &stMsg);
    return SS_Rpmsg_SendMsg(&stMsg, CMR_RPMSG_DEF_MS);
}

s32 InterCoreMgr_Rpmsg_HbStop(SS_InterCoreMgr_CPU_e peerCpu, SS_InterCoreMgr_HbInfo_t *pHbInfo)
{
    SS_Rpmsg_Msg_t stMsg = {0};

    _InterCoreMgr_Rpmsg_Pack(E_COREMGR_HB_STOP, pHbInfo, &stMsg);
    return SS_Rpmsg_SendMsg(&stMsg, CMR_RPMSG_DEF_MS);
}

s32 InterCoreMgr_Rpmsg_NotifyState(SS_InterCoreMgr_CPU_e peerCpu, SS_InterCoreMgr_stateInfo_t *pStateInfo)
{
    SS_Rpmsg_Msg_t stMsg = {0};

    _InterCoreMgr_Rpmsg_Pack(E_COREMGR_STATE_NOTIFY, pStateInfo, &stMsg);
    return SS_Rpmsg_SendMsg(&stMsg, CMR_RPMSG_DEF_MS);
}

s32 InterCoreMgr_Rpmsg_QueryState(SS_InterCoreMgr_CPU_e peerCpu, SS_InterCoreMgr_queryStateInfo_t *pQueryStateInfo)
{
    SS_Rpmsg_Msg_t stMsg = {0};

    _InterCoreMgr_Rpmsg_Pack(E_COREMGR_STATE_QUERY, pQueryStateInfo, &stMsg);
    return SS_Rpmsg_SendMsg(&stMsg, CMR_RPMSG_DEF_MS);
}
