// SPDX-License-Identifier: GPL-2.0
/*
 * SD host of Ingenic SoCs with XBurst2 cores: a DesignWare SDHCI, its card
 * clock made in the CGU
 */

#include <linux/clk.h>
#include <linux/mfd/syscon.h>
#include <linux/mmc/host.h>
#include <linux/module.h>
#include <linux/regmap.h>
#include <linux/sizes.h>

#include "sdhci-pltfm.h"

/* Clock divider register in the CGU; the vendor sets this for slow clocks */
#define MSCCDR_SLOW		BIT(21)

#define SLOW_CLOCK		400000

#define BOUNDARY		SZ_128M
#define BOUNDARY_OK(addr, len) \
	(((addr) | (BOUNDARY - 1)) == (((addr) + (len) - 1) | (BOUNDARY - 1)))

struct sdhci_ingenic {
	struct clk *slow, *pll;
	struct regmap *cgu;
	unsigned int cdr;
};

static void sdhci_ingenic_set_clock(struct sdhci_host *host, unsigned int clock)
{
	struct sdhci_pltfm_host *pltfm = sdhci_priv(host);
	struct sdhci_ingenic *priv = sdhci_pltfm_priv(pltfm);
	bool slow = clock <= SLOW_CLOCK;
	int err;

	sdhci_set_clock(host, 0);
	if (!clock)
		return;

	clk_disable_unprepare(pltfm->clk);
	err = clk_set_parent(pltfm->clk, slow ? priv->slow : priv->pll);
	if (err)
		dev_err(mmc_dev(host->mmc), "can't select the clock source: %d\n",
			err);
	if (slow)
		regmap_set_bits(priv->cgu, priv->cdr, MSCCDR_SLOW);
	if (clk_set_rate(pltfm->clk, clock))
		dev_err(mmc_dev(host->mmc), "can't set %u Hz\n", clock);
	clk_prepare_enable(pltfm->clk);

	sdhci_set_clock(host, clock);
	host->mmc->actual_clock = clk_get_rate(pltfm->clk);
}

static void sdhci_ingenic_adma_write_desc(struct sdhci_host *host, void **desc,
					  dma_addr_t addr, int len,
					  unsigned int cmd)
{
	int first;

	if (len && !BOUNDARY_OK(addr, len)) {
		first = BOUNDARY - (addr & (BOUNDARY - 1));
		sdhci_adma_write_desc(host, desc, addr, first, cmd);
		addr += first;
		len -= first;
	}

	sdhci_adma_write_desc(host, desc, addr, len, cmd);
}

static const struct sdhci_ops sdhci_ingenic_ops = {
	.set_clock		= sdhci_ingenic_set_clock,
	.set_bus_width		= sdhci_set_bus_width,
	.reset			= sdhci_reset,
	.set_uhs_signaling	= sdhci_set_uhs_signaling,
	.adma_write_desc	= sdhci_ingenic_adma_write_desc,
};

static const struct sdhci_pltfm_data sdhci_ingenic_pdata = {
	.ops	= &sdhci_ingenic_ops,
	.quirks	= SDHCI_QUIRK_INVERTED_WRITE_PROTECT |
		  SDHCI_QUIRK_NO_ENDATTR_IN_NOPDESC |
		  SDHCI_QUIRK_NO_HISPD_BIT |
		  SDHCI_QUIRK_32BIT_DMA_ADDR |
		  SDHCI_QUIRK_32BIT_DMA_SIZE,
	.quirks2 = SDHCI_QUIRK2_NO_1_8_V,
};

static int sdhci_ingenic_probe(struct platform_device *pdev)
{
	/* The vendor's: 24 MHz timeout clock, 200 MHz base, ADMA2, 8 bits */
	u32 caps = 0x276dc898, caps1 = 0;
	struct device *dev = &pdev->dev;
	struct sdhci_pltfm_host *pltfm;
	struct sdhci_ingenic *priv;
	struct sdhci_host *host;
	int err;

	host = sdhci_pltfm_init(pdev, &sdhci_ingenic_pdata, sizeof(*priv));
	if (IS_ERR(host))
		return PTR_ERR(host);

	pltfm = sdhci_priv(host);
	priv = sdhci_pltfm_priv(pltfm);
	host->adma_table_cnt += DIV_ROUND_UP(SZ_128K * SDHCI_MAX_SEGS, BOUNDARY);

	priv->cgu = syscon_regmap_lookup_by_phandle_args(dev->of_node,
							 "ingenic,cgu", 1,
							 &priv->cdr);
	if (IS_ERR(priv->cgu))
		return dev_err_probe(dev, PTR_ERR(priv->cgu), "no CGU\n");

	pltfm->clk = devm_clk_get(dev, "mmc");
	priv->slow = devm_clk_get(dev, "ext");
	priv->pll = devm_clk_get(dev, "pll");
	err = PTR_ERR_OR_ZERO(pltfm->clk) ?: PTR_ERR_OR_ZERO(priv->slow) ?:
	      PTR_ERR_OR_ZERO(priv->pll);
	if (err)
		return dev_err_probe(dev, err, "no clocks\n");

	/* The T40 has no slow source: it divides the PLL to some 1.2 MHz */
	if (!clk_has_parent(pltfm->clk, priv->slow))
		priv->slow = priv->pll;

	err = clk_prepare_enable(pltfm->clk);
	if (err)
		return err;

	__sdhci_read_caps(host, NULL, &caps, &caps1);

	err = mmc_of_parse(host->mmc);
	if (err)
		goto err_clk;

	err = sdhci_add_host(host);
	if (err)
		goto err_clk;

	return 0;

err_clk:
	clk_disable_unprepare(pltfm->clk);
	return err;
}

static const struct of_device_id sdhci_ingenic_of_match[] = {
	{ .compatible = "ingenic,a1-sdhci" },
	{ }
};
MODULE_DEVICE_TABLE(of, sdhci_ingenic_of_match);

static struct platform_driver sdhci_ingenic_driver = {
	.probe	= sdhci_ingenic_probe,
	.remove	= sdhci_pltfm_remove,
	.driver	= {
		.name		= "sdhci-ingenic",
		.probe_type	= PROBE_PREFER_ASYNCHRONOUS,
		.of_match_table	= sdhci_ingenic_of_match,
	},
};
module_platform_driver(sdhci_ingenic_driver);

MODULE_DESCRIPTION("Ingenic XBurst2 SDHCI driver");
MODULE_LICENSE("GPL");
