/*
 *  Author: Rich Lee	
 *  Created: Aug 28, 2018
 *  Copyright:	Novatek Inc.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/sysctl.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of_device.h>
#include <nvt_stbc_rtc_drv.h>

static struct nvt_stbc_rtc_hwplat stbc_rtc_hwplat;

static void nvt_soc_stbc_rtc_unlock_reg(void)
{
	if (!(readl(stbc_rtc_hwplat.stbc_keypass) & STBC_KEY_PASS_EN)) {
		writel(STBC_PATT_START, stbc_rtc_hwplat.stbc_pattern);
		writel(STBC_PATT_END, stbc_rtc_hwplat.stbc_pattern);
		writel(STBC_KEY_PASS_EN, stbc_rtc_hwplat.stbc_keypass);
	}
}

u32 nvt_stbc_drv_get_time(void)
{
	u32 reg_val;
	u32 ret_total_sec;

	reg_val = readl(stbc_rtc_hwplat.stbc_rtc_base_reg);

	ret_total_sec =
	((readl(stbc_rtc_hwplat.stbc_rtc_sec_reg) >> STBC_RTC_SEC_SFT) &
	 STBC_RTC_SEC_MSK);

	ret_total_sec += (((
	readl(stbc_rtc_hwplat.stbc_rtc_sec_reg) >> STBC_RTC_MIN_SFT)
	& STBC_RTC_MIN_MSK) * 60);

	ret_total_sec += (((
	readl(stbc_rtc_hwplat.stbc_rtc_sec_reg) >> STBC_RTC_HOUR_SFT)
	& STBC_RTC_HOUR_MSK) * 3600);

	ret_total_sec += readl(stbc_rtc_hwplat.stbc_rtc_day_reg) * 86400;

	ret_total_sec += reg_val;

	return ret_total_sec;
}

u32 nvt_stbc_drv_get_rtc_base_reg(void)
{
	return readl(stbc_rtc_hwplat.stbc_rtc_base_reg);
}

void nvt_stbc_drv_set_time(u32 total_sec)
{
	writel((readl(stbc_rtc_hwplat.stbc_rtc_switch_reg) |
	(1 << STBC_RTC_SWITCH_ARM_SFT)), stbc_rtc_hwplat.stbc_rtc_switch_reg);

	writel(total_sec, stbc_rtc_hwplat.stbc_rtc_base_reg);

	writel(0, stbc_rtc_hwplat.stbc_rtc_ctl_reg);

	writel((readl(stbc_rtc_hwplat.stbc_rtc_ctl_reg) | STBC_RTC_RESET)
		, stbc_rtc_hwplat.stbc_rtc_ctl_reg);
}

void nvt_stbc_rtc_remove(void)
{
	iounmap(stbc_rtc_hwplat.stbc_rtc_vbase);
}

int __init nvt_stbc_rtc_init(void)
{
	stbc_rtc_hwplat.stbc_rtc_vbase = ioremap_nocache(REG_STBC_BASE, 0x288);
	stbc_rtc_hwplat.stbc_rtc_base_reg = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_RTC_TM_BASE;
	stbc_rtc_hwplat.stbc_rtc_sec_reg = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_RTC_SEC_CNT;
	stbc_rtc_hwplat.stbc_rtc_day_reg = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_RTC_DAT_CNT;
	stbc_rtc_hwplat.stbc_rtc_ctl_reg = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_RTC_CTRL;
	stbc_rtc_hwplat.stbc_rtc_switch_reg = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_RTC_SWITCH;
	stbc_rtc_hwplat.stbc_pattern = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_KEYPASS1;
	stbc_rtc_hwplat.stbc_keypass = stbc_rtc_hwplat.stbc_rtc_vbase + STBCREG_KEYPASS2;

	nvt_soc_stbc_rtc_unlock_reg();
	return 0;
}

module_init(nvt_stbc_rtc_init);
module_exit(nvt_stbc_rtc_remove);
