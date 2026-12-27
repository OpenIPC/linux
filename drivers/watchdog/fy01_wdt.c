// SPDX-License-Identifier: GPL-2.0-only
/*
 * Watchdog of the Molchip FY01 (MC6630, MC6830)
 *
 * A 32-bit down counter at 32768 Hz that resets the chip when it reaches zero.
 * It is also the only way to restart.
 */

#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>
#include <linux/watchdog.h>

#define WDT_LOAD		0x00	/* a write restarts the count */
#define WDT_CTRL		0x04
#define  WDT_CTRL_RUN		BIT(1)
#define  WDT_CTRL_NEW		BIT(2)
#define  WDT_CTRL_RST_EN	BIT(3)
#define WDT_CLEAR		0x08
#define WDT_VALUE		0x14
#define WDT_LOCK		0x18
#define  WDT_LOCK_KEY		0x1acce551
#define WDT_IRQVAL		0x20

#define WDT_DEFAULT_TIMEOUT	60

struct fy01_wdt {
	struct watchdog_device wdd;
	void __iomem *base;
	unsigned long rate;
	spinlock_t lock;	/* the registers are open under it */
};

static bool nowayout = WATCHDOG_NOWAYOUT;
module_param(nowayout, bool, 0);
MODULE_PARM_DESC(nowayout, "Watchdog cannot be stopped once started (default="
		 __MODULE_STRING(WATCHDOG_NOWAYOUT) ")");

static void fy01_wdt_run(struct fy01_wdt *wdt, u32 load)
{
	unsigned long flags;

	spin_lock_irqsave(&wdt->lock, flags);
	writel(WDT_LOCK_KEY, wdt->base + WDT_LOCK);
	writel(0, wdt->base + WDT_CTRL);
	writel(load, wdt->base + WDT_LOAD);
	writel(1, wdt->base + WDT_CLEAR);
	writel(0, wdt->base + WDT_IRQVAL);
	writel(WDT_CTRL_RUN | WDT_CTRL_NEW | WDT_CTRL_RST_EN,
	       wdt->base + WDT_CTRL);
	writel(0, wdt->base + WDT_LOCK);
	spin_unlock_irqrestore(&wdt->lock, flags);
}

static int fy01_wdt_start(struct watchdog_device *wdd)
{
	struct fy01_wdt *wdt = watchdog_get_drvdata(wdd);

	fy01_wdt_run(wdt, wdd->timeout * wdt->rate);

	return 0;
}

static int fy01_wdt_stop(struct watchdog_device *wdd)
{
	struct fy01_wdt *wdt = watchdog_get_drvdata(wdd);
	unsigned long flags;

	spin_lock_irqsave(&wdt->lock, flags);
	writel(WDT_LOCK_KEY, wdt->base + WDT_LOCK);
	writel(0, wdt->base + WDT_CTRL);
	writel(0, wdt->base + WDT_LOCK);
	spin_unlock_irqrestore(&wdt->lock, flags);

	return 0;
}

static int fy01_wdt_ping(struct watchdog_device *wdd)
{
	struct fy01_wdt *wdt = watchdog_get_drvdata(wdd);
	unsigned long flags;

	spin_lock_irqsave(&wdt->lock, flags);
	writel(WDT_LOCK_KEY, wdt->base + WDT_LOCK);
	writel(wdd->timeout * wdt->rate, wdt->base + WDT_LOAD);
	writel(0, wdt->base + WDT_LOCK);
	spin_unlock_irqrestore(&wdt->lock, flags);

	return 0;
}

static int fy01_wdt_set_timeout(struct watchdog_device *wdd,
				unsigned int timeout)
{
	wdd->timeout = timeout;

	if (watchdog_active(wdd))
		return fy01_wdt_ping(wdd);

	return 0;
}

static unsigned int fy01_wdt_get_timeleft(struct watchdog_device *wdd)
{
	struct fy01_wdt *wdt = watchdog_get_drvdata(wdd);

	return readl(wdt->base + WDT_VALUE) / wdt->rate;
}

static int fy01_wdt_restart(struct watchdog_device *wdd, unsigned long action,
			    void *data)
{
	struct fy01_wdt *wdt = watchdog_get_drvdata(wdd);

	fy01_wdt_run(wdt, 1);

	return 0;
}

static const struct watchdog_info fy01_wdt_info = {
	.identity = "Molchip FY01 watchdog",
	.options = WDIOF_SETTIMEOUT | WDIOF_KEEPALIVEPING | WDIOF_MAGICCLOSE,
};

static const struct watchdog_ops fy01_wdt_ops = {
	.owner = THIS_MODULE,
	.start = fy01_wdt_start,
	.stop = fy01_wdt_stop,
	.ping = fy01_wdt_ping,
	.set_timeout = fy01_wdt_set_timeout,
	.get_timeleft = fy01_wdt_get_timeleft,
	.restart = fy01_wdt_restart,
};

static int fy01_wdt_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct fy01_wdt *wdt;
	struct clk *clk;

	wdt = devm_kzalloc(dev, sizeof(*wdt), GFP_KERNEL);
	if (!wdt)
		return -ENOMEM;

	wdt->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(wdt->base))
		return PTR_ERR(wdt->base);

	/* Both stay on: a restart needs them, and cannot sleep */
	clk = devm_clk_get_enabled(dev, "apb");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no bus clock\n");

	clk = devm_clk_get_enabled(dev, "wdt");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no counter clock\n");

	wdt->rate = clk_get_rate(clk);
	if (!wdt->rate)
		return dev_err_probe(dev, -EINVAL, "no counter clock rate\n");

	spin_lock_init(&wdt->lock);

	wdt->wdd.parent = dev;
	wdt->wdd.info = &fy01_wdt_info;
	wdt->wdd.ops = &fy01_wdt_ops;
	wdt->wdd.min_timeout = 1;
	wdt->wdd.max_timeout = U32_MAX / wdt->rate;
	wdt->wdd.timeout = WDT_DEFAULT_TIMEOUT;

	watchdog_init_timeout(&wdt->wdd, 0, dev);
	watchdog_set_nowayout(&wdt->wdd, nowayout);
	watchdog_set_restart_priority(&wdt->wdd, 128);
	watchdog_set_drvdata(&wdt->wdd, wdt);
	watchdog_stop_on_unregister(&wdt->wdd);

	/* The boot loader may have started it: take over with our timeout */
	if (readl(wdt->base + WDT_CTRL) & WDT_CTRL_RUN) {
		fy01_wdt_start(&wdt->wdd);
		set_bit(WDOG_HW_RUNNING, &wdt->wdd.status);
	}

	return devm_watchdog_register_device(dev, &wdt->wdd);
}

static const struct of_device_id fy01_wdt_of_match[] = {
	{ .compatible = "molchip,fy01-wdt" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_wdt_of_match);

static struct platform_driver fy01_wdt_driver = {
	.probe = fy01_wdt_probe,
	.driver = {
		.name = "fy01-wdt",
		.of_match_table = fy01_wdt_of_match,
	},
};
module_platform_driver(fy01_wdt_driver);

MODULE_DESCRIPTION("Molchip FY01 watchdog driver");
MODULE_LICENSE("GPL");
