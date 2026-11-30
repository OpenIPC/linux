/*
 *  Author: Rich Lee	
 *  Created: Aug 28, 2018
 *  Copyright:	Novatek Inc.
 */

#ifndef __NVT_STBC_RTC_H__
#define __NVT_STBC_RTC_H__

#include "nvt_stbc_regs.h"
#include "nvt_stbc.h"

#define STBC_RTC_RESET				(1 << 0)
#define STBC_RTC_SEC_MSK			0x3F
#define STBC_RTC_SEC_SFT			0
#define STBC_RTC_MIN_MSK			0x3F
#define STBC_RTC_MIN_SFT			8
#define STBC_RTC_HOUR_MSK			0x1F
#define STBC_RTC_HOUR_SFT			16
#define STBC_RTC_DAY_MSK 			0xFF
#define STBC_RTC_DAY_SFT 			0
#define STBC_RTC_SWITCH_ARM_SFT 7

struct nvt_stbc_rtc_hwplat {
	void __iomem *stbc_rtc_vbase;
	void __iomem *stbc_rtc_base_reg;
	void __iomem *stbc_rtc_sec_reg;
	void __iomem *stbc_rtc_day_reg;
	void __iomem *stbc_rtc_ctl_reg;
	void __iomem *stbc_rtc_switch_reg;
	void __iomem *stbc_pattern;
	void __iomem *stbc_keypass;
};

u32 nvt_stbc_drv_get_time(void);
void nvt_stbc_drv_set_time(u32 total_sec);
u32 nvt_stbc_drv_get_rtc_base_reg(void);

#endif
