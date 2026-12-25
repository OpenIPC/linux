/*
 * drv_remote_os_ctrl.c - Sgs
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

#include <linux/init.h>
#include <linux/io.h>
#include "linux/irq.h"
#include "linux/cpu.h"
#include "linux/irqdomain.h"
#include "linux/interrupt.h"
#include "cam_os_wrapper.h"
#include "drv_lw_notify.h"
#include "rtos_info.h"
#include "drv_remote_os_ctrl.h"
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include "prof.h"
#include <linux/platform_device.h>

#ifdef CONFIG_SGS_LIGHTNING
typedef struct
{
    struct CamOsListHead_t link_list_node;
    u32                    id;
    char                   name[16];
    void (*func)(bool);
} RemoteOsCtrlCb_t;

static CAM_OS_LIST_HEAD(_gstRemoteOsCtrlCbList);
extern unsigned long g_rtos_addr;
CamOsTsem_t          tSemTakeOverRtosCore, tSemRtosLog, tSemShutdownDone;
static char *        g_rtos_log_buf          = NULL;
static u32           g_rtos_log_size         = 0;
void *               g_rtos_timestamp_record = NULL;

static int  _drv_remote_os_ctrl_rtos_log_proc_open(struct inode *inode, struct file *file);
static int  _drv_remote_os_ctrl_shutdown_rtos_proc_open(struct inode *inode, struct file *file);
static int  _drv_remote_os_ctrl_shutdown_rtos_proc_write(struct file *file, const char __user *buf, size_t count,
                                                         loff_t *ppos);
static void _drv_remote_os_ctrl_get_rtos_log(void);
static int  _drv_remote_os_ctrl_suspend(struct platform_device *dev, pm_message_t state);

static const struct file_operations proc_remote_os_ctrl_rtos_log_operations = {
    .open    = _drv_remote_os_ctrl_rtos_log_proc_open,
    .read    = seq_read,
    .llseek  = seq_lseek,
    .release = single_release,
};

static const struct file_operations proc_remote_os_ctrl_shutdown_rtos_operations = {
    .open    = _drv_remote_os_ctrl_shutdown_rtos_proc_open,
    .read    = seq_read,
    .write   = _drv_remote_os_ctrl_shutdown_rtos_proc_write,
    .llseek  = seq_lseek,
    .release = single_release,
};

static struct of_device_id remote_os_ctrl_of_device_ids[] = {
    {.compatible = "sgs,remote_os_ctrl"},
    {},
};

static struct platform_driver remote_os_ctrl_platform_driver = {
    .suspend = _drv_remote_os_ctrl_suspend,
    .driver =
        {
            .name           = "SGS-remote_os_ctrl",
            .of_match_table = remote_os_ctrl_of_device_ids,
            .owner          = THIS_MODULE,
        },
};

static int _drv_remote_os_ctrl_suspend(struct platform_device *dev, pm_message_t state)
{
    if (!cpu_online(RTOS_CORE_ID))
    {
        printk(KERN_EMERG "%s: Rtos core hasn't been taken over\n", __func__);
        return 1;
    }

    return 0;
}

static int _drv_remote_os_ctrl_rtos_log_proc_show(struct seq_file *m, void *v)
{
    bool isRtosShutdown = 1;

    CamOsTsemDown(&tSemRtosLog);
    if (!g_rtos_log_buf)
    {
        isRtosShutdown = 0;
        _drv_remote_os_ctrl_get_rtos_log();
    }

    memcpy(m->buf, g_rtos_log_buf, g_rtos_log_size);
    m->count                                 = g_rtos_log_size;
    *((unsigned char *)m->buf + m->size - 1) = '\0';

    if (!isRtosShutdown)
    {
        CamOsMemRelease(g_rtos_log_buf);
        g_rtos_log_buf  = NULL;
        g_rtos_log_size = 0;
    }
    CamOsTsemUp(&tSemRtosLog);

    return 0;
}

static int _drv_remote_os_ctrl_rtos_log_proc_open(struct inode *inode, struct file *file)
{
    return single_open(file, _drv_remote_os_ctrl_rtos_log_proc_show, PDE_DATA(inode));
}

static int _drv_remote_os_ctrl_shutdown_rtos_proc_show(struct seq_file *m, void *v)
{
    return 0;
}

static int _drv_remote_os_ctrl_shutdown_rtos_proc_open(struct inode *inode, struct file *file)
{
    return single_open(file, _drv_remote_os_ctrl_shutdown_rtos_proc_show, PDE_DATA(inode));
}

static int _drv_remote_os_ctrl_shutdown_rtos_proc_write(struct file *file, const char __user *buf, size_t count,
                                                        loff_t *ppos)
{
    printk(KERN_INFO "%s\n", __func__);
    CamInterOsLwNotify(LW_NOTIFY_RTOS_SHUTDOWN_ID, 10);
    drv_remote_os_ctrl_handle_shutdowned_rtos(50);
    return count;
}

/** Register a Callback function which will be called after RTOS shutdown
 *  @param id[in]   Callback function's unique id. Range 0~0xFFFFFFF. Id also decides the sequence of
 *                  the execution. The smaller the id is, the earlier the callback function been called.
 *  @param func[in] The callback function. The only argument shows if rtos has been shutdowned.
 *  @param name[in] The name of the callback function. Only for readability
 *  @return 0 for success, 1 for error code
 */
u8 drv_remote_os_ctrl_cb_reg(E_REMOTE_OS_CTRL_CB_ID id, void (*func)(bool isRtosShutdownDone), const char *name)
{
    RemoteOsCtrlCb_t *      entry, *new_entry;
    struct CamOsListHead_t *pNode = _gstRemoteOsCtrlCbList.pNext;

    CAM_OS_LIST_FOR_EACH_PREV(pNode, &_gstRemoteOsCtrlCbList)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, RemoteOsCtrlCb_t, link_list_node);
        if (id > entry->id)
            break;
        else if (id == entry->id)
        {
            printk(KERN_ERR "%s: id %u has been registed, named %s\n", __func__, id, entry->name);
            return 1;
        }
    }

    new_entry = (RemoteOsCtrlCb_t *)CamOsMemAlloc(sizeof(RemoteOsCtrlCb_t));
    if (!new_entry)
    {
        printk(KERN_ERR "%s: CamOsMemAlloc fail. id %u name %s\n", __func__, id, name);
        return 1;
    }
    new_entry->id   = id;
    new_entry->func = func;
    CamOsMemset(new_entry->name, 0, sizeof(new_entry->name));
    strncpy(new_entry->name, name, sizeof(new_entry->name) - 1);

    CAM_OS_LIST_ADD(&new_entry->link_list_node, pNode);

    return 0;
}
EXPORT_SYMBOL(drv_remote_os_ctrl_cb_reg);

/** De-register a Callback function
 *  @param id[in] The id of the callback function, which is going to be de-registered.
 *  @return 0 for success, 1 for error code
 */
u8 drv_remote_os_ctrl_cb_dereg(E_REMOTE_OS_CTRL_CB_ID id)
{
    RemoteOsCtrlCb_t *      entry = NULL;
    struct CamOsListHead_t *pNode = NULL, *q = NULL;

    CAM_OS_LIST_FOR_EACH_SAFE(pNode, q, &_gstRemoteOsCtrlCbList)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, RemoteOsCtrlCb_t, link_list_node);
        if (entry->id == id)
        {
            CAM_OS_LIST_DEL(pNode);
            CamOsMemRelease(entry);
            return 0;
        }
    }
    printk(KERN_ERR "%s: Cannot find id %u\n", __func__, id);
    return 1;
}
EXPORT_SYMBOL(drv_remote_os_ctrl_cb_dereg);

static void _drv_remote_os_ctrl_call_cb_func(bool isRtosShutdownDone)
{
    RemoteOsCtrlCb_t *      entry;
    struct CamOsListHead_t *pNode = NULL;

    printk(KERN_DEBUG "%s: isRtosShutdownDone = %u\n", __func__, isRtosShutdownDone);

    CAM_OS_LIST_FOR_EACH(pNode, &_gstRemoteOsCtrlCbList)
    {
        entry = CAM_OS_LIST_ENTRY(pNode, RemoteOsCtrlCb_t, link_list_node);
        if (entry->func)
        {
            printk(KERN_DEBUG "%s: Callback function %s (id = %u) start\n", __func__, entry->name, entry->id);
            entry->func(isRtosShutdownDone);
            printk(KERN_DEBUG "%s: Callback function %s (id = %u) done\n", __func__, entry->name, entry->id);
        }
    }
}

static void _drv_remote_os_ctrl_rtos_to_linux_handler(void)
{
    printk(KERN_INFO "%s\n", __func__);
    CamInterOsLwNotifyDereg(LW_NOTIFY_LINUX_LIGHTNING_ID);

    CamOsTsemUp(&tSemTakeOverRtosCore);
    CamOsTsemUp(&tSemShutdownDone);
}

static void _drv_remote_os_ctrl_get_rtos_log(void)
{
    char *pRtosLogBuf     = NULL;
    u8 ** pRtosLogBufVa   = NULL;
    u32 * pRtosLogBufSize = NULL, *pRtosLogBufHead = NULL, *pRtosLogBufTail = NULL;

    if (g_rtos_log_buf)
        return;

    pRtosLogBufVa   = (u8 **)drv_rtos_info_get_consoleTxRingBuf();
    pRtosLogBufSize = (u32 *)drv_rtos_info_get_consoleTxRingEnd();
    pRtosLogBufHead = (u32 *)drv_rtos_info_get_consoleTxRingHead();
    pRtosLogBufTail = (u32 *)drv_rtos_info_get_consoleTxRingTail();
    if (!pRtosLogBufVa || !pRtosLogBufSize || !pRtosLogBufHead || !pRtosLogBufTail)
    {
        printk(KERN_ERR "%s: Fail to get rtos info\n", __func__);
        return;
    }

    if (*pRtosLogBufTail == *pRtosLogBufHead)
        return;

    pRtosLogBuf = (char *)CamOsMemMap(drv_rtos_info_va_to_pa((unsigned long)*pRtosLogBufVa), *pRtosLogBufSize, 0);
    if (!pRtosLogBuf)
        printk(KERN_ERR "%s: CamOsMemMap fail\n", __func__);

    if (*pRtosLogBufTail < *pRtosLogBufHead)
    {
        g_rtos_log_size = *pRtosLogBufHead - *pRtosLogBufTail;
        g_rtos_log_buf  = CamOsMemAlloc(g_rtos_log_size);
        memcpy(g_rtos_log_buf, pRtosLogBuf + *pRtosLogBufTail, g_rtos_log_size);
    }
    else
    {
        g_rtos_log_size = *pRtosLogBufSize - *pRtosLogBufTail + *pRtosLogBufHead;
        g_rtos_log_buf  = CamOsMemAlloc(g_rtos_log_size);
        memcpy(g_rtos_log_buf, pRtosLogBuf + *pRtosLogBufTail, *pRtosLogBufSize - *pRtosLogBufTail);
        memcpy(g_rtos_log_buf + *pRtosLogBufSize - *pRtosLogBufTail, pRtosLogBuf, *pRtosLogBufHead);
    }
    CamOsMemUnmap(pRtosLogBuf, *pRtosLogBufSize);
}

static void _drv_remote_os_ctrl_get_rtos_timestamp(void)
{
    struct timecrecord *pRtosTimestampSrc = NULL;
    void *              pRtosTimestampDes = NULL;

    if (g_rtos_timestamp_record)
        return;

    pRtosTimestampSrc = (struct timecrecord *)drv_rtos_info_get_rtosTimestampRecord();
    if (!pRtosTimestampSrc)
    {
        printk(KERN_ERR "[ERROR] %s: Fail to get Rtos timestamp record source\n", __func__);
        return;
    }

    pRtosTimestampDes = CamOsMemAlloc(sizeof(struct timecrecord));
    if (!pRtosTimestampDes)
    {
        printk(KERN_ERR "[ERROR] %s: Fail to alloc buffer for Rtos timestamp record\n", __func__);
        return;
    }

    memcpy(pRtosTimestampDes, pRtosTimestampSrc, sizeof(struct timecrecord));
    g_rtos_timestamp_record = pRtosTimestampDes;
}

static void _drv_remote_os_ctrl_take_over_rtos_core(void)
{
    recode_timestamp(__LINE__, "Take over Rtos core");

    CamOsTsemDown(&tSemRtosLog);
    _drv_remote_os_ctrl_get_rtos_log();
    CamOsTsemUp(&tSemRtosLog);

    _drv_remote_os_ctrl_get_rtos_timestamp();

    if (!cpu_online(RTOS_CORE_ID))
        cpu_up(RTOS_CORE_ID);
}

static int _drv_remote_os_ctrl_waiting_for_rtos_shutdown(void *pUserData)
{
    static u8 enter_cnt            = 0;
    bool      isRtosShutdownDone   = 0;
    u32       wait_rtos_timeout_ms = *(u32 *)pUserData;

    if (enter_cnt)
        return 0;

    enter_cnt++;

    if (CamOsTsemTimedDown(&tSemShutdownDone, wait_rtos_timeout_ms) == CAM_OS_TIMEOUT)
    {
        printk(KERN_ERR "%s: RTOS hasn't been shutdown. Send shutdown force command\n", __func__);
        CamInterOsLwNotify(LW_NOTIFY_RTOS_SHUTDOWN_FORCE_ID, 10);
        if (CamOsTsemTimedDown(&tSemShutdownDone, wait_rtos_timeout_ms) == CAM_OS_TIMEOUT)
            printk(KERN_ERR "%s: Fail to shutdown RTOS forcibly\n", __func__);
        else
            isRtosShutdownDone = 1;
    }
    else
        isRtosShutdownDone = 1;

    CamOsTsemDeinit(&tSemShutdownDone);
    _drv_remote_os_ctrl_call_cb_func(isRtosShutdownDone);

    return 0;
}

/* After some application call CamInterOsLwNotify(LW_NOTIFY_LINUX_LIGHTNING_ID, ...) to
 * shutdown Rtos, it should call drv_remote_os_ctrl_handle_shutdowned_rtos() too. This
 * functions will wait for RTOS shutdown done and then get its log and call all callback
 * functions registed in lighnting driver.
 *
 * @param  wait_rtos_timeout_ms[in] timeout for rtos shutdown
 * @return nothing
 */
void drv_remote_os_ctrl_handle_shutdowned_rtos(u32 wait_rtos_timeout_ms)
{
    CamOsThread tThread;
    static u32  static_wait_rtos_timeout_ms = 0;

    static_wait_rtos_timeout_ms = wait_rtos_timeout_ms;

    CamOsThreadCreate(&tThread, NULL, (void *)_drv_remote_os_ctrl_waiting_for_rtos_shutdown,
                      &static_wait_rtos_timeout_ms);
}
EXPORT_SYMBOL(drv_remote_os_ctrl_handle_shutdowned_rtos);

static int _drv_remote_os_ctrl_take_over_rtos_core_thread(void *pUserData)
{
    CamOsTsemDown(&tSemTakeOverRtosCore);
    CamOsTsemDeinit(&tSemTakeOverRtosCore);

    _drv_remote_os_ctrl_take_over_rtos_core();

    return 0;
}

static int _drv_remote_os_ctrl_init(void)
{
    char  proc_name[32]     = {'\0'};
    bool *pRtosShutdownDone = NULL;

    CamOsTsemInit(&tSemShutdownDone, 0);
    CamOsTsemInit(&tSemRtosLog, 1);

    proc_mkdir("remote_os_ctrl", NULL);
    snprintf(proc_name, sizeof(proc_name), "remote_os_ctrl/rtos_log");
    proc_create(proc_name, 0, NULL, &proc_remote_os_ctrl_rtos_log_operations);
    snprintf(proc_name, sizeof(proc_name), "remote_os_ctrl/shutdown_rtos");
    proc_create(proc_name, 0, NULL, &proc_remote_os_ctrl_shutdown_rtos_operations);

    pRtosShutdownDone = (bool *)drv_rtos_info_get_rtosShutdownDone();
    if (!(*pRtosShutdownDone))
    {
        CamOsThread tThread;

        CamOsTsemInit(&tSemTakeOverRtosCore, 0);
        CamOsThreadCreate(&tThread, NULL, (void *)_drv_remote_os_ctrl_take_over_rtos_core_thread, NULL);

        CamInterOsLwNotifyReg(LW_NOTIFY_LINUX_LIGHTNING_ID, _drv_remote_os_ctrl_rtos_to_linux_handler, "LGHTNG_R2L");
        CamInterOsLwNotify(LW_NOTIFY_RTOS_LINUX_READY_ID, 10);
    }
    else
    {
        CamOsTsemUp(&tSemShutdownDone);
        _drv_remote_os_ctrl_take_over_rtos_core();
    }

    return platform_driver_register(&remote_os_ctrl_platform_driver);
}
fs_initcall(_drv_remote_os_ctrl_init);

#else

u8 drv_remote_os_ctrl_cb_reg(E_REMOTE_OS_CTRL_CB_ID id, void (*func)(bool isRtosShutdownDone), const char *name)
{
    return 0;
}
EXPORT_SYMBOL(drv_remote_os_ctrl_cb_reg);

u8 drv_remote_os_ctrl_cb_dereg(E_REMOTE_OS_CTRL_CB_ID id)
{
    return 0;
}
EXPORT_SYMBOL(drv_remote_os_ctrl_cb_dereg);

void drv_remote_os_ctrl_handle_shutdowned_rtos(u32 wait_rtos_timeout_ms) {}
EXPORT_SYMBOL(drv_remote_os_ctrl_handle_shutdowned_rtos);

#endif
