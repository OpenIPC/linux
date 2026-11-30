/* =========================================================================
 * The Synopsys DWC ETHER QOS Software Driver and documentation (hereinafter
 * "Software") is an unsupported proprietary work of Synopsys, Inc. unless
 * otherwise expressly agreed to in writing between Synopsys and you.
 *
 * The Software IS NOT an item of Licensed Software or Licensed Product under
 * any End User Software License Agreement or Agreement for Licensed Product
 * with Synopsys or any supplement thereto.  Permission is hereby granted,
 * free of charge, to any person obtaining a copy of this software annotated
 * with this license and the Software, to deal in the Software without
 * restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software,
 * and to permit persons to whom the Software is furnished to do so, subject
 * to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THIS SOFTWARE IS BEING DISTRIBUTED BY SYNOPSYS SOLELY ON AN "AS IS" BASIS
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE HEREBY DISCLAIMED. IN NO EVENT SHALL SYNOPSYS BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 * ========================================================================= */

/*!@file: dwc_eth_qos.c
 * @brief: Driver functions.
 */
#include "DWC_ETH_QOS_yheader.h"
//#include <plat/nvt-sramctl.h>

#ifdef CONFIG_OF
#include <linux/of_device.h>
#endif

#ifdef CONFIG_PM
static INT DWC_ETH_QOS_resume(struct platform_device *pdev);
static INT DWC_ETH_QOS_suspend(struct platform_device *pdev, pm_message_t state);
#endif

#define DRV_VERSION		"1.00.030"
static UCHAR dev_addr[6] = {0, 0x55, 0x7b, 0xb5, 0x7d, 0xf7};

//void __iomem *ETH_QOS_REG_BASE;
//static UINT ETH_QOS_INDEX;	// index to MAC (0: MAC0, 1: MAC1);

void DWC_ETH_QOS_init_all_fptrs(struct DWC_ETH_QOS_prv_data *pdata)
{
	DWC_ETH_QOS_init_function_ptrs_dev(&pdata->hw_if);
	DWC_ETH_QOS_init_function_ptrs_desc(&pdata->desc_if);
}

struct NVT_PLAT_INFO {
	UINT	base_pa;		// base physical address
	char	*rmii_refclk_i_name;	// name of rmii_refclk_i
	char	*rxclk_i_name;
	char	*txclk_i_name;
	char	*ext_phy_clk_name;

	UINT	pinmux_rgmii;
	UINT	pinmux_rmii;
	UINT	pinmux_emb;

	UINT	gpio_reset;

	UINT	pad_phy_clk;		// 25MHz clock for phy osc 
	UINT	pad_txclk;		// TXCLK (RGMII)
	UINT	pad_txctl;		// TXCTL (RGMII) / TXEN (RMII)
	UINT	pad_rmii_refclk;	// REFCLK (RMII) 
	UINT	pad_tx_d0;		// TXD[0]
	UINT	pad_tx_d1;		// TXD[1]
	UINT	pad_tx_d2;		// TXD[2]
	UINT	pad_tx_d3;		// TXD[3]
};

static const struct NVT_PLAT_INFO v_nvt_plat_info[2] = {
	// MAC0 (0xFCC0_0000)
	{
		0xFCC00000,
		"rmii0_refclk_i",
		"eth0_rxclk_i",
		"eth0_txclk_i",
		"eth0_extphy_clk",

		PIN_ETH_CFG_RGMII_1ST_PINMUX,
		PIN_ETH_CFG_RMII_1ST_PINMUX,
		PIN_ETH_CFG_PHY_ROUTE_ETH0,

		2*32+21,			// gpio reset

		PAD_X_EPHY0_REFCLK,	// PHYCLK
		PAD_X_RGMII0_TX_CLK,	// TXCLK
		PAD_X_RGMII0_TX_CTL,	// TXCTL
		PAD_X_RGMII0_RX_CLK,	// REFCLK (RMII)
		PAD_X_RGMII0_TXD0,	// TXD[0]
		PAD_X_RGMII0_TXD1,	// TXD[1]
		PAD_X_RGMII0_TXD2,	// TXD[2]
		PAD_X_RGMII0_TXD3,	// TXD[3]
	},
	// MAC1 (0xFCD0_0000)
	{
		0xFCD00000,
		"rmii1_refclk_i",
		"eth1_rxclk_i",
		"eth1_txclk_i",
		"eth1_extphy_clk",

		PIN_ETH_CFG_RGMII_2ND_PINMUX,
		PIN_ETH_CFG_RMII_2ND_PINMUX,
		PIN_ETH_CFG_PHY_ROUTE_ETH1,

		1*32+17,			// gpio reset

		PAD_X_CAP0_CLK,		// PHYCLK
		PAD_X_CAP0_DATA7,	// TXCLK
		PAD_X_CAP1_CLK,		// TXCTL
		PAD_X_CAP0_DATA1,	// REFCLK (RMII)
		PAD_X_CAP1_DATA0,	// TXD[0]
		PAD_X_CAP1_DATA1,	// TXD[1]
		PAD_X_CAP1_DATA2,	// TXD[2]
		PAD_X_CAP1_DATA3,	// TXD[3]
	},
};


static void nvt_eth_phy_poweron(void __iomem *base_addr)
{
	unsigned long reg;

	reg = ioread32((void*)(base_addr + 0x3800 + 0xF8));
	iowrite32(reg | (1<<7), (void *)(base_addr + 0x3800 + 0xF8));
	udelay(20);
	reg = ioread32((void*)(base_addr + 0x3800 + 0xC8));
	iowrite32(reg & (~(1<<0)), (void *)(base_addr + 0x3800 + 0xC8));
	udelay(200);
	reg = ioread32((void*)(base_addr + 0x3800 + 0xC8));
	iowrite32(reg & (~(1<<1)), (void *)(base_addr + 0x3800 + 0xC8));
	udelay(250);
	reg = ioread32((void*)(base_addr + 0x3800 + 0x2E8));
	iowrite32(reg & (~(1<<0)), (void *)(base_addr + 0x3800 + 0x2E8));
	reg = ioread32((void*)(base_addr + 0x3800 + 0xCC));
	iowrite32(reg & (~(1<<0)), (void *)(base_addr + 0x3800 + 0xCC));
	reg = ioread32((void*)(base_addr + 0x3800 + 0xDC));
	iowrite32(reg | (1<<0), (void *)(base_addr + 0x3800 + 0xDC));
	reg = ioread32((void*)(base_addr + 0x3800 + 0x9C));
	iowrite32(reg & (~(1<<0)), (void *)(base_addr + 0x3800 + 0x9C));
}

static int set_pad_driving(phy_interface_t interface, const struct NVT_PLAT_INFO *p_info)
{
	switch (interface) {
	case PHY_INTERFACE_MODE_RMII:
		pad_set_drivingsink(p_info->pad_phy_clk, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_rmii_refclk, PAD_DRIVINGSINK_4MA);
		pad_set_drivingsink(p_info->pad_txctl, PAD_DRIVINGSINK_4MA);
		pad_set_drivingsink(p_info->pad_tx_d0, PAD_DRIVINGSINK_4MA);
		pad_set_drivingsink(p_info->pad_tx_d1, PAD_DRIVINGSINK_4MA);
		break;
	case PHY_INTERFACE_MODE_RGMII:
		pad_set_drivingsink(p_info->pad_phy_clk, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_txclk, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_txctl, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_tx_d0, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_tx_d1, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_tx_d2, PAD_DRIVINGSINK_8MA);
		pad_set_drivingsink(p_info->pad_tx_d3, PAD_DRIVINGSINK_8MA);
		break;
	default:
		return -1;
	}

	return 0;
}

static int nvt_eth_env_probe(struct platform_device *pdev, void __iomem **p_base)
{
//	int ret = 0;
	struct resource *res;
	void __iomem *base;
	PIN_GROUP_CONFIG pinmux_config[1];
	UINT ETH_QOS_INDEX;	// index to MAC (0: MAC0, 1: MAC1);
#ifdef CONFIG_OF
	struct device_node *np = pdev->dev.of_node;
	int spclk_en = 0;
	int refclk_out = 0;
#endif

//	ETH_QOS_REG_BASE = (void __iomem *)(0xFCD00000);    // pre-assume base address
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	printk("%s: IO MEM res start 0x%x\r\n", __func__, res->start);
	base = devm_ioremap_resource(&pdev->dev, res);
	if (IS_ERR(base)) {
		dev_err(&pdev->dev, "Unable to find IORESOURCE_MEM\n");
		return -1;
//		ETH_QOS_REG_BASE = (void __iomem *)(0xFCD00000);    // pre-assume base address
	} else {
		*p_base = base;
//		ETH_QOS_REG_BASE = base;
	}
	if (res->start == v_nvt_plat_info[0].base_pa) {
		ETH_QOS_INDEX = 0;
	} else {
		ETH_QOS_INDEX = 1;
	}
//	ETH_QOS_INDEX = 1;	// temp force to MAC1 (for embedded phy)
	printk("%s: get IO MEM 0x%p\r\n", __func__, base);

	pinmux_config[0].pin_function = PIN_FUNC_ETH;
	nvt_pinmux_capture(pinmux_config, 1);
	printk("%s: get pinmux 0x%x\r\n", __func__, pinmux_config[0].config);

	// impelment MAC1
	if (pinmux_config[0].config & v_nvt_plat_info[ETH_QOS_INDEX].pinmux_rmii) {
		unsigned long reg;

		printk("%s: pinmux detect RMII 0x%x\r\n", __func__, pinmux_config[0].config);
		set_pad_driving(PHY_INTERFACE_MODE_RMII, &v_nvt_plat_info[ETH_QOS_INDEX]);
#ifdef CONFIG_OF
		// output 25 MHz as external phy crystal input by DTB setting
		if(!of_property_read_u32(np, "sp-clk", &spclk_en)) {
			struct clk *clk;

			printk("%s: find sp-clk %d\r\n", __func__, spclk_en);
#if 1
			printk("%s: TBD: pinctrl still not implement split phy clk\r\n", __func__);
			if(spclk_en) {
				clk = clk_get(&pdev->dev, v_nvt_plat_info[ETH_QOS_INDEX].ext_phy_clk_name);
				if (IS_ERR(clk)) {
					dev_err(&pdev->dev, "can't find clock %s\n",
						v_nvt_plat_info[ETH_QOS_INDEX].ext_phy_clk_name);
					clk = NULL;
				} else {
					clk_prepare(clk);
					clk_enable(clk);
				}
				clk_put(clk);
			}
#else
			if(spclk_en &&
					(!(pinmux_config[0].config & PIN_ETH_CFG_EXTPHYCLK))) {
				struct clk *clk;

				printk("%s: change extphyclk pinmux\r\n", __func__);
				pinmux_config[0].config |= PIN_ETH_CFG_EXTPHYCLK;

				ret = nvt_pinmux_update(pinmux_config, 1);
				if (ret)
					pr_info("%s(%d) setup EXTPHYCLK pinmux fail\n",
					        __func__,__LINE__);

				clk = clk_get(&pdev->dev, "ext_phy_clk");
				if (IS_ERR(clk)) {
					dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
					clk = NULL;
				} else {
					clk_prepare(clk);
					clk_enable(clk);
				}
				clk_put(clk);
			}
#endif
		}

		// assert phy reset
		gpio_direction_output(v_nvt_plat_info[ETH_QOS_INDEX].gpio_reset, 0);
		gpio_set_value(v_nvt_plat_info[ETH_QOS_INDEX].gpio_reset, 0);
		mdelay(20);
		gpio_set_value(v_nvt_plat_info[ETH_QOS_INDEX].gpio_reset, 1);
		mdelay(50);
#endif

		// select external phy
		reg = ioread32((void*)(base + 0x3000 + 0x4));
#ifdef CONFIG_NVT_FPGA_EMULATION
		reg |= 1<<31;	// output at clock falling
#endif
		iowrite32(reg | (1<<8), (void *)(base + 0x3000 + 0x4));
		iowrite32(0x1FF, (void *)(base + 0x3000 + 0xC));

		// setup RMII REF_CLK direction
		reg = ioread32((void*)(base + 0x3000 + 0x14));
		// pre-assume refclk: phy--> mac
		reg |= 1<<0;
		reg &= ~(1<<4);
#ifdef CONFIG_OF
		// change RMII REF_CLK direction by DTB setting
		if(!of_property_read_u32(np, "ref-clk-out", &refclk_out)) {
			printk("%s: find ref-clk-out %d\r\n", __func__, refclk_out);
			if(refclk_out) {
				printk("%s: change REF_CLK out\r\n", __func__);
				reg &= ~(1<<0);
				reg |= 1<<4;
			}
		}
		{
			struct clk *clk;

			clk = clk_get(NULL, v_nvt_plat_info[ETH_QOS_INDEX].rmii_refclk_i_name);
			if (IS_ERR(clk)) {
				printk("%s: can't find clock %s\n", __func__,
					v_nvt_plat_info[ETH_QOS_INDEX].rmii_refclk_i_name);
				clk = NULL;
			}
			else {
				clk_prepare(clk);
				clk_enable(clk);
			}
			clk_put(clk);

		}
//		iowrite32(reg | (1<<5), (void *)(ETH_QOS_REG_BASE + 0x3000 + 0x14));
#endif
		iowrite32(reg, (void *)(base + 0x3000 + 0x14));
	} else if (pinmux_config[0].config & v_nvt_plat_info[ETH_QOS_INDEX].pinmux_rgmii) {
		unsigned long reg;

		printk("%s: pinmux detect RGMII 0x%x\r\n", __func__, pinmux_config[0].config);
		set_pad_driving(PHY_INTERFACE_MODE_RGMII, &v_nvt_plat_info[ETH_QOS_INDEX]);
#ifdef CONFIG_OF
		// output 25 MHz as external phy crystal input by DTB setting
		if(!of_property_read_u32(np, "sp-clk", &spclk_en)) {
			struct clk *clk;

			printk("%s: find sp-clk %d\r\n", __func__, spclk_en);
#if 1
			printk("%s: TBD: pinctrl still not implement split phy clk\r\n", __func__);
			if(spclk_en) {
				clk = clk_get(&pdev->dev, v_nvt_plat_info[ETH_QOS_INDEX].ext_phy_clk_name);
				if (IS_ERR(clk)) {
					dev_err(&pdev->dev, "can't find clock %s\n",
						v_nvt_plat_info[ETH_QOS_INDEX].ext_phy_clk_name);
					clk = NULL;
				} else {
					clk_prepare(clk);
					clk_enable(clk);
				}
				clk_put(clk);
			}
#else
			if(spclk_en &&
					(!(pinmux_config[0].config & PIN_ETH_CFG_EXTPHYCLK))) {
				struct clk *clk;

				printk("%s: change extphyclk pinmux\r\n", __func__);
				pinmux_config[0].config |= PIN_ETH_CFG_EXTPHYCLK;

				ret = nvt_pinmux_update(pinmux_config, 1);
				if (ret)
					pr_info("%s(%d) setup EXTPHYCLK pinmux fail\n",
					        __func__,__LINE__);

				clk = clk_get(&pdev->dev, "ext_phy_clk");
				if (IS_ERR(clk)) {
					dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
					clk = NULL;
				} else {
					clk_prepare(clk);
					clk_enable(clk);
				}
				clk_put(clk);
			}
#endif
		}

		// assert phy reset
		gpio_direction_output(v_nvt_plat_info[ETH_QOS_INDEX].gpio_reset, 0);
		gpio_set_value(v_nvt_plat_info[ETH_QOS_INDEX].gpio_reset, 0);
		mdelay(20);
		gpio_set_value(v_nvt_plat_info[ETH_QOS_INDEX].gpio_reset, 1);
		mdelay(50);
#endif

		// select external phy
		reg = ioread32((void*)(base + 0x3000 + 0x4));
		iowrite32(reg | (1<<8), (void *)(base + 0x3000 + 0x4));
		iowrite32(0x1FF, (void *)(base + 0x3000 + 0xC));

		// setup TXD_SRC as RGMII
		reg = ioread32((void*)(base + 0x3000 + 0x14));
		reg &= ~(3<<30);
		reg |= 1<<30;
#ifdef CONFIG_NVT_FPGA_EMULATION
		if (ETH_QOS_INDEX == 0) {
			// TXCLK_DELAY = 12, RX_DLY = 7;
			reg |= (12<<16) | (7<<20);
		} else {
			// TXCLK_DELAY = 8, RX_DLY = 8;
			reg |= (8<<16) | (8<<20);
		}
#endif
		iowrite32(reg, (void *)(base + 0x3000 + 0x14));
	} else {
		unsigned long reg;

		printk("%s: pinmux detect emb phy 0x%x\r\n", __func__, pinmux_config[0].config);

		nvt_eth_phy_poweron(base);

		// set phy mdio address
		reg = ioread32((void*)(base + 0x3800 + 0x00));
		iowrite32(reg | (1<<1), (void *)(base + 0x3800 + 0x00));
		reg = ioread32((void*)(base + 0x3800 + 0x1C));
		iowrite32(reg | (1<<0), (void *)(base + 0x3800 + 0x1C));
		reg = ioread32((void*)(base + 0x3800 + 0x00));
		iowrite32(reg & ~(1<<1), (void *)(base + 0x3800 + 0x00));
	}


	{
		struct clk *clk;

		// enable rx_clk_i
		clk = clk_get(NULL, v_nvt_plat_info[ETH_QOS_INDEX].rxclk_i_name);
		if (IS_ERR(clk)) {
			printk("%s: can't find clock %s\n", __func__,
				v_nvt_plat_info[ETH_QOS_INDEX].rxclk_i_name);
				clk = NULL;
		}
		else {
			clk_prepare(clk);
			clk_enable(clk);
		}
		clk_put(clk);

		// enable tx_clk_i
		clk = clk_get(NULL, v_nvt_plat_info[ETH_QOS_INDEX].txclk_i_name);
		if (IS_ERR(clk)) {
			printk("%s: can't find clock %s\n", __func__,
				v_nvt_plat_info[ETH_QOS_INDEX].txclk_i_name);
				clk = NULL;
		}
		else {
			clk_prepare(clk);
			clk_enable(clk);
		}
		clk_put(clk);

	}

	return (int)ETH_QOS_INDEX;
}


/*!
* \brief API to initialize the device.
*
* \details This probing function gets called (during execution of
* pci_register_driver() for already existing devices or later if a
* new device gets inserted) for all PCI devices which match the ID table
* and are not "owned" by the other drivers yet. This function gets passed
* a "struct pci_dev *" for each device whose entry in the ID table matches
* the device. The probe function returns zero when the driver chooses to take
* "ownership" of the device or an error code (negative number) otherwise.
* The probe function always gets called from process context, so it can sleep.
*
* \param[in] pdev - pointer to platform_device structure.
*
* \return integer
*
* \retval 0 on success & -ve number on failure.
*/

static int DWC_ETH_QOS_probe(struct platform_device *pdev)
{

	struct DWC_ETH_QOS_prv_data *pdata = NULL;
	struct net_device *dev = NULL;
	int i, ret = 0;
	int idx_mac;
	struct hw_if_struct *hw_if = NULL;
	struct desc_if_struct *desc_if = NULL;
	UCHAR tx_q_count = 0, rx_q_count = 0;
	struct clk *clk;
	void __iomem *base;

	DBGPR("--> DWC_ETH_QOS_probe\n");

	idx_mac = nvt_eth_env_probe(pdev, &base);
	if (idx_mac < 0) {
		return -ENXIO;
	}

	/* queue count */
	tx_q_count = probe_get_tx_queue_count((unsigned long)base);
	rx_q_count = probe_get_rx_queue_count((unsigned long)base);

	dev = alloc_etherdev_mqs(sizeof(struct DWC_ETH_QOS_prv_data),
				tx_q_count, rx_q_count);
	if (dev == NULL) {
		printk(KERN_ALERT "%s:Unable to alloc new net device\n",
		    DEV_NAME);
		ret = -ENOMEM;
		goto err_out_dev_failed;
	}
	dev->dev_addr[0] = dev_addr[0];
	dev->dev_addr[1] = dev_addr[1];
	dev->dev_addr[2] = dev_addr[2];
	dev->dev_addr[3] = dev_addr[3];
	dev->dev_addr[4] = dev_addr[4];
	dev->dev_addr[5] = dev_addr[5];

	dev->base_addr = (unsigned long)base;

	SET_NETDEV_DEV(dev, &pdev->dev);
	pdata = netdev_priv(dev);
	DWC_ETH_QOS_init_all_fptrs(pdata);
	hw_if = &(pdata->hw_if);
	desc_if = &(pdata->desc_if);
	platform_set_drvdata(pdev, dev);
	pdata->pdev = pdev;

	pdata->dev = dev;
	pdata->tx_queue_cnt = tx_q_count;
	pdata->rx_queue_cnt = rx_q_count;

	pdata->bus_id = idx_mac;

#ifdef CONFIG_OF
	clk = clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (IS_ERR(clk)) {
		dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
		clk = NULL;
	}
	else {
		clk_prepare(clk);
		clk_enable(clk);
	}
	clk_put(clk);
//	nvt_disable_sram_shutdown(ETH_SD);	// temp skip SRAM control
#endif

#ifdef DWC_ETH_QOS_CONFIG_DEBUGFS
	create_debug_files(pdata);
	/* to give prv data to debugfs */
//	DWC_ETH_QOS_get_pdata(pdata);
#endif

	dev->irq = platform_get_irq(pdev, 0);

	DWC_ETH_QOS_get_all_hw_features(pdata);
	//DWC_ETH_QOS_print_all_hw_features(pdata);
	pdata->max_addr_reg_cnt = 32;

	ret = desc_if->alloc_queue_struct(pdata);
	if (ret < 0) {
		printk(KERN_ALERT "ERROR: Unable to alloc Tx/Rx queue\n");
		goto err_out_q_alloc_failed;
	}

	dev->netdev_ops = DWC_ETH_QOS_get_netdev_ops();

	pdata->interface = DWC_ETH_QOS_get_phy_interface(pdata);
#if CONFIG_OF
	if (of_phy_is_fixed_link(pdev->dev.of_node)) {
		printk("%s: fixed link found\r\n", __func__);
		if (of_phy_register_fixed_link(pdev->dev.of_node) == 0) {
			pdata->phy_node = of_node_get(pdev->dev.of_node);
			printk("%s: register fixed phy ok\r\n", __func__);
		}
	}
#endif
	/* Bypass PHYLIB for TBI, RTBI and SGMII interface */
	if (1 == pdata->hw_feat.sma_sel) {
		ret = DWC_ETH_QOS_mdio_register(dev);
		if (ret < 0) {
			printk(KERN_ALERT "MDIO bus (id %d) registration failed\n",
			       pdata->bus_id);
			goto err_out_mdio_reg;
		}
	} else {
		printk(KERN_ALERT "%s: MDIO is not present\n\n", DEV_NAME);
#ifndef _NVT_FPGA_
		printk(KERN_ALERT "Plz ensure you select correct FPGA bit file\n");
#endif
	}

	/* issue software reset to device (after phy probe) */
	hw_if->exit(pdata);

#ifndef DWC_ETH_QOS_CONFIG_PGTEST
	/* enabling and registration of irq with magic wakeup */
	if (1 == pdata->hw_feat.mgk_sel) {
		device_set_wakeup_capable(&pdev->dev, 1);
		pdata->wolopts = WAKE_MAGIC;
		enable_irq_wake(dev->irq);
	}

	for (i = 0; i < DWC_ETH_QOS_RX_QUEUE_CNT; i++) {
		struct DWC_ETH_QOS_rx_queue *rx_queue = GET_RX_QUEUE_PTR(i);

		netif_napi_add(dev, &rx_queue->napi, DWC_ETH_QOS_poll_mq,
				(128 * DWC_ETH_QOS_RX_QUEUE_CNT));
	}

	dev->ethtool_ops = DWC_ETH_QOS_get_ethtool_ops();
	if (pdata->hw_feat.tso_en) {
		dev->hw_features = NETIF_F_TSO;
#ifdef DWC_ETH_QOS_CONFIG_UFO
#if LINUX_VERSION_CODE < KERNEL_VERSION(4,14,00)
		dev->hw_features |= NETIF_F_UFO;
#endif
#endif
		dev->hw_features |= NETIF_F_SG;
		dev->hw_features |= NETIF_F_IP_CSUM;
		dev->hw_features |= NETIF_F_IPV6_CSUM;
		printk(KERN_ALERT "Supports TSO, SG and TX COE\n");
	}
	else if (pdata->hw_feat.tx_coe_sel) {
		dev->hw_features = NETIF_F_IP_CSUM ;
		dev->hw_features |= NETIF_F_IPV6_CSUM;
		printk(KERN_ALERT "Supports TX COE\n");
	}

	if (pdata->hw_feat.rx_coe_sel) {
		dev->hw_features |= NETIF_F_RXCSUM;
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4,6,00)
		dev->hw_features |= NETIF_F_GRO;
		printk(KERN_ALERT "Supports RX COE and GRO\n");
#else
		dev->hw_features |= NETIF_F_LRO;
		printk(KERN_ALERT "Supports RX COE and LRO\n");
#endif
	}
#ifdef DWC_ETH_QOS_ENABLE_VLAN_TAG
	dev->vlan_features |= dev->hw_features;
	dev->hw_features |= NETIF_F_HW_VLAN_CTAG_RX;
	if (pdata->hw_feat.sa_vlan_ins) {
		dev->hw_features |= NETIF_F_HW_VLAN_CTAG_TX;
		printk(KERN_ALERT "VLAN Feature enabled\n");
	}
	if (pdata->hw_feat.vlan_hash_en) {
		dev->hw_features |= NETIF_F_HW_VLAN_CTAG_FILTER;
		printk(KERN_ALERT "VLAN HASH Filtering enabled\n");
	}
#endif /* end of DWC_ETH_QOS_ENABLE_VLAN_TAG */
	dev->features |= dev->hw_features;
	pdata->dev_state |= dev->features;

	DWC_ETH_QOS_init_rx_coalesce(pdata);

#ifdef DWC_ETH_QOS_CONFIG_PTP
	DWC_ETH_QOS_ptp_init(pdata);
#endif	/* end of DWC_ETH_QOS_CONFIG_PTP */

#endif /* end of DWC_ETH_QOS_CONFIG_PGTEST */

	spin_lock_init(&pdata->lock);
	spin_lock_init(&pdata->tx_lock);
	spin_lock_init(&pdata->pmt_lock);
	spin_lock_init(&pdata->rx_int_lock);
	mutex_init(&pdata->ethtool_lock);

#ifdef DWC_ETH_QOS_CONFIG_PGTEST
	ret = DWC_ETH_QOS_alloc_pg(pdata);
	if (ret < 0) {
		printk(KERN_ALERT "ERROR:Unable to allocate PG memory\n");
		goto err_out_pg_failed;
	}
	printk(KERN_ALERT "\n");
	printk(KERN_ALERT "/*******************************************\n");
	printk(KERN_ALERT "*\n");
	printk(KERN_ALERT "* PACKET GENERATOR MODULE ENABLED IN DRIVER\n");
	printk(KERN_ALERT "*\n");
	printk(KERN_ALERT "*******************************************/\n");
	printk(KERN_ALERT "\n");
#endif /* end of DWC_ETH_QOS_CONFIG_PGTEST */

	ret = register_netdev(dev);
	if (ret) {
		printk(KERN_ALERT "%s: Net device registration failed\n",
		    DEV_NAME);
		goto err_out_q_alloc_failed;
	}

	DBGPR("<-- DWC_ETH_QOS_probe\n");

	if (pdata->hw_feat.pcs_sel) {
		netif_carrier_off(dev);
		printk(KERN_ALERT "carrier off till LINK is up\n");
	}

	return 0;

err_out_dev_failed:
#ifdef DWC_ETH_QOS_CONFIG_PTP
	DWC_ETH_QOS_ptp_remove(pdata);
#endif	/* end of DWC_ETH_QOS_CONFIG_PTP */
	platform_set_drvdata(pdev, NULL);
	return ret;

#ifdef DWC_ETH_QOS_CONFIG_PGTEST
	DWC_ETH_QOS_free_pg(pdata);
err_out_pg_failed:
#endif
	if (1 == pdata->hw_feat.sma_sel)
		DWC_ETH_QOS_mdio_unregister(dev);

err_out_mdio_reg:
	desc_if->free_queue_struct(pdata);

err_out_q_alloc_failed:
#ifdef DWC_ETH_QOS_CONFIG_DEBUGFS
	remove_debug_files(pdata);
#endif
	free_netdev(dev);
	return ret;
}

/*!
* \brief API to release all the resources from the driver.
*
* \details The remove function gets called whenever a device being handled
* by this driver is removed (either during deregistration of the driver or
* when it is manually pulled out of a hot-pluggable slot). This function
* should reverse operations performed at probe time. The remove function
* always gets called from process context, so it can sleep.
*
* \param[in] pdev - pointer to platform_device structure.
*
* \return void
*/
static int DWC_ETH_QOS_remove(struct platform_device *pdev)
{
	struct net_device *dev = platform_get_drvdata(pdev);
	struct DWC_ETH_QOS_prv_data *pdata = netdev_priv(dev);
//	struct desc_if_struct *desc_if = &(pdata->desc_if);
	struct clk *clk;

	DBGPR("--> DWC_ETH_QOS_remove\n");

#ifdef DWC_ETH_QOS_CONFIG_DEBUGFS
	remove_debug_files(pdata);
#endif

	if (pdata->irq_number != 0) {
		free_irq(pdata->irq_number, pdata);
		pdata->irq_number = 0;
	}

#ifdef DWC_ETH_QOS_CONFIG_PTP
	DWC_ETH_QOS_ptp_remove(pdata);
#endif /* end of DWC_ETH_QOS_CONFIG_PTP */

	netif_carrier_off(dev);
	unregister_netdev(dev);

	if (1 == pdata->hw_feat.sma_sel)
		DWC_ETH_QOS_mdio_unregister(dev);

#ifdef DWC_ETH_QOS_CONFIG_PGTEST
	DWC_ETH_QOS_free_pg(pdata);
#endif /* end of DWC_ETH_QOS_CONFIG_PGTEST */

	// later free_netdev() will access pointer in allocated queue.
	// If we free queue buffer here, later will encounter kernel exception.
	// ***BUT** queue buffer is allocated by devm_alloc(), so just skip free
//	desc_if->free_queue_struct(pdata);

#ifdef CONFIG_OF
	if (pdata->phy_node) {
		of_node_put(pdata->phy_node);
	}

	clk = clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (IS_ERR(clk)) {
		dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
		clk = NULL;
	} else {
		clk_disable(clk);
		clk_unprepare(clk);
	}
	clk_put(clk);
#endif

	free_netdev(dev);

	DBGPR("<-- DWC_ETH_QOS_remove\n");

	return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id synopsys_eth_of_dt_ids[] = {
    { .compatible = "nvt,synopsys_eth" },
    {},
};
MODULE_DEVICE_TABLE(of, synopsys_eth_of_dt_ids);
#endif

static struct platform_driver DWC_ETH_QOS_driver = {
	.probe = DWC_ETH_QOS_probe,
	.remove = DWC_ETH_QOS_remove,
#ifdef CONFIG_PM
	.suspend = DWC_ETH_QOS_suspend,
	.resume = DWC_ETH_QOS_resume,
#endif
	.driver = {
			.name = DEV_NAME,
			.owner = THIS_MODULE,
#ifdef CONFIG_OF
			.of_match_table = synopsys_eth_of_dt_ids,
#endif
	},
};

#ifdef CONFIG_PM

/*!
 * \brief Routine to put the device in suspend mode
 *
 * \details This function gets called by PCI core when the device is being
 * suspended. The suspended state is passed as input argument to it.
 * Following operations are performed in this function,
 * - stop the phy.
 * - detach the device from stack.
 * - stop the queue.
 * - Disable napi.
 * - Stop DMA TX and RX process.
 * - Enable power down mode using PMT module or disable MAC TX and RX process.
 * - Save the pci state.
 *
 * \param[in] pdev ??pointer to platform_device structure.
 * \param[in] state ??suspend state of device.
 *
 * \return int
 *
 * \retval 0
 */

static INT DWC_ETH_QOS_suspend(struct platform_device *pdev, pm_message_t state)
{
	struct net_device *dev = platform_get_drvdata(pdev);
	struct clk *clk;
	INT ret = 0;

	DBGPR("-->DWC_ETH_QOS_suspend\n");

	if (!dev || !netif_running(dev)) {
		printk("@@ <--DWC_ETH_QOS_dev_suspend\n");
	} else {
		DWC_ETH_QOS_drv_suspend(dev);
	}

#ifdef CONFIG_OF
        clk = clk_get(&pdev->dev, dev_name(&pdev->dev));
        if (IS_ERR(clk)) {
                dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
                clk = NULL;
        } else {
                clk_disable(clk);
                clk_unprepare(clk);
        }
        clk_put(clk);
#endif

	DBGPR("<--DWC_ETH_QOS_suspend\n");

	return ret;
}

/*!
 * \brief Routine to resume device operation
 *
 * \details This function gets called by PCI core when the device is being
 * resumed. It is always called after suspend has been called. These function
 * reverse operations performed at suspend time. Following operations are
 * performed in this function,
 * - restores the saved pci power state.
 * - Wakeup the device using PMT module if supported.
 * - Starts the phy.
 * - Enable MAC and DMA TX and RX process.
 * - Attach the device to stack.
 * - Enable napi.
 * - Starts the queue.
 *
 * \param[in] pdev ?“pointer to platform_device structure.
 *
 * \return int
 *
 * \retval 0
 */

static INT DWC_ETH_QOS_resume(struct platform_device *pdev)
{
	struct net_device *dev = platform_get_drvdata(pdev);
	struct clk *clk;
	INT ret = 0;

	DBGPR("-->DWC_ETH_QOS_resume\n");

#ifdef CONFIG_OF
        clk = clk_get(&pdev->dev, dev_name(&pdev->dev));
        if (IS_ERR(clk)) {
                dev_err(&pdev->dev, "can't find clock %s\n", dev_name(&pdev->dev));
                clk = NULL;
        }
        else {
                clk_prepare(clk);
                clk_enable(clk);
        }
        clk_put(clk);
#endif

	if (!dev || !netif_running(dev)) {
		printk("@@ <--DWC_ETH_QOS_dev_resume\n");
		return 0;
	}

	DWC_ETH_QOS_drv_resume(dev);

	DBGPR("<--DWC_ETH_QOS_resume\n");

	return ret;
}

#endif	/* CONFIG_PM */

/*!
* \brief Macro to register the driver registration function.
*
* \details A module always begin with either the init_module or the function
* you specify with module_init call. This is the entry function for modules;
* it tells the kernel what functionality the module provides and sets up the
* kernel to run the module's functions when they're needed. Once it does this,
* entry function returns and the module does nothing until the kernel wants
* to do something with the code that the module provides.
*/
module_platform_driver(DWC_ETH_QOS_driver);


/*!
* \brief Macro to declare the module author.
*
* \details This macro is used to declare the module's authore.
*/
MODULE_AUTHOR("Synopsys India Pvt Ltd");

/*!
* \brief Macro to describe what the module does.
*
* \details This macro is used to describe what the module does.
*/
MODULE_DESCRIPTION("DWC_ETH_QOS Driver");

/*!
* \brief Macro to describe the module license.
*
* \details This macro is used to describe the module license.
*/
MODULE_VERSION(DRV_VERSION);
MODULE_LICENSE("GPL");
