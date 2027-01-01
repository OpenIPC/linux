/*
 * OpenIPC's U-Boot counts boot attempts in a word of RAM and falls into
 * failsafe past bootlimit; the firmware's bootcount-clear clears it once a
 * boot is healthy. Since December 2026 (OpenIPC/u-boot#332) the word is past
 * the DSP and named on the command line as bootcount=. Before that it was at
 * DRAM + 0x1f20000, in the middle of Linux's memory and named nowhere: nobody
 * cleared it, and whatever Linux put there was taken for a count.
 *
 * sysupgrade leaves the bootloader alone, so for those U-Boots keep the page
 * out of the allocator and name it "bootcount" in /proc/iomem, where
 * bootcount-clear looks.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/init.h>
#include <linux/ioport.h>
#include <linux/memblock.h>
#include <linux/string.h>

#include <asm/page.h>
#include <asm/setup.h>

#include <plat/bootcount.h>

/* DRAM starts at 0xc0000000, below PHYS_OFFSET: the PPM is first */
#define BOOTCOUNT_PAGE	0xc1f20000

static struct resource bootcount_res = {
	.name	= "bootcount",
	.start	= BOOTCOUNT_PAGE,
	.end	= BOOTCOUNT_PAGE + PAGE_SIZE - 1,
	.flags	= IORESOURCE_MEM,
};

static int bootcount_kept __initdata;

void __init gk_reserve_bootcount(void)
{
	if (strstr(boot_command_line, "bootcount=0x"))
		return;
	/* mem= ends below it, or something else has it */
	if (!memblock_is_region_memory(BOOTCOUNT_PAGE, PAGE_SIZE) ||
	    memblock_is_region_reserved(BOOTCOUNT_PAGE, PAGE_SIZE))
		return;
	memblock_reserve(BOOTCOUNT_PAGE, PAGE_SIZE);
	bootcount_kept = 1;
}

static int __init gk_name_bootcount(void)
{
	if (bootcount_kept)
		insert_resource(&iomem_resource, &bootcount_res);
	return 0;
}
arch_initcall(gk_name_bootcount);
