/*
 *  arch/arm/include/asm/mach-nvt72668/nvt72668_stbc.h
 *
 *  Author:	Z Y Chai
 *  Created:	Oct 10, 2013
 *  Copyright:	Novatek Inc.
 *
 */

#ifndef __NVT72668_STBC_H__
#define __NVT72668_STBC_H__

#include <linux/rtc.h>
#include "nvt_stbc_regs.h"

struct nvt_stbc_alarm {
	u8 u8Sec;
	u8 u8Min;
	u8 u8Hour;
	u16 u16Day;
};

void nvt_soc_stbc_enable_wdog(unsigned short sec);
void nvt_soc_stbc_kick_wdog(void);
int nvt_soc_stbc_get_time(struct rtc_time *tm);
int nvt_soc_stbc_set_time(struct rtc_time *tm);
void nvt_soc_stbc_enable_wdog(unsigned short sec);
void nvt_soc_stbc_kick_wdog(void);
int nvt_soc_stbc_set_alarm(struct nvt_stbc_alarm *palarm);
int nvt_soc_stbc_get_alarm(struct rtc_time *tm);

u8 nvt_stbc_read_reg(unsigned short reg);
int nvt_stbc_write_reg(u8 reg_val, unsigned short reg);
int nvt_stbc_stay_in_sram(void);
void nvt_stbc_reset(void);
void nvt_stbc_power_off(void);
void nvt_stbc_exit_idle(void);

#endif
