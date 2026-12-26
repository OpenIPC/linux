/*
 * platform_msys.c- Sgs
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

#include <asm/uaccess.h>
#include <linux/errno.h>
#include "ms_platform.h"
#include <asm/pgtable.h>
#include "gpio.h"
#include "registers.h"
#include "mdrv_msys_io_st.h"
#include "../platform_msys.h"

#define MSYS_ERROR(fmt, args...) printk(KERN_ERR "MSYS: " fmt, ##args)
#define MSYS_WARN(fmt, args...)  printk(KERN_WARNING "MSYS: " fmt, ##args)

#define UNUSED(x) (x = x)

int msys_miu_check_cmd(const char *buf)
{
    char name[32];

    sscanf(buf, "%s", name);

    if (strcmp(name, "MIU_BIST_ALL") == 0)
        return 1;
    else if (strcmp(name, "MIU_BIST_ONESHOT") == 0)
        return 1;
    else if (strcmp(name, "MIU_BIST1_ONESHOT") == 0)
        return 1;
    else if (strcmp(name, "MIU_BIST2_ONESHOT") == 0)
        return 1;
    else if (strcmp(name, "MIU_GC0_BIST") == 0)
        return 1;
    else if (strcmp(name, "MIU_GC1_BIST") == 0)
        return 1;
    else if (strcmp(name, "MIU_GC2_BIST") == 0)
        return 1;
    else if (strcmp(name, "MIU_TEST") == 0)
        return 1;
    else if (strcmp(name, "MIU_PBIST") == 0)
        return 1;

    return 0;
}

int msys_miu_set_bist(U8 enable)
{
    MSYS_WARN("Not support this command\r\n");
    return 0;
}

int msys_miu_client_switch(msys_miu_client_sw_e sw)
{
    switch (sw)
    {
        case MSYS_MIU_CLIENT_SW_BIST:
            break;
        case MSYS_MIU_CLIENT_SW_TVTOOL:
            break;
        default:
            return -1;
    }

    return 0;
}

int msys_request_freq(MSYS_FREQGEN_INFO *freq_info)
{
    if (freq_info->padnum != PAD_CLOCK_OUT)
    {
        MSYS_ERROR("Not implement PAD: %d for this platform\n", freq_info->padnum);
        return -EINVAL;
    }

    if (freq_info->bEnable)
    {
        if (freq_info->freq != FREQ_24MHZ)
        {
            MSYS_ERROR("Not implement FREQ: %d for this platform\n", freq_info->freq);
            return -EINVAL;
        }

        if (freq_info->bInvert != false)
            MSYS_WARN("Not support invert clock in this platform");

        switch (freq_info->padnum)
        {
            case PAD_CLOCK_OUT:
                // reg_ext_xtali_se_enb[1]=0
                CLRREG16(BASE_REG_XTAL_ATOP_PA + REG_ID_06, BIT0); // enable clock
                break;
            default:
                MSYS_ERROR("Not implement PAD: %d for this platform\n", freq_info->padnum);
                break;
        }
    }
    else
    {
        // disable clk
        switch (freq_info->padnum)
        {
            case PAD_CLOCK_OUT:
                // reg_ext_xtali_se_enb[1]=1
                SETREG16(BASE_REG_XTAL_ATOP_PA + REG_ID_06, BIT1); // disable clk
                break;
            default:
                MSYS_ERROR("Not implement PAD: %d for this platform\n", freq_info->padnum);
                break;
        }
    }
    return 0;
}

void msys_miu_ioctl(MSYS_DMEM_INFO mem_info, const char *buf)
{
    printk("This method %d is not supported!\r\n", __LINE__);
    UNUSED(mem_info);
    UNUSED(buf);
}
