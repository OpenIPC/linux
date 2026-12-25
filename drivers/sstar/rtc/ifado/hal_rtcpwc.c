/*
 * hal_rtcpwc.c- Sigmastar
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

#include <rtcpwc_os.h>
#include <hal_rtcpwc.h>
#include <hal_rtcpwcreg.h>
#include <registers.h>

#define RTC_CHECK_STATUS_DELAY_TIME_US 100

#define READ_WORD(_reg)        (*(volatile u16 *)(_reg))
#define WRITE_WORD(_reg, _val) (*((volatile u16 *)(_reg))) = (u16)(_val)
#define WRITE_WORD_MASK(_reg, _val, _mask) \
    (*((volatile u16 *)(_reg))) = ((*((volatile u16 *)(_reg))) & ~(_mask)) | ((u16)(_val) & (_mask))

#define RTC_READ(_reg_)         READ_WORD(hal->rtc_base + ((_reg_) << 2))
#define RTC_WRITE(_reg_, _val_) WRITE_WORD(hal->rtc_base + ((_reg_) << 2), (_val_))

#define RTC_WRITE_MASK(_reg_, _val_, mask) WRITE_WORD_MASK(hal->rtc_base + ((_reg_) << 2), (_val_), (mask))

bool hal_rtc_iso_ctrl_ex(struct hal_rtcpwc_t *hal)
{
    u8  retry = ISO_ACK_RETRY_TIME;
    u16 reg   = 0;

    /*
     * Input ISO ctrl sequence ,  3'b000(S0) -> 3'b001(S1)  -> 3'b011(S2)  -> 3'b111(S3)  -> 3'b101(S4)  -> 3'b001(S5)
     * -> 3'b000(S0) Following notes is from MV2 The switch of state needs delay, 1ms at least according to designer,
     * but in our test, set to 3ms will still causes incorrect data read.
     * And the sequence should be finished within 1 sec.
     */

    reg = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S0);

    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = ISO_ACK_RETRY_TIME;
    reg   = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg | ISO_S1);
    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg != RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = ISO_ACK_RETRY_TIME;
    reg   = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg | ISO_S2);
    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = ISO_ACK_RETRY_TIME;
    reg   = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg | ISO_S3);
    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg != RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = ISO_ACK_RETRY_TIME;
    reg   = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S4);
    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = ISO_ACK_RETRY_TIME;
    reg   = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S5);
    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg != RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = ISO_ACK_RETRY_TIME;
    reg   = RTC_READ(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S0);

    reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while ((reg) && (--retry))
    {
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        reg = RTC_READ(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }

    if (retry == 0)
    {
        return FALSE;
    }

    retry = 22;
    do
    {
        reg = RTC_READ(RTCPWC_DIG2PWC_RTC_TESTBUS);
        if (reg & RTCPWC_ISO_EN)
        {
            break;
        }
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
        retry--;
    } while (retry);

    if (retry == 0)
    {
        return FALSE;
    }

    /*
     * [from designer Belon.Chen] wait 2 ms is must since read/write base/counter/SW0/SW1
     * is valid after iso state complete
     */
#ifdef CONFIG_HIGH_RES_TIMERS
    rtc_os_usleep(2000);
#else
    rtc_os_udelay(2000);
#endif

    return TRUE;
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

    while (!hal_rtc_iso_ctrl_ex(hal) && (--retry))
    {
        RTC_WRITE_MASK(RTCPWC_ISO_AUTO_REGEN, RTCPWC_ISO_AUTO_REGEN_bit, RTCPWC_ISO_AUTO_REGEN_bit);
        hal->fail_count.iso_fail++;
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(RTC_CHECK_STATUS_DELAY_TIME_US);
#else
        rtc_os_udelay(RTC_CHECK_STATUS_DELAY_TIME_US);
#endif
    }
    if (RTC_READ(RTCPWC_ISO_AUTO_REGEN) & RTCPWC_ISO_AUTO_REGEN_bit)
    {
        RTC_WRITE_MASK(RTCPWC_ISO_AUTO_REGEN, 0, RTCPWC_ISO_AUTO_REGEN_bit);
    }
}

// SW0 has only 16 bits
u32 hal_rtc_get_sw0(struct hal_rtcpwc_t *hal)
{
    u16 base_h    = 0;
    u16 base_l    = 0;
    u32 base_time = 0;
    u16 reg       = 0;
    // I.   read SW0
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW0_RD);
    hal_rtc_iso_ctrl(hal);
    // read base time
    base_h = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    base_l = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    // RTC_DBG("SW0 BaseH %x \n", BaseH);
    // RTC_DBG("SW0 BaseL %x \n", BaseL);
    base_time = base_h << 16;
    base_time |= base_l;
    // reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW0_RD);
    return base_time;
}

// SW0 has only 16 bits
void hal_rtc_set_sw0(struct hal_rtcpwc_t *hal, u32 val)
{
    u16 reg = 0;
    // Set sw bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW0_WR);
    // Set sw password
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, ((val >> 0) & 0xFFFF));
    RTC_DBG("Set RTC SetSW0=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    // Trigger ISO
    hal_rtc_iso_ctrl(hal);
    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW0_WR);
}

// SW1 has only 16 bits
u32 hal_rtc_get_sw1(struct hal_rtcpwc_t *hal)
{
    u16 reg       = 0;
    u16 base_h    = 0;
    u16 base_l    = 0;
    u32 base_time = 0;
    // I.   read SW1
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW1_RD);
    hal_rtc_iso_ctrl(hal);
    // read base time
    base_h    = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    base_l    = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    base_time = base_h << 16;
    base_time |= base_l;
    // reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW1_RD);
    return base_time;
}

// SW1 has only 16 bits
void hal_rtc_set_sw1(struct hal_rtcpwc_t *hal, u32 val)
{
    u16 reg = 0;
    // Set sw bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW1_WR);
    // Set sw password
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, ((val >> 0) & 0xFFFF));
    RTC_DBG("Set RTC SetSW1=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    // Trigger ISO
    hal_rtc_iso_ctrl(hal);
    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW1_WR);
}

static u32 hal_rtc_get_base(struct hal_rtcpwc_t *hal)
{
    u16 reg;
    u16 base_h    = 0;
    u16 base_l    = 0;
    u32 base_time = 0;

    // Set read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_BASE_RD);
    hal_rtc_iso_ctrl(hal);
    // read base time
    base_h = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    base_l = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    RTC_DBG("BaseH %x \n", BaseH);
    RTC_DBG("BaseL %x \n", BaseL);
    base_time = base_h << 16;
    base_time |= base_l;
    // reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_BASE_RD);

    return base_time;
}

void hal_rtc_set_base_time(struct hal_rtcpwc_t *hal, u32 seconds)
{
    u16 reg;

    hal->base_time.is_vaild  = TRUE;
    hal->base_time.base_time = seconds;

    // Set Base time bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_BASE_WR_BIT);

    // Set RTC Base Time
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (u16)seconds);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (u16)((seconds) >> 16));
    RTC_DBG("Set RTC Base Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    RTC_DBG("Set RTC Base Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_H));

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);

    // Set counter RST bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_CNT_RST_WR);

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_CNT_RST_WR);

    // reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_SET);
    RTC_WRITE(RTCPWC_DIG2RTC_SET, reg & ~RTCPWC_DIG2RTC_SET_BIT);
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_BASE_WR_BIT);
}

static u32 hal_rtc_get_base_time(struct hal_rtcpwc_t *hal)
{
    u32 password  = 0;
    u32 base_time = 0;
    u32 sw1_value = 0;

    if (hal->base_time.is_vaild)
    {
        return hal->base_time.base_time;
    }

    password  = hal_rtc_get_sw0(hal);
    base_time = hal_rtc_get_base(hal);
    sw1_value = hal_rtc_get_sw1(hal);

    RTC_DBG("password = %08x BaseTime = %08x Sw1Value = %08x\r\n", password, base_time, sw1_value);

    if ((password != RTC_PASSWORD) || ((sw1_value & 0xFFFF) != (base_time & 0xFFFF)))
    {
        RTC_ERR("Please set rtc timer (hwclock -w) \n");
        hal_rtc_set_base_time(hal, hal->default_base);
        hal_rtc_set_sw0(hal, RTC_PASSWORD);
        base_time = hal->default_base;
        hal_rtc_set_sw1(hal, hal->default_base);
    }

    hal->base_time.is_vaild  = TRUE;
    hal->base_time.base_time = base_time;

    return base_time;
}

static u32 hal_rtc_get_count(struct hal_rtcpwc_t *hal)
{
    u16 reg       = 0;
    u32 run_sec   = 0;
    u32 chk_times = 5;
    u16 counter_h = 0;
    u16 counter_l = 0;

    // Set read bit of RTC counter
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_CNT_RD_BIT);

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);
    chk_times = 5;

    // Latch RTC counter and Check valid bit of RTC counter
    do
    {
        reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD_TRIG);
        RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD_TRIG, reg | RTCPWC_DIG2RTC_CNT_RD_TRIG_BIT);
        // Note : The first to retrieve RTC counter will failed without below delay
#ifdef CONFIG_HIGH_RES_TIMERS
        rtc_os_usleep(200);
#else
        rtc_os_udelay(200);
#endif
    } while ((RTC_READ(RTCPWC_RTC2DIG_CNT_UPDATING) & RTCPWC_RTC2DIG_CNT_UPDATING_BIT) && (chk_times--));

    if (chk_times == 0)
    {
        hal->fail_count.read_fail++;
        RTC_ERR("Check valid bit of RTC counter failed!\n");
        // Reset read bit of RTC counter
        reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
        RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);
        return 0;
    }

    // read RTC counter
    counter_h = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_H);
    counter_l = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_L);
    run_sec   = counter_h << 16;
    run_sec |= counter_l;
    RTC_DBG("CounterL = 0x%x\r\n", counterL);
    RTC_DBG("CounterH = 0x%x\r\n", counterH);

    // Reset read bit of RTC counter
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);

    return run_sec;
}

int hal_rtc_read_time(struct hal_rtcpwc_t *hal, u32 *seconds)
{
    u32 run_sec       = 0;
    u64 second_result = 0;

    second_result = hal_rtc_get_base_time(hal);

    RTC_DBG("second_result= 0x%llx\r\n", second_result);

    if (RTC_PASSWORD == hal_rtc_get_sw0(hal))
    {
        // Read RTC Counter
        run_sec = hal_rtc_get_count(hal);
    }
    RTC_DBG("run_sec = 0x%x\r\n", run_sec);
    RTC_DBG("second_result = 0x%llx\r\n", second_result);
    second_result = second_result + run_sec;

    if (second_result > 0xFFFFFFFF)
    {
        second_result = 0xFFFFFFFF;
    }

    *seconds = second_result;
    return 0;
}

int hal_rtc_set_time(struct hal_rtcpwc_t *hal, u32 seconds)
{
    hal_rtc_set_base_time(hal, seconds);
    hal_rtc_set_sw0(hal, RTC_PASSWORD);
    hal_rtc_set_sw1(hal, seconds);
    return 0;
}

static void hal_rtc_set_alarm_time(struct hal_rtcpwc_t *hal, u32 seconds)
{
    u16 reg;

    // Clear ALARM Interrupt
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_INT_CLR_BIT);

    // Set Base time bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_ALARM_WR);

    // Set RTC Alarm Time
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, (u16)seconds);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (u16)((seconds) >> 16));
    RTC_DBG("Set RTC Alarm Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    RTC_DBG("Set RTC Alarm Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_H));

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);

    // Reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_ALARM_WR);

    // Reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_INT_CLR_BIT);
}

void hal_rtc_get_alarm(struct hal_rtcpwc_t *hal, u32 *seconds)
{
    u16 reg;
    u32 base;
    u32 alarm;

    base = hal_rtc_get_base(hal);

    // Set read bit of alarm
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_ALARM_RD_BIT);

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);

    // Reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_ALARM_RD_BIT);

    alarm = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L) | (RTC_READ(RTCPWC_RTC2DIG_RDDATA_H) << 16);
    if (alarm == RTC_DEFAULT_ALARM)
    {
        alarm = 0;
    }
    *seconds = base + alarm;
}

void hal_rtc_set_alarm(struct hal_rtcpwc_t *hal, u32 seconds)
{
    u32 base;
    u32 alarm;

    base  = hal_rtc_get_base(hal);
    alarm = seconds - base;

    // set alarm time
    hal_rtc_set_alarm_time(hal, alarm);
}

void hal_rtc_alarm_enable(struct hal_rtcpwc_t *hal, u8 enable)
{
    u16 reg;

    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    if (enable)
        reg |= RTCPWC_DIG2RTC_ALARM_EN_BIT;
    else
        reg &= ~RTCPWC_DIG2RTC_ALARM_EN_BIT;

    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg);

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);
}

u8 hal_rtc_get_alarm_enable(struct hal_rtcpwc_t *hal)
{
    return RTC_READ(RTCPWC_RTC2DIG_ISO_ALARM_INT) & RTCPWC_RTC2DIG_ALARM_EN_BIT;
}

static void hal_rtc_alarm_init(struct hal_rtcpwc_t *hal)
{
    hal_rtc_alarm_enable(hal, 1);
}

u32 hal_rtc_get_alarm_int(struct hal_rtcpwc_t *hal)
{
    return (RTC_READ(RTCPWC_RTC2DIG_ISO_ALARM_INT) & RTCPWC_RTC2DIG_ISO_ALARM_INT_BIT);
}

void hal_rtc_clear_alarm_int(struct hal_rtcpwc_t *hal)
{
    u16 reg;

    // Clear ALARM Interrupt
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_INT_CLR_BIT);

    // Trigger ISO
    hal_rtc_iso_ctrl(hal);

    // Reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_INT_CLR_BIT);
}

void hal_rtc_interrupt(struct hal_rtcpwc_t *hal) {}

void hal_rtc_init(struct hal_rtcpwc_t *hal)
{
    hal_rtc_alarm_init(hal);
}

void hal_rtc_suspend(struct hal_rtcpwc_t *hal)
{
    hal->rtc_suspend_info.cmd0 = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    hal->rtc_suspend_info.cmd1 = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
}

void hal_rtc_resume(struct hal_rtcpwc_t *hal)
{
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, hal->rtc_suspend_info.cmd0);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, hal->rtc_suspend_info.cmd1);
}
