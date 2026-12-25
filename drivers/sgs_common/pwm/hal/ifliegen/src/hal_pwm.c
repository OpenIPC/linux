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

#include "hal_pwm.h"

#ifdef PWM_STR_MODE
static u8  duty_qe0[HAL_PWM_MAX_CHANNEL]    = {0};
static u8  duty0_pol[HAL_PWM_MAX_CHANNEL]   = {0};
static u32 hold_low_mode[HAL_PWM_MAX_GROUP] = {0};
static u32 group_enable[HAL_PWM_MAX_GROUP]  = {0};
static u32 group_stop[HAL_PWM_MAX_GROUP]    = {0};
static u32 group_reset[HAL_PWM_MAX_GROUP]   = {0};
static u32 pwm_polar[HAL_PWM_MAX_CHANNEL]   = {0};
static u32 pwm_div[HAL_PWM_MAX_CHANNEL]     = {0};
static u32 pwm_sync[HAL_PWM_MAX_CHANNEL]    = {0};
static u32 pwm_reset[HAL_PWM_MAX_CHANNEL]   = {0};
static u64 pwm_period[HAL_PWM_MAX_CHANNEL]  = {0};
static u64 pwm_duty[HAL_PWM_MAX_CHANNEL]    = {0};
static u64 pwm_shift[HAL_PWM_MAX_CHANNEL]   = {0};
#endif
static const u32 pwm_clk_div[17] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 23768, 65536};

void hal_pwm_dben(struct hal_pwm_cfg *pwm_cfg, u8 enable)
{
    HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_DBEN, (enable << HAL_PWM_DBEN_BIT), HAL_PWM_DBEN_MASK);
}

void hal_pwm_vdben_sw_en(struct hal_pwm_cfg *pwm_cfg, u8 enable)
{
    if (enable)
    {
        if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->addr_base + (pwm_vdben_sw[pwm_cfg->channel].bank << 9),
                                   pwm_vdben_sw[pwm_cfg->channel].offset, pwm_vdben_sw[pwm_cfg->channel].bit,
                                   pwm_vdben_sw[pwm_cfg->channel].bit);
        }
        else
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_PM_VDBEN_SW, (0x1 << HAL_PWM_PM_VDBEN_SW_BIT),
                                   HAL_PWM_PM_VDBEN_SW_MASK);
        }
    }
    else
    {
        if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->addr_base + (pwm_vdben_sw[pwm_cfg->channel].bank << 9),
                                   pwm_vdben_sw[pwm_cfg->channel].offset, 0, pwm_vdben_sw[pwm_cfg->channel].bit);
        }
        else
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_PM_VDBEN_SW, (0x0 << HAL_PWM_PM_VDBEN_SW_BIT),
                                   HAL_PWM_PM_VDBEN_SW_MASK);
        }
    }
}

u8 hal_pwm_get_duty0_pol_status(struct hal_pwm_cfg *pwm_cfg)
{
    u8 ret;

    ret = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY0_POL) & HAL_PWM_DUTY0_POL_EN_MASK;

    return ret ? 1 : 0;
}

static void hal_pwm_duty0_pol_enable(struct hal_pwm_cfg *pwm_cfg, u8 enable)
{
    if (enable)
    {
        if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_DUTY0_POL, (0x1 << HAL_PWM_DUTY0_POL_EN_BIT),
                                   HAL_PWM_DUTY0_POL_EN_MASK);
        }
        else
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_PM_DUTY0_POL_EN,
                                   (0x1 << HAL_PWM_PM_DUTY0_POL_EN_BIT), HAL_PWM_PM_DUTY0_POL_EN_MASK);
        }
    }
    else if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_DUTY0_POL, (0x0 << HAL_PWM_DUTY0_POL_EN_BIT),
                               HAL_PWM_DUTY0_POL_EN_MASK);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_PM_DUTY0_POL_EN, (0x0 << HAL_PWM_PM_DUTY0_POL_EN_BIT),
                               HAL_PWM_PM_DUTY0_POL_EN_MASK);
    }
}

u8 hal_pwm_get_duty0_status(struct hal_pwm_cfg *pwm_cfg)
{
    u8 ret;

    ret = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_QE0) & HAL_PWM_DUTY_QE0_MASK;

    return ret ? 1 : 0;
}

static void hal_pwm_duty0_enable(struct hal_pwm_cfg *pwm_cfg, u8 enable)
{
    if (enable)
    {
        if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_QE0, (0x1 << HAL_PWM_DUTY_QE0_BIT),
                                   HAL_PWM_DUTY_QE0_MASK);
        }
        else
        {
            HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_PM_DUTY_QE0, (0x1 << HAL_PWM_PM_DUTY_QE0_BIT),
                                   HAL_PWM_PM_DUTY_QE0_MASK);
        }
    }
    else if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_QE0, (0x0 << HAL_PWM_DUTY_QE0_BIT),
                               HAL_PWM_DUTY_QE0_MASK);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_PM_DUTY_QE0, (0x0 << HAL_PWM_PM_DUTY_QE0_BIT),
                               HAL_PWM_PM_DUTY_QE0_MASK);
    }
}

u32 hal_pwm_get_group_reset(u64 addr, u32 group)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(addr + (pwm_group_reset[group].bank << 9), pwm_group_reset[group].offset)
          & pwm_group_reset[group].bit;

    return ret ? 1 : 0;
}

void hal_pwm_set_group_reset(u64 addr, u32 group, u8 reset)
{
    if (reset)
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_group_reset[group].bank << 9), pwm_group_reset[group].offset,
                               pwm_group_reset[group].bit, pwm_group_reset[group].bit);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_group_reset[group].bank << 9), pwm_group_reset[group].offset, 0,
                               pwm_group_reset[group].bit);
    }
}

u32 hal_pwm_get_group_status(u64 addr, u32 group)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(addr + (pwm_group_enable[group].bank << 9), pwm_group_enable[group].offset)
          & pwm_group_enable[group].bit;

    return ret ? 1 : 0;
}

void hal_pwm_group_enable(u64 addr, u32 group, u8 enable)
{
    if (enable)
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_group_enable[group].bank << 9), pwm_group_enable[group].offset,
                               pwm_group_enable[group].bit, pwm_group_enable[group].bit);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_group_enable[group].bank << 9), pwm_group_enable[group].offset, 0,
                               pwm_group_enable[group].bit);
    }
}

u32 hal_pwm_get_hold_int(u64 addr, u32 group)
{
    u32 ret;

    ret =
        HAL_PWM_READ_REG(addr + (pwm_hold_int[group].bank << 9), pwm_hold_int[group].offset) & pwm_hold_int[group].bit;

    return ret ? 1 : 0;
}

u32 hal_pwm_get_round_int(u64 addr, u32 group)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(addr + (pwm_round_int[group].bank << 9), pwm_round_int[group].offset)
          & pwm_round_int[group].bit;

    return ret ? 1 : 0;
}

u32 hal_pwm_get_hold_low_mode_status(u64 addr, u32 group)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(addr + (pwm_hold_low_mode[group].bank << 9), pwm_hold_low_mode[group].offset)
          & pwm_hold_low_mode[group].bit;

    return ret ? 1 : 0;
}

void hal_pwm_hold_low_mode_enable(u64 addr, u8 enable)
{
    u8 i;

    for (i = 0; i < sizeof(pwm_hold_low_mode) / sizeof(pwm_hold_low_mode[0]); i++)
    {
        if (enable)
        {
            HAL_PWM_WRITE_REG_MASK(addr + (pwm_hold_low_mode[i].bank << 9), pwm_hold_low_mode[i].offset,
                                   pwm_hold_low_mode[i].bit, pwm_hold_low_mode[i].bit);
        }
        else
        {
            HAL_PWM_WRITE_REG_MASK(addr + (pwm_hold_low_mode[i].bank << 9), pwm_hold_low_mode[i].offset, 0,
                                   pwm_hold_low_mode[i].bit);
        }
    }
}

u32 hal_pwm_get_hold_mode_status(u64 addr, u32 group)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(addr + (pwm_hold_mode[group].bank << 9), pwm_hold_mode[group].offset)
          & pwm_hold_mode[group].bit;

    return ret ? 1 : 0;
}

void hal_pwm_hold_mode_enable(u64 addr, u32 group, u8 enable)
{
    if (enable)
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_hold_mode[group].bank << 9), pwm_hold_mode[group].offset,
                               pwm_hold_mode[group].bit, pwm_hold_mode[group].bit);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_hold_mode[group].bank << 9), pwm_hold_mode[group].offset, 0,
                               pwm_hold_mode[group].bit);
    }
}

u32 hal_pwm_get_round_cnt(u64 addr, u32 group)
{
    u32 mask      = 0;
    u32 decimal   = 0;
    u32 gray_code = 0;

    gray_code = HAL_PWM_READ_REG(addr + (pwm_round_cnt[group].bank << 9), pwm_round_cnt[group].offset);
    mask      = gray_code >> 1;

    while (mask != 0)
    {
        decimal ^= gray_code;
        gray_code >>= 1;
        mask >>= 1;
    }

    return decimal;
}

u32 hal_pwm_get_round_num(u64 addr, u32 group)
{
    return HAL_PWM_READ_REG(addr + (pwm_round_mode[group].bank << 9), pwm_round_mode[group].offset);
}

void hal_pwm_set_round_num(u64 addr, u32 group, u32 value)
{
    HAL_PWM_WRITE_REG(addr + (pwm_round_mode[group].bank << 9), pwm_round_mode[group].offset, value);
}

u32 hal_pwm_get_stop_mode_status(u64 addr, u32 group)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(addr + (pwm_stop_mode[group].bank << 9), pwm_stop_mode[group].offset)
          & pwm_stop_mode[group].bit;

    return ret ? 1 : 0;
}

void hal_pwm_stop_mode_enable(u64 addr, u32 group, u8 enable)
{
    if (enable)
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_stop_mode[group].bank << 9), pwm_stop_mode[group].offset,
                               pwm_stop_mode[group].bit, pwm_stop_mode[group].bit);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(addr + (pwm_stop_mode[group].bank << 9), pwm_stop_mode[group].offset, 0,
                               pwm_stop_mode[group].bit);
    }
}

u32 hal_pwm_get_sync_mode_status(struct hal_pwm_cfg *pwm_cfg)
{
    u32 ret;

    if (pwm_cfg->channel < HAL_PWM_MAX_ADD_GROUP_CH)
    {
        ret = HAL_PWM_READ_REG(pwm_cfg->addr_base + (pwm_sync_mode[pwm_cfg->channel].bank << 9),
                               pwm_sync_mode[pwm_cfg->channel].offset)
              & pwm_sync_mode[pwm_cfg->channel].bit;

        return ret ? 1 : 0;
    }
    else
    {
        return 0;
    }
}

void hal_pwm_sync_mode_enable(struct hal_pwm_cfg *pwm_cfg, u8 enable)
{
    u32 ret;

    if (pwm_cfg->channel >= HAL_PWM_MAX_ADD_GROUP_CH)
    {
        pwm_dbg("pwm channel with group property over the maximum\n");
        return;
    }

    ret = hal_pwm_get_sync_mode_status(pwm_cfg);
    if (enable && ret)
    {
        pwm_dbg("channel already join group\n");
        return;
    }

    if (enable)
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->addr_base + (pwm_sync_mode[pwm_cfg->channel].bank << 9),
                               pwm_sync_mode[pwm_cfg->channel].offset, pwm_sync_mode[pwm_cfg->channel].bit,
                               pwm_sync_mode[pwm_cfg->channel].bit);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->addr_base + (pwm_sync_mode[pwm_cfg->channel].bank << 9),
                               pwm_sync_mode[pwm_cfg->channel].offset, 0, pwm_sync_mode[pwm_cfg->channel].bit);
    }
}

u32 hal_pwm_get_channel_reset(struct hal_pwm_cfg *pwm_cfg)
{
    u32 ret;

    ret = HAL_PWM_READ_REG(pwm_cfg->addr_base + (pwm_channel_reset[pwm_cfg->channel].bank << 9),
                           pwm_channel_reset[pwm_cfg->channel].offset)
          & pwm_channel_reset[pwm_cfg->channel].bit;

    return ret ? 1 : 0;
}

void hal_pwm_set_channel_reset(struct hal_pwm_cfg *pwm_cfg, u8 reset)
{
    if (reset)
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->addr_base + (pwm_channel_reset[pwm_cfg->channel].bank << 9),
                               pwm_channel_reset[pwm_cfg->channel].offset, pwm_channel_reset[pwm_cfg->channel].bit,
                               pwm_channel_reset[pwm_cfg->channel].bit);
    }
    else
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->addr_base + (pwm_channel_reset[pwm_cfg->channel].bank << 9),
                               pwm_channel_reset[pwm_cfg->channel].offset, 0, pwm_channel_reset[pwm_cfg->channel].bit);
    }
#ifdef PWM_STR_MODE
    pwm_reset[pwm_cfg->channel] = reset;
#endif
}

u32 hal_pwm_get_div(struct hal_pwm_cfg *pwm_cfg)
{
    u32 div;
    div = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DIVIDER);

    return div;
}

int hal_pwm_set_div(struct hal_pwm_cfg *pwm_cfg, u64 period_wf, u8 sync)
{
    u8  i;
    u32 div_reg    = 1;
    u64 period_max = 0;

#ifdef CONFIG_SGS_PWM_EXTEND

    if (period_wf == 0)
    {
        div_reg = pwm_clk_div[0];
        goto div_set;
    }

    for (i = 0; i < (sizeof(pwm_clk_div) / sizeof(pwm_clk_div[0])); i++)
    {
        period_max = ((u64)pwm_clk_div[i] * 262144 / pwm_cfg->clk_freq) * pwm_cfg->hz_to_ns;
        if (period_wf < period_max)
        {
            div_reg = pwm_clk_div[i];
            break;
        }
    }

#else

    if (period_wf == 0)
    {
        div_reg = pwm_clk_div[0];
        goto div_set;
    }

    for (i = 0; i < (sizeof(pwm_clk_div) / sizeof(pwm_clk_div[0])); i++)
    {
        period_max = pwm_cfg->clk_freq / (pwm_clk_div[i] * 262144);
        if (period_wf > period_max)
        {
            div_reg = pwm_clk_div[i];
            break;
        }
    }

#endif

div_set:
    div_reg--;
    pwm_cfg->pwm_attr.divider = div_reg;

    if (!sync)
    {
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DIVIDER, (div_reg & 0xFFFF));
#ifdef PWM_STR_MODE
        pwm_div[pwm_cfg->channel] = div_reg;
#endif
    }

    return 0;
}

u64 hal_pwm_get_period(struct hal_pwm_cfg *pwm_cfg)
{
    u32 div;
    u64 period;
    u64 period_reg;

    period_reg = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L)
                 | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H) & 0x3) << 16);

    div = hal_pwm_get_div(pwm_cfg);
    div++;

    if (period_reg)
    {
        period_reg++;
#ifdef CONFIG_SGS_PWM_EXTEND
        period = (period_reg * div * pwm_cfg->hz_to_ns) / pwm_cfg->clk_freq;
        return period;
#else
        period = pwm_cfg->clk_freq / (period_reg * div);
        return period;
#endif
    }

    return 0;
}

int hal_pwm_set_period(struct hal_pwm_cfg *pwm_cfg, u64 period_wf, u8 sync)
{
    u32 div_reg;
    u64 duty_wf;
    u64 shift_wf;
    u64 period_reg;
#ifdef CONFIG_SGS_PWM_EXTEND
    u64 divisor;
    u64 remainder;
    u64 period_store;
#endif

    hal_pwm_set_div(pwm_cfg, period_wf, sync);
    div_reg = pwm_cfg->pwm_attr.divider;
    div_reg++;

#ifdef CONFIG_SGS_PWM_EXTEND

    if (period_wf == 0)
    {
        period_reg = 0x1;
        goto period_set;
    }

    if (period_wf < (0xFFFFFFFF / pwm_cfg->clk_freq))
    {
        period_reg = (pwm_cfg->clk_freq * period_wf) / (div_reg * pwm_cfg->hz_to_ns);
        divisor    = div_reg * pwm_cfg->hz_to_ns;
        remainder  = (pwm_cfg->clk_freq * period_wf) % divisor;
        if (remainder > (divisor / 2))
        {
            period_reg++;
        }
    }
    else
    {
        period_reg = (period_wf / div_reg) * pwm_cfg->clk_freq / pwm_cfg->hz_to_ns;
        period_reg++;
    }

#else

    if (period_wf == 0)
    {
        period_reg = 0x1;
        goto period_set;
    }
    else
    {
        period_reg = pwm_cfg->clk_freq / (period_wf * div_reg);
    }

#endif

    if (period_reg < 0x2)
    {
        pwm_dbg("pwm%u period setting over the maximun\n", pwm_cfg->channel);
        period_reg = 0x2;
        goto period_set;
    }
    else if (period_reg & 0xFFFC0000)
    {
        pwm_dbg("pwm%u period setting below the minimun\n", pwm_cfg->channel);
        period_reg = 0x40000;
        goto period_set;
    }

period_set:
    period_reg--;
    pwm_cfg->pwm_attr.period = period_reg;

    pwm_cfg->pwm_attr.period_sync = sync;
    if (!sync)
    {
        if (pwm_cfg->spwm_gp == 0xFFFF)
        {
            if ((!pwm_cfg->pwm_attr.duty) && (pwm_cfg->pwm_attr.period == 0x1))
            {
                hal_pwm_duty0_enable(pwm_cfg, 0);
            }
            else if ((!pwm_cfg->pwm_attr.duty) && (pwm_cfg->pwm_attr.period >= 0x1))
            {
                hal_pwm_duty0_enable(pwm_cfg, 1);
            }
        }
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L, (period_reg & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H, ((period_reg >> 16) & 0x3));
#ifdef PWM_STR_MODE
        pwm_period[pwm_cfg->channel] = period_reg;
#endif
    }

#ifdef CONFIG_SGS_PWM_EXTEND
    period_store = pwm_cfg->pwm_attr.period_wf;
#endif
    pwm_cfg->pwm_attr.period_wf = period_wf;
    if (pwm_cfg->pwm_attr.duty)
    {
#ifdef CONFIG_SGS_PWM_EXTEND
        if (period_store)
        {
            duty_wf = (period_wf * (pwm_cfg->pwm_attr.duty_wf * 100 / period_store) / 100);
        }
        else
        {
            duty_wf = 0;
        }
#else
        duty_wf  = pwm_cfg->pwm_attr.duty_wf;
#endif
        hal_pwm_set_duty(pwm_cfg, duty_wf, sync);
    }

    if (pwm_cfg->pwm_attr.shift)
    {
#ifdef CONFIG_SGS_PWM_EXTEND
        if (period_store)
        {
            shift_wf = (period_wf * (pwm_cfg->pwm_attr.shift_wf * 100 / period_store) / 100);
        }
        else
        {
            shift_wf = 0;
        }
#else
        shift_wf = pwm_cfg->pwm_attr.shift_wf;
#endif
        hal_pmw_set_shift(pwm_cfg, shift_wf, sync);
    }

    return 0;
}

u64 hal_pwm_get_duty(struct hal_pwm_cfg *pwm_cfg)
{
    u32 div;
    u64 duty;
    u64 duty_reg;
    u64 period_reg;

    duty_reg = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_L)
               | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_H) & 0x3) << 16);

    period_reg = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L)
                 | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H) & 0x3) << 16);

    div = hal_pwm_get_div(pwm_cfg);
    div++;

    if (duty_reg && period_reg)
    {
        duty_reg++;
#ifdef CONFIG_SGS_PWM_EXTEND
        duty = (duty_reg * div * pwm_cfg->hz_to_ns) / pwm_cfg->clk_freq;
        return duty;
#else
        duty     = (duty_reg * 100) / (period_reg + 1);
        return duty;
#endif
    }

    return 0;
}

int hal_pwm_set_duty(struct hal_pwm_cfg *pwm_cfg, u64 duty_wf, u8 sync)
{
    u32 div_reg;
    u64 duty_reg;
    u64 period_reg;
#ifdef CONFIG_SGS_PWM_EXTEND
    u64 divisor;
    u64 remainder;
#endif

    if (duty_wf > pwm_cfg->pwm_attr.period_wf)
    {
        pwm_err("pwm%u duty setting over the period\n", pwm_cfg->channel);
        return -HAL_PWM_DUTY_ERR;
    }

    div_reg = pwm_cfg->pwm_attr.divider;
    div_reg++;

    period_reg = pwm_cfg->pwm_attr.period;
    period_reg++;

#ifdef CONFIG_SGS_PWM_EXTEND

    if (duty_wf == 0)
    {
        duty_reg = 0x1;
        goto duty_set;
    }

    if (duty_wf < (0xFFFFFFFF / pwm_cfg->clk_freq))
    {
        duty_reg  = (pwm_cfg->clk_freq * duty_wf) / (div_reg * pwm_cfg->hz_to_ns);
        divisor   = div_reg * pwm_cfg->hz_to_ns;
        remainder = (pwm_cfg->clk_freq * duty_wf) % divisor;
        if (remainder > (divisor / 2))
        {
            duty_reg++;
        }
    }
    else
    {
        duty_reg = (duty_wf / div_reg) * pwm_cfg->clk_freq / pwm_cfg->hz_to_ns;
        duty_reg++;
    }

#else

    if (duty_wf == 0)
    {
        duty_reg = 0x1;
        goto duty_set;
    }
    else
    {
        duty_reg = ((period_reg * div_reg * duty_wf) / 100) / div_reg;
    }

#endif

    if (duty_reg < 0x1)
    {
        pwm_dbg("pwm%u duty setting below the minimun\n", pwm_cfg->channel);
        duty_reg = 0x1;
        goto duty_set;
    }
    else if (duty_reg & 0xFFFC0000)
    {
        pwm_dbg("pwm%u duty setting over the maximun\n", pwm_cfg->channel);
        duty_reg = 0x40000;
        goto duty_set;
    }

duty_set:
    duty_reg--;
    pwm_cfg->pwm_attr.duty    = duty_reg;
    pwm_cfg->pwm_attr.duty_wf = duty_wf;

    pwm_cfg->pwm_attr.duty_sync = sync;
    if (!sync)
    {
        if ((!pwm_cfg->pwm_attr.duty) && (pwm_cfg->pwm_attr.period == 0x1))
        {
            hal_pwm_duty0_enable(pwm_cfg, 0);
        }
        else if ((!pwm_cfg->pwm_attr.duty) && (pwm_cfg->pwm_attr.period >= 0x1))
        {
            hal_pwm_duty0_enable(pwm_cfg, 1);
        }
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_L, (duty_reg & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_H, ((duty_reg >> 16) & 0x3));
#ifdef PWM_STR_MODE
        pwm_duty[pwm_cfg->channel] = duty_reg;
#endif
    }

    return 0;
}

u64 hal_pwm_get_shift(struct hal_pwm_cfg *pwm_cfg)
{
    u32 div;
    u64 shift;
    u64 shift_reg;
    u64 period_reg;

    shift_reg = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_L)
                | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_H) & 0x3) << 16);

    period_reg = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L)
                 | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H) & 0x3) << 16);

    div = hal_pwm_get_div(pwm_cfg);
    div++;

    if (shift_reg && period_reg)
    {
        shift_reg++;
#ifdef CONFIG_SGS_PWM_EXTEND
        shift = (shift_reg * div * pwm_cfg->hz_to_ns) / pwm_cfg->clk_freq;
        return shift;
#else
        shift = (shift_reg * 100) / (period_reg + 1);
        return shift;
#endif
    }

    return 0;
}

int hal_pmw_set_shift(struct hal_pwm_cfg *pwm_cfg, u64 shift_wf, u8 sync)
{
    u32 div_reg;
    u64 shift_reg;
    u64 period_reg;
#ifdef CONFIG_SGS_PWM_EXTEND
    u64 divisor;
    u64 remainder;
#endif

    if (shift_wf > pwm_cfg->pwm_attr.period_wf)
    {
        pwm_err("pwm%u shift_reg setting over the period\n", pwm_cfg->channel);
        return -HAL_PWM_SHIFT_ERR;
    }

    div_reg = pwm_cfg->pwm_attr.divider;
    div_reg++;

    period_reg = pwm_cfg->pwm_attr.period;
    period_reg++;

#ifdef CONFIG_SGS_PWM_EXTEND

    if (shift_wf == 0)
    {
        shift_reg = 0x1;
        goto shift_set;
    }

    if (shift_wf < (0xFFFFFFFF / pwm_cfg->clk_freq))
    {
        shift_reg = (pwm_cfg->clk_freq * shift_wf) / (div_reg * pwm_cfg->hz_to_ns);
        divisor   = div_reg * pwm_cfg->hz_to_ns;
        remainder = (pwm_cfg->clk_freq * shift_wf) % divisor;
        if (remainder > (divisor / 2))
        {
            shift_reg++;
        }
    }
    else
    {
        shift_reg = (shift_wf / div_reg) * pwm_cfg->clk_freq / pwm_cfg->hz_to_ns;
        shift_reg++;
    }

#else

    if (shift_wf == 0)
    {
        shift_reg = 0x1;
        goto shift_set;
    }
    else
    {
        shift_reg = ((period_reg * div_reg * shift_wf) / 100) / div_reg;
    }

#endif

    if (shift_reg < 0x1)
    {
        pwm_dbg("pwm%u shift_reg setting below the minimun\n", pwm_cfg->channel);
        shift_reg = 0x1;
        goto shift_set;
    }
    else if (shift_reg & 0xFFFC0000)
    {
        pwm_dbg("pwm%u shift_reg setting over the maximun\n", pwm_cfg->channel);
        shift_reg = 0x40000;
        goto shift_set;
    }

shift_set:
    shift_reg--;
    pwm_cfg->pwm_attr.shift    = shift_reg;
    pwm_cfg->pwm_attr.shift_wf = shift_wf;

    pwm_cfg->pwm_attr.shift_sync = sync;
    if (!sync)
    {
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_L, (shift_reg & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_H, ((shift_reg >> 16) & 0x3));
    }

    return 0;
}

u32 hal_pwm_get_polarity(struct hal_pwm_cfg *pwm_cfg)
{
    u32 polar;

    polar = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_POLARITY) & HAL_PWM_POLARITY_MASK;

    return polar ? 1 : 0;
}

void hal_pwm_set_polarity(struct hal_pwm_cfg *pwm_cfg, u8 value, u8 sync)
{
    pwm_cfg->pwm_attr.polar      = value;
    pwm_cfg->pwm_attr.polar_sync = sync;
    if (!sync)
    {
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_POLARITY, (value << HAL_PWM_POLARITY_BIT),
                               HAL_PWM_POLARITY_MASK);
#ifdef PWM_STR_MODE
        pwm_polar[pwm_cfg->channel] = value;
#endif
    }
}

u8 hal_pwm_sync_config(struct hal_pwm_cfg *pwm_cfg)
{
    u8 sync = 0;

    if ((!pwm_cfg->pwm_attr.duty) && (pwm_cfg->pwm_attr.period == 0x1))
    {
        hal_pwm_duty0_enable(pwm_cfg, 0);
    }
    else if ((!pwm_cfg->pwm_attr.duty) && (pwm_cfg->pwm_attr.period >= 0x1))
    {
        hal_pwm_duty0_enable(pwm_cfg, 1);
    }

    if (pwm_cfg->pwm_attr.period_sync)
    {
        sync++;
        pwm_cfg->pwm_attr.period_sync = 0;
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DIVIDER, (pwm_cfg->pwm_attr.divider & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L, (pwm_cfg->pwm_attr.period & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H, ((pwm_cfg->pwm_attr.period >> 16) & 0x3));
    }
    if (pwm_cfg->pwm_attr.duty_sync)
    {
        sync++;
        pwm_cfg->pwm_attr.duty_sync = 0;
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_L, (pwm_cfg->pwm_attr.duty & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_H, ((pwm_cfg->pwm_attr.duty >> 16) & 0x3));
    }
    if (pwm_cfg->pwm_attr.shift_sync)
    {
        sync++;
        pwm_cfg->pwm_attr.shift_sync = 0;
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_L, (pwm_cfg->pwm_attr.shift & 0xFFFF));
        HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_H, ((pwm_cfg->pwm_attr.shift >> 16) & 0x3));
    }
    if (pwm_cfg->pwm_attr.polar_sync)
    {
        sync++;
        pwm_cfg->pwm_attr.polar_sync = 0;
        HAL_PWM_WRITE_REG_MASK(pwm_cfg->bank_base, HAL_PWM_REG_POLARITY,
                               (pwm_cfg->pwm_attr.polar << HAL_PWM_POLARITY_BIT), HAL_PWM_POLARITY_MASK);
    }

    return sync;
}

#ifdef PWM_STR_MODE
void hal_pwm_suspend_channel(struct hal_pwm_cfg *pwm_cfg)
{
    pwm_period[pwm_cfg->channel] = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L)
                                   | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H) & 0x3) << 16);
    pwm_duty[pwm_cfg->channel] = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_L)
                                 | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_H) & 0x3) << 16);
    pwm_shift[pwm_cfg->channel] = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_L)
                                  | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_H) & 0x3) << 16);
    pwm_polar[pwm_cfg->channel] = hal_pwm_get_polarity(pwm_cfg);
    pwm_div[pwm_cfg->channel]   = hal_pwm_get_div(pwm_cfg);
    pwm_sync[pwm_cfg->channel]  = hal_pwm_get_sync_mode_status(pwm_cfg);
    pwm_reset[pwm_cfg->channel] = hal_pwm_get_channel_reset(pwm_cfg);
    duty_qe0[pwm_cfg->channel]  = hal_pwm_get_duty0_status(pwm_cfg);
    duty0_pol[pwm_cfg->channel] = hal_pwm_get_duty0_pol_status(pwm_cfg);
}

void hal_pwm_suspend_group(u64 addr, u32 group)
{
    if (group >= HAL_PWM_MAX_GROUP)
    {
        pwm_err("pwm group over the maximum\n");
        return;
    }
    group_enable[group]  = hal_pwm_get_group_status(addr, group);
    group_stop[group]    = hal_pwm_get_stop_mode_status(addr, group);
    group_reset[group]   = hal_pwm_get_group_reset(addr, group);
    hold_low_mode[group] = hal_pwm_get_hold_low_mode_status(addr, group);
}

void hal_pwm_resume_channel(struct hal_pwm_cfg *pwm_cfg)
{
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L, (pwm_period[pwm_cfg->channel] & 0xFFFF));
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H, ((pwm_period[pwm_cfg->channel] >> 16) & 0x3));
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_L, (pwm_duty[pwm_cfg->channel] & 0xFFFF));
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_H, ((pwm_duty[pwm_cfg->channel] >> 16) & 0x3));
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_L, (pwm_shift[pwm_cfg->channel] & 0xFFFF));
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_H, ((pwm_shift[pwm_cfg->channel] >> 16) & 0x3));
    HAL_PWM_WRITE_REG(pwm_cfg->bank_base, HAL_PWM_REG_DIVIDER, (pwm_div[pwm_cfg->channel] & 0xFFFF));
    hal_pwm_set_polarity(pwm_cfg, pwm_polar[pwm_cfg->channel], 0);
    hal_pwm_sync_mode_enable(pwm_cfg, pwm_sync[pwm_cfg->channel]);
    hal_pwm_set_channel_reset(pwm_cfg, pwm_reset[pwm_cfg->channel]);
    hal_pwm_duty0_enable(pwm_cfg, duty_qe0[pwm_cfg->channel]);
    hal_pwm_duty0_pol_enable(pwm_cfg, duty0_pol[pwm_cfg->channel]);
    hal_pwm_dben(pwm_cfg, 1);
    hal_pwm_vdben_sw_en(pwm_cfg, 1);
}

void hal_pwm_resume_group(u64 addr, u32 group)
{
    if (group >= HAL_PWM_MAX_GROUP)
    {
        pwm_err("pwm group over the maximum\n");
        return;
    }
    hal_pwm_stop_mode_enable(addr, group, group_stop[group]);
    hal_pwm_hold_low_mode_enable(addr, hold_low_mode[group]);
    hal_pwm_set_group_reset(addr, group, group_reset[group]);
    hal_pwm_group_enable(addr, group, group_enable[group]);
}
#endif

void hal_pwm_deinit(struct hal_pwm_cfg *pwm_cfg)
{
    if ((pwm_cfg->group >= 0) && (pwm_cfg->group < HAL_PWM_MAX_GROUP))
    {
        hal_pwm_sync_mode_enable(pwm_cfg, 0);
        hal_pwm_set_group_reset(pwm_cfg->addr_base, pwm_cfg->group, 1);
        hal_pwm_group_enable(pwm_cfg->addr_base, pwm_cfg->group, 0);
        hal_pwm_stop_mode_enable(pwm_cfg->addr_base, pwm_cfg->group, 0);
        hal_pwm_set_round_num(pwm_cfg->addr_base, pwm_cfg->group, 0);
        hal_pwm_hold_mode_enable(pwm_cfg->addr_base, pwm_cfg->group, 0);
    }
    hal_pwm_set_channel_reset(pwm_cfg, 1);
    hal_pwm_set_duty(pwm_cfg, 0, 0);
    hal_pmw_set_shift(pwm_cfg, 0, 0);
    hal_pwm_set_period(pwm_cfg, 0, 0);
    hal_pwm_vdben_sw_en(pwm_cfg, 0);
    hal_pwm_dben(pwm_cfg, 0);
}

int hal_pwm_init(struct hal_pwm_cfg *pwm_cfg)
{
#ifdef CONFIG_SGS_PWM_EXTEND
    u32 gcd;
    u32 divisor;
    u32 dividend;
#endif

    if (pwm_cfg->channel >= HAL_PWM_MAX_CHANNEL)
    {
        pwm_err("pwm channel over the maximum\n");
        return -HAL_PWM_CHANNEL_ERR;
    }
    if ((pwm_cfg->group >= HAL_PWM_MAX_GROUP) && (pwm_cfg->group != 0xFFFF))
    {
        pwm_err("pwm group over the maximum\n");
        return -HAL_PWM_GROUP_ERR;
    }

#ifdef CONFIG_SGS_PWM_EXTEND
    divisor  = HAL_PWM_HIGH_PRECISION;
    dividend = pwm_cfg->clk_freq;
    while ((gcd = dividend % divisor))
    {
        dividend = divisor;
        divisor  = gcd;
    }
    gcd = divisor;
    pwm_cfg->clk_freq /= gcd;
    pwm_cfg->hz_to_ns = HAL_PWM_HIGH_PRECISION / gcd;
#endif

    hal_pwm_dben(pwm_cfg, 1);
    hal_pwm_vdben_sw_en(pwm_cfg, 1);
    hal_pwm_duty0_pol_enable(pwm_cfg, 1);
    hal_pwm_hold_low_mode_enable(pwm_cfg->addr_base, 1);

    if ((pwm_cfg->group >= 0) && (pwm_cfg->group < HAL_PWM_MAX_GROUP))
    {
        pwm_dbg("pwm%u sync mode enable\n", pwm_cfg->channel);
        hal_pwm_sync_mode_enable(pwm_cfg, 1);
        hal_pwm_group_enable(pwm_cfg->addr_base, pwm_cfg->group, 1);
        hal_pwm_set_group_reset(pwm_cfg->addr_base, pwm_cfg->group, 0);
    }
    else
    {
        pwm_dbg("pwm%u sync mode disable\n", pwm_cfg->channel);
        hal_pwm_sync_mode_enable(pwm_cfg, 0);
    }

    pwm_cfg->pwm_attr.reset = hal_pwm_get_channel_reset(pwm_cfg);

    pwm_cfg->pwm_attr.period = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_L)
                               | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_PERIOD_H) & 0x3) << 16);

    if ((pwm_cfg->pwm_attr.reset == 0) && (pwm_cfg->pwm_attr.period))
    {
        pwm_cfg->pwm_attr.polar   = hal_pwm_get_polarity(pwm_cfg);
        pwm_cfg->pwm_attr.divider = hal_pwm_get_div(pwm_cfg);

        pwm_cfg->pwm_attr.duty = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_L)
                                 | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_DUTY_H) & 0x3) << 16);
        pwm_cfg->pwm_attr.shift = HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_L)
                                  | ((HAL_PWM_READ_REG(pwm_cfg->bank_base, HAL_PWM_REG_SHIFT_H) & 0x3) << 16);

        pwm_cfg->pwm_attr.period++;
        pwm_cfg->pwm_attr.divider++;
        pwm_cfg->pwm_attr.shift++;
        pwm_cfg->pwm_attr.duty++;

#ifdef CONFIG_SGS_PWM_EXTEND
        pwm_cfg->pwm_attr.period_wf =
            (pwm_cfg->pwm_attr.period * pwm_cfg->pwm_attr.divider * pwm_cfg->hz_to_ns) / pwm_cfg->clk_freq;
        if (pwm_cfg->pwm_attr.duty > 0x1)
        {
            pwm_cfg->pwm_attr.duty_wf =
                (pwm_cfg->pwm_attr.duty * pwm_cfg->pwm_attr.divider * pwm_cfg->hz_to_ns) / pwm_cfg->clk_freq;
        }
        if (pwm_cfg->pwm_attr.shift > 0x1)
        {
            pwm_cfg->pwm_attr.shift_wf =
                (pwm_cfg->pwm_attr.shift * pwm_cfg->pwm_attr.divider * pwm_cfg->hz_to_ns) / pwm_cfg->clk_freq;
        }
#else
        pwm_cfg->pwm_attr.period_wf = pwm_cfg->clk_freq / (pwm_cfg->pwm_attr.period * pwm_cfg->pwm_attr.divider);
        if (pwm_cfg->pwm_attr.duty > 0x1)
        {
            pwm_cfg->pwm_attr.duty_wf = (pwm_cfg->pwm_attr.duty * pwm_cfg->pwm_attr.divider * 100)
                                        / (pwm_cfg->pwm_attr.period * pwm_cfg->pwm_attr.divider);
        }
        if (pwm_cfg->pwm_attr.shift > 0x1)
        {
            pwm_cfg->pwm_attr.shift_wf = (pwm_cfg->pwm_attr.shift * pwm_cfg->pwm_attr.divider * 100)
                                         / (pwm_cfg->pwm_attr.period * pwm_cfg->pwm_attr.divider);
        }
#endif
    }
    else
    {
        pwm_cfg->pwm_attr.divider = pwm_clk_div[0];
        pwm_cfg->pwm_attr.divider--;
        hal_pwm_set_channel_reset(pwm_cfg, 1);
        /*during initialization, the default value of shift needs to be set to 0 */
        hal_pmw_set_shift(pwm_cfg, 0, 0);
    }

    return 0;
}
