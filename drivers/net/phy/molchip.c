// SPDX-License-Identifier: GPL-2.0-only
/*
 * The 10/100 PHY inside Molchip's FY01 (MC6630, MC6830)
 *
 * The analogue settings are those of Molchip's driver. Nothing documents them.
 */

#include <linux/bits.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/phy.h>

#define MOLCHIP_FY01_PHY_ID	0x00177c01

#define MOLCHIP_PAGE		0x1f

/* Page 0 */
#define MOLCHIP_CTRL		0x13
#define  MOLCHIP_CTRL_LED_LOW	BIT(2)
#define  MOLCHIP_CTRL_RMII	BIT(5)
#define  MOLCHIP_CTRL_FIFO32	BIT(9)
#define  MOLCHIP_CTRL_LED_MODE1	BIT(11)
/* Page 4 */
#define MOLCHIP_PCS_STATUS	0x14
#define  MOLCHIP_PCS_LOCKED	BIT(15)

/* How many polls the descrambler has to lock after a reset */
#define MOLCHIP_LOCK_POLLS	3

struct molchip_priv {
	unsigned int lock_polls;
};

static const struct {
	u8 page;
	u8 reg;
	u16 val;
} molchip_settings[] = {
	{ 0, 0x14, 0x2000 },	/* Auto-MDIX */
	{ 2, 0x11, 0x8059 },
	{ 2, 0x12, 0x8975 },
	{ 2, 0x13, 0xba60 },
	{ 4, 0x12, 0x5a40 },
	{ 1, 0x10, 0x7560 },
	{ 1, 0x11, 0xa528 },
	{ 1, 0x13, 0xa448 },
	{ 1, 0x14, 0x3780 },
	{ 1, 0x15, 0xb600 },
	{ 1, 0x16, 0xc800 },
};

/* All go to register 0x16 of page 2, the index in the high bits */
static const u16 molchip_table[] = {
	0x6f00, 0x6f8c, 0x7018, 0x70a2, 0x712a, 0x71aa, 0x722a, 0x72a2,
	0x7318, 0x738c, 0x7400, 0x748c, 0x7518, 0x75a2, 0x762a, 0x76a2,
	0x7722, 0x77a2, 0x7822, 0x78a2, 0x7922, 0x79a2, 0x7a22, 0x7aa2,
	0x7b22, 0x7b94, 0x7c08, 0x7c84, 0x7d00, 0x7d80, 0x5d80,
};

static int molchip_read_page(struct phy_device *phydev)
{
	return __phy_read(phydev, MOLCHIP_PAGE);
}

static int molchip_write_page(struct phy_device *phydev, int page)
{
	return __phy_write(phydev, MOLCHIP_PAGE, page);
}

static int molchip_soft_reset(struct phy_device *phydev)
{
	int ret;

	ret = phy_write(phydev, MOLCHIP_PAGE, 0);
	if (ret)
		return ret;

	ret = genphy_soft_reset(phydev);
	if (ret)
		return ret;

	msleep(100);

	return 0;
}

static int molchip_config_init(struct phy_device *phydev)
{
	struct molchip_priv *priv = phydev->priv;
	u16 ctrl = MOLCHIP_CTRL_LED_MODE1;
	int i, ret;

	switch (phydev->interface) {
	case PHY_INTERFACE_MODE_RMII:
		ctrl |= MOLCHIP_CTRL_RMII | MOLCHIP_CTRL_FIFO32;
		break;
	case PHY_INTERFACE_MODE_MII:
		break;
	default:
		return -EINVAL;
	}

	ret = phy_modify_paged(phydev, 0, MOLCHIP_CTRL,
			       MOLCHIP_CTRL_LED_LOW | MOLCHIP_CTRL_RMII, ctrl);
	if (ret)
		return ret;

	for (i = 0; i < ARRAY_SIZE(molchip_settings); i++) {
		ret = phy_write_paged(phydev, molchip_settings[i].page,
				      molchip_settings[i].reg,
				      molchip_settings[i].val);
		if (ret)
			return ret;
	}

	for (i = 0; i < ARRAY_SIZE(molchip_table); i++) {
		ret = phy_write_paged(phydev, 2, 0x16, molchip_table[i]);
		if (ret)
			return ret;
	}

	priv->lock_polls = MOLCHIP_LOCK_POLLS;

	return molchip_soft_reset(phydev);
}

/*
 * At 100 Mbit/s the descrambler may fail to lock although the link is up. Then
 * only a reset with the PHY's clock helps. That may lose the settings.
 */
static int molchip_check_lock(struct phy_device *phydev)
{
	struct molchip_priv *priv = phydev->priv;
	int val, ret;

	val = phy_read(phydev, MII_LPA);
	if (val < 0)
		return val;
	if (!(val & (LPA_100FULL | LPA_100HALF)))
		return 0;

	/* The first read gives what was latched */
	phy_read_paged(phydev, 4, MOLCHIP_PCS_STATUS);
	val = phy_read_paged(phydev, 4, MOLCHIP_PCS_STATUS);
	if (val < 0)
		return val;

	if (val & MOLCHIP_PCS_LOCKED) {
		priv->lock_polls = 0;
		return 0;
	}

	if (priv->lock_polls) {
		priv->lock_polls--;
		return 0;
	}

	phydev_dbg(phydev, "no lock at 100 Mbit/s, resetting\n");
	mdio_device_reset(&phydev->mdio, 1);
	mdio_device_reset(&phydev->mdio, 0);

	ret = molchip_config_init(phydev);
	if (ret)
		return ret;

	return genphy_config_aneg(phydev);
}

static int molchip_read_status(struct phy_device *phydev)
{
	int ret;

	ret = molchip_check_lock(phydev);
	if (ret < 0)
		return ret;

	return genphy_read_status(phydev);
}

static int molchip_resume(struct phy_device *phydev)
{
	int ret;

	ret = genphy_resume(phydev);
	if (ret)
		return ret;

	return molchip_soft_reset(phydev);
}

static int molchip_probe(struct phy_device *phydev)
{
	struct molchip_priv *priv;

	priv = devm_kzalloc(&phydev->mdio.dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	phydev->priv = priv;

	return 0;
}

static struct phy_driver molchip_drivers[] = {
	{
		.phy_id		= MOLCHIP_FY01_PHY_ID,
		.phy_id_mask	= 0x001fffff,
		.name		= "Molchip FY01 10/100 PHY",
		.flags		= PHY_IS_INTERNAL,
		.probe		= molchip_probe,
		.soft_reset	= molchip_soft_reset,
		.config_init	= molchip_config_init,
		.read_status	= molchip_read_status,
		.suspend	= genphy_suspend,
		.resume		= molchip_resume,
		.read_page	= molchip_read_page,
		.write_page	= molchip_write_page,
	},
};
module_phy_driver(molchip_drivers);

static const struct mdio_device_id __maybe_unused molchip_tbl[] = {
	{ MOLCHIP_FY01_PHY_ID, 0x001fffff },
	{ }
};
MODULE_DEVICE_TABLE(mdio, molchip_tbl);

MODULE_DESCRIPTION("Molchip PHY driver");
MODULE_LICENSE("GPL");
