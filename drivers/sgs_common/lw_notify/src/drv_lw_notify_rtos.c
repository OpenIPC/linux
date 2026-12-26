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

#include "drv_lw_notify.h"
#include "rtos_info.h"
#include "sys_MsWrapper_cus_os_int_ctrl.h"
#include "initcall.h"

extern RTOS_INFO gstRtosInfo;

static CAM_OS_LIST_HEAD(_gstCamInterOsLwNotify);
RTOS_INFO_RW_VAR_DECLARE(u32, gCamInterOsLwNotifyIdL2R, LW_NOTIFY_ID_READY);
RTOS_INFO_RW_VAR_DECLARE(u32, gCamInterOsLwNotifyIdR2L, LW_NOTIFY_ID_READY);

/** Register a CamInterOsNotify in the local OS
 *  @param id[in]   Notify's unique id. Range 0~0xFFFFFFF
 *  @param func[in] The callback function of the notify
 *  @param name[in] The name of the notify. Only for readability
 *  @return 0 for success, 1 for error code
 */
u8 CamInterOsLwNotifyReg(u32 id, void (*func)(void), const char *name)
{
    CamInterOsLwNotifyList_t *entry, *new_entry;
    struct CamOsListHead_t *  pNode = _gstCamInterOsLwNotify.pNext;

    if (id == LW_NOTIFY_ID_READY)
    {
        CamOsPrintf("%s: Id can't be 0x%08X. It's reserved\n", __func__, LW_NOTIFY_ID_READY);
        return 1;
    }

    CAM_OS_LIST_FOR_EACH_PREV(pNode, &_gstCamInterOsLwNotify)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, CamInterOsLwNotifyList_t, link_list_node);
        if (id > entry->id)
            break;
        else if (id == entry->id)
        {
            return 1;
        }
    }

    new_entry = (CamInterOsLwNotifyList_t *)CamOsMemCalloc(1, sizeof(CamInterOsLwNotifyList_t));
    if (!new_entry)
    {
        return 1;
    }
    new_entry->id   = id;
    new_entry->func = func;
    CamOsMemset(new_entry->name, 0, sizeof(new_entry->name));
    strncpy(new_entry->name, name, sizeof(new_entry->name) - 1);

    CAM_OS_LIST_ADD(&new_entry->link_list_node, pNode);

    return 0;
}

/** De-register a CamInterOsNotify in the local OS
 *  @param id[in] The id of the notify going to be de-registered.
 *  @return 0 for success, 1 for error code
 */
u8 CamInterOsLwNotifyDereg(u32 id)
{
    CamInterOsLwNotifyList_t *entry = NULL;
    struct CamOsListHead_t *  pNode = NULL, *q = NULL;

    CAM_OS_LIST_FOR_EACH_SAFE(pNode, q, &_gstCamInterOsLwNotify)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, CamInterOsLwNotifyList_t, link_list_node);
        if (entry->id == id)
        {
            CAM_OS_LIST_DEL(pNode);
            CamOsMemRelease(entry);
        }
    }
    return 0;
}

/** Trigger a CanInterOsNotify in the other OS
 *  @param id[in] The id of the notify going to be triggered.
 *  @return 0 for success, 1 for error code
 */
u8 CamInterOsLwNotify(u32 id, u32 timeout_ms)
{
    CamOsMemInvalidate(&gCamInterOsLwNotifyIdR2L, 64);
    while (timeout_ms && gCamInterOsLwNotifyIdR2L.val != LW_NOTIFY_ID_READY)
    {
        CamOsMsDelay(1);
        timeout_ms--;
        CamOsMemInvalidate(&gCamInterOsLwNotifyIdR2L, 64);
    }
    if (gCamInterOsLwNotifyIdR2L.val != LW_NOTIFY_ID_READY)
    {
        CamOsPrintf("%s: Wait for id %u ready timeout\n", __func__, gCamInterOsLwNotifyIdR2L.val);
        return 1;
    }

    gCamInterOsLwNotifyIdR2L.val = id;
    CamOsMemFlush(&gCamInterOsLwNotifyIdR2L, 64);
    DrvIntSendIpiToNs(0, LW_NOTIFY_IPI_RTOS_2_LINUX);
    return 0;
}

static void _drv_lw_notify_handler(void)
{
    CamInterOsLwNotifyList_t *entry;
    struct CamOsListHead_t *  pNode       = NULL;
    bool                      bFindNotify = 0;

    CamOsMemInvalidate(&gCamInterOsLwNotifyIdL2R, 64);

    CAM_OS_LIST_FOR_EACH(pNode, &_gstCamInterOsLwNotify)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, CamInterOsLwNotifyList_t, link_list_node);
        if (entry->id == gCamInterOsLwNotifyIdL2R.val)
        {
            bFindNotify = 1;
            if (entry->func)
                entry->func();
            break;
        }
    }

    if (!bFindNotify)
        CamOsPrintf("%s: Unknown ID %u\n", __func__, gCamInterOsLwNotifyIdL2R.val);

    gCamInterOsLwNotifyIdL2R.val = LW_NOTIFY_ID_READY;
    CamOsMemFlush(&gCamInterOsLwNotifyIdL2R, 64);
}

static void _drv_lw_notify_init(void)
{
    MsIntInitParam_u uInitParam = {{0}};

    uInitParam.intc.eMap      = INTC_MAP_FIQ;
    uInitParam.intc.ePriority = INTC_PRIORITY_6;
    uInitParam.intc.pfnIsr    = (PfnIntcISR)_drv_lw_notify_handler;
    uInitParam.intc.pcName    = "LwNotify_L2R";
    MsInitInterrupt(&uInitParam, LW_NOTIFY_IPI_LINUX_2_RTOS);
    MsUnmaskInterrupt(LW_NOTIFY_IPI_LINUX_2_RTOS);
}
rtos_device_initcall(_drv_lw_notify_init);
