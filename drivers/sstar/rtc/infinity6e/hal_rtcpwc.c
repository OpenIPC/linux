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
#include <ms_platform.h>
#include <ms_types.h>
#include <ms_msys.h>
#include <cam_os_wrapper.h>
#include <hal_rtcpwc.h>
#include <hal_rtcpwcreg.h>

// #define RTC_CHECK_STATUS_DELAY_TIME_MS  2
#define RTC_CHECK_STATUS_DELAY_TIME_US  100

#define ISO_S0                          0x00
#define ISO_S1                          0x01
#define ISO_S2                          0x03
#define ISO_S3                          0x07
#define ISO_S4                          0x05
#define ISO_S5                          0x01


#define READ_WORD(_reg)                     (*(volatile u16*)(_reg))
#define WRITE_WORD(_reg, _val)              (*((volatile u16*)(_reg))) = (u16)(_val)

#define RTC_READ(_reg_)                     READ_WORD(hal->rtc_base + ((_reg_)<<2))
#define RTC_WRITE(_reg_, _val_)             WRITE_WORD(hal->rtc_base + ((_reg_)<<2), (_val_))
#define RTC_WRITE_MASK(_reg_, _val_, mask)  WRITE_WORD_MASK(hal->rtc_base + ((_reg_)<<2), (_val_), (mask))

static int hal_rtc_has_1k_clk(struct hal_rtcpwc_t *hal)
{
    u16 reg = 0 ;
    u8  ubCheck = 22; /// delay 22 * 100 = 2200 us

    do
    {
        reg = RTC_READ(RTCPWC_DIG2PWC_RTC_TESTBUS);
        if (reg & RTCPWC_CLK_1K)
        {
            return 1;
        }
        CamOsUsDelay(100);
        ubCheck--;
    }
    while (ubCheck);
    return 0;
}

bool hal_rtc_iso_ctrl_ex(struct hal_rtcpwc_t *hal)
{
    u16 reg = 0 ;
    u8 ubCheck = ISO_ACK_RETRY_TIME;

    // Input ISO ctrl sequence ,  3'b000(S0) -> 3'b001(S1)  -> 3'b011(S2)  -> 3'b111(S3)  -> 3'b101(S4)  -> 3'b001(S5)  -> 3'b000(S0)
    // Following notes is from MV2
    // The switch of state needs delay, 1ms at least according to designer,
    // but in our test, set to 3ms will still causes incorrect data read.
    // And the sequence should be finished within 1 sec.

    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S0);
    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg ) && (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;

    ubCheck = ISO_ACK_RETRY_TIME;
    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg | ISO_S1);
    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg != RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT)&& (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;


    ubCheck = ISO_ACK_RETRY_TIME;
    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg | ISO_S2);
    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg )&& (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;

    ubCheck = ISO_ACK_RETRY_TIME;
    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg | ISO_S3);
    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg != RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT) && (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;

    ubCheck = ISO_ACK_RETRY_TIME;
    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S4);
    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg )&& (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;

    ubCheck = ISO_ACK_RETRY_TIME;
    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S5);
    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg != RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT )&& (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;

    ubCheck = ISO_ACK_RETRY_TIME;
    reg = READ_WORD(RTCPWC_DIG2RTC_ISO_CTRL);
    RTC_WRITE(RTCPWC_DIG2RTC_ISO_CTRL, reg & ISO_S0);

    reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
    reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;

    while((reg )&& (--ubCheck)) {
        // mdelay(RTC_CHECK_STATUS_DELAY_TIME_MS);
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
        reg = READ_WORD(RTCPWC_RTC2DIG_ISO_CTRL_ACK);
        reg = reg & RTCPWC_RTC2DIG_ISO_CTRL_ACK_BIT;
    }
    if(ubCheck == 0)
        return FALSE;

    ubCheck = 22;
    do
    {
        reg = READ_WORD(RTCPWC_DIG2PWC_RTC_TESTBUS);
        if (reg & RTCPWC_ISO_EN)
        {
            break;
        }
        CamOsUsDelay(100);
        ubCheck--;
    }
    while (ubCheck);

    if(ubCheck == 0)
        return FALSE;

    // [from designer Belon.Chen] wait 2 ms is must since read/write base/counter/SW0/SW1 is valid after iso state complete
    CamOsMsDelay(2);
    return TRUE;
}


static void hal_rtc_iso_ctrl(struct hal_rtcpwc_t *hal)
{
    static int warn_once = 0;
    U8 ubCheck = ISO_ACK_RETRY_TIME;

    if (0 == hal_rtc_has_1k_clk(hal))
    {
        if (!warn_once)
        {
            warn_once = 1;
            RTC_DBG("[%s][%d] RTCPWC fail to enter correct state and possibly caused by no power supplied\n", __FUNCTION__, __LINE__);
        }
        return;
    }
    while (!hal_rtc_iso_ctrl_ex(hal) && (--ubCheck))
    {
        CamOsUsDelay(RTC_CHECK_STATUS_DELAY_TIME_US);
    }
    if(ubCheck == 0)
        hal->iso_fail = 1;
}



//------------------------------------------------------------------------------
//  Function    : ms_RTC_GetSW0
//  Description :
//------------------------------------------------------------------------------
/** @brief This function is used for getting RTC SW0.

This function is used for getting RTC SW0.
@param[out] The value of RTC SW0(magic number).
@return It reports the status of the operation.
*/
// SW0 has only 16 bits
u32 hal_rtc_get_sw0(struct hal_rtcpwc_t *hal)
{
    u16 BaseH = 0, BaseL = 0;
    u32 ulBaseTime = 0;
    u16 reg = 0;
    // I.   read SW0
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW0_RD);
    hal_rtc_iso_ctrl(hal);
    // read base time
    BaseH = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    BaseL = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    RTC_DBG("SW0 BaseH %x \n", BaseH);
    RTC_DBG("SW0 BaseL %x \n", BaseL);
    ulBaseTime = BaseH << 16;
    ulBaseTime |= BaseL;
    //reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW0_RD);
    return ulBaseTime;
}

// SW0 has only 16 bits
void hal_rtc_set_sw0(struct hal_rtcpwc_t *hal, u32 val)
{
    u16 reg = 0;
    //Set sw bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW0_WR);
    // Set sw password
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, ((val>> 0) & 0xFFFF));
    RTC_DBG("Set RTC SetSW0=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    //Trigger ISO
    hal_rtc_iso_ctrl(hal);
    //reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW0_WR);
}

#ifdef CONFIG_RTCPWC_INNER_EHHE
// SW1 has only 16 bits
u32 hal_rtc_get_sw1(struct hal_rtcpwc_t *hal)
{
    u16 reg = 0;
    u16 BaseH = 0;
    u16 BaseL = 0;
    u32 ulBaseTime = 0;
    // I.   read SW1
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW1_RD);
    hal_rtc_iso_ctrl(hal);
    // read base time
    BaseH = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    BaseL = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    ulBaseTime = BaseH << 16;
    ulBaseTime |= BaseL;
    //reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW1_RD);
    return ulBaseTime;
}

// SW1 has only 16 bits
void hal_rtc_set_sw1(struct hal_rtcpwc_t *hal, u32 val)
{
    u16 reg = 0;
    //Set sw bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_SW1_WR);
    // Set sw password
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, ((val>> 0) & 0xFFFF));
    RTC_DBG("Set RTC SetSW1=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    //Trigger ISO
    hal_rtc_iso_ctrl(hal);
    //reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_SW1_WR);
}

u32 hal_rtc_get_base_sw1(struct hal_rtcpwc_t *hal)
{
    u16 reg;
    u16 BaseH = 0;
    u16 BaseL = 0;
    u32 ulBaseTime = 0;

    //reset read bit
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);

    // Set read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_BASE_RD);
    hal_rtc_iso_ctrl(hal);
    // read base time
    BaseH = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
    BaseL = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
    RTC_DBG("BaseH %x \n", BaseH);
    RTC_DBG("BaseL %x \n", BaseL);
    ulBaseTime = BaseH << 16;
    ulBaseTime |= BaseL;
    //reset read bit of base time
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_BASE_RD);

    return ulBaseTime;
}

#endif

//------------------------------------------------------------------------------
//  Function    : ms_RTC_SetBaseTime
//  Description :
//------------------------------------------------------------------------------
/** @brief This function is used for getting RTC BaseTime.

This function is used for getting RTC BaseTime.
@param[out] The value of RTC BaseTime.
@return It reports the status of the operation.
*/
void hal_rtc_set_base_time(struct hal_rtcpwc_t *hal, unsigned long seconds)
{
    u16 reg;

    // Toggle reset
    reg = RTC_READ(RTCPWC_DIG2PWC_OPT);
#ifndef CONFIG_RTCPWC_SW_RST_OFF
    RTC_DBG("%s: RTC SW reset\r\n", __FUNCTION__);
    RTC_WRITE(RTCPWC_DIG2PWC_OPT, reg | RTCPWC_SW_RST);
    CamOsMsDelay(1);
#endif
    RTC_WRITE(RTCPWC_DIG2PWC_OPT, reg);

    //Set Base time bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_BASE_WR_BIT);

    // Set RTC Base Time
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, seconds);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (seconds) >> 16);
    RTC_DBG("Set RTC Base Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    RTC_DBG("Set RTC Base Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_H));

    //Trigger ISO
    hal_rtc_iso_ctrl(hal);

    //Set counter RST bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_CNT_RST_WR);

    //Trigger ISO
    hal_rtc_iso_ctrl(hal);
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_CNT_RST_WR);

    //reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_SET);
    RTC_WRITE(RTCPWC_DIG2RTC_SET, reg & ~RTCPWC_DIG2RTC_SET_BIT);
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_BASE_WR_BIT);
}


//------------------------------------------------------------------------------
//  Function    : ms_RTC_GetBaseTime
//  Description :
//------------------------------------------------------------------------------
/** @brief This function is used for getting RTC BaseTime.

This function is used for getting RTC BaseTime.
@param[out] The value of RTC BaseTime.
@return It reports the status of the operation.
*/
static u32 hal_rtc_get_base_time(struct hal_rtcpwc_t *hal)
{
    u32 ulBaseTime = 0;
    u32 password = 0;
    password = hal_rtc_get_sw0(hal);

#ifdef CONFIG_RTCPWC_INNER_EHHE
    if ((password == RTC_PASSWORD) &&
        ((hal_rtc_get_sw1(hal) & 0xFFFF) == ((ulBaseTime = hal_rtc_get_base_sw1(hal)) & 0xFFFF)))
#else
    if(password == RTC_PASSWORD)
#endif
    {
#ifndef CONFIG_RTCPWC_INNER_EHHE
        u16 reg;
        u16 BaseH = 0, BaseL = 0;

        //reset read bit
        reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
        RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);

        // Set read bit of base time
        reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
        RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_BASE_RD);
        hal_rtc_iso_ctrl(hal);
        // read base time
        BaseH = RTC_READ(RTCPWC_RTC2DIG_RDDATA_H);
        BaseL = RTC_READ(RTCPWC_RTC2DIG_RDDATA_L);
        RTC_DBG("BaseH %x \n", BaseH);
        RTC_DBG("BaseL %x \n", BaseL);
        ulBaseTime = BaseH << 16;
        ulBaseTime |= BaseL;
        //reset read bit of base time
        reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
        RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_BASE_RD);
#endif
    }
    else
    {
        RTC_ERR("Please set rtc timer (hwclock -w) \n");
        hal_rtc_set_base_time(hal, hal->default_base);
        hal_rtc_set_sw0(hal, RTC_PASSWORD);
        ulBaseTime = hal->default_base;
#ifdef CONFIG_RTCPWC_INNER_EHHE
        hal_rtc_set_sw1(hal, hal->default_base);
#endif // #ifdef CONFIG_RTCPWC_INNER_EHHE
    }
    return ulBaseTime;
}


int hal_rtc_read_time(struct hal_rtcpwc_t *hal, u64 *second)
{
    u16 reg = 0;
    u32 run_sec = 0;
    u16 counterH = 0;
    u16 counterL = 0;
    u32 chk_times = 5;
    u64 second_result = 0;

    second_result = hal_rtc_get_base_time(hal);

    RTC_DBG("second_result= 0x%llx\r\n", second_result);

    if(RTC_PASSWORD == hal_rtc_get_sw0(hal))
    {
        // Read RTC Counter
        do
        {
            //Set read bit of RTC counter
            reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
            RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_CNT_RD_BIT);

            //Trigger ISO
            hal_rtc_iso_ctrl(hal);
            chk_times = 5;

            //Latch RTC counter and Check valid bit of RTC counter
            do
            {
                reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD_TRIG);
                RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD_TRIG, reg | RTCPWC_DIG2RTC_CNT_RD_TRIG_BIT);
                //Note : The first to retrieve RTC counter will failed without below delay
                CamOsMsDelay(5);
            }while((RTC_READ(RTCPWC_RTC2DIG_CNT_UPDATING) & RTCPWC_RTC2DIG_CNT_UPDATING_BIT) && (chk_times--));

            if(chk_times == 0)
            {
                RTC_ERR("Check valid bit of RTC counter failed!\n");
                //Reset read bit of RTC counter
                reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
                RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);
                return 0;
            }

            //read RTC counter
            {
                counterH = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_H);
                counterL = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_L);
                run_sec =  counterH << 16;
                run_sec |= counterL;
                RTC_DBG("CounterL = 0x%x\r\n", counterL);
                RTC_DBG("CounterH = 0x%x\r\n", counterH);
            }
            //Reset read bit of RTC counter
            reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
            RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);
        } while(0);
    }
    RTC_DBG("run_sec = 0x%x\r\n", run_sec);
    RTC_DBG("second_result = 0x%llx\r\n", second_result);
    second_result = second_result + run_sec;

    //_RTC_PRINT("Base = 0x%x, counter = 0x%x, ullSeconds = 0x%x\n",m_ulBaseTimeInSeconds,run_sec,ullSeconds);

    if (second_result > 0xFFFFFFFF) {
        second_result = 0xFFFFFFFF;
    }

    *second = second_result;
    return 0;
}

int hal_rtc_set_time(struct hal_rtcpwc_t *hal, u32 seconds)
{
    hal_rtc_set_base_time(hal, seconds);
    hal_rtc_set_sw0(hal, RTC_PASSWORD);
#ifdef CONFIG_RTCPWC_INNER_EHHE
    hal_rtc_set_sw1(hal, seconds);
#endif // #ifdef CONFIG_RTCPWC_INNER_EHHE
    return 0;
}

void hal_rtc_alarm_init(struct hal_rtcpwc_t *hal)
{
    u16 reg;

    if(hal->pwc_io4_valid)
    {
        reg = RTC_READ(RTCPWC_DIG2PWC_PWR_EN_CTRL);
        if (!hal->pwc_io4_value)
        {
            RTC_WRITE(RTCPWC_DIG2PWC_PWR_EN_CTRL, reg & ~RTCPWC_ALARM_ON_EN);
        }
        else
        {
            RTC_WRITE(RTCPWC_DIG2PWC_PWR_EN_CTRL, reg | RTCPWC_ALARM_ON_EN);
        }
    }

    if(hal->pwc_io5_valid)
    {
        reg = RTC_READ(RTCPWC_DIG2PWC_PWR2_EN_CTRL);
        if (!hal->pwc_io5_value)
        {
            RTC_WRITE(RTCPWC_DIG2PWC_PWR2_EN_CTRL, reg & ~RTCPWC_ALARM2_ON_EN);
        }
        else
        {
            RTC_WRITE(RTCPWC_DIG2PWC_PWR2_EN_CTRL, reg | RTCPWC_ALARM2_ON_EN);
        }
    }

    if(hal->pwc_alm_valid)
    {
        reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
        if (!hal->pwc_alm_value)
        {
            RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_ALARM_EN_BIT);
        }
        else
        {
            RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_ALARM_EN_BIT);
        }
    }

    //Trigger ISO
    hal_rtc_iso_ctrl(hal);
}

static unsigned long hal_rtc_get_count(struct hal_rtcpwc_t *hal)
{
    u16 reg = 0;
    u32 run_sec = 0;
    u32 chk_times = 5;
    u16 counterH = 0;
    u16 counterL = 0;

    //Set read bit of RTC counter
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_CNT_RD_BIT);

    //Trigger ISO
    hal_rtc_iso_ctrl(hal);
    chk_times = 5;

    //Latch RTC counter and Check valid bit of RTC counter
    do
    {
       reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD_TRIG);
       RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD_TRIG, reg | RTCPWC_DIG2RTC_CNT_RD_TRIG_BIT);
       //Note : The first to retrieve RTC counter will failed without below delay
       CamOsMsDelay(5);
    }while((RTC_READ(RTCPWC_RTC2DIG_CNT_UPDATING) & RTCPWC_RTC2DIG_CNT_UPDATING_BIT) && (chk_times--));

    if(chk_times == 0)
    {
       RTC_ERR("Check valid bit of RTC counter failed!\n");
       //Reset read bit of RTC counter
       reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
       RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);
       return 0;
    }

    //read RTC counter
    {
       counterH = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_H);
       counterL = RTC_READ(RTCPWC_REG_RTC2DIG_RDDATA_CNT_L);
       run_sec =  counterH << 16;
       run_sec |= counterL;
       RTC_DBG("CounterL = 0x%x\r\n", counterL);
       RTC_DBG("CounterH = 0x%x\r\n", counterH);
    }
    //Reset read bit of RTC counter
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg & ~RTCPWC_DIG2RTC_CNT_RD_BIT);

    return run_sec;
}


static void hal_rtc_set_alarm_time(struct hal_rtcpwc_t *hal, unsigned long seconds)
{
    u16 reg;

    //Clear ALARM Interrupt
    reg = RTC_READ(RTCPWC_DIG2RTC_CNT_RD);
    RTC_WRITE(RTCPWC_DIG2RTC_CNT_RD, reg | RTCPWC_DIG2RTC_INT_CLR_BIT);

    //Set Base time bit
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg | RTCPWC_DIG2RTC_ALARM_WR);

    // Set RTC Alarm Time
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_L, seconds);
    RTC_WRITE(RTCPWC_DIG2RTC_WRDATA_H, (seconds) >> 16);
    RTC_DBG("Set RTC Alarm Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_L));
    RTC_DBG("Set RTC Alarm Time=%x\r\n", RTC_READ(RTCPWC_DIG2RTC_WRDATA_H));

    //Trigger ISO
    hal_rtc_iso_ctrl(hal);

    //Reset control bits
    reg = RTC_READ(RTCPWC_DIG2RTC_BASE_WR);
    RTC_WRITE(RTCPWC_DIG2RTC_BASE_WR, reg & ~RTCPWC_DIG2RTC_ALARM_WR);
}

void hal_rtc_set_alarm(struct hal_rtcpwc_t *hal, unsigned long seconds)
{
    u16 reg;

    //set alarm time
    hal->alarm_time = hal_rtc_get_count(hal)+seconds;

    hal_rtc_set_alarm_time(hal, hal->alarm_time);

    //pull down io4/io5
    reg = RTC_READ(RTCPWC_DIG2PWC_PWR_EN_CTRL);
    RTC_WRITE(RTCPWC_DIG2PWC_PWR_EN_CTRL, reg & ~RTCPWC_PWR_EN);

    reg = RTC_READ(RTCPWC_DIG2PWC_PWR2_EN_CTRL);
    RTC_WRITE(RTCPWC_DIG2PWC_PWR2_EN_CTRL, reg & ~RTCPWC_PWR2_EN);

    //Trigger ISO
    hal_rtc_iso_ctrl(hal);

}

u32 hal_rtc_get_rddata(struct hal_rtcpwc_t *hal)
{
    return ((RTC_READ(RTCPWC_RTC2DIG_RDDATA_H) << 16) | (RTC_READ(RTCPWC_RTC2DIG_RDDATA_L)));
}


