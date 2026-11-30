#include <linux/types.h>
#include <linux/cpe.h>
#include <linux/printk.h>
#include "synopGMAC_Dev.h"
#include "m_internal_Phy.h"
#include "nvt_trim.h"

#define TDATA_OFFSET	1877
#define VALID_OFFSET	1988

enum trim_type {
	TRIMDATA_ETH_RTER_RX,
	TRIMDATA_ETH_RTER_TX,
	TRIMDATA_ETH_TX_ROUT,
	TRIMDATA_ETH_TX_SWING
};

typedef union trim_data {
	struct {
		u8 TRIM1_ETH_RTER_RX:3;
		u8 TRIM1_ETH_RTER_TX:3;
		u8 TRIM1_ETH_PTER_Reserved:2;
		u8 TRIM1_ETH_TX_ROUT:3;
		u8 TRIM1_ETH_TX_SWING:5;
		u8 DONT_CARE_1;

		u8 DONT_CARE_2[5];
		u8 TRIM2_ETH_RTER_RX:3;
		u8 TRIM2_ETH_RTER_TX:3;
		u8 TRIM2_ETH_PTER_Reserved:2;
		u8 TRIM2_ETH_TX_ROUT:3;
		u8 TRIM2_ETH_TX_SWING:5;
		u8 DONT_CARE_3;

		u8 DONT_CARE_4[5];
		u8 TRIM3_ETH_RTER_RX:3;
		u8 TRIM3_ETH_RTER_TX:3;
		u8 TRIM3_ETH_PTER_Reserved:2;
		u8 TRIM3_ETH_TX_ROUT:3;
		u8 TRIM3_ETH_TX_SWING:5;
	} u;
	u8 data[18];
} data_t;

typedef union trim_valid {
	struct {
		u8 DONT_CARE_1:2;
		u8 ETH_RTER_TRIM1_VALID:1;
		u8 DONT_CARE_2:1;
		u8 ETH_TX_ROUT_TRIM1_VALID:1;
		u8 DONT_CARE_3:2;
		u8 ETH_RTER_TRIM2_VALID:1;

		u8 DONT_CARE_4:1;
		u8 ETH_TX_ROUT_TRIM2_VALID:1;
		u8 DONT_CARE_5:2;
		u8 ETH_RTER_TRIM3_VALID:1;
		u8 DONT_CARE_6:1;
		u8 ETH_TX_ROUT_TRIM3_VALID:1;
		u8 DONT_CARE_7:1;

		u8 DONT_CARE_8:7;
		u8 ETH_TX_SWING_TRIM1_VALID:1;

		u8 ETH_TX_SWING_TRIM2_VALID:1;
		u8 ETH_TX_SWING_TRIM3_VALID:1;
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
	case TRIMDATA_ETH_RTER_RX:
		if (valid.u.ETH_RTER_TRIM3_VALID)
			trim = data.u.TRIM3_ETH_RTER_RX;
		else if (valid.u.ETH_RTER_TRIM2_VALID)
			trim = data.u.TRIM2_ETH_RTER_RX;
		else if (valid.u.ETH_RTER_TRIM1_VALID)
			trim = data.u.TRIM1_ETH_RTER_RX;
		else
			trim = -1;
		break;

	case TRIMDATA_ETH_RTER_TX:
		if (valid.u.ETH_RTER_TRIM3_VALID)
			trim = data.u.TRIM3_ETH_RTER_TX;
		else if (valid.u.ETH_RTER_TRIM2_VALID)
			trim = data.u.TRIM2_ETH_RTER_TX;
		else if (valid.u.ETH_RTER_TRIM1_VALID)
			trim = data.u.TRIM1_ETH_RTER_TX;
		else
			trim = -1;
		break;

	case TRIMDATA_ETH_TX_ROUT:
		if (valid.u.ETH_TX_ROUT_TRIM3_VALID)
			trim = data.u.TRIM3_ETH_TX_ROUT;
		else if (valid.u.ETH_TX_ROUT_TRIM2_VALID)
			trim = data.u.TRIM2_ETH_TX_ROUT;
		else if (valid.u.ETH_TX_ROUT_TRIM1_VALID)
			trim = data.u.TRIM1_ETH_TX_ROUT;
		else
			trim = -1;
		break;

	case TRIMDATA_ETH_TX_SWING:
		if (valid.u.ETH_TX_SWING_TRIM3_VALID)
			trim = data.u.TRIM3_ETH_TX_SWING;
		else if (valid.u.ETH_TX_SWING_TRIM2_VALID)
			trim = data.u.TRIM2_ETH_TX_SWING;
		else if (valid.u.ETH_TX_SWING_TRIM1_VALID)
			trim = data.u.TRIM1_ETH_TX_SWING;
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

	trim = read_trimdata(TRIMDATA_ETH_RTER_RX);
	if (trim >= 0) {
		/* [7:5]: RX_TRIM_SEL_RX<2:0> */
		ioremap_AND_value(0xFD130368, ~((u32)0x7  << 5));
		ioremap_OR_value( 0xFD130368,  ((u32)trim << 5));
		pr_crit("[NTKETHMAC]: Trim RTER_RX = 0x%X, 0368[%x]\n", trim, ioremap_read(0xFD130368));
	}

	trim = read_trimdata(TRIMDATA_ETH_RTER_TX);
	if (trim >= 0) {
		/* [4:2]: RX_TRIM_SEL_TX<2:0> */
		ioremap_AND_value(0xFD130368, ~((u32)0x7  << 2));
		ioremap_OR_value( 0xFD130368,  ((u32)trim << 2));
		pr_crit("[NTKETHMAC]: Trim RTER_TX = 0x%X, 0368[%x]\n", trim, ioremap_read(0xFD130368));
	}

	trim = read_trimdata(TRIMDATA_ETH_TX_ROUT);
	if (trim >= 0) {
		/* [5:3]: TX_TRIM_ROUT<2:0> */
		ioremap_AND_value(0xFD130374, ~((u32)0x7  << 3));
		ioremap_OR_value( 0xFD130374,  ((u32)trim << 3));
		pr_crit("[NTKETHMAC]: Trim TX_ROUT = 0x%X, 0374[%x]\n", trim, ioremap_read(0xFD130374));
	}

	trim = read_trimdata(TRIMDATA_ETH_TX_SWING);
	if (trim >= 0) {
#ifdef CONFIG_NVT_ETH_TRIM_SWING_MODIFY
		pr_crit("[NTKETHMAC]: original swing = 0x%X\n", trim);
		pr_crit("[NTKETHMAC]: SWING para 0x%X\n",
			(CONFIG_NVT_ETH_SWING_PARA));

		trim = (trim + (CONFIG_NVT_ETH_SWING_PARA)) & 0x1f;
#endif

		/* [4:0]: TX_TRIM_DAC<4:0> */
		ioremap_AND_value(0xFD130378, ~((u32)0x1f << 0));
		ioremap_OR_value( 0xFD130378,  ((u32)trim << 0));
		pr_crit("[NTKETHMAC]: Trim TX_SWING = 0x%X, 0378[%x]\n", trim, ioremap_read(0xFD130378));
	}
}

