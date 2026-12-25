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

#include <linux/delay.h>
#include <ms_platform.h>
#include <registers.h>
#include <drv_types.h>

enum measure_clk_dev
{
    MEASURE_CLK_TEST = 0,
    MEASURE_CLK_MIU,
    MEASURE_CLK_MCU,
    MEASURE_CLK_IMI,
    MEASURE_CLK_RISC,
    MEASURE_CLK_PCIE0,
    MEASURE_CLK_PCIE1,
    MEASURE_CLK_SPI,
    MEASURE_CLK_NUM,
};

int measure_clk_function(enum measure_clk_dev dev, char *buf)
{
    u32     calc_cnt  = 0;
    u32     speed     = 0;
    ktime_t timeout   = 5; // 5 msec
    ktime_t starttime = 0;

    if (dev >= MEASURE_CLK_NUM)
        return 0;

    OUTREGMSK16(BASE_REG_L3BRIDGE + REG_ID_7C, 0x0001, 0x0001);

    OUTREGMSK16(BASE_REG_L3BRIDGE + REG_ID_7F, 0x2000, 0xFF00);

    starttime = ktime_get();

    while (ktime_ms_delta(ktime_get(), starttime) < timeout)
    {
        if ((INREG16(BASE_REG_L3BRIDGE + REG_ID_7F) & 0xFF00) == 0x0000)
            break;
    }

    if ((INREG16(BASE_REG_L3BRIDGE + REG_ID_7F) & 0xFF00) != 0x0000)
    {
        pr_err("measure clock clear timeout!!!\n");
        print_hex_dump(KERN_CONT, "l3brodge:", DUMP_PREFIX_OFFSET, 32, 4,
                       (const void *)(unsigned long)IO_ADDRESS(BASE_REG_L3BRIDGE), 0x80 << 2, false);
        return 0;
    }

    OUTREGMSK16(BASE_REG_L3BRIDGE + REG_ID_7F, dev, 0x0007);

    OUTREGMSK16(BASE_REG_L3BRIDGE + REG_ID_7F, 0x4000, 0xFF00);

    starttime = ktime_get();

    while (ktime_ms_delta(ktime_get(), starttime) < timeout)
    {
        if ((INREG16(BASE_REG_L3BRIDGE + REG_ID_7F) & 0xFF00) == 0x8000)
            break;
    }

    if ((INREG16(BASE_REG_L3BRIDGE + REG_ID_7F) & 0xFF00) != 0x8000)
    {
        pr_err("measure clock timeout!!!\n");
        print_hex_dump(KERN_CONT, "l3brodge:", DUMP_PREFIX_OFFSET, 32, 4,
                       (const void *)(unsigned long)IO_ADDRESS(BASE_REG_L3BRIDGE), 0x80 << 2, false);
        return 0;
    }

    calc_cnt = INREG16(BASE_REG_L3BRIDGE + REG_ID_7D) | ((INREG16(BASE_REG_L3BRIDGE + REG_ID_7E) & 0x1) << 16);
    speed    = calc_cnt * 12000;

    switch (dev)
    {
        case MEASURE_CLK_TEST:
            return scnprintf(buf, PAGE_SIZE, "TEST  CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_MIU:
            return scnprintf(buf, PAGE_SIZE, "MIU   CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_MCU:
            return scnprintf(buf, PAGE_SIZE, "MCU   CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_IMI:
            return scnprintf(buf, PAGE_SIZE, "IMI   CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_RISC:
            return scnprintf(buf, PAGE_SIZE, "RISC  CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_PCIE0:
            return scnprintf(buf, PAGE_SIZE, "PCIE0 CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_PCIE1:
            return scnprintf(buf, PAGE_SIZE, "PCIE1 CLK rate = %d Hz \n", speed);
        case MEASURE_CLK_SPI:
            return scnprintf(buf, PAGE_SIZE, "SPI   CLK rate = %d Hz \n", speed);
        default:
            return 0;
    }

    return 0;
}

