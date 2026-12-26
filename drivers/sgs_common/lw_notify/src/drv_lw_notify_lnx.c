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
#include <asm/cputype.h>
#include <linux/init.h>
#include "linux/string.h"
#include "rtos_info.h"
#include "linux/io.h"

#define GICD_SGIR 0x0F00
#define GICD_BASE 0x16001000

static CAM_OS_LIST_HEAD(_gstCamInterOsLwNotify);
extern unsigned long g_rtos_addr;
u32 *                gpNotifyIdR2L = NULL;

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

    CAM_OS_LIST_FOR_EACH_PREV(pNode, &_gstCamInterOsLwNotify)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, CamInterOsLwNotifyList_t, link_list_node);
        if (id > entry->id)
            break;
        else if (id == entry->id)
        {
            printk(KERN_EMERG "%s: The notify is registed\n", __func__);
            return 1;
        }
    }

    new_entry = (CamInterOsLwNotifyList_t *)CamOsMemCalloc(1, sizeof(CamInterOsLwNotifyList_t));
    if (!new_entry)
    {
        printk(KERN_EMERG "%s: CamOsMemCalloc Fail\r\n", __func__);
        return 1;
    }
    new_entry->id   = id;
    new_entry->func = func;
    CamOsMemset(new_entry->name, 0, sizeof(new_entry->name));
    strncpy(new_entry->name, name, sizeof(new_entry->name) - 1);

    CAM_OS_LIST_ADD(&new_entry->link_list_node, pNode);

    return 0;
}
EXPORT_SYMBOL(CamInterOsLwNotifyReg);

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
EXPORT_SYMBOL(CamInterOsLwNotifyDereg);

/** Trigger a CanInterOsNotify in the other OS
 *  @param id[in] The id of the notify going to be triggered.
 *  @return 0 for success, 1 for error code
 */
u8 CamInterOsLwNotify(u32 id, u32 timeout_ms)
{
    u32 *         pNotifyId    = NULL;
    volatile u32 *GICD_SGIR_VA = NULL;

    if (cpu_online(RTOS_CORE_ID))
        return 0;

    pNotifyId    = (u32 *)drv_rtos_info_get_CamInterOsLwNotifyIdL2R();
    GICD_SGIR_VA = (volatile u32 *)ioremap(GICD_BASE + GICD_SGIR, sizeof(unsigned int));

    CamOsMemInvalidate(pNotifyId, 64);

    while (timeout_ms && *pNotifyId != LW_NOTIFY_ID_READY)
    {
        CamOsMsDelay(1);
        timeout_ms--;
        CamOsMemInvalidate(pNotifyId, 64);
    }
    if (*pNotifyId != LW_NOTIFY_ID_READY)
    {
        CamOsPrintf("%s: Wait for id %u ready timeout\n", __func__, *pNotifyId);
        return 1;
    }

    if (pNotifyId)
        *pNotifyId = id;

    CamOsMemFlush(pNotifyId, 64);

    *GICD_SGIR_VA = (1 << (RTOS_CORE_ID + 16)) | (1 << 15) | LW_NOTIFY_IPI_LINUX_2_RTOS;

    return 0;
}
EXPORT_SYMBOL(CamInterOsLwNotify);

void drv_lw_notify_handler(void)
{
    CamInterOsLwNotifyList_t *entry;
    struct CamOsListHead_t *  pNode       = NULL;
    bool                      bFindNotify = 0;

    CamOsMemInvalidate(gpNotifyIdR2L, 64);

    CAM_OS_LIST_FOR_EACH(pNode, &_gstCamInterOsLwNotify)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, CamInterOsLwNotifyList_t, link_list_node);
        if (entry->id == *gpNotifyIdR2L)
        {
            bFindNotify = 1;
            if (entry->func)
                entry->func();
            break;
        }
    }

    if (!bFindNotify)
        printk(KERN_INFO "%s: Unknown ID %u\n", __func__, *gpNotifyIdR2L);

    *gpNotifyIdR2L = LW_NOTIFY_ID_READY;
    CamOsMemFlush(gpNotifyIdR2L, 64);
}

static int _drv_lw_notify_init(void)
{
    gpNotifyIdR2L = (u32 *)drv_rtos_info_get_CamInterOsLwNotifyIdR2L();
    return 0;
}
subsys_initcall(_drv_lw_notify_init);
