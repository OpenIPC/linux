/*
 * hal_pwm.h- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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

#ifndef _HAL_PWM_H_
#define _HAL_PWM_H_

#include <pwm_os.h>

#ifdef CONFIG_ARM64
#define READ_WORD(_reg)        (*(volatile u16 *)(u64)(_reg))
#define WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u64)(_reg)) = (u16)(_val))
#define WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u64)(_reg)) = ((*(volatile u16 *)(u64)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))
#else
#define READ_WORD(_reg)        (*(volatile u16 *)(u32)(_reg))
#define WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u32)(_reg)) = (u16)(_val))
#define WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = ((*(volatile u16 *)(u32)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))
#endif

#define HAL_PWM_READ_REG(bank, offset)                  READ_WORD((bank + (offset << 2)))
#define HAL_PWM_WRITE_REG(bank, offset, val)            WRITE_WORD((bank + (offset << 2)), val)
#define HAL_PWM_WRITE_REG_MASK(bank, offset, val, mask) WRITE_WORD_MASK((bank + (offset << 2)), val, mask)

enum hal_pwm_errno
{
    HAL_PWM_CHANNEL_ERR = 1,
    HAL_PWM_GROUP_ERR,
    HAL_PWM_DIV_ERR,
    HAL_PWM_DUTY_ERR,
    HAL_PWM_SHIFT_ERR,
    HAL_PWM_PERIOD_ERR,
    HAL_PWM_DDT_ERR,
    HAL_SPWM_CHANNEL_ERR,
    HAL_SPWM_GROUP_ERR,
    HAL_SPWM_MODE_ERR,
    HAL_SPWM_DUTY_ERR,
    HAL_SPWM_TIMEOUT,
};

#ifdef CONFIG_SSTAR_SPWM
enum hal_spwm_wave
{
    HAL_SPWM_SYMM_HALF = 0,
    HAL_SPWM_HALF_WAVE,
    HAL_SPWM_FULL_WAVE,
};
#endif

#ifdef CONFIG_SSTAR_PWM_DDT
enum hal_pwm_ddt
{
    HAL_PWM_DDT_OUTP = 0,
    HAL_PWM_DDT_OUTN = 1,
};

struct hal_ddt_attr
{
    u64 p_ddt;
    u64 n_ddt;
    u8  enable;
    u32 clk_freq;
    u8  p_idle_sta;
    u8  n_idle_sta;
};
#endif

struct hal_pwm_attr
{
    u64 duty;
    u64 shift;
    u32 reset;
    u32 polar;
    u64 period;
    u64 divider;
    u64 duty_wf;
    u64 shift_wf;
    u64 period_wf;
    u8  duty_sync;
    u8  polar_sync;
    u8  shift_sync;
    u8  period_sync;
};

struct hal_pwm_cfg
{
    u32                 group;
    u32                 spwm_gp;
    u32                 channel;
    u32                 hz_to_ns;
    u32                 clk_freq;
    u64                 ddt_base;
    struct hal_pwm_attr pwm_attr;
    u64                 addr_base;
    u64                 bank_base;

#ifdef CONFIG_SSTAR_PWM_DDT
    struct hal_ddt_attr ddt_attr;
#endif
};

struct hal_pwm_com_res
{
    u32 bit;
    u32 offset;
    u32 bank;
};

#define HAL_PWM_BIT0  0x00000001
#define HAL_PWM_BIT1  0x00000002
#define HAL_PWM_BIT2  0x00000004
#define HAL_PWM_BIT3  0x00000008
#define HAL_PWM_BIT4  0x00000010
#define HAL_PWM_BIT5  0x00000020
#define HAL_PWM_BIT6  0x00000040
#define HAL_PWM_BIT7  0x00000080
#define HAL_PWM_BIT8  0x00000100
#define HAL_PWM_BIT9  0x00000200
#define HAL_PWM_BIT10 0x00000400
#define HAL_PWM_BIT11 0x00000800
#define HAL_PWM_BIT12 0x00001000
#define HAL_PWM_BIT13 0x00002000
#define HAL_PWM_BIT14 0x00004000
#define HAL_PWM_BIT15 0x00008000
#define HAL_PWM_BIT16 0x00010000
#define HAL_PWM_BIT17 0x00020000
#define HAL_PWM_BIT18 0x00040000
#define HAL_PWM_BIT19 0x00080000
#define HAL_PWM_BIT20 0x00100000
#define HAL_PWM_BIT21 0x00200000
#define HAL_PWM_BIT22 0x00400000
#define HAL_PWM_BIT23 0x00800000
#define HAL_PWM_BIT24 0x01000000
#define HAL_PWM_BIT25 0x02000000
#define HAL_PWM_BIT26 0x04000000
#define HAL_PWM_BIT27 0x08000000
#define HAL_PWM_BIT28 0x10000000
#define HAL_PWM_BIT29 0x20000000
#define HAL_PWM_BIT30 0x40000000
#define HAL_PWM_BIT31 0x80000000

extern void hal_pwm_dben(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern void hal_pwm_vdben_sw_en(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern u32  hal_pwm_get_group_reset(u64 addr, u32 group);
extern void hal_pwm_set_group_reset(u64 addr, u32 group, u8 reset);
extern u32  hal_pwm_get_group_status(u64 addr, u32 group);
extern void hal_pwm_group_enbale(u64 addr, u32 group, u8 enable);
extern u32  hal_pwm_get_hold_int(u64 addr, u32 group);
extern u32  hal_pwm_get_round_int(u64 addr, u32 group);
extern u32  hal_pwm_get_hold_mode_status(u64 addr, u32 group);
extern void hal_pwm_hold_mode_enable(u64 addr, u32 group, u8 enable);
extern u32  hal_pwm_get_round_cnt(u64 addr, u32 group);
extern u32  hal_pwm_get_round_num(u64 addr, u32 group);
extern void hal_pwm_set_round_num(u64 addr, u32 group, u32 value);
extern u32  hal_pwm_get_stop_mode_status(u64 addr, u32 group);
extern void hal_pwm_stop_mode_enable(u64 addr, u32 group, u8 enable);
extern u32  hal_pwm_get_sync_mode_status(struct hal_pwm_cfg *pwm_cfg);
extern void hal_pwm_sync_mode_enbale(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern u32  hal_pwm_get_channel_reset(struct hal_pwm_cfg *pwm_cfg);
extern void hal_pwm_set_channel_reset(struct hal_pwm_cfg *pwm_cfg, u8 reset);
extern u32  hal_pwm_get_div(struct hal_pwm_cfg *pwm_cfg);
extern u64  hal_pwm_get_period_hz(struct hal_pwm_cfg *pwm_cfg);
extern int  hal_pwm_set_period(struct hal_pwm_cfg *pwm_cfg, u64 period_wf, u8 sync);
extern u64  hal_pwm_get_duty_pct(struct hal_pwm_cfg *pwm_cfg);
extern int  hal_pwm_set_duty(struct hal_pwm_cfg *pwm_cfg, u64 duty_wf, u8 sync);
extern u64  hal_pwm_get_shift_pct(struct hal_pwm_cfg *pwm_cfg);
extern int  hal_pmw_set_shift(struct hal_pwm_cfg *pwm_cfg, u64 shift_wf, u8 sync);
extern u32  hal_pwm_get_polarity(struct hal_pwm_cfg *pwm_cfg);
extern void hal_pwm_set_polarity(struct hal_pwm_cfg *pwm_cfg, u8 value, u8 sync);
extern u8   hal_pwm_sync_config(struct hal_pwm_cfg *pwm_cfg);
extern void hal_pwm_deinit(struct hal_pwm_cfg *pwm_cfg);
extern int  hal_pwm_init(struct hal_pwm_cfg *pwm_cfg);
#ifdef CONFIG_PM_SLEEP
extern void hal_pwm_suspend_channel(struct hal_pwm_cfg *pwm_cfg);
extern void hal_pwm_suspend_group(u64 addr, u32 group);
extern void hal_pwm_resume_channel(struct hal_pwm_cfg *pwm_cfg);
extern void hal_pwm_resume_group(u64 addr, u32 group);
#endif

#define HAL_PWM_MAX_GROUP        4
#define HAL_PWM_MAX_CHANNEL      20
#define HAL_PWM_MAX_ADD_GROUP_CH 18
#define HAL_PWM_HIGH_PRECISION   1000000000

/* General register */
#define HAL_PWM_REG_SHIFT_L   0x00
#define HAL_PWM_REG_SHIFT_H   0x01
#define HAL_PWM_REG_DUTY_L    0x02
#define HAL_PWM_REG_DUTY_H    0x03
#define HAL_PWM_REG_PERIOD_L  0x04
#define HAL_PWM_REG_PERIOD_H  0x05
#define HAL_PWM_REG_DIVIDER   0x06
#define HAL_PWM_REG_DBEN      0x07
#define HAL_PWM_REG_DIFFP_EN  0x07
#define HAL_PWM_REG_POLARITY  0x07
#define HAL_PWM_REG_SHIFT2    0x08
#define HAL_PWM_REG_DUTY2     0x09
#define HAL_PWM_REG_SHIFT3    0x0A
#define HAL_PWM_REG_DUTY3     0x0B
#define HAL_PWM_REG_SHIFT4    0x0C
#define HAL_PWM_REG_DUTY4     0x0D
#define HAL_PWM_DBEN_BIT      0x01
#define HAL_PWM_DIFFP_EN_BIT  0x02
#define HAL_PWM_POLARITY_BIT  0x04
#define HAL_PWM_DBEN_MASK     HAL_PWM_BIT1
#define HAL_PWM_DIFFP_EN_MASK HAL_PWM_BIT2
#define HAL_PWM_POLARITY_MASK HAL_PWM_BIT4

/* PM domain register */
#define HAL_PWM_REG_PM_VDBEN_SW  0x07
#define HAL_PWM_PM_VDBEN_SW_BIT  0x0
#define HAL_PWM_PM_VDBEN_SW_MASK HAL_PWM_BIT0

#define HAL_PWM_REG_PM_DUTY_QE0      0x76
#define HAL_PWM_REG_PM_DUTY0_POL_EN  0x78
#define HAL_PWM_PM_DUTY_QE0_BIT      0x00
#define HAL_PWM_PM_DUTY0_POL_EN_BIT  0x00
#define HAL_PWM_PM_DUTY_QE0_MASK     HAL_PWM_BIT0
#define HAL_PWM_PM_DUTY0_POL_EN_MASK HAL_PWM_BIT0

/* NonPM domain register */
#define HAL_PWM_REG_PERIOD_INT       0x0F
#define HAL_PWM_PERIOD_INT_EN_BIT    0x00
#define HAL_PWM_PERIOD_INT_CLR_BIT   0x01
#define HAL_PWM_PERIOD_INT_FLAG_BIT  0x04
#define HAL_PWM_PERIOD_INT_EN_MASK   HAL_PWM_BIT0
#define HAL_PWM_PERIOD_INT_CLR_MASK  HAL_PWM_BIT1
#define HAL_PWM_PERIOD_INT_FLAG_MASL HAL_PWM_BIT4

#define HAL_PWM_REG_DUTY_QE0      0x07
#define HAL_PWM_REG_DUTY0_POL     0x07
#define HAL_PWM_DUTY_QE0_BIT      0x05
#define HAL_PWM_DUTY0_POL_EN_BIT  0x06
#define HAL_PWM_DUTY_QE0_MASK     HAL_PWM_BIT5
#define HAL_PWM_DUTY0_POL_EN_MASK HAL_PWM_BIT6

static const struct hal_pwm_com_res pwm_hold_int[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT8},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT8},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT8},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT8},
};

static const struct hal_pwm_com_res pwm_round_int[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT9},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT9},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT9},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT9},
};

static const struct hal_pwm_com_res pwm_channel_reset[] = {
    {.bank = 0x1019, .offset = 0x61, .bit = HAL_PWM_BIT0}, {.bank = 0x1019, .offset = 0x61, .bit = HAL_PWM_BIT1},
    {.bank = 0x1019, .offset = 0x61, .bit = HAL_PWM_BIT2}, {.bank = 0x1019, .offset = 0x61, .bit = HAL_PWM_BIT3},
    {.bank = 0x101A, .offset = 0x61, .bit = HAL_PWM_BIT0}, {.bank = 0x101A, .offset = 0x61, .bit = HAL_PWM_BIT1},
    {.bank = 0x101A, .offset = 0x61, .bit = HAL_PWM_BIT2}, {.bank = 0x101A, .offset = 0x61, .bit = HAL_PWM_BIT3},
    {.bank = 0x101C, .offset = 0x61, .bit = HAL_PWM_BIT0}, {.bank = 0x101C, .offset = 0x61, .bit = HAL_PWM_BIT1},
    {.bank = 0x101C, .offset = 0x61, .bit = HAL_PWM_BIT2}, {.bank = 0x101C, .offset = 0x61, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT0}, {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT1},
    {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT2}, {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT4}, {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT5},
    {.bank = 0x001A, .offset = 0x7F, .bit = HAL_PWM_BIT0}, {.bank = 0x001A, .offset = 0x7F, .bit = HAL_PWM_BIT1},
};

static const struct hal_pwm_com_res pwm_group_reset[] = {
    {.bank = 0x1019, .offset = 0x61, .bit = HAL_PWM_BIT8},
    {.bank = 0x101A, .offset = 0x61, .bit = HAL_PWM_BIT8},
    {.bank = 0x101C, .offset = 0x61, .bit = HAL_PWM_BIT8},
    {.bank = 0x102B, .offset = 0x61, .bit = HAL_PWM_BIT8},
};

static const struct hal_pwm_com_res pwm_vdben_sw[] = {
    {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT0}, {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT1},
    {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT2}, {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT3},
    {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT0}, {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT1},
    {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT2}, {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT3},
    {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT0}, {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT1},
    {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT2}, {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT0}, {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT1},
    {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT2}, {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT4}, {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT5},
};

static const struct hal_pwm_com_res pwm_sync_mode[] = {
    {.bank = 0x1019, .offset = 0x63, .bit = HAL_PWM_BIT0}, {.bank = 0x1019, .offset = 0x63, .bit = HAL_PWM_BIT1},
    {.bank = 0x1019, .offset = 0x63, .bit = HAL_PWM_BIT2}, {.bank = 0x1019, .offset = 0x63, .bit = HAL_PWM_BIT3},
    {.bank = 0x101A, .offset = 0x63, .bit = HAL_PWM_BIT0}, {.bank = 0x101A, .offset = 0x63, .bit = HAL_PWM_BIT1},
    {.bank = 0x101A, .offset = 0x63, .bit = HAL_PWM_BIT2}, {.bank = 0x101A, .offset = 0x63, .bit = HAL_PWM_BIT3},
    {.bank = 0x101C, .offset = 0x63, .bit = HAL_PWM_BIT0}, {.bank = 0x101C, .offset = 0x63, .bit = HAL_PWM_BIT1},
    {.bank = 0x101C, .offset = 0x63, .bit = HAL_PWM_BIT2}, {.bank = 0x101C, .offset = 0x63, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x63, .bit = HAL_PWM_BIT0}, {.bank = 0x102B, .offset = 0x63, .bit = HAL_PWM_BIT1},
    {.bank = 0x102B, .offset = 0x63, .bit = HAL_PWM_BIT2}, {.bank = 0x102B, .offset = 0x63, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x63, .bit = HAL_PWM_BIT4}, {.bank = 0x102B, .offset = 0x63, .bit = HAL_PWM_BIT5},
};

static const struct hal_pwm_com_res pwm_group_enable[] = {
    {.bank = 0x1019, .offset = 0x64, .bit = HAL_PWM_BIT0},
    {.bank = 0x101A, .offset = 0x64, .bit = HAL_PWM_BIT0},
    {.bank = 0x101C, .offset = 0x64, .bit = HAL_PWM_BIT0},
    {.bank = 0x102B, .offset = 0x64, .bit = HAL_PWM_BIT0},
};

static const struct hal_pwm_com_res pwm_hold_mode[] = {
    {.bank = 0x1019, .offset = 0x64, .bit = HAL_PWM_BIT1},
    {.bank = 0x101A, .offset = 0x64, .bit = HAL_PWM_BIT1},
    {.bank = 0x101C, .offset = 0x64, .bit = HAL_PWM_BIT1},
    {.bank = 0x102B, .offset = 0x64, .bit = HAL_PWM_BIT1},
};

static const struct hal_pwm_com_res pwm_hold_low_mode[] = {
    {.bank = 0x1019, .offset = 0x64, .bit = HAL_PWM_BIT2},
    {.bank = 0x101A, .offset = 0x64, .bit = HAL_PWM_BIT2},
    {.bank = 0x101C, .offset = 0x64, .bit = HAL_PWM_BIT2},
    {.bank = 0x102B, .offset = 0x64, .bit = HAL_PWM_BIT2},
};

static const struct hal_pwm_com_res pwm_stop_mode[] = {
    {.bank = 0x1019, .offset = 0x64, .bit = HAL_PWM_BIT3},
    {.bank = 0x101A, .offset = 0x64, .bit = HAL_PWM_BIT3},
    {.bank = 0x101C, .offset = 0x64, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x64, .bit = HAL_PWM_BIT3},
};

static const struct hal_pwm_com_res pwm_round_mode[] = {
    {.bank = 0x1019, .offset = 0x6B},
    {.bank = 0x101A, .offset = 0x6B},
    {.bank = 0x101C, .offset = 0x6B},
    {.bank = 0x102B, .offset = 0x6B},
};

static const struct hal_pwm_com_res pwm_round_cnt[] = {
    {.bank = 0x1019, .offset = 0x6C},
    {.bank = 0x101A, .offset = 0x6C},
    {.bank = 0x101C, .offset = 0x6C},
    {.bank = 0x102B, .offset = 0x6C},
};

#ifdef CONFIG_SSTAR_PWM_DDT
extern void hal_pwmddt_enable(struct hal_pwm_cfg *pwm_cfg, enum hal_pwm_ddt type, u8 enable);
extern void hal_pwmddt_idle_status(struct hal_pwm_cfg *pwm_cfg, enum hal_pwm_ddt type, u8 status);
extern void hal_pwmddt_break_pol(struct hal_pwm_cfg *pwm_cfg, u8 pol);
extern void hal_pwmddt_hw_break_en(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern int  hal_pwmddt_cnt(struct hal_pwm_cfg *pwm_cfg, enum hal_pwm_ddt type, u64 ddt_ns);
extern void hal_pwmddt_sync_trig(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern void hal_pwmddt_init(struct hal_pwm_cfg *pwm_cfg);

#define HAL_PWMDDT_MIN_CH         12
#define HAL_PWMDDT_MAX_CH         17
#define HAL_PWMDDT_REG_CTRL       0x00
#define HAL_PWMDDT_REG_P_DDT      0x01
#define HAL_PWMDDT_REG_N_DDT      0x02
#define HAL_PWMDDT_OUTP_EN_BIT    HAL_PWM_BIT0
#define HAL_PWMDDT_OUTN_EN_BIT    HAL_PWM_BIT1
#define HAL_PWMDDT_DDTP_EN_BIT    HAL_PWM_BIT2
#define HAL_PWMDDT_DDTN_EN_BIT    HAL_PWM_BIT3
#define HAL_PWMDDT_IDLE_P_BIT     HAL_PWM_BIT4
#define HAL_PWMDDT_IDLE_N_BIT     HAL_PWM_BIT5
#define HAL_PWMDDT_BK_POL_BIT     HAL_PWM_BIT10
#define HAL_PWMDDT_AOE_SET_BIT    HAL_PWM_BIT11
#define HAL_PWMDDT_MOE_SET_BIT    HAL_PWM_BIT12
#define HAL_PWMDDT_SYNC_TRIG_BIT  HAL_PWM_BIT13
#define HAL_PWMDDT_OUTP_EN_MASK   HAL_PWM_BIT0
#define HAL_PWMDDT_OUTN_EN_MASK   HAL_PWM_BIT1
#define HAL_PWMDDT_DDTP_EN_MASK   HAL_PWM_BIT2
#define HAL_PWMDDT_DDTN_EN_MASK   HAL_PWM_BIT3
#define HAL_PWMDDT_IDLE_P_MASK    HAL_PWM_BIT4
#define HAL_PWMDDT_IDLE_N_MASK    HAL_PWM_BIT5
#define HAL_PWMDDT_BK_POL_MASK    HAL_PWM_BIT10
#define HAL_PWMDDT_AOE_SET_MASK   HAL_PWM_BIT11
#define HAL_PWMDDT_MOE_SET_MASK   HAL_PWM_BIT12
#define HAL_PWMDDT_SYNC_TRIG_MASK HAL_PWM_BIT13
#endif

#ifdef CONFIG_SSTAR_SPWM
extern void hal_spwm_period_int_en(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern void hal_spwm_period_int_clear(struct hal_pwm_cfg *pwm_cfg);
extern u8   hal_spwm_period_int_status(struct hal_pwm_cfg *pwm_cfg);
extern void hal_spwm_periods_int_en(u64 addr, u32 spwm_gp, u8 enable);
extern void hal_spwm_periods_int_clear(u64 addr, u32 spwm_gp);
extern u8   hal_spwm_periods_int_status(u64 addr, u32 spwm_gp);
extern void hal_spwm_sram_data_mody_cnt(u64 addr, u32 spwm_gp, u8 count);
extern void hal_spwm_sram_data_int_en(u64 addr, u32 spwm_gp, u8 enable);
extern void hal_spwm_sram_data_int_clear(u64 addr, u32 spwm_gp);
extern u8   hal_spwm_sram_data_int_status(u64 addr, u32 spwm_gp);
extern void hal_spwm_vdben_sw_en(u64 addr, u32 spwm_gp, u8 enable);
extern u8   hal_spwm_get_scale(u64 addr, u32 spwm_gp);
extern void hal_spwm_scale_config(u64 addr, u32 spwm_gp, u8 scale);
extern int  hal_spwm_sram_duty(u64 addr, u32 spwm_gp, u64 period_ns, u8 index, u64 duty_ns);
extern int  hal_spwm_wait_duty_ready(struct hal_pwm_cfg *pwm_cfg);
extern u8   hal_spwm_get_current_step(struct hal_pwm_cfg *pwm_cfg);
extern u8   hal_spwm_get_init_pointer(struct hal_pwm_cfg *pwm_cfg);
extern int  hal_spwm_set_init_pointer(struct hal_pwm_cfg *pwm_cfg, u8 step);
extern void hal_spwm_get_pointer_config(u64 addr, u32 spwm_gp, u8 *wave_mode, u8 *duty_len);
extern int  hal_spwm_pointer_config(u64 addr, u32 spwm_gp, u8 wave_mode, u8 duty_len);
extern void hal_spwm_config_mode(struct hal_pwm_cfg *pwm_cfg, u8 enable);
extern void hal_spwm_get_clamp_config(u64 addr, u32 spwm_gp, u32 *upper, u32 *lower);
extern void hal_spwm_clamp_config(u64 addr, u32 spwm_gp, u32 upper, u32 lower);
extern u8   hal_spwm_get_clamp_status(u64 addr, u32 spwm_gp);
extern void hal_spwm_clamp_enable(u64 addr, u32 spwm_gp, u8 enable);
extern void hal_spwm_deinit(struct hal_pwm_cfg *pwm_cfg);
extern int  hal_spwm_init(struct hal_pwm_cfg *pwm_cfg);

#define HAL_SPWM_MAX_GROUP          4
#define HAL_SPWM_MAX_DUTY           64
#define HAL_SPWM_MAX_CHANNEL        18
#define HAL_SPWM_MAX_ADD_GROUP_CH   18
#define HAL_SPWM_DUTY_MODY_MAX_CNT  16
#define HAL_SPWM_WAIT_DUTY_READY_US 1000

#define HAL_SPWM_INIT_POINTER        0x0E
#define HAL_SPWM_SRAM_COUNTER        0x0E
#define HAL_SPWM_PERIOD_INT          0xF
#define HAL_SPWM_PE_INT_EN_BIT       HAL_PWM_BIT0
#define HAL_SPWM_PE_INT_CLR_BIT      HAL_PWM_BIT1
#define HAL_SPWM_PE_INT_FLAG_BIT     HAL_PWM_BIT4
#define HAL_SPWM_STA_FAIL_CLR_BIT    HAL_PWM_BIT8
#define HAL_SPWM_STA_FAIL_BIT12      HAL_PWM_BIT12
#define HAL_SPWM_STA_FAIL_BIT13      HAL_PWM_BIT13
#define HAL_SPWM_STA_FAIL_BIT14      HAL_PWM_BIT14
#define HAL_SPWM_STA_FAIL_BIT15      HAL_PWM_BIT15
#define HAL_SPWM_PE_INT_EN_MASK      HAL_PWM_BIT0
#define HAL_SPWM_PE_INT_CLR_MASK     HAL_PWM_BIT1
#define HAL_SPWM_PE_INT_FLAG_MASK    HAL_PWM_BIT4
#define HAL_SPWM_STA_FAIL_CLR_MASK   HAL_PWM_BIT8
#define HAL_SPWM_INIT_POINTER_MASK   0x00FF
#define HAL_SPWM_CUR_POINTER_MASK    0xFF00
#define HAL_SPWM_DATA_MODY_CNT_MASK  0x0F00
#define HAL_SPWM_MAX_POINTER_MASK    0x00FF
#define HAL_SPWM_DATA_SCALE_MASK     0x0700
#define HAL_SPWM_POINTER_MODE_MASK   0x3000
#define HAL_SPWM_CUR_POINTER_OFFSET  8
#define HAL_SPWM_DATA_SCALE_OFFSET   8
#define HAL_SPWM_DATA_MOD_CNT_OFFSET 8
#define HAL_SPWM_POINTER_MODE_OFFSET 12

static const struct hal_pwm_com_res spwm_periods_int[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT10},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT10},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT10},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT10},
};

static const struct hal_pwm_com_res sram_data_mody_int[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT11},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT11},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT11},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT11},
};

static const struct hal_pwm_com_res spwm_periods_int_en[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT12},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT12},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT12},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT12},
};

static const struct hal_pwm_com_res spwm_periods_int_clr[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT13},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT13},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT13},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT13},
};

static const struct hal_pwm_com_res sram_data_mody_int_en[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT14},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT14},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT14},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT14},
};

static const struct hal_pwm_com_res sram_data_mody_int_clr[] = {
    {.bank = 0x1019, .offset = 0x60, .bit = HAL_PWM_BIT15},
    {.bank = 0x101A, .offset = 0x60, .bit = HAL_PWM_BIT15},
    {.bank = 0x101C, .offset = 0x60, .bit = HAL_PWM_BIT15},
    {.bank = 0x102B, .offset = 0x60, .bit = HAL_PWM_BIT15},
};

static const struct hal_pwm_com_res spwm_vden_sw[] = {
    {.bank = 0x1019, .offset = 0x62, .bit = 0x000F},
    {.bank = 0x101A, .offset = 0x62, .bit = 0x000F},
    {.bank = 0x101C, .offset = 0x62, .bit = 0x000F},
    {.bank = 0x102B, .offset = 0x62, .bit = 0x003F},
};

static const struct hal_pwm_com_res spwm_first_duty_ready[] = {
    {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT8},  {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT9},
    {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT10}, {.bank = 0x1019, .offset = 0x62, .bit = HAL_PWM_BIT11},
    {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT8},  {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT9},
    {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT10}, {.bank = 0x101A, .offset = 0x62, .bit = HAL_PWM_BIT11},
    {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT8},  {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT9},
    {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT10}, {.bank = 0x101C, .offset = 0x62, .bit = HAL_PWM_BIT11},
    {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT8},  {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT9},
    {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT10}, {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT11},
    {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT12}, {.bank = 0x102B, .offset = 0x62, .bit = HAL_PWM_BIT13},
};

static const struct hal_pwm_com_res spwm_round_mode[] = {
    {.bank = 0x1019, .offset = 0x64, .bit = HAL_PWM_BIT4},
    {.bank = 0x101A, .offset = 0x64, .bit = HAL_PWM_BIT4},
    {.bank = 0x101C, .offset = 0x64, .bit = HAL_PWM_BIT4},
    {.bank = 0x102B, .offset = 0x64, .bit = HAL_PWM_BIT4},
};

static const struct hal_pwm_com_res spwm_clamp_mode[] = {
    {.bank = 0x1019, .offset = 0x64, .bit = HAL_PWM_BIT8},
    {.bank = 0x101A, .offset = 0x64, .bit = HAL_PWM_BIT8},
    {.bank = 0x101C, .offset = 0x64, .bit = HAL_PWM_BIT8},
    {.bank = 0x102B, .offset = 0x64, .bit = HAL_PWM_BIT8},
};

static const struct hal_pwm_com_res spwm_config_mode[] = {
    {.bank = 0x1019, .offset = 0x65, .bit = HAL_PWM_BIT0}, {.bank = 0x1019, .offset = 0x65, .bit = HAL_PWM_BIT1},
    {.bank = 0x1019, .offset = 0x65, .bit = HAL_PWM_BIT2}, {.bank = 0x1019, .offset = 0x65, .bit = HAL_PWM_BIT3},
    {.bank = 0x101A, .offset = 0x65, .bit = HAL_PWM_BIT0}, {.bank = 0x101A, .offset = 0x65, .bit = HAL_PWM_BIT1},
    {.bank = 0x101A, .offset = 0x65, .bit = HAL_PWM_BIT2}, {.bank = 0x101A, .offset = 0x65, .bit = HAL_PWM_BIT3},
    {.bank = 0x101C, .offset = 0x65, .bit = HAL_PWM_BIT0}, {.bank = 0x101C, .offset = 0x65, .bit = HAL_PWM_BIT1},
    {.bank = 0x101C, .offset = 0x65, .bit = HAL_PWM_BIT2}, {.bank = 0x101C, .offset = 0x65, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x65, .bit = HAL_PWM_BIT0}, {.bank = 0x102B, .offset = 0x65, .bit = HAL_PWM_BIT1},
    {.bank = 0x102B, .offset = 0x65, .bit = HAL_PWM_BIT2}, {.bank = 0x102B, .offset = 0x65, .bit = HAL_PWM_BIT3},
    {.bank = 0x102B, .offset = 0x65, .bit = HAL_PWM_BIT4}, {.bank = 0x102B, .offset = 0x65, .bit = HAL_PWM_BIT5},
};

static const struct hal_pwm_com_res spwm_data_mody_cnt[] = {
    {.bank = 0x1019, .offset = 0x65},
    {.bank = 0x101A, .offset = 0x65},
    {.bank = 0x101C, .offset = 0x65},
    {.bank = 0x102B, .offset = 0x65},
};

static const struct hal_pwm_com_res spwm_max_pointer[] = {
    {.bank = 0x1019, .offset = 0x66},
    {.bank = 0x101A, .offset = 0x66},
    {.bank = 0x101C, .offset = 0x66},
    {.bank = 0x102B, .offset = 0x66},
};

static const struct hal_pwm_com_res spwm_data_scale[] = {
    {.bank = 0x1019, .offset = 0x66},
    {.bank = 0x101A, .offset = 0x66},
    {.bank = 0x101C, .offset = 0x66},
    {.bank = 0x102B, .offset = 0x66},
};

static const struct hal_pwm_com_res spwm_pointer_mode[] = {
    {.bank = 0x1019, .offset = 0x66},
    {.bank = 0x101A, .offset = 0x66},
    {.bank = 0x101C, .offset = 0x66},
    {.bank = 0x102B, .offset = 0x66},
};

static const struct hal_pwm_com_res spwm_clamp_upper[] = {
    {.bank = 0x1019, .offset = 0x67},
    {.bank = 0x101A, .offset = 0x67},
    {.bank = 0x101C, .offset = 0x67},
    {.bank = 0x102B, .offset = 0x67},
};

static const struct hal_pwm_com_res spwm_clamp_lower[] = {
    {.bank = 0x1019, .offset = 0x69},
    {.bank = 0x101A, .offset = 0x69},
    {.bank = 0x101C, .offset = 0x69},
    {.bank = 0x102B, .offset = 0x69},
};

static const struct hal_pwm_com_res spwm_sram[] = {
    {.bank = 0x102C, .offset = 0x00},
    {.bank = 0x102D, .offset = 0x00},
    {.bank = 0x102E, .offset = 0x00},
    {.bank = 0x102F, .offset = 0x00},
};

#endif

#endif
