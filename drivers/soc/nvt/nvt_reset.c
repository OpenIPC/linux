/*
 *  driver/soc/nvt/nvt_reset.c
 *
 *  Author:	Alvin lin
 *  Created:	Dec 20, 2012
 *  Copyright:	Novatek Inc.
 *
 */

#include <linux/io.h>
#include <linux/reboot.h>
#include <nvt_stbc_regs.h>
#include <nvt_stbc.h>

void nvt_machine_restart(enum reboot_mode mode, const char *cmd)
{
	pr_info("Kernel restart stbc!\n");
	nvt_stbc_reset();
}

void nvt_machine_power_off(void)
{
	pr_info("Kernel power off stbc!\n");
	nvt_stbc_power_off();
}
