#include <linux/types.h>
#include <linux/cpe.h>
#include <linux/printk.h>
#include <linux/delay.h>
#include "synopGMAC_Dev.h"
#include "m_internal_Phy.h"
#include "nvt_trim.h"

#define TDATA_OFFSET	1877
#define VALID_OFFSET	1988

enum trim_type {
	TRIMDATA_ETH_RESISTANCE,
	TRIMDATA_ETH_CURRENT,
};

typedef union trim_data {
	struct {
		u8 TRIM1_ETH_CURRENT:6;
		u8 TRIM1_ETH_CURRENT_Reserved:2;
		u8 TRIM1_ETH_RESISTANCE;
		u8 DONT_CARE_1;

		u8 DONT_CARE_2[5];
		u8 TRIM2_ETH_CURRENT:6;
		u8 TRIM2_ETH_CURRENT_Reserved:2;
		u8 TRIM2_ETH_RESISTANCE;
		u8 DONT_CARE_3;

		u8 DONT_CARE_4[5];
		u8 TRIM3_ETH_CURRENT:6;
		u8 TRIM3_ETH_CURRENT_Reserved:2;
		u8 TRIM3_ETH_RESISTANCE;
	} u;
	u8 data[18];
} data_t;

typedef union trim_valid {
	struct {
		u8 DONT_CARE_1:4;
		u8 ETH_CURRENT_TRIM1_VALID:1;
		u8 DONT_CARE_2:3;

		u8 DONT_CARE_3:1;
		u8 ETH_CURRENT_TRIM2_VALID:1;
		u8 DONT_CARE_4:4;
		u8 ETH_CURRENT_TRIM3_VALID:1;
		u8 DONT_CARE_5:1;

		u8 DONT_CARE_6:7;
		u8 ETH_RESISTANCE_TRIM1_VALID:1;

		u8 ETH_RESISTANCE_TRIM2_VALID:1;
		u8 ETH_RESISTANCE_TRIM3_VALID:1;
	} u;
	u8 data[4];
} valid_t;

#ifdef CONFIG_NVT_CPE_DRV
static int read_trimdata(enum trim_type type)
{
	int trim;
	data_t  data;
	valid_t valid;

	if (NTCPE_Read_OTP(TDATA_OFFSET, sizeof(data),  &data)  < 0)
		return -1;
	if (NTCPE_Read_OTP(VALID_OFFSET, sizeof(valid), &valid) < 0)
		return -1;

	switch (type) {
	case TRIMDATA_ETH_RESISTANCE:
		if (valid.u.ETH_RESISTANCE_TRIM3_VALID)
			trim = data.u.TRIM3_ETH_RESISTANCE;
		else if (valid.u.ETH_RESISTANCE_TRIM2_VALID)
			trim = data.u.TRIM2_ETH_RESISTANCE;
		else if (valid.u.ETH_RESISTANCE_TRIM1_VALID)
			trim = data.u.TRIM1_ETH_RESISTANCE;
		else
			trim = -1;
		break;

	case TRIMDATA_ETH_CURRENT:
		if (valid.u.ETH_CURRENT_TRIM3_VALID)
			trim = data.u.TRIM3_ETH_CURRENT;
		else if (valid.u.ETH_CURRENT_TRIM2_VALID)
			trim = data.u.TRIM2_ETH_CURRENT;
		else if (valid.u.ETH_CURRENT_TRIM1_VALID)
			trim = data.u.TRIM1_ETH_CURRENT;
		else
			trim = -1;
		break;

	default:
		return -1;
	}

	return trim;
}
#else
static int read_trimdata(enum trim_type type)
{
	return -1;
}
#endif

void nvt_trim(void)
{
	int trim;

	trim = read_trimdata(TRIMDATA_ETH_RESISTANCE);
	if (trim >= 0) {
		ioremap_write(0xFD1302C0, 0x4);		/* Calibration manual mode */

		ioremap_write(0xFD1302CC, (u32)trim);
		ioremap_write(0xFD1302D0, (u32)trim >> 1);
		pr_crit("[NTKETHMAC]: Trim resistance - 02CC[%x] - 02D0[%x]\n",
			ioremap_read(0xFD1302CC),
			ioremap_read(0xFD1302D0));
	} else {
		int i;

		ioremap_write(0xFD1302C0, 0x0);		/* Disable calibration manual mode */

		/* re-cal process */
		ioremap_write(0xFD1302E4, 0x1);
		for (i = 0; i < 10; i++) {
			udelay(3);
			if (ioremap_read(0xFD1302E4) != 0x0) {
				/* fails, try again */
				ioremap_write(0xFD1302E4, 0x0);
				ioremap_write(0xFD1302E4, 0x1);
				pr_crit("[NTKETHMAC]: Re-Cal = %d\n", i);
			} else {
				break;
			}
		}
		usleep_range(1 * 1000, 2 * 1000);
		pr_crit("[NTKETHMAC]: Re-Cal 02CC[%x] - 02D0[%x]\n",
			ioremap_read(0xFD1302CC),
			ioremap_read(0xFD1302D0));
	}

	/* Trimming Tx swing. */
	trim = read_trimdata(TRIMDATA_ETH_CURRENT);
	if (trim >= 0) {
		ioremap_write(0xFD1302D4, (u32)trim);
		pr_crit("[NTKETHMAC]: Trim current = 0x%X\n",
			ioremap_read(0xFD1302D4));
	}
}

