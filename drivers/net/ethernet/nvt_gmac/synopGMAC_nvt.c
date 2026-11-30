
#include "synopGMAC_network_interface.h"
#include "synopGMAC_Dev.h"
#include "synopGMAC_nvt.h"
#include "m_internal_Phy.h"
#include "synopGMAC_debug.h"
#include "nvt_rgmii.h"
#include "nvt_mac_phy.h"

void synopGMAC_NVT_hw_rst(struct synop_device *gmacdev, NVT_HW hw)
{
	if (hw == GMAC_RGMII) {
		/**
		 * [30]: r_sel_rgmii_gmac (HW layout select)
		 *	0: original 10/100 gmac
		 *	1: for rgmii gmac
		 */
		ioremap_OR_value(0xfc040dc8, 0x40000000);

		/**
		 * [17]: r_arst_giga_mac
		 *	0: release giga mac peripheral reset (Let giga HW ON)
		 *	1: assert giga mac peripheral reset (default, OFF)
		 * [16]: r_rst_giga_mac
		 *	0: release giga mac reset (Let giga HW ON)
		 *	1: assert giga mac reset (default, OFF)
		 */
		ioremap_OR_value(0xfc040254, 0x00030000);
		ioremap_AND_value(0xfc040254, (u32)(~(0x00030000)));
	} else if (hw == MAC_MII) {
		/**
		 * Release AXI and AHB RESET of MAC
		 * [28]: MAC_RST
		 *	MAC hclk domain Reset
		 * [29]: MAC_AXI_RST
		 *	MAC aclk domain Reset
		 * [30]: MAC_PHY_RST
		 *	MAC PHY Reset
		 */
		ioremap_OR_value(MAC_AXI_CLK_RESET, 0x70000000);
		ioremap_AND_value(MAC_AXI_CLK_RESET, (u32)(~(0x70000000)));
		usleep_range(1 * 1000, 2 * 1000);
	} else {
		mac_err(gmacdev->eth_device, "err HW sel.\n");
	}
}

void synopGMAC_NVT_basic_init(struct synop_device *gmacdev)
{
#ifdef CONFIG_NVT_INTERNAL_PHY
	unsigned long value;
#endif

	/*Set STBC Key.*/
	ioremap_write(MAC_STBC_KEY_ADDR, 0x72682);
	ioremap_write(MAC_STBC_KEY_ADDR, 0x28627);
	ioremap_write(MAC_STBC_KEY_SET_ADDR, 0x1);

	/**
	 * [8]: MAC dedicated h/w switch control register
	 *	0 : Switch MAC dedicated hardware to 8051
	 *	1 : Switch MAC dedicated hardware to ARM
	 */
	ioremap_OR_value(MAC_STBC_CTRL_SWITCH_ADDR, 0x00000100);

	/**
	 * [2]: MAC_HCLK_SEL
	 *	0: MAC ahb clock from OSC
	 *	1: MAC ahb clock from AHB clock
	 * [3]: MAC_ACLK_SEL
	 *	0: MAC axi clock from OSC
	 *	1: MAC axi clock from AHB clock
	 */
	ioremap_OR_value(MAC_CLK_SRC_SWITCH_ADDR, 0x0000000C);

#ifndef CONFIG_NVT_INTERNAL_PHY
	synopGMAC_NVT_hw_rst(gmacdev, GMAC_RGMII);

	/**
	 * [To-Do]
	 * rgmii_io_ref_clk_en
	 * rgmii_io_ADLL_toggle
	 * rgmii_io_TXC_delay_path_sel
	 * rgmii_io_RXC_delay_path_sel
	 */
#else
	synopGMAC_NVT_hw_rst(gmacdev, MAC_MII);

	/*MII pad-in*/
	value = readl(gmacdev->RxPadinReg); /*0xfc040bf0*/
	/**
	 * [29]: MAC TXCLK enable
	 *	0: disable
	 *	1: enable
	 * [30]: MAC RXCLK enable
	 *	0: disable
	 *	1: enable
	 */
	value |= 0x60000000;
	//value |= 0x62000000;
	writel(value, gmacdev->RxPadinReg);

	/* Set spread spectrum */
	ioremap_write(0xFD0200BC, 0x00000001);
	ioremap_write(0xFD6702A4, 0x0000004A);
	ioremap_write(0xFD6702B4, 0x00000096);
	ioremap_write(0xFD6702B8, 0x00000009);
#endif
}

int synopGMAC_NVT_board_init(struct synop_device *gmacdev)
{
#ifndef CONFIG_NVT_INTERNAL_PHY
	/*GPIO is necessary*/
	return nvt_rgmii_gpio();
#else
	return 0;
#endif
}

void synopGMAC_NVT_mac_init(struct synop_device *gmacdev)
{
	unsigned int value;

	synopGMACWriteReg((unsigned long *)gmacdev->DmaBase,
					DmaBusMode, DmaResetOn);

#ifndef CONFIG_NVT_INTERNAL_PHY
	synopGMAC_NVT_sel_mode(gmacdev, GMAC_RGMII);
#else
	synopGMAC_NVT_sel_mode(gmacdev, MAC_MII);
#endif

	value = synopGMACReadReg((unsigned long *)gmacdev->DmaBase,
						DmaBusMode);

	if (value & (0x1 << 0))
		mac_err(gmacdev->eth_device, "Wait mac reset to complete\n");
}

int synopGMAC_NVT_hw_init(struct synop_device *gmacdev)
{
	synopGMAC_NVT_basic_init(gmacdev);

	if (synopGMAC_NVT_board_init(gmacdev))
		return -1;

	synopGMAC_NVT_mac_init(gmacdev);

	return 0;
}

void synopGMAC_NVT_sel_mode(struct synop_device *gmacdev, NVT_HW hw)
{
	unsigned long value;

	/**
	 * [31:29]: Select RMII/MII mode
	 *	000: for MII
	 *	010: for Realtek MII (FPGA only)
	 *	100: for Realtek RMII
	 *	001: for GMAC RGMII
	 * [28]: for Internal RMII
	 *	0: Others (kernel is always here)
	 *	1: for Internal RMII (187/185, not support in kernel)
	 */

	value = readl(gmacdev->MacBase); /*0xFD160000*/
	value &= ~(0xE0000000);
	writel(value, gmacdev->MacBase);

	value = readl(gmacdev->MacBase); /*0xFD160000*/
	if (hw == GMAC_RGMII)
		value |= (0x1 << 29);
	else if (hw == MAC_MII)
		value |= (0x0 << 29);
	else if (hw == MAC_RMII)
		value |= (0x4 << 29);
	else
		mac_err(gmacdev->eth_device, "sel mode fail.\n");
}


#ifdef CONFIG_DEBUG_FS
#include <linux/debugfs.h>

static int
nvt_dbg_regdump_get(void *data, u64 *val)
{
	struct synop_device *gmacdev = data;

	nvt_gmac_dump(gmacdev);
	nvt_dump_phy(gmacdev);
	*val = 0x0;
	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(nvt_dbg_regdump_fops,
	nvt_dbg_regdump_get, NULL, "%lld\n");

/* create debugfs node! */
void
ndp_mac_add_debugfs(struct synop_device *gmacdev)
{
	struct dentry *root;

	root = debugfs_create_dir("nvt_gmac", NULL);
	if (IS_ERR(root))
		/* Don't complain -- debugfs just isn't enabled */
		return;
	if (!root)
		/* Complain -- debugfs is enabled, but it failed to
		 * create the directory.
		 */
		goto err_root;

	gmacdev->debugfs_root = root;

	if (!debugfs_create_file("regdump", 0666, root, gmacdev,
		&nvt_dbg_regdump_fops))
		goto err_node;

	return;

err_node:
	debugfs_remove_recursive(root);
	gmacdev->debugfs_root = NULL;
err_root:
	mac_warn(gmacdev->eth_device, "failed to init debugfs\n");
}

void
ndp_mac_remove_debugfs(struct synop_device *gmacdev)
{
	debugfs_remove_recursive(gmacdev->debugfs_root);
}
#endif


