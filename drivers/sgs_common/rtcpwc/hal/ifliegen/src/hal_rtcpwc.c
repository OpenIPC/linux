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

#include <rtcpwc_os.h>
#include <hal_rtcpwc.h>
#include <hal_rtcpwc_reg.h>
#include <registers.h>

#define RTC_CHECK_STATUS_DELAY_TIME_US 100

#define READ_WORD(_reg)        (*(volatile u16 *)(_reg))
#define WRITE_WORD(_reg, _val) ((*((volatile u16 *)(_reg))) = (u16)(_val))
#define WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*((volatile u16 *)(_reg))) = ((*((volatile u16 *)(_reg))) & ~(_mask)) | ((u16)(_val) & (_mask)))

#define RTC_READ(_reg_)         READ_WORD(hal->rtc_base + ((_reg_) << 2))
#define RTC_WRITE(_reg_, _val_) WRITE_WORD(hal->rtc_base + ((_reg_) << 2), (_val_))

#define RTC_WRITE_MASK(_reg_, _val_, mask) WRITE_WORD_MASK(hal->rtc_base + ((_reg_) << 2), (_val_), (mask))

static void hal_rtc_wait(u32 wait_time)
{
#ifdef CONFIG_HIGH_RES_TIMERS
    if (rtc_os_cant_sleep())
    {
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
    }
    else
    {
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
    }
#else
    rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
}

u8 hal_rtc_iso_ctrl_ex(struct hal_rtcpwc_t *hal)
{
    u16 reg   = 0;
    u8  retry = ISO_ACK_RETRY_TIME;

    RTC_WRITE(RTCPWC_ISO_EN_CLR, RTCPWC_ISO_EN_CLR_BIT);
    reg   = RTC_READ(RTCPWC_ISO_EN_ACK);
    reg   = reg & RTCPWC_ISO_EN_ACK_BIT;
    retry = ISO_ACK_RETRY_TIME;
    while ((reg) && (--retry))
    {
        hal_rtc_wait(RTC_CHECK_STATUS_DELAY_TIME_US);

        reg = RTC_READ(RTCPWC_ISO_EN_ACK);
        reg = reg & RTCPWC_ISO_EN_ACK_BIT;
    }
    if (retry == 0)
    {
        return 0;
    }

    RTC_WRITE(RTCPWC_ISO_TRIG, RTCPWC_ISO_TRIG_BIT);
    reg = RTC_READ(RTCPWC_ISO_EN_ACK);
    reg = reg & RTCPWC_ISO_EN_ACK_BIT;
    while ((!reg) && (--retry))
    {
        hal_rtc_wait(RTC_CHECK_STATUS_DELAY_TIME_US);

        reg = RTC_READ(RTCPWC_ISO_EN_ACK);
        reg = reg & RTCPWC_ISO_EN_ACK_BIT;
    }
    if (retry == 0)
    {
        return 0;
    }

    RTC_WRITE(RTCPWC_ISO_EN_CLR, RTCPWC_ISO_EN_CLR_BIT);
    reg   = RTC_READ(RTCPWC_ISO_EN_ACK);
    reg   = reg & RTCPWC_ISO_EN_ACK_BIT;
    retry = ISO_ACK_RETRY_TIME;
    while ((reg) && (--retry))
    {
        hal_rtc_wait(RTC_CHECK_STATUS_DELAY_TIME_US);

        reg = RTC_READ(RTCPWC_ISO_EN_ACK);
        reg = reg & RTCPWC_ISO_EN_ACK_BIT;
    }
    if (retry == 0)
    {
        return 0;
    }

    return 1;
}

static int hal_rtc_has_1k_clk(struct hal_rtcpwc_t *hal)
{
    u16 reg = 0;

    reg = RTC_READ(RTC_PWC_PWC2DIG_STATE2);
    if (reg & RTC_PWC_PWC2DIG_32K_OK)
    {
        return 1;
    }
    return 0;
}

static void hal_rtc_iso_ctrl(struct hal_rtcpwc_t *hal)
{
    static u8 warn_once = 0;
    u8        retry     = ISO_ACK_RETRY_TIME;

    if (0 == hal_rtc_has_1k_clk(hal))
    {
        if (!warn_once)
        {
            warn_once = 1;
            RTC_ERR("[%s][%d] RTCPWC fail to enter correct state and possibly caused by no power supplied\n",
                    __FUNCTION__, __LINE__);
        }
        hal->fail_count.clock_fail++;
        return;
    }

    if (((RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0)
          & (RTCPWC_DIG2RTC_BASE_RD | RTCPWC_DIG2RTC_SW0_RD | RTCPWC_DIG2RTC_SW1_RD))
         == 0)
        && (((RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1) & RTCPWC_DIG2RTC_ALARM_RD)) == 0))
    {
        hal->default_state = 1;
    }
    else
    {
        hal->default_state = 0;
    }

    while (!hal_rtc_iso_ctrl_ex(hal) && (--retry))
    {
        RTC_WRITE_MASK(RTCPWC_ISO_AUTO_REGEN, RTCPWC_ISO_AUTO_REGEN_bit, RTCPWC_ISO_AUTO_REGEN_bit);
        hal->fail_count.iso_fail++;
        hal_rtc_wait(RTC_CHECK_STATUS_DELAY_TIME_US);
    }
    if (RTC_READ(RTCPWC_ISO_AUTO_REGEN) & RTCPWC_ISO_AUTO_REGEN_bit)
    {
        RTC_WRITE_MASK(RTCPWC_ISO_AUTO_REGEN, 0, RTCPWC_ISO_AUTO_REGEN_bit);
    }
}

/**
 *  hal_rtc_get_sw0 - get sw0 register value from rtc (16-bits)
 *  @hal: hal driver handle
 *  Returns: sw0 register value
 */
u32 hal_rtc_get_sw0(struct hal_rtcpwc_t *hal)
{
    u16 data_h = 0;
    u16 data_l = 0;
    u32 sw0    = 0;
    u16 reg    = 0;

    if (hal->sw0.is_vaild)
    {
        return hal->sw0.value;
    }

    // read sw0 register command
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_SW0_RD);
    hal_rtc_iso_ctrl(hal);

    // read data from data buffer register
    data_h = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    data_l = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);

    sw0 = data_h << 16;
    sw0 |= data_l;

    // reset control register
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_SW0_RD);

    // update shadow variable
    hal->sw0.value    = sw0;
    hal->sw0.is_vaild = 1;

    return sw0;
}

/**
 *  hal_rtc_set_sw0 - set sw0 register value from rtc (16-bits)
 *  @hal: hal driver handle
 *  @val: setting value
 */
void hal_rtc_set_sw0(struct hal_rtcpwc_t *hal, u32 val)
{
    u16 reg = 0;

    // set write sw0 register command
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_SW0_WR);

    // set sw password
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (val & 0xFFFF));
    RTC_DBG("set sw0 register to 0x%04x\n", (val & 0xFFFF));

    // trigger iso flow
    hal_rtc_iso_ctrl(hal);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_SW0_WR);

    // update shadow variable
    hal->sw0.value    = val;
    hal->sw0.is_vaild = 1;
}

/**
 *  hal_rtc_get_sw3 - get sw3 register value from rtc (16-bits)
 *  @hal: hal driver handle
 *  Returns: sw3 register value
 */
u32 hal_rtc_get_sw3(struct hal_rtcpwc_t *hal)
{
    u16 sw3 = 0;

    if (hal->sw3.is_vaild)
    {
        return hal->sw3.value;
    }

    // read data from data buffer register
    sw3 = RTC_READ(RTCPWC_SW3_RDDATA);

    // update shadow variable
    hal->sw3.value    = sw3;
    hal->sw3.is_vaild = TRUE;

    return sw3;
}

/**
 *  hal_rtc_set_sw3 - set sw3 register value from rtc (16-bits)
 *  @hal: hal driver handle
 *  @val: setting value
 */
void hal_rtc_set_sw3(struct hal_rtcpwc_t *hal, u32 val)
{
    u16 reg = 0;

    // set write sw3 register command
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_SW3_WR);

    // set sw password
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (val & 0xFFFF));
    RTC_DBG("set sw3 register to 0x%04x\n", (val & 0xFFFF));

    // trigger iso flow
    hal_rtc_iso_ctrl(hal);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_SW3_WR);

    // update shadow variable
    hal->sw3.value    = val;
    hal->sw3.is_vaild = TRUE;
}

static u32 hal_rtc_get_base(struct hal_rtcpwc_t *hal)
{
    u16 reg;
    u16 base_h    = 0;
    u16 base_l    = 0;
    u32 base_time = 0;

    // set read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_BASE_RD);
    hal_rtc_iso_ctrl(hal);

    // read base time
    base_h    = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    base_l    = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    base_time = base_h << 16;
    base_time |= base_l;
    RTC_DBG("get base time is 0x%08x\n", base_time);

    // reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_BASE_RD);

    return base_time;
}

void hal_rtc_set_base_time(struct hal_rtcpwc_t *hal, u32 seconds)
{
    u16 reg;

    hal->base_time.is_vaild = 1;
    hal->base_time.value    = seconds;

    // set base time bit command
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_BASE_WR);

    // set value to base time register
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (u16)seconds);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (u16)((seconds) >> 16));
    RTC_DBG("set baset time to 0x%08x\n", seconds);

    // trigger iso flow
    hal_rtc_iso_ctrl(hal);

    // set counter reset bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_CNT_RST_WR);

    // trigger iso flow
    hal_rtc_iso_ctrl(hal);
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_CNT_RST_WR);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_SET);
    RTC_WRITE(RTCPWC_DIG2RTC_SET, reg & ~RTCPWC_DIG2RTC_SET_BIT);
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_BASE_WR);

    hal_rtc_set_sw0(hal, RTC_PASSWORD);
}

static u32 hal_rtc_get_base_time(struct hal_rtcpwc_t *hal)
{
    u32 password  = 0;
    u32 base_time = 0;

    if (hal->base_time.is_vaild)
    {
        return hal->base_time.value;
    }

    password  = hal_rtc_get_sw0(hal);
    base_time = hal_rtc_get_base(hal);

    RTC_DBG("read password 0x%08x baset time 0x%08x\n", password, base_time);

    if (password != RTC_PASSWORD)
    {
        RTC_ERR("please set rtc timer (hwclock -w)\n");
        hal_rtc_set_base_time(hal, hal->default_base);
        hal_rtc_set_sw0(hal, RTC_PASSWORD);
        base_time = hal->default_base;
    }

    hal->base_time.is_vaild = 1;
    hal->base_time.value    = base_time;

    return base_time;
}

static u32 hal_rtc_get_count(struct hal_rtcpwc_t *hal)
{
    u16 reg       = 0;
    u32 run_sec   = 0;
    u32 chk_times = 5;
    u16 counter_h = 0;
    u16 counter_l = 0;

    if (!hal->default_state)
    {
        // set read bit of rtc counter
        reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
        RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg | RTCPWC_DIG2RTC_CNT_RD);

        // trigger iso flow
        hal_rtc_iso_ctrl(hal);
    }

    chk_times = 5;

    // Latch RTC counter and Check valid bit of RTC counter
    do
    {
        reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD_TRIG);
        RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD_TRIG, reg | RTCPWC_DIG2RTC_CNT_RD_TRIG_BIT);

        // Note : The first to retrieve RTC counter will failed without below delay
        hal_rtc_wait(200);

    } while ((RTC_READ(RTCPWC_RTC2DIG_CNT_UPDATING) & RTCPWC_RTC2DIG_CNT_UPDATING_BIT) && (chk_times--));

    if (chk_times == 0)
    {
        hal->fail_count.read_fail++;
        RTC_ERR("Check valid bit of RTC counter failed!\n");
        // Reset read bit of RTC counter
        reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
        RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg & ~RTCPWC_DIG2RTC_CNT_RD);
        return 0;
    }

    // read RTC counter
    counter_h = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_H);
    counter_l = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_L);
    run_sec   = counter_h << 16;
    run_sec |= counter_l;
    RTC_DBG("get counter is 0x%08x\r\n", run_sec);

    // reset read bit of rtc counter
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg & ~RTCPWC_DIG2RTC_CNT_RD);

    return run_sec;
}

int hal_rtc_read_time(struct hal_rtcpwc_t *hal, u32 *seconds)
{
    u32 count     = 0;
    u32 base_time = 0;

    // read base time register
    base_time = hal_rtc_get_base_time(hal);
    RTC_DBG("get base time is 0x%08x\r\n", base_time);

    // read count register
    count = hal_rtc_get_count(hal);
    RTC_DBG("get count is 0x%08x\n", count);

    if ((base_time + count) > 0xFFFFFFFF)
    {
        *seconds = 0xFFFFFFFF;
    }
    else
    {
        *seconds = base_time + count;
    }

    return 0;
}

int hal_rtc_set_time(struct hal_rtcpwc_t *hal, u32 seconds)
{
    hal_rtc_set_base_time(hal, seconds);
    return 0;
}

void hal_rtc_get_alarm(struct hal_rtcpwc_t *hal, u32 *seconds)
{
    u16 reg;
    u32 base;
    u32 alarm;

    base = hal_rtc_get_base_time(hal);

    if (hal->alm_inited)
    {
        // set read bit of alarm
        reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
        RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg | RTCPWC_DIG2RTC_ALARM_RD);

        // trigger iso flow flow
        hal_rtc_iso_ctrl(hal);

        // reset control bits
        reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
        RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg & ~RTCPWC_DIG2RTC_ALARM_RD);

        alarm = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L) | (RTC_READ(RTCPWC_RTC2DIG_RDDATA_H) << 16);
    }
    else
    {
        // when reading alarm for the first time, assign alarm to 0.
        hal->alm_inited = 1;
        alarm           = 0;
    }

    *seconds = base + alarm;
}

void hal_rtc_set_alarm_and_enable(struct hal_rtcpwc_t *hal, u32 seconds)
{
    u16 reg;
    u32 base;
    u32 alarm;

    base  = hal_rtc_get_base_time(hal);
    alarm = seconds - base;

    // enable alarm
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    reg |= RTCPWC_DIG2RTC_ALARM_EN;
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg);

    // clear alarm interrupt
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg | RTCPWC_DIG2RTC_INT_CLR);

    // set base time bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_ALARM_WR);

    // set rtc alarm time
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (u16)alarm);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (u16)((alarm) >> 16));
    RTC_DBG("set alarm time to 0x%08x\n", alarm);

    // trigger iso flow flow
    hal_rtc_iso_ctrl(hal);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_ALARM_WR);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg & ~RTCPWC_DIG2RTC_INT_CLR);
}

void hal_rtc_alarm_enable(struct hal_rtcpwc_t *hal, u8 enable)
{
    u16 reg;

    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    if (enable)
    {
        reg |= RTCPWC_DIG2RTC_ALARM_EN;
    }
    else
    {
        reg &= ~RTCPWC_DIG2RTC_ALARM_EN;
    }

    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg);

    // trigger iso flow flow
    hal_rtc_iso_ctrl(hal);
}

u8 hal_rtc_get_alarm_enable(struct hal_rtcpwc_t *hal)
{
    return RTC_READ(RTCPWC_RTC2DIG_ISO_ALARM_INT) & RTCPWC_RTC2DIG_ALARM_EN_BIT;
}

static void hal_rtc_alarm_init(struct hal_rtcpwc_t *hal)
{
    hal->alm_inited = 0;
    hal_rtc_alarm_enable(hal, 1);
}

u32 hal_rtc_get_alarm_int(struct hal_rtcpwc_t *hal)
{
    return (RTC_READ(RTCPWC_RTC2DIG_ISO_ALARM_INT) & RTCPWC_RTC2DIG_ISO_ALARM_INT_BIT);
}

void hal_rtc_clear_alarm_int(struct hal_rtcpwc_t *hal)
{
    u16 reg;

    // clear alarm interrupt
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg | RTCPWC_DIG2RTC_INT_CLR);

    // trigger iso flow flow
    hal_rtc_iso_ctrl(hal);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL1);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, reg & ~RTCPWC_DIG2RTC_INT_CLR);
}

void hal_rtc_interrupt(struct hal_rtcpwc_t *hal)
{
    hal_rtc_clear_alarm_int(hal);
}

s16 hal_rtc_get_offset(struct hal_rtcpwc_t *hal)
{
    u16 reg;
    s16 offset;

    // read offset reg
    reg    = RTC_READ(RTCPWC_OFFSET_REG);
    offset = (reg & RTCPWC_OFFSET_MASK) >> RTCPWC_OFFSET_SHIFT;
    if (!(reg & RTCPWC_OFFSET_SIGN_BIT))
    {
        offset = -offset;
    }
    return offset;
}

void hal_rtc_set_offset(struct hal_rtcpwc_t *hal, s16 offset)
{
    u16 reg;

    if (offset > 0)
    {
        reg = offset << RTCPWC_OFFSET_SHIFT;
        reg |= RTCPWC_OFFSET_SIGN_BIT;
    }
    else
    {
        reg = -offset;
        reg = reg << RTCPWC_OFFSET_SHIFT;
        reg &= ~RTCPWC_OFFSET_SIGN_BIT;
    }

    // write offset reg
    RTC_WRITE(RTCPWC_OFFSET_REG, reg);
    // trigger iso flow
    hal_rtc_iso_ctrl(hal);
}

void hal_rtc_init(struct hal_rtcpwc_t *hal)
{
    if (hal->iso_auto_regen)
    {
        RTC_WRITE_MASK(RTCPWC_ISO_AUTO_REGEN, BIT0, BIT0);
    }

    // set iso trigger timer to 3ms
    RTC_WRITE(RTCPWC_ISO_TIMER_L, (U16)RTC_ISO_TRI_TIMER);
    RTC_WRITE(RTCPWC_ISO_TIMER_H, (U16)((RTC_ISO_TRI_TIMER) >> 16));

    hal_rtc_alarm_init(hal);
    hal_rtc_set_offset(hal, hal->offset_count);
}

void hal_rtc_suspend(struct hal_rtcpwc_t *hal)
{
    u16 reg;

    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_SW3_WR);

    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (u16)SUSPEND_MAGIC);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (u16)(SUSPEND_MAGIC >> 16));

    hal_rtc_iso_ctrl(hal);

    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_SW3_WR);

    hal->rtc_suspend_info.cmd0 = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    hal->rtc_suspend_info.cmd1 = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
}

void hal_rtc_resume(struct hal_rtcpwc_t *hal)
{
    u16 reg;

    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, hal->rtc_suspend_info.cmd0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL1, hal->rtc_suspend_info.cmd1);

    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg | RTCPWC_DIG2RTC_SW3_WR);

    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (u16)SUSPEND_WAKEUP);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (u16)(SUSPEND_WAKEUP >> 16));

    hal_rtc_iso_ctrl(hal);

    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_CTRL0);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_CTRL0, reg & ~RTCPWC_DIG2RTC_SW3_WR);
}
