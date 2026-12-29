// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon I2C controller of the Hi3516CV200, Hi3516AV100 and Hi3519V101
 * camera SoCs ("I2C V100/V110" in the vendor kernels).
 *
 * The block resembles a DesignWare controller with moved registers, but the
 * vendor only ever uses, and only documents by its drivers, a "single" mode:
 * one register write starts a whole transaction made of a 1 or 2 byte device
 * register address and 1 or 2 bytes of data. That is what this driver does,
 * so a transfer is either
 *
 *  - one write of 2 to 4 bytes, or
 *  - a write of 1 or 2 bytes followed by a read of 1 or 2 bytes.
 *
 * Anything else is refused. The controller is polled, as in the vendor
 * drivers: the interrupt is not described for all of these SoCs.
 */

#include <linux/bitfield.h>
#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/property.h>

#define HISI_I2C_CON			0x00
#define   CON_RESTART_EN		BIT(5)
/* master only, fast mode, repeated START */
#define   CON_FAST_MASTER		0x65
#define HISI_I2C_TAR			0x04
#define HISI_I2C_SCL_H			0x1c
#define HISI_I2C_SCL_L			0x20
#define HISI_I2C_INTR_MASK		0x30
#define HISI_I2C_INTR_RAW		0x34
#define   INTR_TX_ABRT			BIT(6)
#define HISI_I2C_CLR_INTR		0x40
#define HISI_I2C_ENABLE			0x6c
#define HISI_I2C_STATUS			0x70
#define   STATUS_BUSY			BIT(0)
#define HISI_I2C_SDA_HOLD		0x7c
#define HISI_I2C_TX_ABRT_SRC		0x80
#define HISI_I2C_LOCK			0xac
#define   LOCK_KEY			0x1acce551
#define HISI_I2C_SINGLE			0xb0
#define   SINGLE_EN			BIT(31)
#define   SINGLE_READ			BIT(30)
#define   SINGLE_REG16			BIT(29)
#define   SINGLE_DATA16			BIT(28)
#define   SINGLE_CLR_STATUS		GENMASK(27, 24)
#define   SINGLE_TX_EMPTY		BIT(20)
#define   SINGLE_RX_NOT_EMPTY		BIT(8)
#define HISI_I2C_DATA			0xb4
#define   DATA_REG			GENMASK(31, 16)
#define   DATA_VAL			GENMASK(15, 0)
#define HISI_I2C_SEQ_CMD0		0xb8

/*
 * A transfer has at most 6 bytes: 0.15 ms at 400 kHz, 0.6 ms at 100 kHz.
 * Spin that long, as a sleep takes a whole 10 ms tick on a kernel without
 * high resolution timers. Sleep only if the transfer is overdue.
 */
#define HISI_I2C_SPIN_US		1000
#define HISI_I2C_POLL_US		10
#define HISI_I2C_TIMEOUT_US		50000

struct hisi_i2c_soc {
	/* set the whole control register, not only the repeated START bit */
	bool set_con;
	/* two bytes read arrive with the first one in bits 15:8 */
	bool rx_msb_first;
};

struct hisi_i2c {
	struct i2c_adapter adap;
	void __iomem *base;
	struct clk *clk;
	const struct hisi_i2c_soc *soc;
	u32 freq;
};

static void hisi_i2c_hw_init(struct hisi_i2c *i2c)
{
	unsigned long rate = clk_get_rate(i2c->clk);
	u32 high, low, con;

	writel(LOCK_KEY, i2c->base + HISI_I2C_LOCK);
	writel(0, i2c->base + HISI_I2C_ENABLE);

	if (i2c->soc->set_con)
		con = CON_FAST_MASTER;
	else
		con = readl(i2c->base + HISI_I2C_CON) | CON_RESTART_EN;
	writel(con, i2c->base + HISI_I2C_CON);

	if (i2c->freq <= I2C_MAX_STANDARD_MODE_FREQ) {
		high = rate / (i2c->freq * 2);
		low = high;
	} else {
		high = rate / 100 * 36 / i2c->freq;
		low = rate / 100 * 64 / i2c->freq;
	}
	writel(high, i2c->base + HISI_I2C_SCL_H);
	writel(low, i2c->base + HISI_I2C_SCL_L);
	writel(high / 2, i2c->base + HISI_I2C_SDA_HOLD);

	writel(~0, i2c->base + HISI_I2C_INTR_MASK);
}

#define hisi_i2c_poll(op, val, cond, args...)				\
({									\
	int __ret = read_poll_timeout_atomic(op, val, cond,		\
					     HISI_I2C_POLL_US,		\
					     HISI_I2C_SPIN_US, false,	\
					     args);			\
									\
	if (__ret)							\
		__ret = read_poll_timeout(op, val, cond,		\
					  HISI_I2C_POLL_US,		\
					  HISI_I2C_TIMEOUT_US, false,	\
					  args);			\
	__ret;								\
})

/* Wait until (single & mask) == val, or until the controller gives up. */
static int hisi_i2c_wait(struct hisi_i2c *i2c, u32 mask, u32 val)
{
	u32 raw, single;
	int ret;

	ret = hisi_i2c_poll(readl, raw,
			    (raw & INTR_TX_ABRT) ||
			    ((single = readl(i2c->base + HISI_I2C_SINGLE)) &
			     mask) == val,
			    i2c->base + HISI_I2C_INTR_RAW);
	if (raw & INTR_TX_ABRT) {
		/* usually nobody at that address: probing is not an error */
		dev_dbg(&i2c->adap.dev, "transfer aborted, source %#x\n",
			readl(i2c->base + HISI_I2C_TX_ABRT_SRC));
		return -ENXIO;
	}
	return ret;
}

static int hisi_i2c_wait_done(struct hisi_i2c *i2c)
{
	u32 status;
	int ret;

	ret = hisi_i2c_wait(i2c, SINGLE_TX_EMPTY | SINGLE_RX_NOT_EMPTY,
			    SINGLE_TX_EMPTY);
	if (ret)
		return ret;

	ret = hisi_i2c_poll(readl, status, !(status & STATUS_BUSY),
			    i2c->base + HISI_I2C_STATUS);
	if (ret)
		return ret;

	/* the last byte may have been refused */
	return hisi_i2c_wait(i2c, 0, 0);
}

/* The byte that goes first on the wire is the low one of each half. */
static u32 hisi_i2c_pack(const u8 *buf, unsigned int len)
{
	return len == 2 ? buf[0] | buf[1] << 8 : buf[0];
}

static int hisi_i2c_xfer(struct i2c_adapter *adap, struct i2c_msg *msgs,
			 int num)
{
	struct hisi_i2c *i2c = i2c_get_adapdata(adap);
	struct i2c_msg *rd = num == 2 ? &msgs[1] : NULL;
	unsigned int reg_len;
	u32 single = SINGLE_EN;
	u32 data;
	int ret;

	/* i2c-dev offers 10-bit addresses without asking for them */
	if (msgs[0].flags & (I2C_M_RD | I2C_M_TEN))
		return -EOPNOTSUPP;

	if (rd) {
		reg_len = msgs[0].len;
		single |= SINGLE_READ;
		if (rd->len == 2)
			single |= SINGLE_DATA16;
		data = 0;
	} else {
		if (msgs[0].len < 2)
			return -EOPNOTSUPP;
		/* where the address ends does not show on the wire */
		reg_len = msgs[0].len > 2 ? 2 : 1;
		if (msgs[0].len == 4)
			single |= SINGLE_DATA16;
		data = hisi_i2c_pack(msgs[0].buf + reg_len,
				     msgs[0].len - reg_len);
	}
	if (reg_len == 2)
		single |= SINGLE_REG16;
	data |= FIELD_PREP(DATA_REG, hisi_i2c_pack(msgs[0].buf, reg_len));

	/* also drops what a failed transfer left behind */
	writel(0, i2c->base + HISI_I2C_ENABLE);
	writel(1, i2c->base + HISI_I2C_CLR_INTR);
	writel(SINGLE_CLR_STATUS, i2c->base + HISI_I2C_SINGLE);
	writel(msgs[0].addr, i2c->base + HISI_I2C_TAR);
	writel(0, i2c->base + HISI_I2C_SEQ_CMD0);
	writel(single, i2c->base + HISI_I2C_SINGLE);
	writel(1, i2c->base + HISI_I2C_ENABLE);

	writel(data, i2c->base + HISI_I2C_DATA);

	if (rd) {
		ret = hisi_i2c_wait(i2c, SINGLE_RX_NOT_EMPTY,
				    SINGLE_RX_NOT_EMPTY);
		if (ret)
			goto out;

		data = FIELD_GET(DATA_VAL, readl(i2c->base + HISI_I2C_DATA));
		if (rd->len == 2 && i2c->soc->rx_msb_first)
			data = swab16(data);
		rd->buf[0] = data;
		if (rd->len == 2)
			rd->buf[1] = data >> 8;
	} else {
		/*
		 * The status bits lag behind the start of a transfer. Any
		 * write takes at least 27 clocks, so wait for most of them.
		 */
		udelay(25 * USEC_PER_SEC / i2c->freq);
	}

	ret = hisi_i2c_wait_done(i2c);
out:
	writel(0, i2c->base + HISI_I2C_ENABLE);
	if (ret == -ETIMEDOUT)
		dev_err(&adap->dev, "timeout, status %#x, single mode %#x\n",
			readl(i2c->base + HISI_I2C_STATUS),
			readl(i2c->base + HISI_I2C_SINGLE));

	return ret ?: num;
}

static u32 hisi_i2c_func(struct i2c_adapter *adap)
{
	return I2C_FUNC_I2C | I2C_FUNC_SMBUS_BYTE_DATA |
	       I2C_FUNC_SMBUS_WORD_DATA;
}

static const struct i2c_algorithm hisi_i2c_algo = {
	.xfer = hisi_i2c_xfer,
	.functionality = hisi_i2c_func,
};

static const struct i2c_adapter_quirks hisi_i2c_quirks = {
	.flags = I2C_AQ_COMB_WRITE_THEN_READ | I2C_AQ_NO_ZERO_LEN,
	.max_num_msgs = 2,
	.max_write_len = 4,
	.max_read_len = 2,
	.max_comb_1st_msg_len = 2,
	.max_comb_2nd_msg_len = 2,
};

static int hisi_i2c_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct i2c_timings t;
	struct hisi_i2c *i2c;

	i2c = devm_kzalloc(dev, sizeof(*i2c), GFP_KERNEL);
	if (!i2c)
		return -ENOMEM;

	i2c->soc = device_get_match_data(dev);

	i2c->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(i2c->base))
		return PTR_ERR(i2c->base);

	i2c->clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(i2c->clk))
		return dev_err_probe(dev, PTR_ERR(i2c->clk), "no clock\n");
	if (!clk_get_rate(i2c->clk))
		return dev_err_probe(dev, -EINVAL, "the clock has no rate\n");

	i2c_parse_fw_timings(dev, &t, true);
	i2c->freq = clamp_t(u32, t.bus_freq_hz, 20000,
			    I2C_MAX_FAST_MODE_FREQ);

	platform_set_drvdata(pdev, i2c);
	hisi_i2c_hw_init(i2c);

	i2c->adap.owner = THIS_MODULE;
	i2c->adap.algo = &hisi_i2c_algo;
	i2c->adap.quirks = &hisi_i2c_quirks;
	i2c->adap.dev.parent = dev;
	device_set_node(&i2c->adap.dev, dev_fwnode(dev));
	strscpy(i2c->adap.name, "hisi-i2c-v110", sizeof(i2c->adap.name));
	i2c_set_adapdata(&i2c->adap, i2c);

	return devm_i2c_add_adapter(dev, &i2c->adap);
}

static int hisi_i2c_suspend(struct device *dev)
{
	struct hisi_i2c *i2c = dev_get_drvdata(dev);

	i2c_mark_adapter_suspended(&i2c->adap);
	clk_disable_unprepare(i2c->clk);
	return 0;
}

static int hisi_i2c_resume(struct device *dev)
{
	struct hisi_i2c *i2c = dev_get_drvdata(dev);
	int ret;

	ret = clk_prepare_enable(i2c->clk);
	if (ret)
		return ret;
	hisi_i2c_hw_init(i2c);
	i2c_mark_adapter_resumed(&i2c->adap);
	return 0;
}

static DEFINE_NOIRQ_DEV_PM_OPS(hisi_i2c_pm_ops, hisi_i2c_suspend,
			       hisi_i2c_resume);

/*
 * The two vendor drivers unpack a two byte read in opposite orders. No
 * sensor library reads two bytes at once, so neither order could be checked
 * against hardware: each SoC keeps what its own vendor kernel returns.
 */
static const struct hisi_i2c_soc hi3516cv200_i2c = {
	.set_con = true,
	.rx_msb_first = true,
};

static const struct hisi_i2c_soc hi3519v101_i2c = { };

static const struct of_device_id hisi_i2c_of_match[] = {
	{ .compatible = "hisilicon,hi3516cv200-i2c", .data = &hi3516cv200_i2c },
	{ .compatible = "hisilicon,hi3519v101-i2c", .data = &hi3519v101_i2c },
	{ }
};
MODULE_DEVICE_TABLE(of, hisi_i2c_of_match);

static struct platform_driver hisi_i2c_driver = {
	.probe = hisi_i2c_probe,
	.driver = {
		.name = "i2c-hisi-v110",
		.of_match_table = hisi_i2c_of_match,
		.pm = pm_sleep_ptr(&hisi_i2c_pm_ops),
	},
};
module_platform_driver(hisi_i2c_driver);

MODULE_DESCRIPTION("HiSilicon Hi3516CV200/Hi3519V101 I2C controller driver");
MODULE_LICENSE("GPL");
