/*
 * nvt_ahbc.c - Novatek AHBC Barrier controller driver.
 *
 * Copyright (C) 2019 Novatek Inc.
 *
 */
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/dma-mapping.h>
#include <plat/nvt_ahbc.h>

unsigned int _AHBC_REGIOBASE;
#define AHBC_GETREG(ofs)           readl((void __iomem *)(_AHBC_REGIOBASE + ofs))
#define AHBC_SETREG(ofs, value)    writel(value, (void __iomem *)(_AHBC_REGIOBASE + ofs))
#define CONTROL_OFS                0x00
#define STATUS_OFS                 0x04
#define TARGET_ADDRESS_OFS         0x08
#define TARGET_DATA_OFS            0x0C
#define PIO_PORT_OFS               0xF0

struct ahbc_dev {
	struct device *dev;
	struct clk *clk;
};

u32 ahbc_trigger_read(void)
{
	return AHBC_GETREG(PIO_PORT_OFS);
}
EXPORT_SYMBOL(ahbc_trigger_read);

static void nvt_ahbc_hwinit(dma_addr_t dma_data_buff_pa)
{
	AHBC_SETREG(TARGET_ADDRESS_OFS, dma_data_buff_pa);
	AHBC_SETREG(CONTROL_OFS, 0x1);
}

static int nvt_ahbc_probe(struct platform_device *pdev)
{
	struct ahbc_dev *ahbc;
	struct resource *res = NULL;
	unsigned char *data_buff;
	dma_addr_t dma_data_buff_pa;

	ahbc = devm_kzalloc(&pdev->dev, sizeof(*ahbc), GFP_KERNEL);
	if (!ahbc)
		return -ENOMEM;

	ahbc->dev = &pdev->dev;

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		dev_err(ahbc->dev, "found no memory resource\n");
		return -EINVAL;
	}

	_AHBC_REGIOBASE = (u32) ioremap_nocache(res->start, resource_size(res));
	if (unlikely(_AHBC_REGIOBASE == 0)) {
		pr_err("%s fails: ioremap_nocache fail\n", __FUNCTION__);
		release_mem_region(res->start, resource_size(res));
		return -1;
	}

	ahbc->clk = devm_clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (IS_ERR(ahbc->clk))
		ahbc->clk = NULL;
	else
		clk_prepare_enable(ahbc->clk);

	data_buff = dma_alloc_coherent(&pdev->dev, 1, &dma_data_buff_pa, 
					GFP_KERNEL);
	if (!data_buff) {
		pr_err("fail to request dma buffer\n");
		return -1;
	}

	nvt_ahbc_hwinit(dma_data_buff_pa);

	platform_set_drvdata(pdev, ahbc);

	return 0;
}

static int nvt_ahbc_remove(struct platform_device *pdev)
{
	struct ahbc_dev *ahbc = platform_get_drvdata(pdev);

	if (ahbc->clk)
		clk_disable_unprepare(ahbc->clk);

	return 0;
}

#ifdef CONFIG_OF
static const struct of_device_id nvt_ahbc_dt_ids[] = {
	{ .compatible = "nvt,nvt_ahbc" },
	{},
};
#endif

static struct platform_driver nvt_ahbc_driver = {
	.driver = {
		.name = "nvt_ahbc",
		.of_match_table = of_match_ptr(nvt_ahbc_dt_ids),
	},
	.probe = nvt_ahbc_probe,
	.remove = nvt_ahbc_remove,
};

static int __init nvt_ahbc_init(void)
{
	return platform_driver_register(&nvt_ahbc_driver);
}

arch_initcall_sync(nvt_ahbc_init);
