/**
    NVT reset function
    This file will setup reset function interface
    @file       nvt-reset.c
    @ingroup
    @note
    Copyright   Novatek Microelectronics Corp. 2016.  All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/
#include <linux/pm.h>
#include <linux/reboot.h>
#include <linux/delay.h>

#include <asm/io.h>
#include <asm/system_misc.h>

#include <linux/soc/nvt/nvt-io.h>
#include <plat/hardware.h>
#include <plat/rtc_int.h>

#define WDT_CG_EN_OFS     0x7C
#define WDT_CG_RESET_OFS  0x9C
#define WDT_CG_BIT        4
#define WDT_RST_BIT       12
#define WDT_MAN_OFS       0xC
#define REG_REMAP_SIZE	  256
static void __iomem *CG_BASE;
static void __iomem *WDT_BASE;
static void (*nvt_fw_restart)(enum reboot_mode mode, const char *cmd);

static void nvt_map_wdt(void)
{
	if (CG_BASE == NULL) {
		CG_BASE = ioremap(NVT_CG_BASE_PHYS, REG_REMAP_SIZE);
		if (CG_BASE == NULL)
			printk("%s: remap CG base 0x%lx fail\r\n", __func__, (unsigned long)NVT_CG_BASE_PHYS);
	}
	if (WDT_BASE == NULL) {
		WDT_BASE = ioremap(NVT_WDT_BASE_PHYS, REG_REMAP_SIZE);
		if (WDT_BASE == NULL)
			printk("%s: remap WDT base 0x%lx fail\r\n", __func__, (unsigned long)NVT_WDT_BASE_PHYS);
	}
}

static void nvt_trigger_wdt_external(void)
{
	uint32_t reg;

	if (CG_BASE == NULL || WDT_BASE == NULL)
		return;

	reg = nvt_readl(CG_BASE + WDT_CG_RESET_OFS);
	reg &= ~(0x1 << WDT_RST_BIT);
	nvt_writel(reg, CG_BASE + WDT_CG_RESET_OFS);

	udelay(50);

	reg = nvt_readl(CG_BASE + WDT_CG_RESET_OFS);
	reg |= (0x1 << WDT_RST_BIT);
	nvt_writel(reg, CG_BASE + WDT_CG_RESET_OFS);

	reg = nvt_readl(CG_BASE + WDT_CG_EN_OFS);
	reg |= (0x1 << WDT_CG_BIT);
	nvt_writel(reg, CG_BASE + WDT_CG_EN_OFS);

	nvt_writel(0x5a960112, WDT_BASE);

	udelay(80);

	nvt_writel(0x5a960113, WDT_BASE);

	nvt_writel(0x1, WDT_BASE + WDT_MAN_OFS);
}

static int nvt_notify_reboot(struct notifier_block *nb, unsigned long action, void *data)
{
	if (action == SYS_RESTART) {
		pr_info("restarting.....\n");
		nvt_map_wdt();
		nvt_trigger_wdt_external();
	}

	return NOTIFY_DONE;
}

static void nvt_power_off_prepare(void)
{
#ifdef CONFIG_RTC_DRV_NA51055
	nvt_rtc_power_control(0);
#endif
}

static struct notifier_block nvt_reboot_notifier = {
	.notifier_call  = nvt_notify_reboot,
	.next       = NULL,
	.priority   = INT_MAX,
};

static void nvt_power_off_done(void)
{
	pr_info(" Power off \n");
}

/* It will be executed when restart done */
void nvt_ivot_restart(enum reboot_mode mode, const char *cmd)
{
	if (nvt_fw_restart)
		nvt_fw_restart(mode, cmd);

	pr_info("done\n");
	/* Waiting for core0 rtc flow ready */
	mdelay(5000);

	nvt_trigger_wdt_external();
}

static int __init nvt_poweroff_setup(void)
{
	pr_info("*** %s \n", __func__);

	nvt_map_wdt();

	if (arm_pm_restart != nvt_ivot_restart)
		nvt_fw_restart = arm_pm_restart;
	arm_pm_restart = nvt_ivot_restart;
	pm_power_off = nvt_power_off_done;
        pm_power_off_prepare = nvt_power_off_prepare;
	register_reboot_notifier(&nvt_reboot_notifier);

	return 0;
}

arch_initcall(nvt_poweroff_setup);
