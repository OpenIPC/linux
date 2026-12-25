/*
 * voltage_request_init.c - Sgs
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
#include <linux/of.h>
#if defined(CONFIG_SGS_VOLTAGE_IDAC_STEP_BY_STEP)
#include <linux/delay.h>
#endif
#include "registers.h"
#include "ms_platform.h"
#include "voltage_ctrl.h"
#include "voltage_ctrl_demander.h"
#include "gpio.h"
#include "voltage_request_init.h"

#define REG_EN_IDAC_CORE       (BASE_REG_PM_SAR_PA + REG_ID_73)
#define REG_IDAC_CURR_CORE_ADJ (BASE_REG_PM_SAR_PA + REG_ID_71)
#define REG_EN_IDAC_CPU        (BASE_REG_PMSLEEP_PA + REG_ID_74)
#define REG_IDAC_CURR_CPU_ADJ  (BASE_REG_PM_SAR1_PA + REG_ID_11)

//####### IDAC VOLTAGE DEFINE FORMAT #########//
// R: 20k ohm
// BIT5:   0.5uA/1uA  (1/0)
#define IDAC_STEP_CUR_SHIFT  5
#define IDAC_STEP_CUR_MASK   BIT5
#define IDAC_STEP_CUR_SEL(n) (((n)&1) << IDAC_STEP_CUR_SHIFT)
#define IDAC_STEP_CUR_VAL(v) (((v)&IDAC_STEP_CUR_MASK) >> IDAC_STEP_CUR_SHIFT)
// BIT4:   Plus/Minus (1/0)
#define IDAC_SRC_SINK_SHIFT  4
#define IDAC_SRC_SINK_MASK   BIT4
#define IDAC_SRC_SINK_SEL(n) (((n)&1) << IDAC_SRC_SINK_SHIFT)
#define IDAC_SRC_SINK_VAL(v) (((v)&IDAC_SRC_SINK_MASK) >> IDAC_SRC_SINK_SHIFT)
// BIT3-0: Step (0-F)
#define IDAC_STEP_MASK   (BIT3 | BIT2 | BIT1 | BIT0)
#define IDAC_STEP_VAL(v) ((v)&IDAC_STEP_MASK)

#define IDAC_TB_VALID_ROW 2
#define IDAC_TB_VALID_COL 31
static const u8 idac_contrl_tb[IDAC_TB_VALID_ROW][IDAC_TB_VALID_COL] = {
    {0x00, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
     0x18, 0x19, 0x19, 0x1A, 0x1A, 0x1B, 0x1B, 0x1C, 0x1C, 0x1D, 0x1D, 0x1E, 0x1E, 0x1F, 0x1F},
    {0x00, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
     0x08, 0x08, 0x09, 0x09, 0x0A, 0x0A, 0x0B, 0x0B, 0x0C, 0x0C, 0x0D, 0x0D, 0x0E, 0x0E, 0x0F}};

#define IDAC_DBG 0

static u16 idac_get_control_setting(int voloff)
{
    int row    = !!(voloff < 0);
    int column = abs(voloff) / 10; // 10mV per step

    if (column >= IDAC_TB_VALID_COL)
    {
        printk(KERN_ERR "[%s] the column [%d] is invalid. reset column as 0\n", __FUNCTION__, column);
        column = 0;
    }

    return idac_contrl_tb[row][column];
}

#if defined(CONFIG_SGS_VOLTAGE_IDAC_STEP_BY_STEP)
static u16 idac_set_voltage_step_by_step(int base_vol, int set_vol, int cur_vol, u32 reg)
{
    u16 tmpval, num;
    u16 idac_setvol = idac_get_control_setting(set_vol - base_vol);
    u16 idac_curvol = idac_get_control_setting(cur_vol - base_vol);

#if IDAC_DBG
    printk("%s %d: base_vol=%d, setvol=%d, curr_vol=%d\r\n", __FUNCTION__, __LINE__, base_vol, set_vol, cur_vol);
#endif

    num = 0;
    while (idac_setvol != idac_curvol)
    {
        if (cur_vol > set_vol)
        {
            cur_vol -= 10;
        }
        else
        {
            cur_vol += 10;
        }
        idac_curvol = idac_get_control_setting(cur_vol - base_vol);
        tmpval      = (INREG16(reg) & 0xFFC0) | idac_curvol;
        OUTREG16(reg, tmpval);
        udelay(50);
#if IDAC_DBG
        printk("%s %d: idac_setvol=%x, idac_curvol=%x kcode=%x\r\n", __FUNCTION__, __LINE__, idac_setvol, idac_curvol,
               tmpval);
#endif
        num++;
        if (num > IDAC_TB_VALID_COL * 2)
        {
            printk(KERN_ERR "Set voltage %d is not supported.\r\n", set_vol);
        }
    }

#if IDAC_DBG
    printk("%s %d: current vol=%d\r\n", __FUNCTION__, __LINE__, cur_vol);
#endif

    return 0;
}
#endif

static int idac_get_voloff(u16 idac)
{
    u8  unit   = (idac & (1 << 5)) ? 10 : 20;
    u8  level  = idac & 0xF;
    u8  source = idac & (1 << 4);
    int voloff = 0;

    voloff = unit * level;
    if (!source)
    {
        voloff = -voloff;
    }

    return voloff;
}

int idac_get_voltage(const char *name, u32 base_vol, u32 *curvol)
{
    u16 idac_s;

#if IDAC_DBG
    printk("%s %d: name=%s, base_vol=%d\r\n", __FUNCTION__, __LINE__, name, base_vol);
#endif

    if (!strcmp(name, "core_power"))
    {
        idac_s = INREG16(REG_IDAC_CURR_CORE_ADJ) & 0x3F;
    }
    else if (!strcmp(name, "cpu_power"))
    {
        idac_s = INREG16(REG_IDAC_CURR_CPU_ADJ) & 0x3F;
    }
    else
    {
        printk(KERN_ERR "[%s] Not Support!!\n", name);
        return -1;
    }

    *curvol = base_vol + idac_get_voloff(idac_s);

#if IDAC_DBG
    printk("%s %d: name=%s, curvol=%d\r\n", __FUNCTION__, __LINE__, name, *curvol);
#endif

    return 0;
}

int idac_set_voltage(const char *name, int base_vol, int setvol)
{
    int voloff = setvol - base_vol;
    u16 mask   = IDAC_STEP_CUR_MASK | IDAC_SRC_SINK_MASK | IDAC_STEP_MASK;

#if IDAC_DBG
    printk("%s %d: name=%s, base_vol=%d, setvol=%d\r\n", __FUNCTION__, __LINE__, name, base_vol, setvol);
#endif

    if (!strcmp(name, "core_power"))
    {
        OUTREGMSK16(REG_IDAC_CURR_CORE_ADJ, idac_get_control_setting(voloff), mask);
    }
    else if (!strcmp(name, "cpu_power"))
    {
#if defined(CONFIG_SGS_VOLTAGE_IDAC_STEP_BY_STEP)
        int cur_voltage;

        get_core_voltage(name, &cur_voltage);
        idac_set_voltage_step_by_step(base_vol, setvol, cur_voltage, REG_IDAC_CURR_CPU_ADJ);
#else
        OUTREGMSK16(REG_IDAC_CURR_CPU_ADJ, idac_get_control_setting(voloff), mask);
#endif
    }
    else
    {
        printk(KERN_ERR "[%s] Not Support!!\n", name);
        return -1;
    }

#if IDAC_DBG
    printk("%s %d: name=%s finish\r\n", __FUNCTION__, __LINE__, name);
#endif

    return 0;
}

int idac_set_gpio_analog_mode(int gpio)
{
    if (gpio == PAD_PM_GPIO4)
    {
        SETREG16(BASE_REG_PM_PAD_TOP_PA + REG_ID_75, BIT0);
    }
    else if (gpio == PAD_PM_GPIO5)
    {
        SETREG16(BASE_REG_PM_PAD_TOP_PA + REG_ID_75, BIT1);
    }
    else
    {
        printk(KERN_ERR "Failed to set gpio to analog mode!!\n");
        return -1;
    }

    return 0;
}

void idac_init_core(void)
{
    // reg_en_idac_cp
    SETREG16(REG_EN_IDAC_CORE, BIT0);
    // reg_sw_mode[6]
    SETREG16(REG_IDAC_CURR_CORE_ADJ, BIT6);
}

static void idac_init_cpu(void)
{
    // reg_overwrite_en
    SETREG16(BASE_REG_PM_SAR_PA + REG_ID_7F, BIT0);
    // reg_en_idac_cpu_cp
    SETREG16(REG_EN_IDAC_CPU, BIT8);
    // reg_sw_mode_4[6]
    SETREG16(REG_IDAC_CURR_CPU_ADJ, BIT6);
}

int idac_init_one(const char *name)
{
    if (!strcmp(name, "core_power"))
    {
        idac_init_core();
    }
    else if (!strcmp(name, "cpu_power"))
    {
        idac_init_cpu();
    }
    else
    {
        printk(KERN_ERR "[%s] Not Support!!\n", name);
        return -1;
    }

    return 0;
}

int idac_get_core_max_vol_offset(void)
{
    return 20 * 0xF;
}

int idac_get_cpu_max_vol_offset(void)
{
    return 20 * 0xF;
}

int idac_get_max_vol_offset(const char *name)
{
    if (!strcmp(name, "core_power"))
    {
        return idac_get_core_max_vol_offset();
    }
    else if (!strcmp(name, "cpu_power"))
    {
        return idac_get_cpu_max_vol_offset();
    }
    else
    {
        printk(KERN_ERR "[%s] Not Support!!\n", name);
        return -1;
    }
}

int voltage_request_chip(const char *name)
{
    int ret;
    int voltage;

    ret = get_core_voltage(name, &voltage);
    if (ret < 0)
        return -EINVAL;

    if (!strcmp(name, "core_power"))
    {
        set_core_voltage("core_power", VOLTAGE_DEMANDER_USER, voltage);
    }
    else if (!strcmp(name, "cpu_power"))
    {
        set_core_voltage("cpu_power", VOLTAGE_DEMANDER_CPUFREQ, voltage);
    }

    return 0;
}
