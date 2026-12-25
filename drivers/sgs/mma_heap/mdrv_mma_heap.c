/*
 * mdrv_mma_heap.c- Sgs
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

#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/mman.h>
#include <linux/export.h>
#include <linux/nodemask.h>
#include <linux/initrd.h>
#include <linux/of_fdt.h>
#include <linux/highmem.h>
#include <linux/gfp.h>
#include <linux/memblock.h>
#include <linux/sizes.h>
#include <asm/sections.h>
#include <asm/setup.h>
#include <asm/tlb.h>
#include <asm/fixmap.h>

#include "sgs_miubase.h"
#include "mdrv_mma_heap.h"

#define MMU_MAX_SIZE  0x4000000
#define MMU_HEAP_NAME "MMU_MMA"

int sgs_driver_boot_mma_buffer_num           = 0;
int sgs_driver_boot_mmap_reserved_buffer_num = 0;

struct MMA_BootArgs_Config mma_config[MAX_MMA_AREAS];           // NOLINT
struct MMA_BootArgs_Config mmap_reserved_config[MAX_MMA_AREAS]; // NOLINT

bool b_mma_memblock_remove = false;

#ifdef CONFIG_ARM64
extern int __init arm_add_memory(u64 start, u64 size);
#endif

EXPORT_SYMBOL(mma_config);
EXPORT_SYMBOL(sgs_driver_boot_mma_buffer_num);
EXPORT_SYMBOL(mmap_reserved_config);
EXPORT_SYMBOL(sgs_driver_boot_mmap_reserved_buffer_num);
/*
example:
mma_heap=mma_heap_name0,miu=0,sz=0x300000
mma_heap=mma_heap_name_1,miu=0,sz=0x200000
mma_heap=mma_heap_name_2,miu=0,sz=0x400000
mma_heap=mma_heap_name_3,miu=1,sz=0x100000
*/
static bool parse_mmaheap_config(char *cmdline, struct MMA_BootArgs_Config *heapconfig)
{
    char *       option;
    unsigned int leng = 0;
    int          ret;
    // bool has_start = false;
    // int i;

    if (cmdline == NULL)
    {
        goto INVALID_HEAP_CONFIG;
    }

    option = strstr(cmdline, ",");
    if (option == NULL)
    {
        goto INVALID_HEAP_CONFIG;
    }
    leng = (int)(option - cmdline);
    if (leng > (MMA_HEAP_NAME_LENG - 1))
        leng = MMA_HEAP_NAME_LENG - 1;

    strncpy(heapconfig->name, cmdline, leng);
    heapconfig->name[leng] = '\0';

    option = strstr(cmdline, "sz=");
    if (option == NULL)
    {
        goto INVALID_HEAP_CONFIG;
    }
    option = strstr(cmdline, "miu=");
    if (option == NULL)
    {
        goto INVALID_HEAP_CONFIG;
    }
    ret = sscanf(option, "miu=%d,sz=%lx", &heapconfig->miu, &heapconfig->size);
    if (!ret)
    {
        printk(KERN_ERR "%s %d sscanf fail \r\n", __FUNCTION__, __LINE__);
    }
    option = strstr(cmdline, "max_start_off");
    if (option)
    {
        ret = sscanf(option, "max_start_off=%llx", &heapconfig->max_start_offset_to_curr_bus_base);
        if (!ret)
        {
            printk(KERN_ERR "%s %d sscanf fail \r\n", __FUNCTION__, __LINE__);
        }
    }
    else
    {
        heapconfig->max_start_offset_to_curr_bus_base = -1UL;
    }
    option = strstr(cmdline, "max_end_off");
    if (option)
    {
        ret = sscanf(option, "max_end_off=%llx", &heapconfig->max_end_offset_to_curr_bus_base);
        if (!ret)
        {
            printk(KERN_ERR "%s %d sscanf fail \r\n", __FUNCTION__, __LINE__);
        }
    }
    else
    {
        heapconfig->max_end_offset_to_curr_bus_base = -1UL;
    }

    return true;

INVALID_HEAP_CONFIG:
    heapconfig->size = 0;
    return false;
}

int __init get_mma_memblock_remove(char *cmdline)
{
    int value = 0;
    if (cmdline)
    {
        if (sscanf(cmdline, "%d", &value) != 1)
        {
            printk(KERN_ERR "error: get_mma_memblock_remove\n");
        }
    }
    if (value != 0)
    {
        b_mma_memblock_remove = true;
    }
    return 0;
}

early_param("mma_memblock_remove", get_mma_memblock_remove);

#define MMA_SIZE_MIN    (16ULL << 20)
#define MMA_LINUX_FLOOR (40ULL << 20)

extern ss_phys_addr_t lx_mem_size;

static unsigned long long mma_want[MAX_MMA_AREAS];
static bool               mma_want_given[MAX_MMA_AREAS];
static unsigned long      mma_orig_size[MAX_MMA_AREAS];

static void __init parse_mma_want(const char *cmdline, int i)
{
    const char *w = strstr(cmdline, ",want=");
    char *      end;

    if (!w)
        return;
    w += strlen(",want=");
    mma_want_given[i] = true;
    mma_want[i]       = memparse(w, &end);
    if (end == w || (*end && *end != ','))
        mma_want[i] = 0;
}

int __init setup_mma_info(char *cmdline)
{
    const int i = sgs_driver_boot_mma_buffer_num;

    if (i >= MAX_MMA_AREAS)
        return 0;
    if (cmdline)
        parse_mma_want(cmdline, i);
    if (!parse_mmaheap_config(cmdline, &mma_config[i]))
    {
        printk(KERN_ERR "error: mma_heap args invalid\n");
        mma_want_given[i] = false;
    }
    else
        sgs_driver_boot_mma_buffer_num++;

    return 0;
}

early_param("mma_heap", setup_mma_info);

static void __init apply_one_want(int i, unsigned long long want, const char *from)
{
    struct MMA_BootArgs_Config *heap   = &mma_config[i];
    unsigned long long          others = 0;
    const char *                why    = NULL;
    int                         j;

    for (j = 0; j < sgs_driver_boot_mma_buffer_num; j++)
        if (j != i)
            others += mma_config[j].size;

    if (!want)
        why = "not a size";
    else if (want & (SZ_1M - 1))
        why = "not 1 MiB aligned";
    else if (want < MMA_SIZE_MIN)
        why = "under 16 MiB";
    else if (want > ULONG_MAX)
        why = "larger than the heap's size can hold";
    else if ((unsigned long long)lx_mem_size < MMA_LINUX_FLOOR + others
             || want > (unsigned long long)lx_mem_size - MMA_LINUX_FLOOR - others)
        why = "would leave Linux under 40 MiB";
    else if (heap->max_start_offset_to_curr_bus_base != -1UL && heap->max_end_offset_to_curr_bus_base != -1UL
             && want > heap->max_end_offset_to_curr_bus_base - heap->max_start_offset_to_curr_bus_base)
        why = "larger than the window the boot loader placed it in";

    if (why)
    {
        printk(KERN_WARNING "mma heap %s: %s want=0x%llx ignored, %s; keeping 0x%lx\n", heap->name, from, want, why,
               heap->size);
        return;
    }
    printk(KERN_INFO "mma heap %s: 0x%llx from %s want= (boot loader gave 0x%lx)\n", heap->name, want, from,
           heap->size);
    mma_orig_size[i] = heap->size;
    heap->size       = (unsigned long)want;
}

static void __init apply_mma_want(void)
{
    int i;

    for (i = 0; i < sgs_driver_boot_mma_buffer_num; i++)
        if (mma_want_given[i])
            apply_one_want(i, mma_want[i], "the command line's");

    if (!CONFIG_SS_MMA_HEAP_WANT_128M || lx_mem_size <= SZ_128M - SZ_2M || lx_mem_size > SZ_128M)
        return;

    for (i = 0; i < sgs_driver_boot_mma_buffer_num; i++)
        if (!mma_want_given[i] && !strcmp(mma_config[i].name, "mma_heap_name0"))
            apply_one_want(i, CONFIG_SS_MMA_HEAP_WANT_128M, "this board's default");
}

int __init setup_mmap_reserved_info(char *cmdline)
{
    if (!parse_mmaheap_config(cmdline, &mmap_reserved_config[sgs_driver_boot_mmap_reserved_buffer_num]))
        printk(KERN_ERR "error: mmap_reserved args invalid\n");
    else
        sgs_driver_boot_mmap_reserved_buffer_num++;

    return 0;
}
early_param("mmap_reserved", setup_mmap_reserved_info);

void __init deal_with_reserved_mmap(void)
{
    int            i = 0;
    int            ret;
    ss_phys_addr_t start;
    ss_phys_addr_t end;
    ss_phys_addr_t size;
    ss_phys_addr_t base = 0;

    if (sgs_driver_boot_mmap_reserved_buffer_num == 0)
    {
        // need do nothing
        printk(KERN_WARNING "no any mmap reserved\n");
        return;
    }

    for (i = 0; i < sgs_driver_boot_mmap_reserved_buffer_num; i++)
    {
        mmap_reserved_config[i].reserved_start = 0xFFFFFFFFUL; // INVALID_PHY_ADDR;//init with invalid phy addr
        size                                   = mmap_reserved_config[i].size;
        if (size == 0)
        {
            printk(KERN_WARNING "mmap reserved size is 0, skip\n");
            continue;
        }

        if (mmap_reserved_config[i].max_start_offset_to_curr_bus_base == -1UL
            || mmap_reserved_config[i].max_end_offset_to_curr_bus_base == -1UL)
        {
            printk(KERN_WARNING "mmap reserved[%d] overbound, skip\n", i);
            continue;
        }
        start = mmap_reserved_config[i].max_start_offset_to_curr_bus_base;
        end   = mmap_reserved_config[i].max_end_offset_to_curr_bus_base;
        switch (mmap_reserved_config[i].miu)
        {
            case 0: // miu0
                start += ARM_MIU0_BUS_BASE;
                end += ARM_MIU0_BUS_BASE;
                break;
            case 1: // miu1
                start += ARM_MIU1_BUS_BASE;
                end += ARM_MIU1_BUS_BASE;
                break;
            case 2: // miu2
                start += ARM_MIU2_BUS_BASE;
                end += ARM_MIU2_BUS_BASE;
                break;
            default:
                printk(KERN_ERR "error!!! %s:%d not support miu %d in this chip!!!!\n", __FUNCTION__, __LINE__,
                       mmap_reserved_config[i].miu);
                return;
                break;
        }

        base = memblock_find_in_range(start, end, size, PAGE_SIZE);
        if (base == 0 || base < start || base > end)
        {
            ret = 0xFF0F;
            printk("%s base:%llx start:%llx end:%llx size:%llx\n", __FUNCTION__, base, start, end, size);
            goto RETURN;
        }

        arm_add_memory(base, size);

        ret = memblock_reserve(base, size);
    RETURN:
        if (ret != 0)
        {
            printk(KERN_ERR "%s memblock_reserve fail ,  ret=%d\n", __FUNCTION__, ret);
            // In early stage of starting kernel,do not use BUG().
            // replace BUG() with much normal printk to let user notice what happened for debug easier.
            // BUG();
            printk("#####################################\n");
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("#####################################\n");
            return;
        }
        else
        {
            mmap_reserved_config[i].reserved_start = base;
            printk("%s memblock_reserve success mmap_reserved_config[%d].reserved_start=", __FUNCTION__, i);
            printk("0x%llx", (unsigned long long)mmap_reserved_config[i].reserved_start);
            printk("\n");
        }
    }
}

void __init deal_with_reserve_mma_heap(void)
{
    int            i = 0, j = 0, k = 0;
    ss_phys_addr_t base = 0;
    int            ret;
    ss_phys_addr_t start;
    ss_phys_addr_t end;
    ss_phys_addr_t size;
    deal_with_reserved_mmap();
    apply_mma_want();
    if (sgs_driver_boot_mma_buffer_num == 0)
    {
        // need do nothing
        printk(KERN_WARNING "no any mma heap\n");
        return;
    }

    // check whether have same mma heap name.
    for (i = 0; i < sgs_driver_boot_mma_buffer_num - 1; i++)
    {
        if (mma_config[i].size == 0)
        {
            printk(KERN_WARNING "mma heap size is 0, skip\n");
            continue;
        }
        for (j = i + 1; j < sgs_driver_boot_mma_buffer_num; j++)
        {
            if (mma_config[j].size == 0)
            {
                printk(KERN_WARNING "mma heap size is 0, skip\n");
                continue;
            }
            if (0
                == strncmp((char *)(&mma_config[i].name[0]), (char *)(&mma_config[j].name[0]),
                           strlen((char *)(&mma_config[i].name[0])) + 1))
            {
                printk("fail,error  ,find same mma heap!!!! \n");
                printk(
                    "Please do not use different mma heap with same name , though they may in different miu or have "
                    "different size\n");

                printk("same mma heap name:  ");
                for (k = 0; k < strlen((char *)(&mma_config[i].name[0])); k++)
                {
                    printk("%c", mma_config[i].name[k]);
                }
                printk("\n");

                /*do not give BUG(),for current function deal_with_reserve_mma_heap will
                  be called by arm_memblock_init,and it is in early stage of starting kernel.
                  if BUG() while cause log only be
                  "
                  Starting kernel ...

                  Uncompressing Linux... done, booting the kernel.
                  "
                  and cause not easy to find what happened!!

                  here replace BUG() with much normal printk to let user notice what happened for debug easier.
                  */
                // BUG();
                printk("#####################################\n");
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("%s:%d  fail,error  ,find same mma heap!!!! \n", __FUNCTION__, __LINE__);
                printk("#####################################\n");

                printk("%s:%d  fail,error  return directly!!!!!!!!!!!!!!\n", __FUNCTION__, __LINE__);
                return;
            }
        }
    }

    for (i = 0; i < sgs_driver_boot_mma_buffer_num; i++)
    {
        mma_config[i].reserved_start = -1UL; // INVALID_PHY_ADDR;//init with invalid phy addr
        size                         = mma_config[i].size;
        if (size == 0)
        {
            printk(KERN_WARNING "mma heap size is 0, skip\n");
            continue;
        }
        switch (mma_config[i].miu)
        {
            case 0: // miu0
                start = (mma_config[i].max_start_offset_to_curr_bus_base == -1UL)
                            ? ARM_MIU0_BUS_BASE
                            : mma_config[i].max_start_offset_to_curr_bus_base;
                end   = (mma_config[i].max_end_offset_to_curr_bus_base == -1UL)
                            ? ARM_MIU1_BUS_BASE
                            : mma_config[i].max_end_offset_to_curr_bus_base;
                break;
            case 1: // miu1
                start = (mma_config[i].max_start_offset_to_curr_bus_base == -1UL)
                            ? ARM_MIU1_BUS_BASE
                            : mma_config[i].max_start_offset_to_curr_bus_base;
                end   = (mma_config[i].max_end_offset_to_curr_bus_base == -1UL)
                            ? ARM_MIU2_BUS_BASE
                            : mma_config[i].max_end_offset_to_curr_bus_base;
                break;
            case 2: // miu2
                start = (mma_config[i].max_start_offset_to_curr_bus_base == -1UL)
                            ? ARM_MIU2_BUS_BASE
                            : mma_config[i].max_start_offset_to_curr_bus_base;
                end   = (mma_config[i].max_end_offset_to_curr_bus_base == -1UL)
                            ? ARM_MIU3_BUS_BASE
                            : mma_config[i].max_end_offset_to_curr_bus_base;
                break;
            default:
                printk(KERN_ERR "error!!! %s:%d not support miu %d in this chip!!!!\n", __FUNCTION__, __LINE__,
                       mma_config[i].miu);
                return;
                break;
        }

    find_again:
        if (0 == strncmp(MMU_HEAP_NAME, mma_config[i].name, strlen(MMU_HEAP_NAME)))
        {
            int count = 0;
            while (count < end / MMU_MAX_SIZE)
            {
                base = memblock_find_in_range(start + count * MMU_MAX_SIZE, (count + 1) * MMU_MAX_SIZE + start, size,
                                              PAGE_SIZE);
                if (base > 0)
                {
                    break;
                }
                count++;
            }
        }
        else
        {
            base = memblock_find_in_range(start, end, size, PAGE_SIZE);
        }

        if (base == 0 && mma_orig_size[i] && mma_config[i].size != mma_orig_size[i])
        {
            printk(KERN_WARNING "mma heap %s: 0x%lx does not fit; the boot loader's 0x%lx instead\n",
                   mma_config[i].name, mma_config[i].size, mma_orig_size[i]);
            size = mma_config[i].size = mma_orig_size[i];
            goto find_again;
        }

        if (base == 0)
        {
            printk(KERN_ERR "memblock_find_in_range fail ");
            printk("start=0x%llx, end=0x%llx, size=0x%llx\n", (unsigned long long)start, (unsigned long long)end,
                   (unsigned long long)size);

            // In early stage of starting kernel,do not use BUG().
            // replace BUG() with much normal printk to let user notice what happened for debug easier.
            // BUG();
            printk("#####################################\n");
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_find_in_range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("#####################################\n");

            return;
        }

        // In early stage of starting kernel,do not use BUG_ON().
        // replace BUG_ON() with much normal printk to let user notice what happened for debug easier.
        // BUG_ON(base < start || base > end);
        if (base < start || base > end)
        {
            printk("#####################################\n");
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d base range  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("#####################################\n");
            return;
        }

        // printk("memblock_find_in_range success   \n");

        ret = memblock_reserve(base, size);
        // printk("%s:%d ",__FUNCTION__,__LINE__);
        if (ret != 0)
        {
            printk(KERN_ERR "%s memblock_reserve fail ,  ret=%d\n", __FUNCTION__, ret);
            printk("baset=0x%llx   size=0x%llx\n", (unsigned long long)base, (unsigned long long)size);

            // In early stage of starting kernel,do not use BUG().
            // replace BUG() with much normal printk to let user notice what happened for debug easier.
            // BUG();
            printk("#####################################\n");
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("%s:%d memblock_reserve  fail,error !!!! \n", __FUNCTION__, __LINE__);
            printk("#####################################\n");
        }
        else
        {
            if (b_mma_memblock_remove)
            {
                memblock_remove(base, size);
            }
            mma_config[i].reserved_start = base;
            printk("%s memblock_reserve success mma_config[%d].reserved_start=", __FUNCTION__, i);
            printk("0x%llx size:%llx", (unsigned long long)mma_config[i].reserved_start, size);
            printk("\n");
        }
    }
}
