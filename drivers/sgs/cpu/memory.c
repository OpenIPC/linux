/*
 * memory.c- Sgs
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
#include <linux/mm.h>
//#include <linux/bootmem.h>
#include <linux/pfn.h>
#include <linux/string.h>
#include <linux/module.h>
#include <linux/binfmts.h>
#ifndef CONFIG_ARM64
#include <asm/memblock.h>
#endif
#include <linux/memblock.h>
//#include <asm/bootinfo.h>
#include <asm/page.h>
#include <asm/sections.h>
#include <prom.h>
//#include <Board.h> // #include "../titania2/board/Board.h"
/*#define DEBUG*/
//#include <mach/io.h>
#include <linux/version.h>
//#include <sgs/mpatch_macro.h>

#include <linux/math64.h>

#ifdef CONFIG_ARM_LPAE
//#include <chip_setup.h>
#endif
#include "../../sgs_common/include/drv_types.h"
#include "ms_platform.h"
#include "sgs_miubase.h"

#define SGS_MEM_MAX ULLONG_MAX // aarch64 or aarch32 with LPAE

#ifdef CONFIG_ARM64
int __init arm_add_memory(u64 start, u64 size)
{
    u64 aligned_start;

    /*
     * Ensure that start/size are aligned to a page boundary.
     * Size is rounded down, start is rounded up.
     */
    aligned_start = PAGE_ALIGN(start);
    if (aligned_start > start + size)
        size = 0;
    else
        size -= aligned_start - start;

#ifndef CONFIG_ARCH_PHYS_ADDR_T_64BIT
    if (aligned_start > ULONG_MAX)
    {
        pr_crit("Ignoring memory at 0x%08llx outside 32-bit physical address space\n", (long long)start);
        return -EINVAL;
    }

    if (aligned_start + size > ULONG_MAX)
    {
        pr_crit("Truncating memory at 0x%08llx to fit in 32-bit physical address space\n", (long long)start);
        /*
         * To ensure bank->start + bank->size is representable in
         * 32 bits, we use ULONG_MAX as the upper limit rather than 4GB.
         * This means we lose a page after masking.
         */
        size = ULONG_MAX - aligned_start;
    }
#endif

    if (aligned_start < SGS_MIU0_BUS_BASE)
    {
        if (aligned_start + size <= SGS_MIU0_BUS_BASE)
        {
            pr_info("Ignoring memory below SGS_MIU0_BUS_BASE: 0x%08llx-0x%08llx\n", aligned_start,
                    aligned_start + size);
            return -EINVAL;
        }

        pr_info("Ignoring memory below SGS_MIU0_BUS_BASE: 0x%08llx-0x%08llx\n", aligned_start, (u64)SGS_MIU0_BUS_BASE);

        size -= SGS_MIU0_BUS_BASE - aligned_start;
        aligned_start = SGS_MIU0_BUS_BASE;
    }

    start = aligned_start;
    size  = size & ~(ss_phys_addr_t)(PAGE_SIZE - 1);

    /*
     * Check whether this memory region has non-zero size or
     * invalid node number.
     */
    if (size == 0)
    {
        return -EINVAL;
    }

    memblock_add(start, size);
    return 0;
}
#else /* for ARM32, arm_add_memory() from other file */
extern int __init arm_add_memory(u64 start, u64 size);
#endif

#if defined(CONFIG_ARM) && defined(CONFIG_AEABI)
s64 div64_s64_rem(s64 dividend, s64 divisor, s64 *remainder)
{
    s64 quot;

    quot = div64_s64(dividend, divisor);
    /*
     * There is no div64_s64_rem() in kernel,
     * but C99 asks for (a/b)*b + a%b == a,
     * so a%b = a - (a/b)*b.
     */
    *remainder = dividend - quot * divisor;
    return quot;
}

extern unsigned long long __aeabi_uldivmod(unsigned long long dividend, unsigned long long divisor); // NOLINT
extern long long          __aeabi_ldivmod(long long dividend, long long divisor);                    // NOLINT
EXPORT_SYMBOL(__aeabi_uldivmod);
EXPORT_SYMBOL(__aeabi_ldivmod);
#endif

static char       coredump_path[CORENAME_MAX_SIZE] = {0};
static int __init coredump_setup(char *str)
{
    if (str != NULL)
    {
        strncpy(coredump_path, str, CORENAME_MAX_SIZE - 1);
    }
    else
    {
        printk("depend on core pattern\n");
    }
    return 0;
}
early_param("CORE_DUMP_PATH", coredump_setup);

static unsigned long mmumemsize   = 0;
unsigned long        mmu_mem_size = 0xFFFFFFFFUL; // default setting

static ss_phys_addr_t mmumemaddr   = 0;
ss_phys_addr_t        mmu_mem_addr = 0xFFFFFFFFUL; // default setting

EXPORT_SYMBOL(mmu_mem_addr);
EXPORT_SYMBOL(mmu_mem_size);

static int __init mmu_mem_setup(char *str)
{
    // printk("MMU_MEM= %s\n", str);
    if (str != NULL)
    {
        if (sscanf(str, "%llx,%lx", &mmumemaddr, &mmumemsize) != 2)
        {
            printk("%s: argument format is not exactly match \"%s\"\n", __FUNCTION__, str);
        }
        // Check_MIU_BUS(&MMUmemAddr);
    }
    else
    {
        printk("\nMMU_MEM not set\n");
    }
    return 0;
}

early_param("MMU_MEM", mmu_mem_setup);

// dram_len is the length of DRAM mapping area,not the actual length of DRAM
static ss_phys_addr_t lx_mem = 0, lxmem2size = 0, emac_mem = 0, dram_len = 0 /*, BBAddr=0*/;

// static unsigned long G3Dmem0Addr=0, G3Dmem0Len=0, G3Dmem1Addr=0, G3Dmem1Len=0, G3DCmdQAddr=0, G3DCmdQLen=0;

static ss_phys_addr_t lxmem3size = 0;
static ss_phys_addr_t lxmem3addr = 0, lxmem2addr = 0;
extern int            dts_dram_start;

ss_phys_addr_t lx_mem_addr  = SGS_MEM_MAX; // default setting
ss_phys_addr_t lx_mem2_addr = SGS_MEM_MAX; // default setting
ss_phys_addr_t lx_mem3_addr = SGS_MEM_MAX; // default setting
ss_phys_addr_t lx_mem_size  = SGS_MEM_MAX; // default setting
ss_phys_addr_t lx_mem2_size = SGS_MEM_MAX; // default setting
ss_phys_addr_t lx_mem3_size = SGS_MEM_MAX; // default setting

ss_phys_addr_t lx_mem_left_size  = SGS_MEM_MAX; // to avoid overflow in va2pa
ss_phys_addr_t lx_mem2_left_size = SGS_MEM_MAX; // to avoid overflow in va2pa

EXPORT_SYMBOL(lx_mem_addr);
EXPORT_SYMBOL(lx_mem_size);
EXPORT_SYMBOL(lx_mem2_addr);
EXPORT_SYMBOL(lx_mem2_size);
EXPORT_SYMBOL(lx_mem3_addr);
EXPORT_SYMBOL(lx_mem3_size);

EXPORT_SYMBOL(lx_mem_left_size);
EXPORT_SYMBOL(lx_mem2_left_size);

#ifdef CONFIG_MP_MM_MALI_RESERVE
unsigned long mali_reserve_size_miu0 = 0;
unsigned long mali_reserve_size_miu1 = 0;

// extern unsigned long mali_reserve_level;
#endif

#define NR_BANKS 8

struct membank
{
    unsigned long start;
    unsigned long size;
    unsigned int  highmem;
};
struct meminfo
{
    int            nr_banks;
    struct membank bank[NR_BANKS];
};

struct meminfo meminfo;

static int __init lx_mem_setup(char *str)
{
    if (str != NULL)
    {
#ifdef CONFIG_ARM64
        /*
         * In aarch32 the memory blocks are added by LX parameter.
         * In aarch64 we use the dts memory node to do this.
         * And the LX parameter is used to inform the MI.
         * These parameter should be same as the memory node of dts.
         * Try to findout a better way to do this, api eg.
         */
        if (sscanf(str, "%llx,%llx", &lx_mem_addr, &lx_mem) != 2)
        {
            printk("%s: argv format is not exactly match \"%s\"\n", __FUNCTION__, str);
        }
        else
        {
            printk("LX_MEM addr:0x%llx,size:0x%llx\n", lx_mem_addr, lx_mem);
        }
#else
        if (sscanf(str, "%llx", &lx_mem) != 1)
        {
            printk("%s: argv format is not exactly match \"%s\"\n", __FUNCTION__, str);
        }
#endif
        meminfo.nr_banks = 0;
        lx_mem_size      = lx_mem;
    }
    else
    {
        printk("\nLX_MEM not set\n");
    }
    return 0;
}

static int __init lx_mem2_setup(char *str)
{
    // printk("LX_MEM2= %s\n", str);
    if (str != NULL)
    {
        if (sscanf(str, "%llx,%llx", &lxmem2addr, &lxmem2size) != 2)
        {
            printk("%s: argument format is not exactly match \"%s\"\n", __FUNCTION__, str);
        }
    }
    else
    {
        printk("\nLX_MEM2 not set\n");
    }
    return 0;
}

static int __init lx_mem3_setup(char *str)
{
    // printk("LX_MEM3= %s\n", str);
    if (str != NULL)
    {
        if (sscanf(str, "%llx,%llx", &lxmem3addr, &lxmem3size) != 2)
        {
            printk("%s: argument format is not exactly match \"%s\"\n", __FUNCTION__, str);
        }
    }
    else
    {
        printk("\nLX_MEM3 not set\n");
    }
    return 0;
}

#if !defined(CONFIG_ARM_PATCH_PHYS_VIRT)
/*
 * Pick out the reserved memory size.  We look for reserve_mem=size,
 * where start and size are "size[M]"
 */

#include "registers.h"

int               reserveMemSize     = 0;
int               addToSystemRAMSize = 0;
static int __init early_reserve_mem(char *p)
{
    if (sscanf(p, "%dM", &reserveMemSize) != 1)
    {
        printk("%s: argument format is not exactly match \"%s\"\n", __FUNCTION__, p);
    }
    reserveMemSize *= SZ_1M; // 1 MB alignment
    addToSystemRAMSize = __pa(PAGE_OFFSET) - MIU0_BASE - reserveMemSize;
    pr_info("[%s]: reserveMemSize=%#x, addToSystemRAMSize=%#x, \n", __func__, reserveMemSize, addToSystemRAMSize);
    return 0;
}
early_param("reserve_mem", early_reserve_mem);
#endif

// early_param("mem", MEM_setup);
early_param("LX_MEM", lx_mem_setup);
early_param("LX_MEM2", lx_mem2_setup);
early_param("LX_MEM3", lx_mem3_setup);

static char b_use_def_mmap = 0;

void get_boot_mem_info(BOOT_MEM_INFO type, ss_phys_addr_t *addr, ss_phys_addr_t *len)
{
#if defined(CONFIG_SGS_OFFSET_FOR_SBOOT)
    get_boot_mem_info_sboot(type, addr, len);
    printk("!!!!!!!!!!SBOOT memory type=%x addr=%x, len=%x!!!!!!!!!!\n", type, *addr, *len);
    return;
#endif // CONFIG_SGS_OFFSET_FOR_SBOOT

    if (b_use_def_mmap == 0)
    {
        switch (type)
        {
            case LINUX_MEM:
#ifdef CONFIG_ARM64
                *addr = SGS_MIU0_BUS_BASE;
#else
                *addr = SGS_MIU0_BUS_BASE + PHYS_OFFSET - SOC_LOW_PHYS_START;
#endif
                *len = lx_mem;
                break;
            case EMAC_MEM:
#ifdef CONFIG_ARM64
                *addr = SGS_MIU0_BUS_BASE;
#else
                *addr = SGS_MIU0_BUS_BASE + PHYS_OFFSET + SOC_LOW_PHYS_START;
#endif
                *len = emac_mem;
                break;
            case LINUX_MEM2:
                if (lxmem2addr != 0 && lxmem2size != 0)
                {
                    *addr = lxmem2addr;
                    *len  = lxmem2size;
                }
                else
                {
                    *addr = 0;
                    *len  = 0;
                }
                break;
            case LINUX_MEM3:
                if (lxmem3addr != 0 && lxmem3size != 0)
                {
                    *addr = lxmem3addr;
                    *len  = lxmem3size;
                }
                else
                {
                    *addr = 0;
                    *len  = 0;
                }
                break;
            case MMU_RESERVED_MEM:
                if (mmumemaddr != 0 && mmumemsize != 0)
                {
                    *addr = mmumemaddr;
                    *len  = mmumemsize;
                }
                else
                {
                    *addr = 0;
                    *len  = 0;
                }
                break;
            default:
                *addr = 0;
                *len  = 0;
                break;
        }
    }
    else
    {
        printk("!!!!!!!!!not supported by camera chip!!!!!!!\n");
    }
}
EXPORT_SYMBOL(get_boot_mem_info);

void __init prom_meminit(void)
{
    ss_phys_addr_t linux_memory_address = 0, linux_memory_length = 0;
    ss_phys_addr_t linux_memory2_address = 0, linux_memory2_length = 0;
    ss_phys_addr_t linux_memory3_address = 0, linux_memory3_length = 0;
    ss_phys_addr_t mmu_memory_address = 0, mmu_memory_length = 0;
    u64            size  = 0;
    u64            start = 0;

    // check_boot_mem_info();
    get_boot_mem_info(LINUX_MEM, &linux_memory_address, &linux_memory_length);
    get_boot_mem_info(LINUX_MEM2, &linux_memory2_address, &linux_memory2_length);
    get_boot_mem_info(LINUX_MEM3, &linux_memory3_address, &linux_memory3_length);
    get_boot_mem_info(MMU_RESERVED_MEM, &mmu_memory_address, &mmu_memory_length);

    if ((linux_memory_address | linux_memory_length | linux_memory2_address | linux_memory2_length
         | linux_memory3_address | linux_memory3_length)
        & (0x100000 - 1))
    {
        printk("[ERR] LX_MEM, LX_MEM2, LX_MEM3 not 1MB aligned\n");
        // while(1); can't block it, it will cause printk message not output
    }

    /*
     * if you use cma_buffer, you must ensure having PMD_SIZE alignment
     */
#ifdef CONFIG_CMA
#ifdef CONFIG_MP_CMA_PATCH_LX_MEMORY_ALIGN_TO_8K_CHECK
    // align to 8K which is MIU protect unit
    if ((linux_memory_address | linux_memory_length | linux_memory2_address | linux_memory2_length
         | linux_memory3_address | linux_memory3_length)
        & (0x2000 - 1))
    {
        printk("[ERR] LX_MEM, LX_MEM2, LX_MEM3 not 8K aligned\n");
        // while(1); can't block it, it will cause printk message not output
    }
#endif
#endif
#ifdef CONFIG_ARM64
    printk("lx_mem is 0x%llx PHYS_OFFSET is 0x%llx\n", (u64)lx_mem, (u64)SGS_MIU0_BUS_BASE);
#else
    printk("lx_mem is 0x%llx PHYS_OFFSET is 0x%llx\n", (u64)lx_mem,
           (u64)SGS_MIU0_BUS_BASE + PHYS_OFFSET - SOC_LOW_PHYS_START);
#endif
    if (linux_memory_length != 0)
    {
#if defined(CONFIG_OF)
        /* clear all memblock.memory that DTS declared*/
        static int usermem = 0;
        if (usermem == 0)
        {
            usermem = 1;
            memblock_remove(memblock_start_of_DRAM(), memblock_end_of_DRAM() - memblock_start_of_DRAM());
        }
#endif
#ifdef CONFIG_ARM64
        if (lx_mem_addr == SGS_MEM_MAX)
            lx_mem_addr = start = linux_memory_address;
        else
            start = linux_memory_address = lx_mem_addr;
#else
        lx_mem_addr = start = (linux_memory_address > PHYS_OFFSET) ? (linux_memory_address) : (PHYS_OFFSET);
#endif
        lx_mem_size = size = linux_memory_length + linux_memory_address - start;
        printk("Add mem start 0x%llx size 0x%llx!!!!\n", start, size);
        arm_add_memory(start, size);
    }

    if (linux_memory2_length != 0)
    {
        lx_mem2_addr = start = linux_memory2_address;
        lx_mem2_size = size = linux_memory2_length;
        printk("Add mem start 0x%llx size 0x%llx!!!!\n", start, size);
        arm_add_memory(start, size);
    }

    if (linux_memory3_length != 0)
    {
        lx_mem3_addr = start = linux_memory3_address;
        lx_mem3_size = size = linux_memory3_length;
        printk("Add mem start 0x%llx size 0x%llx!!!!\n", start, size);
        arm_add_memory(start, size);
    }

    if (mmu_memory_length != 0)
    {
        mmu_mem_addr = start = mmu_memory_address;
        mmu_mem_size = size = mmu_memory_length;
        printk("Add mem start 0x%llx size 0x%llx!!!!\n", start, size);
        arm_add_memory(start, size);
        memblock_reserve(start, size);
    }

    printk("\n");
    printk("LX_MEM  = 0x%llx, 0x%llx\n", linux_memory_address, linux_memory_length);
    printk("LX_MEM2 = 0x%llx, 0x%llx\n", linux_memory2_address, linux_memory2_length);
    printk("LX_MEM3 = 0x%llx, 0x%llx\n", linux_memory3_address, linux_memory3_length);
    printk("MMU_MEM = 0x%llx, 0x%llx\n", mmu_memory_address, mmu_memory_length);
    printk("EMAC_LEN= 0x%llX\n", emac_mem);
    printk("DRAM_LEN= 0x%llX\n", dram_len);

    /* prevent overflow while converting pa to va for linux memory */
    if (linux_memory_length > (SGS_MEM_MAX - PAGE_OFFSET))
    {
        lx_mem_left_size  = SGS_MEM_MAX - PAGE_OFFSET;
        lx_mem2_left_size = 0;
    }
    else
    {
        lx_mem_left_size = lx_mem_size;
        if (linux_memory2_length > (SGS_MEM_MAX - PAGE_OFFSET - lx_mem_left_size))
        {
            lx_mem2_left_size = SGS_MEM_MAX - PAGE_OFFSET - lx_mem_left_size;
        }
        else
        {
            lx_mem2_left_size = lx_mem2_size;
        }
    }

    if (lx_mem_left_size != lx_mem_size)
    {
        printk("\033[31mLX_LEFT_MEM_SIZE  = 0x%X\033[m\n", (unsigned int)lx_mem_left_size);
        printk("\033[31mLX2_LEFT_MEM_SIZE  = 0x%X\033[m\n", (unsigned int)lx_mem2_left_size);
    }

    if (lx_mem2_left_size != lx_mem2_size)
    {
        printk("\033[31mLX2_LEFT_MEM_SIZE  = 0x%X\033[m\n", (unsigned int)lx_mem2_left_size);
    }
}

char *get_coredump_path(void)
{
    return coredump_path;
}
EXPORT_SYMBOL(get_coredump_path);
