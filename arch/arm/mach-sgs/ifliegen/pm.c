/*
* pm.c- Sgs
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

#include <linux/suspend.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <asm/suspend.h>
#include <asm/fncpy.h>
#include <asm/cacheflush.h>
#include <asm/secure_cntvoff.h>

#include <ms_platform.h>
#include <registers.h>
#include <suspend_info.h>

#ifdef CONFIG_SGS_MCU
#include <drv_mcu.h>
#endif

#ifdef CONFIG_ARM64
extern void sgs_flush_cache_all(void);
#endif
extern int psci_system_suspend(unsigned long unused);

int suspend_status = SUSPEND_STATE_AWAKE;
bool sgs_suspend_to_ram;

static uint64_t dram_crc_end;
static uint64_t dram_crc_start;
static suspend_keep_info *suspend_info;

static int __init suspend_crc_setup(char *param)
{
    if ((NULL == param) || ('\0' == *param))
    {
        return 0;
    }

    sscanf(param, "%llx,%llx", &dram_crc_start, &dram_crc_end);

    return 0;
}
early_param("suspend_crc", suspend_crc_setup);

#define PM_MCU_POWEROFF_FLAG_MASK (0xFF)

static void sgs_pm_mcu_flag_set(void)
{
    int flag = PM_MCU_POWEROFF_FLAG_MASK;

#ifdef CONFIG_PM_MCU_POWER_OFF
    flag = CONFIG_PM_MCU_MODE_ID;
#endif
    // Set the pm_mcu poweroff mode flag to the mailbox(0x18), for the judgment in tf-a
    OUTREG8(BASE_REG_MAILBOX_PA + REG_ID_18, flag & (PM_MCU_POWEROFF_FLAG_MASK));
}

static int sgs_suspend_ready(unsigned long ret)
{
    suspend_status = SUSPEND_STATE_SLEEP;

    //flush cache to ensure memory is updated before self-refresh
#ifdef CONFIG_ARM64
    sgs_flush_cache_all();
#else
    __cpuc_flush_kern_all();
#endif

    //flush tlb to ensure following translation is all in tlb
    local_flush_tlb_all();

    psci_system_suspend(0);
    return 0;
}
#ifdef CONFIG_SGS_PROFILING_TIME
#if defined(CONFIG_PM) || defined(CONFIG_SUSPEND)
extern int g_pm_stage_profiler_enabled;
extern void recode_timestamp(int mark, const char* name);
extern int recode_show(char *buf);
void sgs_printk_buf_by_line(const char *buf, size_t buf_size)
{
    const char *start = buf;
    const char *end = buf + buf_size;

    while (start < end) {
        const char *newline = strchr(start, '\n');
        if (newline == NULL) {
            printk(KERN_INFO "%.*s", (int)(end - start), start);
            break;
        } else {
            printk(KERN_INFO "%.*s", (int)(newline - start), start);
            start = newline + 1;
        }
    }
}
#endif
#endif

static int sgs_suspend_enter(suspend_state_t state)
{
    switch (state)
    {
        case PM_SUSPEND_MEM:
            printk(KERN_INFO "%s PM_SUSPEND_MEM\n", __func__);
        #ifdef CONFIG_SGS_PROFILING_TIME
        #if defined(CONFIG_PM) || defined(CONFIG_SUSPEND)
            if (g_pm_stage_profiler_enabled == 1) {
                int len = 0;
                char *buf;
                buf = kmalloc(PAGE_SIZE, GFP_KERNEL);
                if (buf == NULL)
                    return -EINVAL;
                memset(buf, 0, PAGE_SIZE);
                recode_timestamp(__LINE__, "PM_SUSPEND_MEM");
                len = recode_show(buf);
                BUG_ON(len > PAGE_SIZE);
                sgs_printk_buf_by_line(buf, len);
                kfree(buf);
            }
        #endif
        #endif
            cpu_suspend(0, sgs_suspend_ready);
            break;
        default:
            return -EINVAL;
    }

    return 0;
}

static void sgs_suspend_wake(void)
{
    sgs_pm_mcu_flag_set();

    suspend_status = SUSPEND_STATE_AWAKE;
}

static int sgs_suspend_begin(suspend_state_t state)
{
    sgs_suspend_to_ram = state == PM_SUSPEND_MEM;
    return 0;
}

struct platform_suspend_ops sgs_suspend_ops = {
    .begin    = sgs_suspend_begin,
    .enter    = sgs_suspend_enter,
    .wake     = sgs_suspend_wake,
    .valid    = suspend_valid_only_mem,
};

int __init sgs_pm_init(void)
{
    printk(KERN_INFO "%s init ...\n", __func__);

    suspend_info = (suspend_keep_info *)__va(MIU0_BASE);

    if ((dram_crc_start >= MIU0_BASE) && (dram_crc_end > dram_crc_start))
    {
        suspend_info->dram_crc_start = dram_crc_start - MIU0_BASE;
        suspend_info->dram_crc_size = dram_crc_end - dram_crc_start;
    }
    else
    {
        suspend_info->dram_crc_size = 0;
    }
    suspend_info->miu_dram_size = ((INREG16(BASE_REG_MIU_MMU + REG_ID_0D) & 0xFF) << 8) | (INREG16(BASE_REG_MIU_PA + REG_ID_3E) & 0xFF);

    suspend_set_ops(&sgs_suspend_ops);

    sgs_pm_mcu_flag_set();

    return 0;
}
