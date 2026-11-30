#include "synopGMAC_Dev.h"

int nvt_rgmii_gpio(void)
{
	/**
	 * STBC_GPI_22 ~ STBC_GPI_31 (x10) in function mode
	 * STBC_GPJ_00 ~ STBC_GPJ_03 (x4) in function mode
	 */
	ioremap_AND_value(0xFC040440, ~((u32)0x3ff << 22));
	ioremap_AND_value(0xFC040444, ~((u32)0xf << 0));

	/**
	 * read back for checking
	 * STBC own the GPIO authority, the setting may not work.
	 */

	if ((ioremap_read(0xFC040440) >> 22) & (u32)0x3ff)
		return -1;
	if ((ioremap_read(0xFC040444) >> 0) & (u32)0xf)
		return -1;

	return 0;
}

