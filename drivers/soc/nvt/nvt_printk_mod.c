#include <linux/module.h>
#include <linux/nvt_printk.h>

static struct platform_device *g_pdev;

static struct platform_driver nvt_printk_test_mod_driver = {
	.driver = {
		.name = "prk_mod",
	},
};

static int __init nvt_printk_mod_init(void)
{
	struct platform_device *pdev;

	pr_err("module init start\n");

	pdev = nvt_platform_bundle_simple(&nvt_printk_test_mod_driver);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	nvt_printk_register(&pdev->dev);

	g_pdev = pdev;

	nvt_info_probe(&pdev->dev, "mod info\n");
	nvt_dbg(&pdev->dev, "mod dbg\n");

	pr_err("module init end\n");
	return 0;
}

static void __exit nvt_printk_mod_exit(void)
{
}

module_init(nvt_printk_mod_init);
module_exit(nvt_printk_mod_exit);
