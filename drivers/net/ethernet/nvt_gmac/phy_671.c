#include <linux/delay.h>
#include "nvt_phy.h"
#include <soc/nvt/nvt_soc.h>

void nvt_phy_reset(struct synop_device *gmacdev)
{
	/* Global Reset Digital Phy (EQ reset included). */
	ioremap_OR_value(0xFD130000, 0x1 << 1);

	/* Config 671 is compatible with Chip 671 and Chip 673 */
	if (get_soc_id() == NVT72671_CHIPID) {
		/**
		 * Power sequence of 671/185D/675
		 *
		 * EN_BGR	0xFD1300F8[7] = 1
		 *	delay 20us
		 * EN_PLL_LDO	0xFD1300C8[0] = 0
		 *	delay 200us
		 * EN_PLL	0xFD1300C8[1] = 0
		 *	delay 250us
		 * EN_TX_DAC	0xFD1302E8[0] = 0
		 * EN_TX_LD	N.A. (Gearing EN_TX_DAC)
		 * EN_RX	0xFD1300CC[0] = 0
		 * EN_ADC	0xFD1300DC[0] = 1, 0xFD13009C[0] = 0
		 */
		ioremap_OR_value(0xFD1300F8,  (0x1 << 7));
		usleep_range(20, 21);
		ioremap_AND_value(0xFD1300C8, ~(0x1 << 0));
		usleep_range(200, 201);
		ioremap_AND_value(0xFD1300C8, ~(0x1 << 1));
		usleep_range(250, 251);
		ioremap_AND_value(0xFD1302E8, ~(0x1 << 0));
		ioremap_AND_value(0xFD1300CC, ~(0x1 << 0));
		ioremap_OR_value(0xFD1300DC,  (0x1 << 0));
		ioremap_AND_value(0xFD13009C, ~(0x1 << 0));

		/**
		 * Best setting
		 *	TX_DAC_RFR<2:0>  default 3'b000
		 *	FD130374[2:0] = 3'b111
		 *	TX_DAC_RFF<2:0>  default 3'b000
		 *	FD13037C[2:0] = 3'b010
		 *
		 * Farendloopback cdc option
		 * 	FD130074 = 0x80
		 */
		ioremap_OR_value(0xFD130374, (0x7 << 0));
		ioremap_OR_value(0xFD13037C, (0x2 << 0));
		ioremap_write(0xFD130074, 0x80);
	} else if (get_soc_id() == NVT72673_CHIPID) {
		/**
		 * EN_BGR	FD1300F8[7] = 1
		 * EN_RX	FD1300CC[0] = 0
		 * EN_ADC	FD1300DC[0] = 1, FD13009C[0] = 0
		 *	delay 0.8us
		 * EN_PLL_LDO	FD1300C8[0] = 0
		 *	delay 200us
		 * EN_PLL	FD1300C8[1] = 0
		 *	delay 200us
		 * EN_TX_DAC	FD1302E8[0] = 0
		 * EN_TX_LD	FD130390[4] = 0
		 *
		 * To fix 673 Eth TX current leakage,
		   modify Eth power-on sequence.
		 * EN_TX_DAC & EN_TX_LD move backward
		 */
		ioremap_OR_value(0xFD1300F8,  (0x1 << 7));
		ioremap_AND_value(0xFD1300CC, ~(0x1 << 0));
		ioremap_OR_value(0xFD1300DC,  (0x1 << 0));
		ioremap_AND_value(0xFD13009C, ~(0x1 << 0));
		usleep_range(1, 2);
		ioremap_AND_value(0xFD1300C8, ~(0x1 << 0));
		usleep_range(200, 201);
		ioremap_AND_value(0xFD1300C8, ~(0x1 << 1));
		usleep_range(200, 201);
		ioremap_AND_value(0xFD1302E8, ~(0x1 << 0));
		ioremap_AND_value(0xFD130390, ~(0x1 << 4));

		/**
		 * Best setting:
		 *	ADC_VLDO<2:0> = 3'b011, FD1302F8[2:0]
		 *	TST_PLL_CLK_EN = 1, FD130354[7]
		 *	TST_PLL_CLK_SEL<1:0>=11, FD130358[5:4]
		 */
		ioremap_AND_value(0xFD1302F8, ~(0x7 << 0));
		ioremap_OR_value(0xFD1302F8,  (0x3 << 0));
		ioremap_OR_value(0xFD130354,  (0x1 << 7));
		ioremap_OR_value(0xFD130358,  (0x3 << 4));
	} else {
		pr_crit("[NTKETHMAC] This chip is not supported\n");
	}

	/**
	 * Best setting for 10M TX
	 *	Turn TX output waveform and
	 *	add the margin of 10Base-T MAU mask
	 */
	/* table 1 */
	ioremap_write(0xfd130304, 0x25);
	ioremap_write(0xfd130300, 0xc0);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x2f);
	ioremap_write(0xfd130300, 0xc1);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x37);
	ioremap_write(0xfd130300, 0xc2);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x3d);
	ioremap_write(0xfd130300, 0xc3);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xc4);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xc5);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x3d);
	ioremap_write(0xfd130300, 0xc6);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x37);
	ioremap_write(0xfd130300, 0xc7);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x2f);
	ioremap_write(0xfd130300, 0xc8);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x25);
	ioremap_write(0xfd130300, 0xc9);
	ioremap_write(0xfd130300, 0x00);
	/* table 2 */
	ioremap_write(0xfd130304, 0x1b);
	ioremap_write(0xfd130300, 0xca);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x11);
	ioremap_write(0xfd130300, 0xcb);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x09);
	ioremap_write(0xfd130300, 0xcc);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x03);
	ioremap_write(0xfd130300, 0xcd);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x00);
	ioremap_write(0xfd130300, 0xce);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x00);
	ioremap_write(0xfd130300, 0xcf);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x03);
	ioremap_write(0xfd130300, 0xd0);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x09);
	ioremap_write(0xfd130300, 0xd1);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x11);
	ioremap_write(0xfd130300, 0xd2);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x1b);
	ioremap_write(0xfd130300, 0xd3);
	ioremap_write(0xfd130300, 0x00);
	/* table 3 */
	ioremap_write(0xfd130304, 0x25);
	ioremap_write(0xfd130300, 0xd4);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x2f);
	ioremap_write(0xfd130300, 0xd5);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x37);
	ioremap_write(0xfd130300, 0xd6);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x3d);
	ioremap_write(0xfd130300, 0xd7);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xd8);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xd9);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xda);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xdb);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x30);
	ioremap_write(0xfd130300, 0xdc);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x1b);
	ioremap_write(0xfd130300, 0xdd);
	ioremap_write(0xfd130300, 0x00);
	/* table 4 */
	ioremap_write(0xfd130304, 0x1b);
	ioremap_write(0xfd130300, 0xde);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x11);
	ioremap_write(0xfd130300, 0xdf);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x09);
	ioremap_write(0xfd130300, 0xe0);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x03);
	ioremap_write(0xfd130300, 0xe1);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x00);
	ioremap_write(0xfd130300, 0xe2);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x00);
	ioremap_write(0xfd130300, 0xe3);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x00);
	ioremap_write(0xfd130300, 0xe4);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x00);
	ioremap_write(0xfd130300, 0xe5);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x10);
	ioremap_write(0xfd130300, 0xe6);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x25);
	ioremap_write(0xfd130300, 0xe7);
	ioremap_write(0xfd130300, 0x00);
	/* table 5 */
	ioremap_write(0xfd130304, 0x25);
	ioremap_write(0xfd130300, 0xe8);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xe9);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xea);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xeb);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xec);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x40);
	ioremap_write(0xfd130300, 0xed);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x3d);
	ioremap_write(0xfd130300, 0xee);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x37);
	ioremap_write(0xfd130300, 0xef);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x2f);
	ioremap_write(0xfd130300, 0xf0);
	ioremap_write(0xfd130300, 0x00);
	ioremap_write(0xfd130304, 0x25);
	ioremap_write(0xfd130300, 0xf1);
	ioremap_write(0xfd130300, 0x00);

	/*Global Reset Digital Phy (EQ reset included).*/
	usleep_range(1000, 1001);	/*make checkpatch happy*/
	ioremap_write(0xFD130000, 0x0);
}

#ifdef CONFIG_NVT_ETH_PHY_POWER_DOWN
void nvt_phy_power_down(void)
{
	/**
	 *		SW enable	 SW value
	 *
	 * EN_ADC	FD1300DC[0] = 1, FD13009C[0] = 1
	 * EN_RX	FD1300CC[0] = 1, FD13008C[0] = 1
	 * EN_TX_DAC	FD1302E8[0] = 1, FD1302E0[4] = 1
	 * EN_PLL_LDO	FD1300C8[0] = 1, FD130088[0] = 0
	 * EN_PLL	FD1300C8[1] = 1, FD130088[1] = 0
	 * EN_BGR	FD1300F8[7] = 0	(Don't touch, EMMC ADLL too)
	 */
	ioremap_OR_value(0xFD1300DC,  (0x1 << 0));	/* EN_ADC*/
	ioremap_OR_value(0xFD13009C,  (0x1 << 0));
	ioremap_OR_value(0xFD1300CC,  (0x1 << 0));	/*EN_RX*/
	ioremap_OR_value(0xFD13008C,  (0x1 << 0));
	ioremap_OR_value(0xFD1302E8,  (0x1 << 0));	/*EN_TX_DAC*/
	ioremap_OR_value(0xFD1302E0,  (0x1 << 4));
	ioremap_OR_value(0xFD1300C8,  (0x1 << 0));	/*EN_PLL_LDO*/
	ioremap_AND_value(0xFD130088, ~(0x1 << 0));
	ioremap_OR_value(0xFD1300C8,  (0x1 << 1));	/*EN_PLL*/
	ioremap_AND_value(0xFD130088, ~(0x1 << 1));
}
#endif

