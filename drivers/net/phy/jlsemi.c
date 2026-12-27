// SPDX-License-Identifier: GPL-2.0-only
/*
 * JLSemi 10/100 Ethernet PHYs
 *
 * Copyright (C) 2026 OpenIPC
 */

#include <linux/module.h>
#include <linux/phy.h>

#define JL1101_PHY_ID		0x937c4020
#define JL1101_PHY_ID_MASK	0xfffffff0

#define JL1101_PAGE_SELECT	0x1f
#define JL1101_RMII_PAGE	7
#define JL1101_RMII_MODE	0x10
#define JL1101_RMII_CLK_IN	0x1ffa

static int jl1101_read_page(struct phy_device *phydev)
{
	return __phy_read(phydev, JL1101_PAGE_SELECT);
}

static int jl1101_write_page(struct phy_device *phydev, int page)
{
	return __phy_write(phydev, JL1101_PAGE_SELECT, page);
}

static int jl1101_config_init(struct phy_device *phydev)
{
	if (phydev->interface != PHY_INTERFACE_MODE_RMII)
		return 0;

	return phy_write_paged(phydev, JL1101_RMII_PAGE, JL1101_RMII_MODE,
			       JL1101_RMII_CLK_IN);
}

static struct phy_driver jlsemi_drivers[] = {
	{
		.phy_id = JL1101_PHY_ID,
		.phy_id_mask = JL1101_PHY_ID_MASK,
		.name = "JLSemi JL1101",
		/* PHY_BASIC_FEATURES */
		.config_init = jl1101_config_init,
		.read_page = jl1101_read_page,
		.write_page = jl1101_write_page,
		.suspend = genphy_suspend,
		.resume = genphy_resume,
	},
};
module_phy_driver(jlsemi_drivers);

static const struct mdio_device_id __maybe_unused jlsemi_tbl[] = {
	{ JL1101_PHY_ID, JL1101_PHY_ID_MASK },
	{ }
};
MODULE_DEVICE_TABLE(mdio, jlsemi_tbl);

MODULE_DESCRIPTION("JLSemi PHY driver");
MODULE_LICENSE("GPL");
