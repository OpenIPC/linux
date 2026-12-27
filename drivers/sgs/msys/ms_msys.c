/*
 * ms_msys.c- Sgs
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
/*
 * mdrv_system.c
 *
 *  Created on: 2012/9/21
 *      Author: Administrator
 */
#include <asm/uaccess.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/errno.h>
#include <linux/dma-mapping.h> /* for dma_alloc_coherent */
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/ctype.h>
#include <linux/swap.h>
#include <linux/vmalloc.h>
#include <linux/delay.h>
#include <linux/seq_file.h>
#include <linux/compaction.h>
#include <linux/version.h>
#include <asm/cacheflush.h>
#include <linux/kthread.h>
#include <linux/sched.h>
#include <linux/kernel.h>
#include <uapi/linux/types.h>
#include <linux/err.h>
#include <linux/cpumask.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/ktime.h>
#include <linux/of_device.h>
#include <linux/freezer.h>
#include <linux/atomic.h>
#include "ms_platform.h"
#include "registers.h"
#include "mdrv_msys_io_st.h"
#include "mdrv_msys_io.h"
#include "platform_msys.h"
#include "mdrv_verchk.h"
#include "drv_gpio.h"
#include "ms_msys.h"
#include "suspend_info.h"

#ifdef CONFIG_SGS_CPU_FREQ
#include "tsensor.h"
#endif
#include "cam_os_wrapper.h"
#include "cam_device_wrapper.h"

#ifdef CONFIG_SGS_RISCV
#include "drv_riscv.h"
#endif

#ifdef CONFIG_SGS_PROFILING_TIME
#include "prof.h"
#endif

#ifdef CONFIG_OPTEE
#include "sgs_smc.h"
#endif

//#define CONFIG_MS_SYSTEM_PART_STRING /*used to in I3*/
//#define CONFIG_MSYS_REQUEST_PROC  /*used to in I3*/
//#define CONFIG_MSYS_KFILE_API /*used to in I3*/
//#define CONFIG_IOCTL_MSYS_MIU_PROTECT /*used to in I3*/
//#define CONFIG_MS_US_TICK_API
//#define CONFIG_MS_PIU_TICK_API
#define CONFIG_IOCTL_MSYS_USER_TO_PHYSICAL
#define CONFIG_IOCTL_MSYS_DMEM
#define CONFIG_IOCTL_MSYS_GET_UDID
#define CONFIG_IOCTL_MSYS_ADDR_TRANS
#define CONFIG_IOCTL_FLUSH_CACHE
//#define CONFIG_IOCTL_IPCM_USELESS

#define MSYS_DEBUG    0
#define MINOR_SYS_NUM 128
#define MAJOR_SYS_NUM 233

#define ERR_INPUT_PERCENT      3
#define SWITCH_LOAD_AND_MEMCPY 4
#define SWITCH_MEMCPY_ONLY     3
#define SWITCH_LOAD_ONLY       2
#define LOADTASK_SIZE          16

#if MSYS_DEBUG
#define MSYS_PRINT(fmt, args...) printk("[MSYS] " fmt, ##args)
#else
#define MSYS_PRINT(fmt, args...)
#endif

#define MSYS_ERROR(fmt, args...) printk(KERN_ERR "MSYS: " fmt, ##args)
#define MSYS_WARN(fmt, args...)  printk(KERN_WARNING "MSYS: " fmt, ##args)
#define MSYS_DBG(fmt, args...)   printk(KERN_DEBUG "MSYS: " fmt, ##args)

static int  msys_open(struct inode *inode, struct file *filp);
static int  msys_release(struct inode *inode, struct file *filp);
static long msys_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
#ifdef CONFIG_COMPAT
static long msys_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg);
#endif

typedef struct
{
    MSYS_PROC_DEVICE       proc_dev;
    void *                 proc_addr;
    struct proc_dir_entry *proc_entry;
    struct list_head       list;
} proc_info_list;

#ifdef CONFIG_MSYS_REQUEST_PROC
static int msys_request_proc_attr(MSYS_PROC_ATTRIBUTE *proc_attr);
static int msys_release_proc_attr(MSYS_PROC_ATTRIBUTE *proc_attr);
static int msys_request_proc_dev(MSYS_PROC_DEVICE *proc_dev);
static int msys_release_proc_dev(MSYS_PROC_DEVICE *proc_dev);
#endif

static struct file_operations msys_fops = {
    .owner          = THIS_MODULE,
    .open           = msys_open,
    .release        = msys_release,
    .unlocked_ioctl = msys_ioctl,
#ifdef CONFIG_COMPAT
    .compat_ioctl = msys_compat_ioctl,
#endif
};

struct miscdevice sys_dev = {
    .minor = MINOR_SYS_NUM,
    .name  = "msys",
    .fops  = &msys_fops,
};

#ifdef CONFIG_MS_SYSTEM_PART_STRING
static unsigned char data_part_string[32]   = {0};
static unsigned char system_part_string[32] = {0};
static unsigned char sgs_property_path[32]  = "/data";
#endif

static u64           sys_dma_mask = 0xffffffffUL;
struct list_head     kept_mem_head;
struct list_head     fixed_mem_head;
static struct mutex  dmem_mutex;
static unsigned char fixed_dmem_enabled   = 0;
static unsigned char dmem_realloc_enabled = 0;
static unsigned int  dmem_retry_count     = 16;

struct dmem_info_list
{
    struct list_head list;
    MSYS_DMEM_INFO   dmem_info;
};

// static void *mm_mem_virt = NULL; /* virtual address of frame buffer 1 */

static int msys_open(struct inode *inode, struct file *filp)
{
    //    printk(KERN_WARNING"%s():\n", __FUNCTION__);
    return 0;
}

static int msys_release(struct inode *inode, struct file *filp)
{
    //    MSYS_PRINT(KERN_WARNING"%s():\n", __FUNCTION__);
    return 0;
}

int msys_fix_dmem(char *name)
{
    int                    err = 0;
    struct list_head *     ptr;
    struct dmem_info_list *entry, *match_entry;
    match_entry = NULL;

    mutex_lock(&dmem_mutex);

    if (name != NULL && name[0] != 0)
    {
        struct dmem_info_list *new = NULL;
        list_for_each(ptr, &fixed_mem_head)
        {
            entry = list_entry(ptr, struct dmem_info_list, list);
            if (0 == strncmp(entry->dmem_info.name, name, strnlen(name, 31)))
            {
                match_entry = entry;
                goto BEACH;
            }
        }

        new = (struct dmem_info_list *)kmalloc(sizeof(struct dmem_info_list), GFP_KERNEL);
        if (new == NULL)
        {
            MSYS_ERROR("allocate memory for fixed_mem_list entry error\n");
            err = -ENOMEM;
            goto BEACH;
        }
        memset(new->dmem_info.name, 0, 32);
        memcpy(new->dmem_info.name, name, strnlen(name, 31));
        // memcpy(&new->dmem_info,&mem_info,sizeof(MSYS_DMEM_INFO));

        list_add(&new->list, &fixed_mem_head);
    }

BEACH:
    mutex_unlock(&dmem_mutex);
    return err;
}
EXPORT_SYMBOL(msys_fix_dmem);

int msys_unfix_dmem(char *name)
{
    // MSYS_DMEM_INFO mem_info;
    struct list_head *     ptr;
    struct dmem_info_list *entry, *match_entry;
    match_entry = NULL;

    mutex_lock(&dmem_mutex);

    if (name != NULL && name[0] != 0)
    {
        list_for_each(ptr, &fixed_mem_head)
        {
            entry = list_entry(ptr, struct dmem_info_list, list);
            if (0 == strncmp(entry->dmem_info.name, name, strnlen(name, 31)))
            {
                match_entry = entry;
                break;
            }
        }
    }

    if (match_entry != NULL)
    {
        list_del_init(&match_entry->list);
        kfree(match_entry);
    }

    // BEACH:
    mutex_unlock(&dmem_mutex);
    return 0;
}
EXPORT_SYMBOL(msys_unfix_dmem);

int msys_find_dmem_by_phys(unsigned long long phys, MSYS_DMEM_INFO *mem_info)
{
    // MSYS_DMEM_INFO mem_info;
    struct list_head *     ptr;
    struct dmem_info_list *entry;

    int res = -EINVAL;

    mutex_lock(&dmem_mutex);

    if (0 != phys)
    {
        list_for_each(ptr, &kept_mem_head)
        {
            entry = list_entry(ptr, struct dmem_info_list, list);
            if ((entry->dmem_info.phys <= phys) && phys < (entry->dmem_info.phys + entry->dmem_info.length))
            {
                memcpy(mem_info, &entry->dmem_info, sizeof(MSYS_DMEM_INFO));
                res = 0;
                goto BEACH;
                ;
            }
        }
    }

BEACH:
    mutex_unlock(&dmem_mutex);
    return res;
}
EXPORT_SYMBOL(msys_find_dmem_by_phys);

int msys_find_dmem_by_name(const char *name, MSYS_DMEM_INFO *mem_info)
{
    struct list_head *     ptr;
    struct dmem_info_list *entry, *match_entry = NULL;
    int                    res = -EINVAL;

    mutex_lock(&dmem_mutex);

    if (name != NULL && name[0] != 0)
    {
        list_for_each(ptr, &kept_mem_head)
        {
            entry = list_entry(ptr, struct dmem_info_list, list);
            res   = strncmp(entry->dmem_info.name, name, strnlen(name, 31));
            if (0 == res)
            {
                // MSYS_ERROR("%s: Find name\n", __func__);
                match_entry = entry;
                break;
            }
        }
    }
    else
    {
        MSYS_ERROR("%s: Invalid name\n", __func__);
    }

    if (match_entry != NULL)
    {
        memcpy(mem_info, &match_entry->dmem_info, sizeof(MSYS_DMEM_INFO));
    }
    else
    {
        memset(mem_info->name, 0, 32);
    }

    mutex_unlock(&dmem_mutex);

    return res;
}

int msys_release_dmem(MSYS_DMEM_INFO *mem_info)
{
    // MSYS_DMEM_INFO mem_info;
    struct list_head *     ptr;
    struct dmem_info_list *entry, *match_entry;

    int dmem_fixed = 0;

    mutex_lock(&dmem_mutex);
    match_entry = NULL;

    //  MSYS_PRINT("\nFREEING DMEM [%s]\n\n",mem_info->name);
    if (mem_info->name[0] != 0)
    {
        list_for_each(ptr, &kept_mem_head)
        {
            int res = 0, c_size = 0;
            entry  = list_entry(ptr, struct dmem_info_list, list);
            c_size = strlen(mem_info->name) >= strlen(entry->dmem_info.name) ? strlen(mem_info->name)
                                                                             : strlen(entry->dmem_info.name);
            res    = strncmp(entry->dmem_info.name, mem_info->name, c_size);
            //          MSYS_PRINT("DMEM0 [%s],%s %d\n",entry->dmem_info.name,match_entry->dmem_info.name,res);
            if (0 == res)
            {
                match_entry = entry;
                break;
            }
        }
    }

    if (match_entry == NULL && (0 != mem_info->phys))
    {
        MSYS_ERROR("WARNING!! DMEM [%s]@0x%*llX can not be found by name, try to find by phys address\n",
                   mem_info->name, 16, mem_info->phys);
        list_for_each(ptr, &kept_mem_head)
        {
            entry = list_entry(ptr, struct dmem_info_list, list);
            if (entry->dmem_info.phys == mem_info->phys)
            {
                match_entry = entry;
                break;
            }
        }
    }

    if (match_entry == NULL)
    {
        MSYS_ERROR("DMEM [%s]@0x%0*llX not found, skipping release...\n", mem_info->name, 16, mem_info->phys);
        goto BEACH;
    }

    if (fixed_dmem_enabled)
    {
        // check if entry is fixed
        list_for_each(ptr, &fixed_mem_head)
        {
            int res = 0;
            entry   = list_entry(ptr, struct dmem_info_list, list);
            res     = strcmp(entry->dmem_info.name, match_entry->dmem_info.name);
            if (0 == res)
            {
                dmem_fixed = 1;
                MSYS_PRINT("DMEM [%s]@0x%0*llX is fixed, skipping release...\n", match_entry->dmem_info.name, 16,
                           match_entry->dmem_info.phys);
                goto BEACH;
            }
        }
    }

    dma_free_coherent(sys_dev.this_device, PAGE_ALIGN(match_entry->dmem_info.length),
                      (void *)(uintptr_t)match_entry->dmem_info.kvirt, match_entry->dmem_info.phys);

    MSYS_PRINT("DMEM [%s]@0x%0*llX successfully released\n", match_entry->dmem_info.name, 16,
               match_entry->dmem_info.phys);

    list_del_init(&match_entry->list);
    kfree(match_entry);

BEACH:
    mutex_unlock(&dmem_mutex);
    return 0;
}
EXPORT_SYMBOL(msys_release_dmem);

int msys_request_dmem(MSYS_DMEM_INFO *mem_info)
{
    dma_addr_t phys_addr;
    int        err   = 0;
    int        retry = 0;

    if (mem_info->name[0] == 0 || strlen(mem_info->name) > 31)
    {
        MSYS_ERROR("Invalid DMEM name!! Either garbage or empty name!!\n");
        return -EINVAL;
    }

    /*if(mem_info->length<=0)
    {
        MSYS_ERROR( "Invalid DMEM length!! [%s]:0x%08X\n",mem_info->name,(unsigned int)mem_info->length);
        return -EFAULT;
    }*/

    MSYS_DBG("DMEM request: [%s]:0x%08X\n", mem_info->name, (unsigned int)mem_info->length);

    mutex_lock(&dmem_mutex);
    //  if(mem_info->name[0]!=0)
    {
        struct list_head *     ptr;
        struct dmem_info_list *entry;

        list_for_each(ptr, &kept_mem_head)
        {
            entry = list_entry(ptr, struct dmem_info_list, list);
            if (0 == strcmp(entry->dmem_info.name, mem_info->name))
            {
                if (dmem_realloc_enabled && (entry->dmem_info.length != mem_info->length))
                {
                    MSYS_DBG("dmem realloc %s", entry->dmem_info.name);
                    dma_free_coherent(sys_dev.this_device, PAGE_ALIGN(entry->dmem_info.length),
                                      (void *)(uintptr_t)entry->dmem_info.kvirt, entry->dmem_info.phys);
                    MSYS_DBG("DMEM [%s]@0x%0*llX successfully released\n", entry->dmem_info.name, 16,
                             entry->dmem_info.phys);
                    list_del_init(&entry->list);
                    break;
                }

                memcpy(mem_info, &entry->dmem_info, sizeof(MSYS_DMEM_INFO));
                MSYS_DBG("DMEM kept entry found: name=%s, phys=0x%0*llX, length=0x%08X\n", mem_info->name, 16,
                         mem_info->phys, (unsigned int)mem_info->length);
                goto BEACH_ENTRY_FOUND;
            }
        }

        // MSYS_PRINT(KERN_WARNING"can not found kept direct requested memory entry name=%s\n",mem_info.name);
    }
    //  else
    //  {
    //      MSYS_PRINT("    !!ERROR!! Anonymous DMEM request is forbidden !!\n");
    //      return -EFAULT;
    //  }

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 10, 0)
#if defined(CONFIG_64BIT) || defined(CONFIG_ARM_LPAE)
    /* new kernel version will bypass one-page size of allocations from the CMA.
     * But some IP of SGS need to allocate in CMA.
     * So, we change the size to two pages if it is no more than one page.
     */
    if (mem_info->length <= PAGE_SIZE)
    {
        mem_info->length = PAGE_SIZE << 1;
        MSYS_DBG("DMEM request alignment: [%s]:0x%08X\n", mem_info->name, (unsigned int)mem_info->length);
    }
#endif
#endif
    while (!(mem_info->kvirt =
                 dma_alloc_coherent(sys_dev.this_device, PAGE_ALIGN(mem_info->length), &phys_addr, GFP_KERNEL)))
    {
        if (retry >= dmem_retry_count)
        {
            MSYS_ERROR("unable to allocate direct memory\n");
            err = -ENOMEM;
            goto BEACH_ALLOCATE_FAILED;
        }
        MSYS_ERROR("retry ALLOC_DMEM %d [%s]:0x%08X\n", retry, mem_info->name, (unsigned int)mem_info->length);
        sysctl_compaction_handler(NULL, 1, NULL, NULL, NULL);
        msleep(1000);
        retry++;
    }

    mem_info->phys = (u64)phys_addr;

    {
        struct dmem_info_list *new = (struct dmem_info_list *)kmalloc(sizeof(struct dmem_info_list), GFP_KERNEL);
        if (new == NULL)
        {
            MSYS_ERROR("allocate memory for mem_list entry error\n");
            err = -ENOMEM;
            goto BEACH;
        }

        memset(new->dmem_info.name, 0, 32);
        memcpy(&new->dmem_info, mem_info, sizeof(MSYS_DMEM_INFO));

        list_add(&new->list, &kept_mem_head);
    }

    if (retry)
    {
        MSYS_DBG("DMEM request: [%s]:0x%08X success, @0x%0*llX (retry=%d)\n", mem_info->name,
                 (unsigned int)mem_info->length, 16, mem_info->phys, retry);
    }
    else
    {
        MSYS_DBG("DMEM request: [%s]:0x%08X success, CPU phy:@0x%0*llX, virt:@%p\n", mem_info->name,
                 (unsigned int)mem_info->length, 16, mem_info->phys, mem_info->kvirt);
    }

BEACH:
    if (err == -ENOMEM)
    {
        msys_release_dmem(mem_info);
    }

BEACH_ALLOCATE_FAILED:
BEACH_ENTRY_FOUND:
    if (err)
    {
        MSYS_ERROR("DMEM request: [%s]:0x%08X FAILED!! (retry=%d)\n", mem_info->name, (unsigned int)mem_info->length,
                   retry);
    }

    mutex_unlock(&dmem_mutex);
    return err;
}
EXPORT_SYMBOL(msys_request_dmem);

#ifdef CONFIG_MS_PIU_TICK_API
unsigned int get_PIU_tick_count(void)
{
    return (INREG16(0x1F006050) | (INREG16(0x1F006054) << 16));
}

EXPORT_SYMBOL(get_PIU_tick_count);

static ssize_t PIU_T_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%X\n", get_PIU_tick_count());

    return (str - buf);
}

DEVICE_ATTR(PIU_T, 0444, PIU_T_show, NULL);
#endif

#ifdef CONFIG_IOCTL_MSYS_USER_TO_PHYSICAL
int msys_user_to_physical(unsigned long addr, unsigned long *phys)
{
    unsigned long paddr = 0;
    struct page * page;
    down_read(&current->mm->mmap_sem);
    // if (get_user_pages(current, current->mm, addr, 1, 1, 0, &page, NULL) <= 0)//3.18
    if (get_user_pages(addr, 1, FOLL_WRITE, &page, NULL) <= 0)
    {
        up_read(&current->mm->mmap_sem);
        printk(KERN_WARNING "ERR!!\n");
        return -EINVAL;
    }
    up_read(&current->mm->mmap_sem);

    paddr = page_to_phys(page) + offset_in_page(addr);
    put_page(page);

    *phys = paddr;
    //	if(paddr>0x21E00000)
    //	{
    //		printk(KERN_WARNING"\nKXX:0x%08X,0x%08X\n",(unsigned int)addr,(unsigned int)paddr);
    //	}

    return 0;
}
EXPORT_SYMBOL(msys_user_to_physical);
#endif

#ifdef CONFIG_IOCTL_MSYS_DMEM
int msys_find_dmem_by_name_verchk(unsigned long arg)
{
    MSYS_DMEM_INFO mem_info;
    int            err = 0;
    if (copy_from_user((void *)&mem_info, (void __user *)arg, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(mem_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(mem_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       mem_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(mem_info.VerChk_Size), sizeof(MSYS_DMEM_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_DMEM_INFO), (mem_info.VerChk_Size));
            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    err = msys_find_dmem_by_name(mem_info.name, &mem_info);
    if (err)
    {
        // return -ENOENT;
    }

    if (copy_to_user((void __user *)arg, (void *)&mem_info, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    return 0;
}

int msys_request_dmem_verchk(unsigned long arg)
{
    MSYS_DMEM_INFO mem_info;
    int            err = 0;
    if (copy_from_user((void *)&mem_info, (void __user *)arg, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(mem_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(mem_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       mem_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(mem_info.VerChk_Size), sizeof(MSYS_DMEM_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_DMEM_INFO), (mem_info.VerChk_Size));
            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    mem_info.name[sizeof(mem_info.name) - 1] = '\0';
    err                                      = msys_request_dmem(&mem_info);
    if (err)
    {
        // MSYS_ERROR("request direct memory failed!!\n" );
        return err;
    }

    if (copy_to_user((void __user *)arg, (void *)&mem_info, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    return 0;
}

int msys_release_dmem_verchk(unsigned long arg)
{
    MSYS_DMEM_INFO mem_info;
    if (copy_from_user((void *)&mem_info, (void __user *)arg, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(mem_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(mem_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       mem_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(mem_info.VerChk_Size), sizeof(MSYS_DMEM_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_DMEM_INFO), (mem_info.VerChk_Size));
            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    mem_info.name[sizeof(mem_info.name) - 1] = '\0';
    return msys_release_dmem(&mem_info);
}
#endif

int msys_flush_cache(unsigned long arg)
{
    MSYS_DUMMY_INFO info;
    if (copy_from_user((void *)&info, (void __user *)arg, sizeof(MSYS_DUMMY_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(info.VerChk_Size), sizeof(MSYS_DUMMY_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_DUMMY_INFO), (info.VerChk_Size));

            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

#ifndef CONFIG_ARM64
    Chip_Flush_CacheAll();
#endif

    return 0;
}

#ifdef CONFIG_IOCTL_MSYS_ADDR_TRANS
int msys_addr_translation_verchk(unsigned long arg, bool direction)
{
    MSYS_ADDR_TRANSLATION_INFO addr_info;

    if (copy_from_user((void *)&addr_info, (void __user *)arg, sizeof(addr_info)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(addr_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(addr_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       addr_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(addr_info.VerChk_Size), sizeof(MSYS_ADDR_TRANSLATION_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_ADDR_TRANSLATION_INFO), (addr_info.VerChk_Size));

            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    if (direction)
    {
        addr_info.addr = Chip_MIU_to_Phys(addr_info.addr);
    }
    else
    {
        addr_info.addr = Chip_Phys_to_MIU(addr_info.addr);
    }

    if (copy_to_user((void __user *)arg, (void *)&addr_info, sizeof(addr_info)))
    {
        return -EFAULT;
    }

    return 0;
}
#endif

int msys_get_riu_map_verchk(unsigned long arg)
{
    MSYS_MMIO_INFO mmio_info;
    if (copy_from_user((void *)&mmio_info, (void __user *)arg, sizeof(MSYS_MMIO_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(mmio_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&mmio_info, IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       mmio_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(mmio_info.VerChk_Size), sizeof(MSYS_MMIO_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_MMIO_INFO), (mmio_info.VerChk_Size));

            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    mmio_info.addr = Chip_Get_RIU_Phys();
    mmio_info.size = Chip_Get_RIU_Size();
    if (copy_to_user((void __user *)arg, (void *)&mmio_info, sizeof(MSYS_MMIO_INFO)))
    {
        return -EFAULT;
    }

    return 0;
}

#ifdef CONFIG_IOCTL_MSYS_DMEM
int msys_fix_dmem_verchk(unsigned long arg)
{
    MSYS_DMEM_INFO mem_info;
    int            err = 0;
    if (copy_from_user((void *)&mem_info, (void __user *)arg, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(mem_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(mem_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       mem_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(mem_info.VerChk_Size), sizeof(MSYS_DMEM_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_DMEM_INFO), (mem_info.VerChk_Size));
            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }
    err = msys_fix_dmem(mem_info.name);
    if (err)
    {
        MSYS_ERROR("fix direct memory failed!! %s\n", mem_info.name);
        return err;
    }

    return 0;
}

int msys_unfix_dmem_verchk(unsigned long arg)
{
    MSYS_DMEM_INFO mem_info;
    int            err = 0;
    if (copy_from_user((void *)&mem_info, (void __user *)arg, sizeof(MSYS_DMEM_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(mem_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(mem_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       mem_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(mem_info.VerChk_Size), sizeof(MSYS_DMEM_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_DMEM_INFO), (mem_info.VerChk_Size));
            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    err = msys_unfix_dmem(mem_info.name);
    if (err)
    {
        MSYS_ERROR("unfix direct memory failed!! %s\n", mem_info.name);
        return err;
    }

    return 0;
}
#endif

#ifdef CONFIG_IOCTL_MSYS_MIU_PROTECT
int msys_miu_protect_verchk(unsigned long arg)
{
    MSYS_MIU_PROTECT_INFO protect_info;
    u64                   miu_addr_start;
    u64                   miu_addr_end;
    u32                   start_unit, end_unit;
    u8                    i = 0;

    if (copy_from_user((void *)&protect_info, (void __user *)arg, sizeof(MSYS_MIU_PROTECT_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(protect_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(protect_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       protect_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }
        else
        {
            if (CHK_VERCHK_SIZE(&(protect_info.VerChk_Size), sizeof(MSYS_MIU_PROTECT_INFO)) == 0)
            {
                VERCHK_ERR("\n\33[1;31m[%s] struct size(%04x) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                           sizeof(MSYS_MIU_PROTECT_INFO), (((MSYS_MIU_PROTECT_INFO __user *)arg)->VerChk_Size));
                return -EINVAL;
            }
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    miu_addr_start = Chip_Phys_to_MIU(protect_info.phys);
    miu_addr_end   = Chip_Phys_to_MIU(protect_info.phys + protect_info.length) - 1;

    /*check 8KB align*/
    if (miu_addr_start & (0x2000 - 1))
    {
        MSYS_WARN("MIU protect start=0x%08X is not 8KB aligned!\n", (u32)miu_addr_start);
    }

    start_unit = (u32)((miu_addr_start & ~(0x2000 - 1)) >> 13); // 8KB unit

    OUTREG16(BASE_REG_MIU_PA + REG_ID_60, (u16)(start_unit & 0xFFFF));
    OUTREG16(BASE_REG_MIU_PA + REG_ID_68, (INREG16(BASE_REG_MIU_PA + REG_ID_68)) | ((start_unit >> 16) & 0x3));

    /*check 8KB align*/
    if ((miu_addr_end & (0x2000 - 1)) != (0x2000 - 1))
    {
        MSYS_WARN("MIU protect end=0x%08X is not 8KB aligned!\n", (u32)miu_addr_end);
    }

    end_unit = (u32)((miu_addr_end & ~(0x2000 - 1)) >> 13); // 8KB unit

    OUTREG16(BASE_REG_MIU_PA + REG_ID_61, (u16)(end_unit & 0xFFFF));
    OUTREG16(BASE_REG_MIU_PA + REG_ID_68, (INREG16(BASE_REG_MIU_PA + REG_ID_68)) | (((end_unit >> 16) & 0x3) << 2));

    printk("\n\tMIU protect start=0x%08X\n", start_unit << 13);
    printk("\tMIU protect end=0x%08X\n", ((end_unit + 1) << 13) - 1);
    printk("\tMIU protect id=");

    do
    {
        OUTREG16(BASE_REG_MIU_PA + REG_ID_17 + (i * 2),
                 (protect_info.id[i] & 0x7F) | (protect_info.id[i + 1] & 0x7F) << 8);
        printk(" 0x%02X 0x%02X", protect_info.id[i], protect_info.id[i + 1]);
        i += 2;
    } while (protect_info.id[i] != 0x00 && i < 16);

    printk("\n");

    OUTREG16(BASE_REG_MIU_PA + REG_ID_10, 0xFFFF); // for test, we set all id enable

    if (protect_info.w_protect)
        SETREG16(BASE_REG_MIU_PA + REG_ID_69, BIT0);
    if (protect_info.r_protect)
        SETREG16(BASE_REG_MIU_PA + REG_ID_69, BIT4);
    if (protect_info.inv_protect)
        SETREG16(BASE_REG_MIU_PA + REG_ID_69, BIT8);

    printk("\tMIU protect W_protect=%d\n", protect_info.w_protect);
    printk("\tMIU protect R_protect=%d\n", protect_info.r_protect);
    printk("\tMIU protect INV_protect=%d\n", protect_info.inv_protect);

    return 0;
}
#endif

#ifdef CONFIG_MS_SYSTEM_PART_STRING
int msys_string_verchk(unsigned long arg, unsigned int op)
{
    MSYS_STRING_INFO info;

    if (copy_from_user((void *)&info, (void __user *)arg, sizeof(MSYS_STRING_INFO)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }
        else
        {
            if (CHK_VERCHK_SIZE(&(info.VerChk_Size), sizeof(MSYS_STRING_INFO)) == 0)
            {
                VERCHK_ERR("\n\33[1;31m[%s] struct size(%04x) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                           sizeof(MSYS_STRING_INFO), (info.VerChk_Size));

                return -EINVAL;
            }
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EINVAL;
    }

    if (op == 0)
    {
        if (copy_to_user(&(((MSYS_STRING_INFO __user *)arg)->str[0]), (void *)system_part_string,
                         sizeof(system_part_string)))
        {
            return -EFAULT;
        }
    }
    else if (op == 1)
    {
        if (copy_to_user(&(((MSYS_STRING_INFO __user *)arg)->str[0]), (void *)data_part_string,
                         sizeof(data_part_string)))
        {
            return -EFAULT;
        }
    }
    else if (op == 2)
    {
        if (copy_to_user(&(((MSYS_STRING_INFO __user *)arg)->str[0]), (void *)sgs_property_path,
                         sizeof(sgs_property_path)))
        {
            return -EFAULT;
        }
    }
    else if (op == 3)
    {
        if (copy_from_user((void *)sgs_property_path, &(((MSYS_STRING_INFO __user *)arg)->str[0]),
                           sizeof(sgs_property_path)))
        {
            return -EFAULT;
        }
        printk("set sgs_property_path=%s\n", sgs_property_path);
    }
    else
    {
        MSYS_ERROR("[%s] unsupport op=%d!!\n", __FUNCTION__, op);
        return -EINVAL;
    }

    return 0;
}
#endif

int msys_read_uuid(unsigned long long *udid)
{
    *udid = (u64)INREG16(BASE_REG_OTP2_PA + REG_ID_7C) | ((u64)INREG16(BASE_REG_OTP2_PA + REG_ID_7D) << 16)
            | ((u64)INREG16(BASE_REG_OTP2_PA + REG_ID_7E) << 32) | ((u64)INREG16(BASE_REG_OTP2_PA + REG_ID_7F) << 48);
    return 0;
}
EXPORT_SYMBOL(msys_read_uuid);

static char *known_boot_reason[ANDR_BOOT_REASON_TYPES] = {
    [ANDR_BOOT_REASON_COLD] = "cold",         [ANDR_BOOT_REASON_HARD] = "hard",     [ANDR_BOOT_REASON_WARM] = "warm",
    [ANDR_BOOT_REASON_WATCHDOG] = "watchdog", [ANDR_BOOT_REASON_REBOOT] = "reboot",
};

static uint16_t msys_trans_reboot_cmd(const char *cmd)
{
    /*
     * TODO: deal cmd then pass cold/warm/hard to
     * bootloader after bootloader need deal those
     * boot/reboot status.
     * now only pass "hard" to bootloader.
     */
    return ANDR_BOOT_REASON_HARD;
}

void msys_set_rebootType(const char *cmd)
{
    uint16_t reg_val = 0;

    reg_val = msys_trans_reboot_cmd(cmd);
    SETREG16(BASE_REG_PMPOR_PA + REG_ID_01, reg_val);
    // remove later
    SETREG16(BASE_REG_WDT_PA + REG_ID_02, BIT0);
}
EXPORT_SYMBOL(msys_set_rebootType);

const char *msys_get_reboot_type(void)
{
    uint16_t reg_val;
    int      reason;

    reg_val = INREG16(BASE_REG_WDT_PA + REG_ID_02);
    if (reg_val & 0x01)
    {
        return known_boot_reason[ANDR_BOOT_REASON_WATCHDOG];
    }

    reg_val = INREG16(BASE_REG_PMPOR_PA + REG_ID_01);

#if !defined(CONFIG_ANDROID)
    if (reg_val & 0x1)
    {
        reason = ANDR_BOOT_REASON_REBOOT;
    }
    else
    {
        reason = ANDR_BOOT_REASON_HARD;
    }
#else
    reason = (reg_val >= ANDR_BOOT_REASON_TYPES) ? ANDR_BOOT_REASON_REBOOT : reg_val;
#endif
    return known_boot_reason[reason];
}
EXPORT_SYMBOL(msys_get_reboot_type);

void msys_watchdog_notify(const unsigned int time)
{
    OUTREG16(BASE_REG_PMPOR_PA + REG_ID_02, time >> 16);
}
EXPORT_SYMBOL(msys_watchdog_notify);

CHIP_VERSION msys_get_chip_version(void)
{
    CHIP_VERSION e_ret = U01;
    e_ret              = (INREG16(BASE_REG_PMTOP_PA + REG_ID_01) >> 8);
    return e_ret;
}
EXPORT_SYMBOL(msys_get_chip_version);

void msys_set_miubist(const char *cmd, unsigned long long phy_addr, unsigned int length)
{
    MSYS_DMEM_INFO mem_info;

    memset(&mem_info, 0, sizeof mem_info);

    memset(mem_info.name, 0, 32);
    memcpy(mem_info.name, cmd, strnlen(cmd, 31));
    mem_info.phys   = phy_addr;
    mem_info.length = length;

    msys_miu_ioctl(mem_info, cmd);
}
EXPORT_SYMBOL(msys_set_miubist);

#ifdef CONFIG_IOCTL_IPCM_USELESS
int msys_get_chipVersion_verchk(unsigned long arg)
{
    MSYS_CHIPVER_INFO chipVer_info;
    if (copy_from_user((void *)&chipVer_info, (void __user *)arg, sizeof(chipVer_info)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(chipVer_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(chipVer_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       chipVer_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }
        else
        {
            if (CHK_VERCHK_SIZE(&(chipVer_info.VerChk_Size), sizeof(MSYS_CHIPVER_INFO)) == 0)
            {
                VERCHK_ERR("\n\33[1;31m[%s] struct size(%04x) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                           sizeof(MSYS_CHIPVER_INFO), chipVer_info.VerChk_Size);

                return -EINVAL;
            }
            else
            {
                chipVer_info.chipVersion = msys_get_chip_version();
                if (copy_to_user((void __user *)arg, (void *)&chipVer_info, sizeof(chipVer_info)))
                {
                    return -EFAULT;
                }
            }
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    return 0;
}
#endif
#ifdef CONFIG_IOCTL_MSYS_GET_UDID
int msys_get_udid_verchk(unsigned long arg)
{
    MSYS_UDID_INFO udid_info;
    if (copy_from_user((void *)&udid_info, (void __user *)arg, sizeof(udid_info)))
    {
        return -EFAULT;
    }

    if (CHK_VERCHK_HEADER(&(udid_info.VerChk_Version)))
    {
        if (CHK_VERCHK_VERSION_LESS(&(udid_info.VerChk_Version), IOCTL_MSYS_VERSION))
        {
            VERCHK_ERR("\n\33[1;31m[%s] verchk version (%04x) < ioctl verision (%04x) !!!\33[0m\n", __FUNCTION__,
                       udid_info.VerChk_Version & VERCHK_VERSION_MASK, IOCTL_MSYS_VERSION);
            return -EINVAL;
        }

        if (CHK_VERCHK_SIZE(&(udid_info.VerChk_Size), sizeof(MSYS_UDID_INFO)) == 0)
        {
            VERCHK_ERR("\n\33[1;31m[%s] struct size(%04zx) != verchk size(%04x) !!!\33[0m\n", __FUNCTION__,
                       sizeof(MSYS_UDID_INFO), (udid_info.VerChk_Size));

            return -EINVAL;
        }
    }
    else
    {
        VERCHK_ERR("\n\33[1;31m[%s] No verchk header !!!\33[0m\n", __FUNCTION__);
        return -EFAULT;
    }

    msys_read_uuid(&(udid_info.udid));

    if (copy_to_user((void __user *)arg, (void *)&udid_info, sizeof(udid_info)))
    {
        return -EFAULT;
    }

    return 0;
}
#endif
#ifdef CONFIG_IOCTL_IPCM_USELESS
static int msys_check_freq_cfg(unsigned long arg)
{
    MSYS_FREQGEN_INFO freq_info;

    if (copy_from_user((void *)&freq_info, (void __user *)arg, sizeof(MSYS_FREQGEN_INFO)))
    {
        return -EFAULT;
    }

    return msys_request_freq(&freq_info);
}
#endif
static long msys_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    int err = 0;

    // wrong cmds: return ENOTTY (inappropriate ioctl) before access_ok()
    if (_IOC_TYPE(cmd) != MSYS_IOCTL_MAGIC)
    {
        return -ENOTTY;
    }
    if (_IOC_NR(cmd) > IOCTL_SYS_MAXNR)
    {
        return -ENOTTY;
    }

    if (_IOC_DIR(cmd) & _IOC_READ)
    {
        err = !access_ok(VERIFY_WRITE, (void __user *)arg, _IOC_SIZE(cmd));
    }
    else if (_IOC_DIR(cmd) & _IOC_WRITE)
    {
        err = !access_ok(VERIFY_READ, (void __user *)arg, _IOC_SIZE(cmd));
    }
    if (err)
    {
        return -EFAULT;
    }

    switch (cmd)
    {
#ifdef CONFIG_IOCTL_MSYS_DMEM
        case IOCTL_MSYS_REQUEST_DMEM:
        {
            err = msys_request_dmem_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_REQUEST_DMEM error!\n");
            }
        }
        break;

        case IOCTL_MSYS_RELEASE_DMEM:
        {
            err = msys_release_dmem_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_RELEASE_DMEM error!\n");
            }
        }
        break;
        case IOCTL_MSYS_FIX_DMEM:
        {
            err = msys_fix_dmem_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_FIX_DMEM error!\n");
            }
        }
        break;

        case IOCTL_MSYS_UNFIX_DMEM:
        {
            err = msys_unfix_dmem_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_UNFIX_DMEM error!\n");
            }
        }
        break;

        case IOCTL_MSYS_FIND_DMEM_BY_NAME:
        {
            err = msys_find_dmem_by_name_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_FIND_DMEM_BY_NAME error!\n");
            }
            msys_find_dmem_by_name_verchk(arg);
            err = 0;
        }
        break;
#endif

#ifdef CONFIG_IOCTL_MSYS_ADDR_TRANS
        case IOCTL_MSYS_PHYS_TO_MIU:
        {
            err = msys_addr_translation_verchk(arg, 0);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_PHYS_TO_MIU error!\n");
            }
        }
        break;

        case IOCTL_MSYS_MIU_TO_PHYS:
        {
            err = msys_addr_translation_verchk(arg, 1);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_MIU_TO_PHYS error!\n");
            }
        }
        break;
#endif
        case IOCTL_MSYS_GET_RIU_MAP:
        {
            err = msys_get_riu_map_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_GET_RIU_MAP error!\n");
            }
        }
        break;
#ifdef CONFIG_IOCTL_MSYS_MIU_PROTECT
        case IOCTL_MSYS_MIU_PROTECT:
        {
            err = msys_miu_protect_verchk(arg);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_MIU_PROTECT error!\n");
        }
        break;
#endif
#ifdef CONFIG_IOCTL_MSYS_USER_TO_PHYSICAL
        case IOCTL_MSYS_USER_TO_PHYSICAL:
        {
            unsigned long addr, paddr;

            if (copy_from_user((void *)&addr, (void __user *)arg, sizeof(addr)))
            {
                return -EFAULT;
            }

            err = msys_user_to_physical(addr, &paddr);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_GET_USER_PAGE error!\n");
                return -EFAULT;
            }

            if (copy_to_user((void __user *)arg, (void *)&paddr, sizeof(paddr)))
            {
                return -EFAULT;
            }
        }
        break;
#endif
#ifdef CONFIG_MS_SYSTEM_PART_STRING
        case IOCTL_MSYS_GET_SYSP_STRING:
        {
            err = msys_string_verchk(arg, 0);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_GET_SYSP_STRING error!\n");
        }
        break;

        case IOCTL_MSYS_GET_DATAP_STRING:
        {
            err = msys_string_verchk(arg, 1);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_GET_DATAP_STRING error!\n");
        }
        break;

        case IOCTL_MSYS_GET_PROPERTY_PATH:
        {
            err = msys_string_verchk(arg, 2);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_GET_PROPERTY_PATH error!\n");
        }
        break;

        case IOCTL_MSYS_SET_PROPERTY_PATH:
        {
            err = msys_string_verchk(arg, 3);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_SET_PROPERTY_PATH error!\n");
        }
        break;
#endif

#ifdef CONFIG_MS_US_TICK_API
        case IOCTL_MSYS_GET_US_TICKS:
        {
            u64 us_ticks = Chip_Get_US_Ticks();
            if (copy_to_user((void __user *)arg, (void *)&us_ticks, sizeof(us_ticks)))
            {
                return -EFAULT;
            }
            return -EPERM;
        }
        break;
#endif
#ifdef CONFIG_IOCTL_MSYS_GET_UDID
        case IOCTL_MSYS_GET_UDID:
        {
            err = msys_get_udid_verchk(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_GET_UDID error!\n");
            }
        }
        break;
#endif
#ifdef CONFIG_MS_PIU_TICK_API
        case IOCTL_MSYS_PRINT_PIU_TIMER_TICKS:
        {
            int id = arg;
            printk(KERN_WARNING "PIU_T:%X#%d#\n", get_PIU_tick_count(), id);
        }
        break;
#endif
#ifdef CONFIG_MSYS_BENCH_MEMORY_FUNC
        case IOCTL_MSYS_BENCH_MEMORY:
        {
            int         test_mem_size_in_MB = arg;
            extern void msys_bench_memory(unsigned int uMemSize);
            msys_bench_memory((unsigned int)test_mem_size_in_MB);
        }
        break;
#endif

#ifdef CONFIG_MSYS_REQUEST_PROC
        case IOCTL_MSYS_REQUEST_PROC_DEVICE:
        {
            MSYS_PROC_DEVICE proc_dev;
            if (copy_from_user((void *)&proc_dev, (void __user *)arg, sizeof(MSYS_PROC_DEVICE)))
                BUG();

            err = msys_request_proc_dev(&proc_dev);
            if (err == -EEXIST)
            {
                MSYS_PRINT("skip since device %s exist\n", proc_attr->name);
            }
            else if (err != 0)
            {
                MSYS_ERROR("msys_request_proc_dev failed!!\n");
                break;
            }

            if (copy_to_user((void *)arg, (void *)&proc_dev, sizeof(MSYS_PROC_DEVICE)))
                BUG();
        }
        break;

        case IOCTL_MSYS_RELEASE_PROC_DEVICE:
        {
            MSYS_PROC_DEVICE proc_dev;
            if (copy_from_user((void *)&proc_dev, (void __user *)arg, sizeof(MSYS_PROC_DEVICE)))
                BUG();

            err = msys_release_proc_dev(&proc_dev);
            if (err != 0)
            {
                MSYS_ERROR("msys_release_proc_dev failed!!\n");
                break;
            }

            if (copy_to_user((void *)arg, (void *)&proc_dev, sizeof(MSYS_PROC_DEVICE)))
                BUG();
        }
        break;

        case IOCTL_MSYS_REQUEST_PROC_ATTRIBUTE:
        {
            MSYS_PROC_ATTRIBUTE proc_attr;

            if (copy_from_user((void *)&proc_attr, (void __user *)arg, sizeof(MSYS_PROC_ATTRIBUTE)))
                BUG();
            err = msys_request_proc_attr(&proc_attr);
            if (err == -EEXIST)
            {
                MSYS_PRINT("skip since attribute %s exist\n", proc_attr.name);
            }
            else if (err != 0)
            {
                MSYS_ERROR("msys_request_proc_attribute failed!!\n");
                break;
            }

            if (copy_to_user((void *)arg, (void *)&proc_attr, sizeof(MSYS_PROC_ATTRIBUTE)))
                BUG();
        }
        break;

        case IOCTL_MSYS_RELEASE_PROC_ATTRIBUTE:
        {
            MSYS_PROC_ATTRIBUTE proc_attr;

            if (copy_from_user((void *)&proc_attr, (void __user *)arg, sizeof(MSYS_PROC_ATTRIBUTE)))
                BUG();

            err = msys_release_proc_attr(&proc_attr);
            if (err != 0)
            {
                MSYS_ERROR("msys_release_proc_attr failed!!\n");
                break;
            }

            if (copy_to_user((void *)arg, (void *)&proc_attr, sizeof(MSYS_PROC_ATTRIBUTE)))
                BUG();
        }
        break;
#endif
#ifdef CONFIG_IOCTL_FLUSH_CACHE
        case IOCTL_MSYS_FLUSH_CACHE:
        {
            err = msys_flush_cache(arg);
            if (err)
            {
                MSYS_ERROR("IOCTL_MSYS_FLUSH_CACHE error!\n");
            }
        }
        break;
#endif
#ifdef CONFIG_IOCTL_IPCM_USELESS
        case IOCTL_MSYS_RESET_TO_UBOOT:
        {
            do
            {
                SETREG16(REG_ADDR_STATUS, FORCE_UBOOT_BIT);
            } while (!(INREG16(REG_ADDR_STATUS) & FORCE_UBOOT_BIT));
            OUTREG16(BASE_REG_PMSLEEP_PA + REG_ID_2E, 0x79);
        }
        break;

        case IOCTL_MSYS_REQUEST_FREQUENCY:
        {
            err = msys_check_freq_cfg(arg);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_REQUEST_FREQUENCY error!\n");
        }
        break;

        case IOCTL_MSYS_GET_CHIPVERSION:
        {
            err = msys_get_chipVersion_verchk(arg);
            if (err)
                MSYS_ERROR("IOCTL_MSYS_GET_CHIPVERSION error!\n");
        }
        break;
#endif
#ifdef CONFIG_SGS_CPU_FREQ
        case IOCTL_MSYS_READ_PM_TSENSOR:
        {
            int temp = sgs_get_temp();
            if (copy_to_user((void __user *)arg, &temp, sizeof(temp)))
            {
                return -EFAULT;
            }
        }
        break;
#endif
        case IOCTL_MSYS_GET_RISCV_TIMESTAMP:
        {
            MSYS_TIMESTAMP timestamp;
#ifdef CONFIG_SGS_RISCV
            timestamp.data = drv_riscv_get_arch_time_us();
#else
            timestamp.data = 0;
#endif /* CONFIG_SGS_RISCV */
            if (copy_to_user((void __user *)arg, &timestamp, sizeof(timestamp)))
                return -EFAULT;
        }
        break;

        default:
            MSYS_ERROR("Unknown IOCTL Command 0x%08X\n", cmd);
            return -ENOTTY;
    }

    return err;
}

#ifdef CONFIG_COMPAT
static long msys_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    return msys_ioctl(filp, cmd, (unsigned long)compat_ptr(arg));
}
#endif

#ifdef CONFIG_MS_SYSTEM_PART_STRING
static int __init setup_system_part_string(char *arg)
{
    memcpy(system_part_string, (arg + 1),
           strlen(arg) < sizeof(system_part_string) ? strlen(arg) : (sizeof(system_part_string) - 1));
    MSYS_WARN("sysp: %s\n", system_part_string);
    return 0;
}
static int __init setup_data_part_string(char *arg)
{
    memcpy(data_part_string, (arg + 1),
           strlen(arg) < sizeof(data_part_string) ? strlen(arg) : (sizeof(data_part_string) - 1));
    MSYS_WARN("data: %s\n", data_part_string);

    return 0;
}

__setup("sysp", setup_system_part_string);
__setup("datap", setup_data_part_string);
#endif

#ifdef CONFIG_MS_US_TICK_API
static ssize_t us_ticks_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%llu\n", (u64)Chip_Get_US_Ticks());

    return (str - buf);
}
DEVICE_ATTR(us_ticks, 0444, us_ticks_show, NULL);
#endif

struct user_para
{
    char               user_name[15];
    unsigned long long user_time;
    unsigned int       user_per;
    unsigned int       user_switch;
    unsigned int       cpu;
};
static unsigned int mem_size = 131072, mem_count = 16;
static atomic_t     print_flag   = ATOMIC_INIT(0);
static atomic_t     loading_flag = ATOMIC_INIT(0);
static atomic_t     run_flag     = ATOMIC_INIT(0);
static DEFINE_MUTEX(loading_lock);
static DEFINE_MUTEX(print_lock);
static DEFINE_MUTEX(irq_lock);
struct sched_param sparam = {1};

s64 cpu_cost(ktime_t *oldt)
{
    s64 runtime = ktime_to_us(ktime_sub(ktime_get(), *oldt));
    return runtime;
}

static int test_para_in(const char *buf, struct user_para *data_in)
{
    int ret = 0;
    ret     = sscanf(buf, "%14s %llu %u %u", data_in->user_name, &data_in->user_time, &data_in->user_per,
                     &data_in->user_switch);
    if (ret != 4)
    {
        printk("test_para_in error\n");
        return ERR_INPUT_PERCENT;
    }

    if (data_in->user_per <= 0 || data_in->user_per > 100)
    {
        printk("The percent number error\n");
        return ERR_INPUT_PERCENT;
    }
    if (data_in->user_time == 0)
    {
        data_in->user_time -= 1;
    }
    return 0;
}

static int print_test_func(void *arg)
{
    struct user_para para_tmp = *(struct user_para *)arg;
    ktime_t          oldt;
    unsigned int     print_count = 0;
#ifdef CONFIG_PM_SLEEP
    wait_queue_head_t waitq;
#endif

#ifdef CONFIG_PM_SLEEP
    init_waitqueue_head(&waitq);
    set_freezable();
#endif
    while ((para_tmp.user_time--) && !kthread_should_stop())
    {
        oldt = ktime_get();
#ifdef CONFIG_PM_SLEEP
        while ((cpu_cost(&oldt) <= (para_tmp.user_per * 1)) && !pm_freezing)
#else
        while (cpu_cost(&oldt) <= (para_tmp.user_per * 1))
#endif
        {
            try_to_freeze();
            printk("Cpu%u case 1\n", para_tmp.cpu);
        }
#ifdef CONFIG_FREEZER
        wait_event_freezable_timeout(waitq, kthread_should_stop(), usecs_to_jiffies(10000 - para_tmp.user_per * 1));
#else
        usleep_range(10000 - para_tmp.user_per * 1, 10100 - para_tmp.user_per * 1);
#endif
    }
    atomic_dec(&print_flag);
    printk("Cpu:%u, Count: %u\n", para_tmp.cpu, print_count);
    return 0;
}

static ssize_t test_print_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "test print is %s\n", atomic_read(&print_flag) ? "running" : "stopped");
    return (str - buf);
}

static ssize_t test_print_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n) // 1666
{
    if (buf != NULL)
    {
        unsigned int               cpu;
        static struct task_struct *print_task[LOADTASK_SIZE + 1];
        static struct user_para    user_print, para_print[LOADTASK_SIZE + 1];

        if (test_para_in(buf, &user_print))
        {
            return n;
        }

        mutex_lock(&print_lock);
        if (user_print.user_switch && atomic_read(&print_flag) == 0)
        {
            for_each_online_cpu(cpu)
            {
                if (cpu >= LOADTASK_SIZE)
                {
                    printk("The number of threads exceeds LOADTASK_SIZE\n");
                    break;
                }
                para_print[cpu]     = user_print;
                para_print[cpu].cpu = cpu;
                print_task[cpu]     = kthread_create_on_cpu(print_test_func, &para_print[cpu], cpu, "Print_test_func");
                if (IS_ERR(print_task[cpu]))
                {
                    printk("fail to kthread_create_on_cpu\n");
                    mutex_unlock(&print_lock);
                    return n;
                }
                sched_setscheduler(print_task[cpu], SCHED_FIFO, &sparam);
                wake_up_process(print_task[cpu]);
            }
            atomic_set(&print_flag, cpu);
        }
        else if (user_print.user_switch && atomic_read(&print_flag))
        {
            printk("The print test task is running\n");
        }
        else if (user_print.user_switch == 0 && atomic_read(&print_flag))
        {
            for_each_online_cpu(cpu)
            {
                if (cpu >= LOADTASK_SIZE)
                {
                    printk("The number of threads exceeds LOADTASK_SIZE\n");
                    break;
                }
                kthread_stop(print_task[cpu]);
            }
        }
        else if (user_print.user_switch == 0 && atomic_read(&print_flag) == 0)
        {
            printk("The print test task is stopping\n");
        }
        mutex_unlock(&print_lock);
    }
    return n;
}
DEVICE_ATTR(test_print, 0644, test_print_show, test_print_store);

int bubbling(void)
{
    unsigned int arr_size = 100, ti, tj, tbuf;
    unsigned int tmp_arr[103];
    for (ti = 0; ti < arr_size + 3; ti++)
    {
        get_random_bytes(&tmp_arr[ti], sizeof(unsigned int));
        tmp_arr[ti] %= (2 * arr_size);
    }
    for (ti = 0; ti < arr_size; ti++)
    {
        for (tj = 0; tj < arr_size - ti; tj++)
        {
            if (tmp_arr[tj] > tmp_arr[tj + 1])
            {
                tbuf            = tmp_arr[tj];
                tmp_arr[tj]     = tmp_arr[tj + 1];
                tmp_arr[tj + 1] = tbuf;
            }
        }
    }
    return 1;
}

int memcpy_cycle(char *dest)
{
    unsigned int i, rand_num;
    for (i = 0; i < mem_count; i++)
    {
        get_random_bytes(&rand_num, sizeof(unsigned int));
        rand_num %= mem_count;
        memcpy(dest + i * mem_size, dest + rand_num * mem_size, mem_size);
    }
    return 1;
}
static int loading_test_func(void *arg)
{
    ktime_t          oldt;
    struct user_para para_tmp      = *(struct user_para *)arg;
    char *           dest          = vmalloc(sizeof(char) * mem_count * mem_size);
    unsigned int     loading_count = 0;

    if (dest == NULL)
    {
        printk("vmalloc failed\n");
        goto fail;
    }

    set_freezable();
    memset(dest, 0, sizeof(char) * mem_count * mem_size);
    printk("Cpu-%u vmalloc success\n", para_tmp.cpu);

    while ((para_tmp.user_time--) && !kthread_should_stop())
    {
        oldt = ktime_get();
        while (cpu_cost(&oldt) <= (para_tmp.user_per * 10))
        {
            try_to_freeze();
            switch (para_tmp.user_switch)
            {
                case SWITCH_LOAD_AND_MEMCPY:
                    loading_count += bubbling();
                    loading_count += memcpy_cycle(dest);
                    break;
                case SWITCH_MEMCPY_ONLY:
                    loading_count += memcpy_cycle(dest);
                    break;
                case SWITCH_LOAD_ONLY:
                    loading_count += bubbling();
                    break;
                default:
                    break;
            }
        }
        try_to_freeze();
        usleep_range(1000 - para_tmp.user_per * 10, 1100 - para_tmp.user_per * 10);
    }
    vfree(dest);
fail:
    atomic_dec(&loading_flag);
    printk("Cpu:%u, Switch:%u, 4:both, 3:memcpy, 2:loading, others:none, Count: %u\n", para_tmp.cpu,
           para_tmp.user_switch, loading_count);
    return 0;
}

static ssize_t cpu_loading_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "cpu loading is %s\n", atomic_read(&loading_flag) ? "running" : "stopped");
    return (str - buf);
}

static ssize_t cpu_loading_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (buf != NULL)
    {
        unsigned int               cpu;
        static struct task_struct *loading_task[LOADTASK_SIZE + 1];
        static struct user_para    user_loading, para_cpu[LOADTASK_SIZE + 1];

        if (test_para_in(buf, &user_loading))
        {
            return n;
        }

        mutex_lock(&loading_lock);
        if (user_loading.user_switch && atomic_read(&loading_flag) == 0)
        {
            for_each_online_cpu(cpu)
            {
                if (cpu >= LOADTASK_SIZE)
                {
                    printk("The number of threads exceeds LOADTASK_SIZE\n");
                    break;
                }
                para_cpu[cpu]     = user_loading;
                para_cpu[cpu].cpu = cpu;
                loading_task[cpu] = kthread_create_on_cpu(loading_test_func, &para_cpu[cpu], cpu, "Loading_test_func");
                if (IS_ERR(loading_task[cpu]))
                {
                    printk("fail to kthread_create_on_cpu\n");
                    mutex_unlock(&loading_lock);
                    return n;
                }
                sched_setscheduler(loading_task[cpu], SCHED_FIFO, &sparam);
                wake_up_process(loading_task[cpu]);
            }

            atomic_set(&loading_flag, num_online_cpus());
        }
        else if (user_loading.user_switch && atomic_read(&loading_flag))
        {
            printk("The cpu loading task is running\n");
        }
        else if (user_loading.user_switch == 0 && atomic_read(&loading_flag))
        {
            for_each_online_cpu(cpu)
            {
                if (cpu >= LOADTASK_SIZE)
                {
                    printk("The number of threads exceeds LOADTASK_SIZE\n");
                    break;
                }
                kthread_stop(loading_task[cpu]);
            }
        }
        else if (user_loading.user_switch == 0 && atomic_read(&loading_flag) == 0)
        {
            printk("The cpu loading task is stopping\n");
        }
        mutex_unlock(&loading_lock);
    }
    return n;
}
DEVICE_ATTR(cpu_loading, 0644, cpu_loading_show, cpu_loading_store); // link device with echo action

struct irq_para
{
    unsigned int time_min;
    unsigned int time_max;
    unsigned int time_sleep;
    unsigned int flag;
    unsigned int cpu;
};

static int irq_control_func(void *arg)
{
    struct irq_para para_tmp = *(struct irq_para *)arg;
    unsigned int    time_tmp, count;
    unsigned long   flags;
    spinlock_t      lock;
#ifdef CONFIG_PM_SLEEP
    wait_queue_head_t waitq;
#endif

    printk("CPU_%u: delay_min=%u, delay_max=%u, sleep_time=%u\n", para_tmp.cpu, para_tmp.time_min, para_tmp.time_max,
           para_tmp.time_sleep);
#ifdef CONFIG_PM_SLEEP
    init_waitqueue_head(&waitq);
    set_freezable();
#endif
    spin_lock_init(&lock);
    while (!kthread_should_stop())
    {
        count = 0;

        get_random_bytes(&time_tmp, sizeof(unsigned int));
        time_tmp = time_tmp % (para_tmp.time_max - para_tmp.time_min);
        time_tmp += para_tmp.time_min; // time_tmp is between (time_min, time_max)

        spin_lock_irqsave(&lock, flags);
#ifdef CONFIG_PM_SLEEP
        while (!pm_freezing)
#else
        while (1)
#endif
        {
            udelay(2); // udelay by 2us
            count += 2;
            if (count >= time_tmp)
            {
                break;
            }
        }
        spin_unlock_irqrestore(&lock, flags);

#ifdef CONFIG_FREEZER
        wait_event_freezable_timeout(waitq, kthread_should_stop(), usecs_to_jiffies(para_tmp.time_sleep));
#else
        if (para_tmp.time_sleep <= 1000)
        {
            usleep_range(para_tmp.time_sleep, para_tmp.time_sleep);
        }
        else
        {
            msleep_interruptible((para_tmp.time_sleep + 999) / 1000);
        }
#endif
    }
    atomic_dec(&run_flag);
    printk("CPU_%u: Irq_control end!\n", para_tmp.cpu);
    return 0;
}

static ssize_t irq_control_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "irq control is %s\n", atomic_read(&run_flag) ? "running" : "stopped");
    return (str - buf);
}

static ssize_t irq_control_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (buf != NULL)
    {
        unsigned int               cpu;
        static struct task_struct *irq_task[LOADTASK_SIZE];
        static struct irq_para     recv_para, task_para[LOADTASK_SIZE];
        char                       irq_name[15];
        int                        ret = 0;
        ret = sscanf(buf, "%14s %u %u %u %u", irq_name, &recv_para.time_min, &recv_para.time_max, &recv_para.time_sleep,
                     &recv_para.flag);
        if (ret != 5)
        {
            printk("%s sscanf fail\n", __FUNCTION__);
            return -EFAULT;
        }
        if (recv_para.time_min >= recv_para.time_max)
        {
            printk("Time_max should be larger than time_min\n");
            return -EFAULT;
        }

        mutex_lock(&irq_lock);
        if (recv_para.flag && atomic_read(&run_flag) == 0)
        {
            for_each_online_cpu(cpu)
            { // on: run irq_control
                if (cpu >= LOADTASK_SIZE)
                {
                    printk("The number of threads exceeds LOADTASK_SIZE\n");
                    break;
                }
                task_para[cpu].time_min   = recv_para.time_min;
                task_para[cpu].time_max   = recv_para.time_max;
                task_para[cpu].time_sleep = recv_para.time_sleep;
                task_para[cpu].flag       = recv_para.flag;
                task_para[cpu].cpu        = cpu;
                irq_task[cpu] = kthread_create_on_cpu(irq_control_func, &task_para[cpu], cpu, "Irq_control_func");
                if (IS_ERR(irq_task[cpu]))
                {
                    printk("fail to kthread_create_on_cpu\n");
                    mutex_unlock(&irq_lock);
                    return -EFAULT;
                }
                sched_setscheduler(irq_task[cpu], SCHED_FIFO, &sparam);
                wake_up_process(irq_task[cpu]);
            }
            atomic_set(&run_flag, num_online_cpus());
        }
        else if (recv_para.flag && atomic_read(&run_flag))
        {
            printk(KERN_ALERT "The task is running !\n");
            mutex_unlock(&irq_lock);
            return -EFAULT;
        }
        else if (recv_para.flag == 0 && atomic_read(&run_flag) == 0)
        {
            printk(KERN_ALERT "The task is stopping !\n");
            mutex_unlock(&irq_lock);
            return -EFAULT;
        }
        else if (recv_para.flag == 0 && atomic_read(&run_flag))
        {
            for_each_online_cpu(cpu)
            { // off: stop irq_control
                if (cpu >= LOADTASK_SIZE)
                {
                    printk("The number of threads exceeds LOADTASK_SIZE\n");
                    break;
                }
                kthread_stop(irq_task[cpu]);
            }
        }
        mutex_unlock(&irq_lock);
    }
    return n;
}
DEVICE_ATTR(irq_control, 0644, irq_control_show, irq_control_store); // link device with echo action

static ssize_t alloc_dmem(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t         len;
        int            error = 0, ret = 0;
        char           name[32];
        unsigned int   size = 0, need_size;
        const char *   str      = buf;
        MSYS_DMEM_INFO mem_info = {0};
        memset(mem_info.name, 0, 32);
        mem_info.phys = 0;
        /* parsing input data */
        need_size = msys_miu_check_cmd(buf);
        if (need_size)
        {
            ret = sscanf(buf, "%31s %d", name, &size);
        }
        else
        {
            ret = sscanf(buf, "%31s", name);
        }

        if (ret <= 0)
        {
            return -EINVAL;
        }

        while (*str && !isspace(*str))
        {
            str++;
        }

        len = str - buf;
        if (!len)
        {
            return -EINVAL;
        }

        memcpy(mem_info.name, name, strnlen(name, 31));

        if (need_size)
        {
            if (0 != size)
            {
                mem_info.length = size;
                error           = msys_request_dmem(&mem_info);
            }
            else
            {
                // MSYS_ERROR("Error size is NULL\n");
                return -EINVAL;
            }
        }

        msys_miu_ioctl(mem_info, buf);
        return n;
    }
    return n;
}
DEVICE_ATTR(dmem_alloc, 0200, NULL, alloc_dmem);

static ssize_t set_bist(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    unsigned int u32enable = 0;
    int          ret       = 0;

    ret = sscanf(buf, "%d", &u32enable);
    if (!ret)
    {
        MSYS_ERROR("function: %s BIST SET Fail \n", __FUNCTION__);
    }

    msys_miu_set_bist(u32enable);
    MSYS_ERROR("BIST SET DONE,enable = %d, ret = %d\n", u32enable, ret);
    return n;
}
DEVICE_ATTR(bw_set_bist, 0200, NULL, set_bist);

static ssize_t dmem_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                 str = buf;
    char *                 end = buf + PAGE_SIZE;
    struct list_head *     ptr;
    struct dmem_info_list *entry;
    int                    i     = 0;
    unsigned int           total = 0;

    list_for_each(ptr, &kept_mem_head)
    {
        entry = list_entry(ptr, struct dmem_info_list, list);
        str += scnprintf(str, end - str, "%04d : 0x%08X@%0*llX [%s]\n", i, (unsigned int)entry->dmem_info.length, 16,
                         entry->dmem_info.phys, entry->dmem_info.name);

        total += (unsigned int)entry->dmem_info.length;
        i++;
    }

    str += scnprintf(str, end - str, "\nTOTAL: 0x%08X\n\n", total);

    return (str - buf);
}
DEVICE_ATTR(dmem, 0444, dmem_show, NULL);

static ssize_t release_dmem_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t         len;
        int            error = 0;
        const char *   str   = buf;
        MSYS_DMEM_INFO mem_info;
        memset(mem_info.name, 0, 32);
        mem_info.phys = 0;

        while (*str && !isspace(*str))
        {
            str++;
        }

        len = str - buf;
        if (!len)
        {
            return -EINVAL;
        }

        memcpy(mem_info.name, buf, strnlen(buf, 31));

        error = msys_release_dmem(&mem_info);
        return n;
    }

    return 0;
}
DEVICE_ATTR(dmem_release, 0200, NULL, release_dmem_store);

#ifdef CONFIG_MSYS_DMEM_SYSFS_ALL
static ssize_t dmem_realloc_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", dmem_realloc_enabled);
    return (str - buf);
}

static ssize_t dmem_realloc_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t      len;
        const char *str = buf;

        while (*str && !isspace(*str))
            str++;
        len = str - buf;

        if (1 == len)
        {
            if ('0' == buf[0])
            {
                dmem_realloc_enabled = 0;
                MSYS_PRINT("dmem realloc disabled\n");
            }
            else if ('1' == buf[0])
            {
                dmem_realloc_enabled = 1;
                MSYS_PRINT("dmem realloc enabled\n");
            }
            return n;
        }
        return -EINVAL;
    }
    return -EINVAL;
}
DEVICE_ATTR(dmem_realloc, 0644, dmem_realloc_show, dmem_realloc_store);

static ssize_t unfix_dmem_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t      len;
        int         error     = 0;
        const char *str       = buf;
        char        nbuf[128] = {0};

        while (*str && !isspace(*str))
            str++;

        len = str - buf;
        if (!len)
            return -EINVAL;

        memcpy(nbuf, buf, min_t(size_t, len, 31));

        error = msys_unfix_dmem(nbuf);
        return error ? error : n;
    }

    return 0;
}
DEVICE_ATTR(unfix_dmem, 0200, NULL, unfix_dmem_store);

static ssize_t fixed_dmem_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t      len;
        int         error    = 0;
        const char *str      = buf;
        char        nbuf[32] = {0};

        while (*str && !isspace(*str))
            str++;

        len = str - buf;
        if (!len)
            return -EINVAL;

        memcpy(nbuf, buf, min_t(size_t, len, 31));

        if (1 == len)
        {
            if ('0' == nbuf[0])
            {
                fixed_dmem_enabled = 0;
                MSYS_ERROR("fix_dmem disabled\n");
            }
            else if ('1' == nbuf[0])
            {
                fixed_dmem_enabled = 1;
                MSYS_ERROR("fix_dmem enabled\n");
            }
        }

        error = msys_fix_dmem((char *)nbuf);
        return error ? error : n;
    }

    return 0;
}

static ssize_t fixed_dmem_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                 str = buf;
    char *                 end = buf + PAGE_SIZE;
    struct list_head *     ptr;
    struct dmem_info_list *entry;
    int                    i = 0;

    list_for_each(ptr, &fixed_mem_head)
    {
        entry = list_entry(ptr, struct dmem_info_list, list);
        str += scnprintf(str, end - str, "%04d: %s\n", i, entry->dmem_info.name);
        i++;
    }
    if (str > buf)
        str--;

    str += scnprintf(str, end - str, "\n");

    return (str - buf);
}

DEVICE_ATTR(fixed_dmem, 0644, fixed_dmem_show, fixed_dmem_store);

static ssize_t dmem_retry_count_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t      len;
        const char *str = buf;
        while (*str && !isspace(*str))
            str++;
        len = str - buf;
        if (len)
        {
            dmem_retry_count = simple_strtoul(buf, NULL, 10);
            // MSYS_ERROR("dmem_retry_count=%d\n", dmem_retry_count);
            return n;
            /*
            if('0'==buf[0])
            {
                cma_monitor_enabled=0;
                return n;
            }
            else if('1'==buf[0])
            {
                cma_monitor_enabled=1;
                return n;
            }
            else
            {
                return -EINVAL;
            }*/
        }
        return -EINVAL;
    }
    return -EINVAL;
}

static ssize_t dmem_retry_count_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", dmem_retry_count);
    return (str - buf);
}
DEVICE_ATTR(dmem_retry_count, 0644, dmem_retry_count_show, dmem_retry_count_store);
#endif // END of CONFIG_MSYS_DMEM_SYSFS_ALL

#ifdef CONFIG_SGS_CPU_FREQ
static ssize_t temp_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "Temperature %d\n", sgs_get_temp());

    return (str - buf);
}

DEVICE_ATTR(TEMP_R, 0444, temp_show, NULL);
#endif

static ssize_t ms_dump_reboot_type(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "Reboot_Type: %s\n", msys_get_reboot_type());

    return (str - buf);
}

DEVICE_ATTR(REBOOT_TYPE, 0444, ms_dump_reboot_type, NULL);

static ssize_t ms_dump_chip_id(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "Chip_ID: 0x%X\n", Chip_Get_Device_ID());

    return (str - buf);
}

DEVICE_ATTR(CHIP_ID, 0444, ms_dump_chip_id, NULL);

static ssize_t ms_dump_chip_version(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "Chip_Version: %d\n", msys_get_chip_version());

    return (str - buf);
}

DEVICE_ATTR(CHIP_VERSION, 0444, ms_dump_chip_version, NULL);

static ssize_t ms_dump_cache_alignment(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "Cache_Alignment: %d\n", CamOsGetCacheLineSize());

    return (str - buf);
}

DEVICE_ATTR(CACHE_ALIGNMENT, 0444, ms_dump_cache_alignment, NULL);

#ifdef CONFIG_SGS_PROFILING_TIME
static ssize_t profiling_booting_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        size_t      len;
        const char *str  = buf;
        int         mark = 0;

        while (*str && !isspace(*str))
        {
            str++;
        }
        len = str - buf;

        if (len)
        {
            mark = simple_strtoul(buf, NULL, 10);
            recode_timestamp(mark, "timestamp");
            return n;
        }
        return -EINVAL;
    }
    return -EINVAL;
}

static ssize_t profiling_booting_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return recode_show(buf);
}
DEVICE_ATTR(booting_time, 0644, profiling_booting_show, profiling_booting_store);
#endif
#if defined(CONFIG_PM) || defined(CONFIG_SUSPEND)
int g_pm_stage_profiler_enabled = 0;

static ssize_t pm_stage_profiler_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    return sprintf(buf, "%d\n", g_pm_stage_profiler_enabled);
}

static ssize_t pm_stage_profiler_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int val;
    if (sscanf(buf, "%d", &val) == 1)
    {
        g_pm_stage_profiler_enabled = val;
    }
    return n;
}

static DEVICE_ATTR(pm_stage_profiler, 0644, pm_stage_profiler_show, pm_stage_profiler_store);
#endif

#ifdef CONFIG_OPTEE
static ssize_t profiling_tz_booting_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct arm_smccc_res res;

    arm_smccc_smc(OPTEE_SMC_BOOT_TS, 0, 0, 0, 0, 0, 0, 0, &res);

    return 0;
}
DEVICE_ATTR(tz_profiling, 0444, profiling_tz_booting_show, NULL);
#endif

#ifdef CONFIG_MSYS_REQUEST_PROC
struct list_head              proc_info_head;
static struct mutex           proc_info_mutex;
static struct proc_dir_entry *proc_class      = NULL;
static struct proc_dir_entry *proc_zen_kernel = NULL;

struct proc_dir_entry *msys_get_proc_class(void)
{
    return proc_class;
}

struct proc_dir_entry *msys_get_proc_zen_kernel(void)
{
    return proc_zen_kernel;
}
EXPORT_SYMBOL(msys_get_proc_class);

static int msys_seq_show(struct seq_file *m, void *p)
{
    struct inode *inode = (struct inode *)m->private;

    proc_info_list *     proc_list = proc_get_parent_data(inode);
    MSYS_PROC_ATTRIBUTE *proc_attr = PDE_DATA(inode);

    switch (proc_attr->type)
    {
        case MSYS_PROC_ATTR_CHAR:
            seq_printf(m, "%c\n", *(unsigned int *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_UINT:
            seq_printf(m, "%u\n", *(unsigned int *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_INT:
            seq_printf(m, "%d\n", *(int *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_XINT:
            seq_printf(m, "0x%x\n", *(unsigned int *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_ULONG:
            seq_printf(m, "%lu\n", *(unsigned long *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_LONG:
            seq_printf(m, "%ld\n", *(long *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_XLONG:
            seq_printf(m, "0x%lx\n", *(unsigned long *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_ULLONG:
            seq_printf(m, "%llu\n", *(unsigned long long *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_LLONG:
            seq_printf(m, "%lld\n", *(long long *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_XLLONG:
            seq_printf(m, "0x%llx\n", *(unsigned long long *)(proc_list->proc_addr + proc_attr->offset));
            break;
        case MSYS_PROC_ATTR_STRING:
            seq_printf(m, "%s\n", (unsigned char *)(proc_list->proc_addr + proc_attr->offset));
            break;
        default:
            break;
    }

    return 0;
}

static int msys_proc_open(struct inode *inode, struct file *file)
{
    return single_open(file, msys_seq_show, inode);
}

static int msys_proc_mmap(struct file *file, struct vm_area_struct *vma)
{
    int          ret  = 0;
    struct page *page = NULL;

    struct inode *inode = (struct inode *)(((struct seq_file *)file->private_data)->private);

    proc_info_list *proc_list = proc_get_parent_data(inode);

    size_t size = vma->vm_end - vma->vm_start;

    if (size > proc_list->proc_dev.size)
    {
        MSYS_ERROR("msys_proc_mmap - invalid size = %d\n", size);
        return -EINVAL;
    }

    page = virt_to_page((unsigned long)proc_list->proc_addr + (vma->vm_pgoff << PAGE_SHIFT));
    ret  = remap_pfn_range(vma, vma->vm_start, page_to_pfn(page), size, vma->vm_page_prot);
    if (ret)
    {
        MSYS_ERROR("msys_proc_mmap - remap_pfn_range failed.\n");
        return ret;
    }
    // vma->vm_start = (unsigned long)info_addr;
    // vma->vm_end = vma->vm_start + PAGE_ALIGN(MAX_LEN);
    // vma->vm_flags |=  VM_SHARED | VM_WRITE | VM_READ;

    // vma->vm_ops = &rpr_vm_ops;

    // if (remap_page_range(start, page, PAGE_SIZE, PAGE_SHARED))
    //                       return -EAGAIN;
    return 0;
}

static const struct file_operations msys_proc_fops = {
    .owner   = THIS_MODULE,
    .open    = msys_proc_open,
    .read    = seq_read,
    .llseek  = seq_lseek,
    .release = single_release,
};

static const struct file_operations msys_proc_mmap_fops = {
    .owner   = THIS_MODULE,
    .open    = msys_proc_open,
    .mmap    = msys_proc_mmap,
    .release = single_release,
};

static proc_info_list *msys_get_proc_info(MSYS_PROC_DEVICE *proc_dev)
{
    struct list_head *tmp_proc_entry = NULL;
    proc_info_list *  tmp_proc_info  = NULL;

    list_for_each(tmp_proc_entry, &proc_info_head)
    {
        tmp_proc_info = list_entry(tmp_proc_entry, proc_info_list, list);
        if (tmp_proc_info->proc_dev.parent == proc_dev->parent
            && strcmp(tmp_proc_info->proc_dev.name, proc_dev->name) == 0)
        {
            // MSYS_ERROR("%s: Find %s handle = %p\n", __func__, proc_dev->name, tmp_proc_info);
            return tmp_proc_info;
        }
    }
    return NULL;
}

static proc_info_list *msys_get_child_proc_info(proc_info_list *parent_proc_info)
{
    struct list_head *tmp_proc_entry = NULL;
    proc_info_list *  tmp_proc_info  = NULL;

    list_for_each(tmp_proc_entry, &proc_info_head)
    {
        tmp_proc_info = list_entry(tmp_proc_entry, proc_info_list, list);
        if (tmp_proc_info->proc_dev.parent == parent_proc_info)
        {
            // MSYS_ERROR("%s; Find %s has child %s = %p\n", __func__, parent_proc_info->proc_dev.name,
            // tmp_proc_info->proc_dev.name, tmp_proc_info);
            return tmp_proc_info;
        }
    }
    return NULL;
}

static int msys_request_proc_attr(MSYS_PROC_ATTRIBUTE *proc_attr)
{
    int                    err = 0;
    struct proc_dir_entry *tmp_proc_entry;
    proc_info_list *       parent_proc_info;
    MSYS_PROC_ATTRIBUTE *  new_proc_attr;

    mutex_lock(&proc_info_mutex);
    if (/*proc_attr->name != NULL &&*/ proc_attr->name[0] != 0)
    {
        new_proc_attr = (MSYS_PROC_ATTRIBUTE *)kmalloc(sizeof(MSYS_PROC_ATTRIBUTE), GFP_KERNEL);
        if (!new_proc_attr)
        {
            MSYS_ERROR("kmalloc MSYS_PROC_ATTRIBUTE failed!!\n");
            BUG();
        }
        *new_proc_attr = *proc_attr; // It will be freed when release device/attributes.

        parent_proc_info = new_proc_attr->handle;
        tmp_proc_entry =
            proc_create_data(new_proc_attr->name, 0, parent_proc_info->proc_entry, &msys_proc_fops, new_proc_attr);
        if (!tmp_proc_entry)
        {
            // MSYS_ERROR("Skip since attribute %s exists\n", proc_attr->name);
            err = -EEXIST;
            kfree(new_proc_attr);
        }
        else
        {
            // MSYS_ERROR("Set attribute %s handle = %p\n", proc_attr->name, proc_attr->handle);
        }
    }
    mutex_unlock(&proc_info_mutex);
    return err;
}

static int msys_release_proc_attr(MSYS_PROC_ATTRIBUTE *proc_attr)
{
    return 0;
}

static int msys_request_proc_dev(MSYS_PROC_DEVICE *proc_dev)
{
    int             err           = 0;
    proc_info_list *new_proc_info = NULL;

    mutex_lock(&proc_info_mutex);

    if (/*proc_dev->name != NULL && */ proc_dev->name[0] != 0)
    {
        proc_dev->handle = msys_get_proc_info(proc_dev);
        if (proc_dev->handle != NULL)
        {
            // MSYS_ERROR("Device proc_info %s exist, return original handle = %p\n" , proc_dev->name,
            // proc_dev->handle);
            err = -EEXIST;
            goto GG;
        }

        new_proc_info = (proc_info_list *)kmalloc(sizeof(proc_info_list), GFP_KERNEL);
        if (!new_proc_info)
        {
            MSYS_ERROR("kmalloc proc_info_list failed!!\n");
            err = -ENOMEM;
            goto GG;
        }

        new_proc_info->proc_entry = proc_mkdir_data(
            proc_dev->name, 0, (proc_dev->parent) ? ((proc_info_list *)proc_dev->parent)->proc_entry : proc_class,
            new_proc_info);
        if (!new_proc_info->proc_entry)
        {
            MSYS_ERROR("Skip since device proc_entry %s exists\n", proc_dev->name);
            err = -EEXIST;
            kfree(new_proc_info);
            goto GG;
        }

        if (proc_dev->parent && proc_dev->size == 0)
        { // subdevice case
            new_proc_info->proc_addr = ((proc_info_list *)proc_dev->parent)->proc_addr;
        }
        else
        { // device case
            if (proc_dev->size & ~PAGE_MASK)
            {
                proc_dev->size &= PAGE_MASK;
                proc_dev->size += PAGE_SIZE;
                // MSYS_ERROR("Size not align with %ld, resize to %ld\n", PAGE_SIZE, proc_dev->size);
            }
            if (proc_dev->size > KMALLOC_MAX_SIZE)
            {
                MSYS_ERROR("allocate %lu kernel memory for proc data error\n", proc_dev->size);
                err = -ENOMEM;
                kfree(new_proc_info);
                goto GG;
            }
            new_proc_info->proc_addr = kmalloc(proc_dev->size, GFP_KERNEL);
            if (!new_proc_info->proc_addr)
            {
                MSYS_ERROR("allocate %lu kernel memory for proc data error\n", proc_dev->size);
                err = -ENOMEM;
                kfree(new_proc_info);
                goto GG;
            }
            proc_create(".mmap", 0, new_proc_info->proc_entry,
                        &msys_proc_mmap_fops); // It will be freed when relealse device.
        }

        proc_dev->handle        = new_proc_info;
        new_proc_info->proc_dev = *proc_dev;
        list_add(&new_proc_info->list, &proc_info_head);
        // MSYS_ERROR("Set device %s handle = %p\n", new_proc_info->proc_dev.name, new_proc_info->proc_dev.handle);
    }
GG:
    mutex_unlock(&proc_info_mutex);
    return err;
}

static int msys_release_proc_dev(MSYS_PROC_DEVICE *proc_dev)
{
    int             err              = 0;
    proc_info_list *tmp_proc_info    = NULL;
    proc_info_list *target_proc_info = NULL;
    proc_info_list *parent_proc_info = NULL;
    proc_info_list *child_proc_info  = NULL;

    target_proc_info = msys_get_proc_info(proc_dev);
    mutex_lock(&proc_info_mutex);
    if (target_proc_info == NULL)
    {
        MSYS_ERROR("%s: Cannot find handle of %s\n", __func__, proc_dev->name);
        err = -ENODEV;
    }
    else
    {
        // Remove proc_entry
        proc_remove(target_proc_info->proc_entry);
        tmp_proc_info = target_proc_info;
        // Find all proc_info's child from proc_info_list and remove proc_info from bottom which doesn't have child.
        do
        {
            child_proc_info = msys_get_child_proc_info(tmp_proc_info);
            if (child_proc_info == NULL)
            {
                parent_proc_info = tmp_proc_info->proc_dev.parent;
                // MSYS_ERROR("%s: Free %s handle = %p\n", __func__, tmp_proc_info->proc_dev.name,
                // tmp_proc_info->proc_dev.handle);
                __list_del_entry(&tmp_proc_info->list);
                kfree(tmp_proc_info);
                if (tmp_proc_info != target_proc_info)
                {
                    tmp_proc_info = parent_proc_info;
                }
                else
                {
                    break;
                }
            }
            else
                tmp_proc_info = child_proc_info;
        } while (1);
    }
    mutex_unlock(&proc_info_mutex);
    return err;
}
#endif
static struct CamClass *msys_sysfs_camclass    = NULL;
static struct class *   msys_sysfs_class       = NULL;
static struct CamClass *msys_sysfs_ut_camclass = NULL;
static struct class *   msys_sysfs_ut_class    = NULL;

struct CamClass *msys_get_sysfs_camclass(void)
{
    if (!msys_sysfs_camclass)
    {
        msys_sysfs_camclass = CamClassCreate(CAM_THIS_MODULE, "sgs");
        if (!msys_sysfs_camclass)
        {
            MSYS_ERROR("cannot get cam class for sysfs\n");
        }
    }
    return msys_sysfs_camclass;
}
EXPORT_SYMBOL(msys_get_sysfs_camclass);

struct class *msys_get_sysfs_class(void)
{
    struct CamClass *cam_class = NULL;
    if (!msys_sysfs_class)
    {
        cam_class = msys_get_sysfs_camclass();
        if (!cam_class)
        {
            MSYS_ERROR("call msys_get_sysfs_camclass fail.\n");
            msys_sysfs_class = NULL;
        }
        else
        {
            msys_sysfs_class = CamClassGetInternalClass(cam_class);
        }
    }
    return msys_sysfs_class;
}
EXPORT_SYMBOL(msys_get_sysfs_class);

struct CamClass *msys_get_sysfs_ut_camclass(void)
{
    if (!msys_sysfs_ut_camclass)
    {
        msys_sysfs_ut_camclass = CamClassCreate(CAM_THIS_MODULE, "sgs_ut");
        if (!msys_sysfs_ut_camclass)
        {
            MSYS_ERROR("cannot get cam class for sysfs\n");
        }
    }
    return msys_sysfs_ut_camclass;
}
EXPORT_SYMBOL(msys_get_sysfs_ut_camclass);

struct class *msys_get_sysfs_ut_class(void)
{
    struct CamClass *cam_class = NULL;
    if (!msys_sysfs_ut_class)
    {
        cam_class = msys_get_sysfs_ut_camclass();
        if (!cam_class)
        {
            MSYS_ERROR("call msys_get_sysfs_ut_camclass fail.\n");
            msys_sysfs_ut_class = NULL;
        }
        else
        {
            msys_sysfs_ut_class = CamClassGetInternalClass(cam_class);
        }
    }
    return msys_sysfs_ut_class;
}
EXPORT_SYMBOL(msys_get_sysfs_ut_class);

#if defined(CONFIG_MSYS_DMA_SYSFS)
extern int msys_dma_copy(MSYS_DMA_COPY *cfg);
extern int msys_dma_fill(MSYS_DMA_FILL *pstDmaCfg);
extern int msys_dma_blit(MSYS_DMA_BLIT *pstMdmaCfg);
extern int msys_dma_copy_lineoffset(MSYS_DMA_BLIT *cfg);
extern int msys_dma_fill_lineoffset(MSYS_DMA_FILL_BILT *pstDmaCfg);

#if defined(CONFIG_MS_MOVE_DMA)
static ssize_t movedma(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        int                ret = 0;
        unsigned long long phyaddr_src;  // MIU address of source
        unsigned long long phyaddr_dst;  // MIU address of destination
        unsigned int       lineofst_src; // line-offset of source, set 0 to disable line offset
        unsigned int       lineofst_dst; // line-offset of destination, set 0 to disable line offset
        unsigned int       width_src;    // width of source, set 0 to disable line offset
        unsigned int       width_dst;    // width of destination, set 0 to disable line offset
        unsigned int       length;       // total size (bytes)
        MSYS_DMA_BLIT      dmaBlit_info;

        /* parsing input data */
        ret = sscanf(buf, "%llu %llu %d %d %d %d %d", &phyaddr_src, &phyaddr_dst, &lineofst_src, &lineofst_dst,
                     &width_src, &width_dst, &length);
            != 1);
            if (!ret)
            {
                MSYS_ERROR("function: %s faill \n", __FUNCTION__);
                return n;
            }
            dmaBlit_info.phyaddr_src  = phyaddr_src;
            dmaBlit_info.phyaddr_dst  = phyaddr_dst;
            dmaBlit_info.lineofst_src = lineofst_src;
            dmaBlit_info.lineofst_dst = lineofst_dst;
            dmaBlit_info.width_src    = width_src;
            dmaBlit_info.width_dst    = width_dst;
            dmaBlit_info.length       = length;
            msys_dma_blit(&dmaBlit_info);
            printk("msys_dma_blit end \n");
    }
    return n;
}
DEVICE_ATTR(movedma, 0200, NULL, movedma);
#else
static ssize_t bdma_bitblit(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        int                ret = 0;
        unsigned long long phyaddr_src;  // MIU address of source
        unsigned long long phyaddr_dst;  // MIU address of destination
        unsigned int       lineofst_src; // line-offset of source, set 0 to disable line offset
        unsigned int       lineofst_dst; // line-offset of destination, set 0 to disable line offset
        unsigned int       width_src;    // width of source, set 0 to disable line offset
        unsigned int       width_dst;    // width of destination, set 0 to disable line offset
        unsigned int       length;       // total size (bytes)
        MSYS_DMA_BLIT      dmaBlit_info = {0};
        /* parsing input data */
        ret = sscanf(buf, "%llu %llu %d %d %d %d %d", &phyaddr_src, &phyaddr_dst, &lineofst_src, &lineofst_dst,
                     &width_src, &width_dst, &length);
        if (!ret)
        {
            MSYS_ERROR("function: %s faill \n", __FUNCTION__);
            return n;
        }

        dmaBlit_info.phyaddr_src  = phyaddr_src;
        dmaBlit_info.phyaddr_dst  = phyaddr_dst;
        dmaBlit_info.lineofst_src = lineofst_src;
        dmaBlit_info.lineofst_dst = lineofst_dst;
        dmaBlit_info.width_src    = width_src;
        dmaBlit_info.width_dst    = width_dst;
        dmaBlit_info.length       = length;
        msys_dma_blit(&dmaBlit_info);
        printk("bitblit done\n");
    }
    return n;
}
DEVICE_ATTR(bdma_bitblit, 0200, NULL, bdma_bitblit);

#endif

static ssize_t bdmacopy_oft(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        unsigned long long phyaddr; // MIU address of source
        unsigned long long desaddr; // MIU address of source
        //            unsigned int pattern;         // width of destination, set 0 to disable line offset
        unsigned int  length; // total size (bytes)
        MSYS_DMA_BLIT dmaCopyoft_info;
        unsigned int  srcw, dstw;
        unsigned int  srcwlineoft, dstwlineoft;
        int           ret = 0;
        ret = sscanf(buf, "%llu %d %llu %d %d %d %d", &phyaddr, &length, &desaddr, &srcw, &srcwlineoft, &dstw,
                     &dstwlineoft);
        /* parsing input data */
        if (!ret)
        {
            MSYS_ERROR("function: %s faill \n", __FUNCTION__);
            return n;
        }

        printk("phyaddr=%llu length=%x desaddr=%llu srcw=%x srcwlineoft=%x dstw=%x dstwlineoft=%x\n", phyaddr, length,
               desaddr, srcw, srcwlineoft, dstw, dstwlineoft);

        dmaCopyoft_info.phyaddr_src = phyaddr;
        dmaCopyoft_info.length      = length;
        dmaCopyoft_info.phyaddr_dst = desaddr;

        dmaCopyoft_info.lineofst_src = srcwlineoft;
        dmaCopyoft_info.lineofst_dst = dstwlineoft;
        dmaCopyoft_info.width_src    = srcw;
        dmaCopyoft_info.width_dst    = dstw;

        msys_dma_copy_lineoffset(&dmaCopyoft_info);
        printk("msys_dma_copy_oft end \n");
    }
    return n;
}
DEVICE_ATTR(bdmacopy_oft, 0200, NULL, bdmacopy_oft);

static ssize_t bdmacopy(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        unsigned long long phyaddr; // MIU address of source
        unsigned long long desaddr; // MIU address of source
        //            unsigned int pattern;         // width of destination, set 0 to disable line offset
        unsigned int  length; // total size (bytes)
        MSYS_DMA_COPY dmaCopy_info;
        int           ret = 0;
        /* parsing input data */
        ret = sscanf(buf, "%llu %d %llu", &phyaddr, &length, &desaddr);
        if (!ret)
        {
            MSYS_ERROR("function: %s faill \n", __FUNCTION__);
            return n;
        }
        printk("phyaddr=%llu length=%x desaddr=%llu\n", phyaddr, length, desaddr);
        dmaCopy_info.phyaddr_src = phyaddr;
        dmaCopy_info.length      = length;
        dmaCopy_info.phyaddr_dst = desaddr;
        msys_dma_copy(&dmaCopy_info);
        printk("msys_dma_copy end \n");
    }
    return n;
}
DEVICE_ATTR(bdmacopy, 0200, NULL, bdmacopy);

static ssize_t bdmafill_oft(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        unsigned long long phyaddr; // MIU address of source
        unsigned int       pattern; // width of destination, set 0 to disable line offset
        unsigned int       length;  // total size (bytes)
        MSYS_DMA_FILL_BILT dmaFilloft_info;
        unsigned int       lineofst_dst, width_dst;
        int                ret = 0;
        /* parsing input data */
        ret = sscanf(buf, "%llu %d %d %d %d", &phyaddr, &length, &pattern, &width_dst, &lineofst_dst) != 1);
        if (!ret)
        {
            MSYS_ERROR("function: %s faill \n", __FUNCTION__);
            return n;
        }

        printk("phyaddr=%llu length=%x pattern=%x w=%x line=%x\n", phyaddr, length, pattern, width_dst, lineofst_dst);
        dmaFilloft_info.phyaddr      = phyaddr;
        dmaFilloft_info.length       = length;
        dmaFilloft_info.pattern      = pattern;
        dmaFilloft_info.lineofst_dst = lineofst_dst;
        dmaFilloft_info.width_dst    = width_dst;

        msys_dma_fill_lineoffset(&dmaFilloft_info);
        printk("msys_dma_fill end \n");
    }
    return n;
}
DEVICE_ATTR(bdmafill_oft, 0200, NULL, bdmafill_oft);

static ssize_t bdmafill(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        unsigned long long phyaddr; // MIU address of source
        unsigned int       pattern; // width of destination, set 0 to disable line offset
        unsigned int       length;  // total size (bytes)
        MSYS_DMA_FILL      dmaFill_info;
        int                ret = 0;
        /* parsing input data */
        ret = sscanf(buf, "%llu %d %d", &phyaddr, &length, &pattern);
        if (!ret)
        {
            MSYS_ERROR("function: %s faill \n", __FUNCTION__);
            return n;
        }
        printk("phyaddr=%llu length=%x pattern=%x\n", phyaddr, length, pattern);
        dmaFill_info.phyaddr = phyaddr;
        dmaFill_info.length  = length;
        dmaFill_info.pattern = pattern;
        msys_dma_fill(&dmaFill_info);
        printk("msys_dma_fill end \n");
    }
    return n;
}
DEVICE_ATTR(bdmafill, 0200, NULL, bdmafill);

#endif
#ifdef CONFIG_MSYS_DDR_SELFREFRESH_REBOOT
extern void    sgs_reboot_with_ddr_selfrefresh(void);
static ssize_t ddr_selfrefresh_reboot(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        printk("jump into SRAM\n");
        printk("put DDR self-refresh\n");
        printk("then reboot...\n");
        sgs_reboot_with_ddr_selfrefresh();
    }

    return n;
}
DEVICE_ATTR(ddr_selfrefresh_reboot, 0200, NULL, ddr_selfrefresh_reboot);
#endif

#ifndef CONFIG_ARM64
static ssize_t arm_mmu_dump_ttbr(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    u32 ttb = 0;

    if (NULL != buf)
    {
        local_irq_disable();
        preempt_disable();

        asm volatile("      mrc     p15, 0, %0, c2, c0, 0           @ read TTBR0\n" : "=r"(ttb));
        isb();
        str += scnprintf(str, end - str, "TTBR0=0x%8x\n", ttb);
        ttb = 0;

        asm volatile("      mrc     p15, 0, %0, c2, c0, 1           @ read TTBR1\n" : "=r"(ttb));
        isb();
        str += scnprintf(str, end - str, "TTBR1=0x%8x\n", ttb);

        local_irq_enable();
        preempt_enable();
    }

    return (str - buf);
}
DEVICE_ATTR(arm_mmu_dump_ttbr, 0444, arm_mmu_dump_ttbr, NULL);
#endif

#ifdef CONFIG_MSYS_PADMUX
static u8   mux_success;
static char mux_string[64];

static ssize_t mux_verify_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    int                      i     = 0;
    int                      count = 0;
    drv_gpio_pad_check_info *info;

    if (mux_success)
    {
        count = drv_gpio_get_check_count();

        for (i = 0; i < count; i++)
        {
            info = (drv_gpio_pad_check_info *)drv_gpio_get_check_info(i);
            if (info->val == info->regval)
            {
                str += scnprintf(str, end - str,
                                 "\nPlease check register value of [bank: 0x%04X, offset: 0x%02X, mask: 0x%04X]\n"
                                 "Correct value is not 0x%04X, but current value is 0x%04X\n",
                                 info->base, info->offset, info->mask, info->val, info->regval);
            }
            else
            {
                str += scnprintf(str, end - str,
                                 "\nPlease check register value of [bank: 0x%04X, offset: 0x%02X, mask: 0x%04X]\n"
                                 "Correct value is 0x%04X, but current value is 0x%04X\n",
                                 info->base, info->offset, info->mask, info->val, info->regval);
            }
            if (i != (count - 1))
            {
                str += scnprintf(str, end - str, "\n");
            }
        }

        if (count == 0)
        {
            str += scnprintf(str, end - str, "success\n");
        }
    }
    else
    {
        str += scnprintf(str, end - str, mux_string);
    }

    if (str > buf)
        str--;

    str += scnprintf(str, end - str, "\n");

    return (str - buf);
}

static ssize_t mux_verify_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        u8  gpioid;
        u32 padmode;
        u8  gpioid_str[32];
        u8  padmode_str[32];

        mux_success = 0;

        /* parsing input data */
        if (sscanf(buf, "%hhd %x", &gpioid, &padmode) != 2)
        {
            if (sscanf(buf, "%31s %31s", gpioid_str, padmode_str) != 2)
            {
                scnprintf(mux_string, sizeof(mux_string), "Format Invalid\n");
                return n;
            }
            if (drv_gpio_name_to_num(gpioid_str, &gpioid))
            {
                scnprintf(mux_string, sizeof(mux_string), "Name Invalid\n");
                return n;
            }
            if (drv_gpio_padmode_to_val(padmode_str, &padmode))
            {
                scnprintf(mux_string, sizeof(mux_string), "Mode Invalid\n");
                return n;
            }
        }

        drv_gpio_pad_val_check((unsigned char)gpioid, (unsigned int)padmode);
        mux_success = 1;
    }
    return n;
}

DEVICE_ATTR(mux_verify, 0644, mux_verify_show, mux_verify_store);

static ssize_t mux_modify_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    if (!mux_success)
    {
        str += scnprintf(str, end - str, mux_string);
    }
    else
    {
        str += scnprintf(str, end - str, "success\n");
    }

    if (str > buf)
        str--;

    str += scnprintf(str, end - str, "\n");

    return (str - buf);
}

static ssize_t mux_modify_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        u8  gpioid;
        u32 padmode;
        u8  gpioid_str[32];
        u8  padmode_str[32];

        mux_success = 0;

        /* parsing input data */
        if (sscanf(buf, "%hhd %x", &gpioid, &padmode) != 2)
        {
            if (sscanf(buf, "%31s %31s", gpioid_str, padmode_str) != 2)
            {
                scnprintf(mux_string, sizeof(mux_string), "Format Invalid\n");
                return n;
            }
            if (drv_gpio_name_to_num(gpioid_str, &gpioid))
            {
                scnprintf(mux_string, sizeof(mux_string), "Name Invalid\n");
                return n;
            }
            if (drv_gpio_padmode_to_val(padmode_str, &padmode))
            {
                scnprintf(mux_string, sizeof(mux_string), "Mode Invalid\n");
                return n;
            }
        }

        if (drv_gpio_pad_val_set((unsigned char)gpioid, (unsigned int)padmode))
        {
            scnprintf(mux_string, sizeof(mux_string), "Pad can not take this mode\n");
            return n;
        }
        mux_success = 1;
    }
    return n;
}
DEVICE_ATTR(mux_modify, 0644, mux_modify_show, mux_modify_store);

#endif

#ifdef CONFIG_MSYS_GPIO

static u8   gpio_success;
static char gpio_string[64];
static u8   gpio_driving_level;
static u8   gpio_pull_status;

static ssize_t gpio_pull_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    if (!gpio_success)
    {
        str += scnprintf(str, end - str, gpio_string);
    }
    else
    {
        if (gpio_pull_status == 0)
        {
            str += scnprintf(str, end - str, "up\n");
        }
        else if (gpio_pull_status == 1)
        {
            str += scnprintf(str, end - str, "down\n");
        }
        else
        {
            str += scnprintf(str, end - str, "off\n");
        }
    }

    if (str > buf)
        str--;

    str += scnprintf(str, end - str, "\n");

    return (str - buf);
}

static ssize_t gpio_pull_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        u8 gpioid;
        u8 gpioid_str[32];
        u8 pullmode_str[32];
        gpio_success = 0;
        /* parsing input data */

        if (sscanf(buf, "%hhd %31s", &gpioid, pullmode_str) == 1)
        {
            if (drv_gpio_pull_status(gpioid, &gpio_pull_status))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport pull mode or Name Invalid\n");
                return n;
            }
            else
            {
                gpio_success = 1;
                return n;
            }
        }
        else if (sscanf(buf, "%31s %31s", gpioid_str, pullmode_str) == 1)
        {
            if (drv_gpio_name_to_num(gpioid_str, &gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "Name Invalid\n");
                return n;
            }
            else
            {
                if (drv_gpio_pull_status(gpioid, &gpio_pull_status))
                {
                    scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport pull mode\n");
                    return n;
                }
                else
                {
                    gpio_success = 1;
                    return n;
                }
            }
        }
        else if (sscanf(buf, "%hhd %31s", &gpioid, pullmode_str) == 2)
        {
        }
        else if (sscanf(buf, "%31s %31s", gpioid_str, pullmode_str) == 2)
        {
            if (drv_gpio_name_to_num(gpioid_str, &gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "Name Invalid\n");
                return n;
            }
        }
        else
        {
            scnprintf(gpio_string, sizeof(gpio_string), "the echo format is error\n");
            return n;
        }

        if (!strcmp(pullmode_str, "up"))
        {
            if (drv_gpio_pull_up(gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport pull mode or Name Invalid\n");
                return n;
            }
            else
            {
                drv_gpio_pull_status(gpioid, &gpio_pull_status);
            }
        }
        else if (!strcmp(pullmode_str, "down"))
        {
            if (drv_gpio_pull_down(gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport pull mode or Name Invalid\n");
                return n;
            }
            else
            {
                drv_gpio_pull_status(gpioid, &gpio_pull_status);
            }
        }
        else if (!strcmp(pullmode_str, "off"))
        {
            if (drv_gpio_pull_off(gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport pull mode or Name Invalid\n");
                return n;
            }
            else
            {
                drv_gpio_pull_status(gpioid, &gpio_pull_status);
            }
        }
        else
        {
            scnprintf(gpio_string, sizeof(gpio_string), "Pull Mode Invalid\n");
            return n;
        }

        gpio_success = 1;
    }
    return n;
}
DEVICE_ATTR(gpio_pull, 0644, gpio_pull_show, gpio_pull_store);

static ssize_t gpio_drive_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    if (!gpio_success)
    {
        str += scnprintf(str, end - str, gpio_string);
    }
    else
    {
        str += scnprintf(str, end - str, "gpio driving level is %d\n", gpio_driving_level);
    }

    if (str > buf)
        str--;

    str += scnprintf(str, end - str, "\n");

    return (str - buf);
}

static ssize_t gpio_drive_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        u8  gpioid;
        int drivelvl;
        u8  gpioid_str[32];

        gpio_success = 0;

        /* parsing input data */
        if (sscanf(buf, "%hhd %d", &gpioid, &drivelvl) == 1)
        {
            if (drv_gpio_drv_get(gpioid, &gpio_driving_level))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport set driving or Name Invalid\n");
                return n;
            }
        }
        else if (sscanf(buf, "%31s %d", gpioid_str, &drivelvl) == 1)
        {
            if (drv_gpio_name_to_num(gpioid_str, &gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "Name Invalid\n");
                return n;
            }
            else
            {
                if (drv_gpio_drv_get(gpioid, &gpio_driving_level))
                {
                    scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport set driving or Name Invalid\n");
                    return n;
                }
            }
        }
        else if (sscanf(buf, "%hhd %d", &gpioid, &drivelvl) == 2)
        {
            if (drv_gpio_drv_set(gpioid, drivelvl))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport this level\n");
                return n;
            }
            else
            {
                drv_gpio_drv_get(gpioid, &gpio_driving_level);
            }
        }
        else if (sscanf(buf, "%31s %d", gpioid_str, &drivelvl) == 2)
        {
            if (drv_gpio_name_to_num(gpioid_str, &gpioid))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "Name Invalid\n");
                return n;
            }
            if (drv_gpio_drv_set(gpioid, drivelvl))
            {
                scnprintf(gpio_string, sizeof(gpio_string), "This GPIO unsupport this level\n");
                return n;
            }
            else
            {
                drv_gpio_drv_get(gpioid, &gpio_driving_level);
            }
        }
        else
        {
            scnprintf(gpio_string, sizeof(gpio_string), "the echo format is error\n");
            return n;
        }

        gpio_success = 1;
    }
    return n;
}
DEVICE_ATTR(gpio_drive, 0644, gpio_drive_show, gpio_drive_store);

#endif

static int __init msys_init(void)
{
    int ret;

    // ret = misc_register(&sys_dev);
    ret = register_chrdev(MAJOR_SYS_NUM, "msys", &msys_fops);
    if (ret != 0)
    {
        MSYS_ERROR("cannot register msys  (err=%d)\n", ret);
    }

    sys_dev.this_device =
        device_create(msys_get_sysfs_class(), NULL, CAM_DEVICE_MKDEV(MAJOR_SYS_NUM, MINOR_SYS_NUM), NULL, "msys");

    sys_dev.this_device->dma_mask          = &sys_dma_mask;
    sys_dev.this_device->coherent_dma_mask = sys_dma_mask;

#ifdef CONFIG_ARM64
    // Because this driver use character dirver mode not plateform-bus-driver mode.
    // So we need to configure the dma to register swiotlb ops.
    of_dma_configure(sys_dev.this_device, sys_dev.this_device->of_node, true);

    // Set the mask of DMA to support DRAM bigger than 4GB
    if (dma_set_mask_and_coherent(sys_dev.this_device, DMA_BIT_MASK(64)))
    {
        MSYS_ERROR("no suitable DMA available\n");
    }
#endif

#if defined(CONFIG_MIU0_DMA_PFN_OFFSET)
    dma_direct_set_offset(sys_dev, SOC_HIGH_PHYS_START, SOC_LOW_PHYS_START, SOC_HIGH_PHYS_SIZE);
#endif

    mutex_init(&dmem_mutex);
    INIT_LIST_HEAD(&kept_mem_head);
    INIT_LIST_HEAD(&fixed_mem_head);

    device_create_file(sys_dev.this_device, &dev_attr_dmem);
    device_create_file(sys_dev.this_device, &dev_attr_dmem_alloc);
    device_create_file(sys_dev.this_device, &dev_attr_bw_set_bist);
    device_create_file(sys_dev.this_device, &dev_attr_dmem_release);
    device_create_file(sys_dev.this_device, &dev_attr_test_print);  // create device file
    device_create_file(sys_dev.this_device, &dev_attr_cpu_loading); // create device file
    device_create_file(sys_dev.this_device, &dev_attr_irq_control); // create device file
#ifdef CONFIG_MSYS_DMEM_SYSFS_ALL
    device_create_file(sys_dev.this_device, &dev_attr_fixed_dmem);
    device_create_file(sys_dev.this_device, &dev_attr_unfix_dmem);
    device_create_file(sys_dev.this_device, &dev_attr_dmem_retry_count);
    device_create_file(sys_dev.this_device, &dev_attr_dmem_realloc);
#endif

#ifdef CONFIG_MS_PIU_TICK_API
    device_create_file(sys_dev.this_device, &dev_attr_PIU_T);
#endif

#ifdef CONFIG_SGS_CPU_FREQ
    device_create_file(sys_dev.this_device, &dev_attr_TEMP_R);
#endif

    device_create_file(sys_dev.this_device, &dev_attr_REBOOT_TYPE);
    device_create_file(sys_dev.this_device, &dev_attr_CHIP_ID);
    device_create_file(sys_dev.this_device, &dev_attr_CHIP_VERSION);
    device_create_file(sys_dev.this_device, &dev_attr_CACHE_ALIGNMENT);

#ifdef CONFIG_MS_US_TICK_API
    device_create_file(sys_dev.this_device, &dev_attr_us_ticks);
#endif

#ifdef CONFIG_SGS_PROFILING_TIME
    device_create_file(sys_dev.this_device, &dev_attr_booting_time);
#if defined(CONFIG_PM) || defined(CONFIG_SUSPEND)
    device_create_file(sys_dev.this_device, &dev_attr_pm_stage_profiler);
#endif
#endif

#ifdef CONFIG_OPTEE
    device_create_file(sys_dev.this_device, &dev_attr_tz_profiling);
#endif

#if defined(CONFIG_MSYS_DMA_SYSFS)
#if defined(CONFIG_MS_MOVE_DMA)
    device_create_file(sys_dev.this_device, &dev_attr_movedma);
#else
    device_create_file(sys_dev.this_device, &dev_attr_bdma_bitblit);
#endif
    device_create_file(sys_dev.this_device, &dev_attr_bdmafill);
    device_create_file(sys_dev.this_device, &dev_attr_bdmafill_oft);
    device_create_file(sys_dev.this_device, &dev_attr_bdmacopy);
    device_create_file(sys_dev.this_device, &dev_attr_bdmacopy_oft);
#endif
#if defined(CONFIG_MSYS_DDR_SELFREFRESH_REBOOT)
    device_create_file(sys_dev.this_device, &dev_attr_ddr_selfrefresh_reboot);
#endif
#ifndef CONFIG_ARM64
    device_create_file(sys_dev.this_device, &dev_attr_arm_mmu_dump_ttbr);
#endif
#ifdef CONFIG_MSYS_PADMUX
    device_create_file(sys_dev.this_device, &dev_attr_mux_verify);
    device_create_file(sys_dev.this_device, &dev_attr_mux_modify);
#endif
#ifdef CONFIG_MSYS_GPIO
    device_create_file(sys_dev.this_device, &dev_attr_gpio_pull);
    device_create_file(sys_dev.this_device, &dev_attr_gpio_drive);
#endif
#if defined(CONFIG_PROC_FS) && defined(CONFIG_MSYS_REQUEST_PROC)
    mutex_init(&proc_info_mutex);
    INIT_LIST_HEAD(&proc_info_head);
    proc_class      = proc_mkdir("sgs", NULL);
    proc_zen_kernel = proc_mkdir("kernel", proc_class);
#endif

    return 0;
}

#ifdef CONFIG_MSYS_KFILE_API
//!!!! msys_kfile_* API has not been tested as they are not used. 2016/07/18
struct file *msys_kfile_open(const char *path, int flags, int rights)
{
    struct file *filp = NULL;
    mm_segment_t oldfs;
    int          err = 0;

    oldfs = get_fs();
    set_fs(get_ds());
    filp = filp_open(path, flags, rights);
    set_fs(oldfs);
    if (IS_ERR(filp))
    {
        err = PTR_ERR(filp);
        return NULL;
    }
    return filp;
}
EXPORT_SYMBOL(msys_kfile_open);

void msys_kfile_close(struct file *fp)
{
    if (fp)
    {
        filp_close(fp, NULL);
    }
}
EXPORT_SYMBOL(msys_kfile_close);

int msys_kfile_write(struct file *fp, unsigned long long offset, unsigned char *data, unsigned int size)
{
    mm_segment_t oldfs;
    int          ret = -EINVAL;

    if (fp)
    {
        oldfs = get_fs();
        set_fs(get_ds());
        ret = vfs_write(fp, data, size, &offset);
        set_fs(oldfs);
    }
    return ret;
}
EXPORT_SYMBOL(msys_kfile_write);

int msys_kfile_read(struct file *fp, unsigned long long offset, unsigned char *data, unsigned int size)
{
    mm_segment_t oldfs;
    int          ret;

    oldfs = get_fs();
    set_fs(get_ds());

    ret = vfs_read(fp, data, size, &offset);

    set_fs(oldfs);
    return ret;
}
EXPORT_SYMBOL(msys_kfile_read);
#endif

pgd_t *msys_get_pgd_offset_k(unsigned long va)
{
    return pgd_offset_k(va);
}
EXPORT_SYMBOL(msys_get_pgd_offset_k);

suspend_keep_info *get_suspend_info(void)
{
    suspend_keep_info *suspend_info = NULL;

    suspend_info = (suspend_keep_info *)__va(MIU0_BASE);
    return suspend_info;
}
EXPORT_SYMBOL(get_suspend_info);

subsys_initcall(msys_init);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SYSTEM driver");
MODULE_LICENSE("GPL");
