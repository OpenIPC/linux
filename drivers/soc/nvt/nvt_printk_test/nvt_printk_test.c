#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_device.h>
#include <linux/debugfs.h>
#include <linux/printk.h>
#include <linux/delay.h>
#include <linux/nvt_printk.h>

static void func1(struct device *dev)
{
	nvt_info(dev, "func1\n");
	nvt_dbg(dev, "func1 debug message\n");
}

static void func2(struct device *dev)
{
	nvt_info(dev, "func2\n");
	nvt_dbg(dev, "func2 debug message 1\n");
	nvt_dbg(dev, "func2 debug message 2\n");
}

static void func3(struct device *dev)
{
	nvt_info(dev, "func3\n");
	nvt_dbg(dev, "func3 debug message 1\n");
	nvt_dbg(dev, "func3 debug message 2\n");
	nvt_dbg(dev, "func3 debug message 3\n");
}

static void func4(struct device *dev)
{
	nvt_notice(dev, "single notice\n");
}

static void func5(struct device *dev)
{
	nvt_info(dev, "single info\n");
}

static void func6(struct device *dev)
{
	nvt_notice(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
	nvt_info(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
}

static void func7(struct device *dev)
{
	int i;

	for (i = 0; i < 20; i++) {
		nvt_notice(dev, "notice (%d secs)\n", i);
		ssleep(1);
	}
}

static void func8(struct device *dev)
{
	int i;

	for (i = 0; i < 10; i++) {
		if (i % 2)
			nvt_info(dev, "info (%d.5 secs)\n", (i / 2));
		else
			nvt_info(dev, "info (%d.0 secs)\n", (i / 2));
		msleep(500);
	}
}

static void func9(struct device *dev)
{
	nvt_emerg(dev, "emergency message\n");
	nvt_emerg(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
	nvt_alert(dev, "alert message\n");
	nvt_alert(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
	nvt_crit(dev, "critical message\n");
	nvt_crit(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
	nvt_err(dev, "error message\n");
	nvt_err(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
	nvt_warn(dev, "warning message\n");
	nvt_warn(dev,
	   "112345678921234567893123456789412345678951234567896123456789---\n");
}

static void func10(struct device *dev)
{
	int i;

	for (i = 0; i < 5; i++)
		nvt_dbg_profile(dev, "dbg_profile %d\n", i);
}

static int g_dev_id;
static struct platform_device *g_pdev[3];

static int nvt_printk_debugfs_select(void *data, u64 value)
{
	g_dev_id = value;
	return 0;
}

static int nvt_printk_debugfs_cmd(void *data, u64 value)
{
	u32 cmd = value;

	switch (cmd) {
		case 1: func1(&g_pdev[g_dev_id]->dev); break;
		case 2: func2(&g_pdev[g_dev_id]->dev); break;
		case 3: func3(&g_pdev[g_dev_id]->dev); break;
		case 4: func4(&g_pdev[g_dev_id]->dev); break;
		case 5: func5(&g_pdev[g_dev_id]->dev); break;
		case 6: func6(&g_pdev[g_dev_id]->dev); break;
		case 7: func7(&g_pdev[g_dev_id]->dev); break;
		case 8: func8(&g_pdev[g_dev_id]->dev); break;
		case 9: func9(&g_pdev[g_dev_id]->dev); break;
		case 10: func10(&g_pdev[g_dev_id]->dev); break;
	}

	return 0;
}

static struct dentry *dfs;
DEFINE_SIMPLE_ATTRIBUTE(cmd_fops, NULL, nvt_printk_debugfs_cmd, "%llu\n");
DEFINE_SIMPLE_ATTRIBUTE(select_fops, NULL, nvt_printk_debugfs_select, "%llu\n");

static int nvt_printk_test_init_debugfs(void)
{
	struct dentry *d;

	dfs = debugfs_create_dir("nvt_printk_test", 0);
	if (!dfs)
		return -EINVAL;

	d = debugfs_create_file("cmd", 0222, dfs, 0, &cmd_fops);
	if (!d)
		return -EINVAL;

	d = debugfs_create_file("select", 0222, dfs, 0, &select_fops);
	if (!d)
		return -EINVAL;

	return 0;
}

static struct platform_driver nvt_printk_test_driver2 = {
	.driver = {
		.name = "prk2",
	},
};

static struct platform_driver nvt_printk_test_driver1 = {
	.driver = {
		.name = "prk1",
	},
};

static struct platform_driver nvt_printk_test_driver0 = {
	.driver = {
		.name = "prk0",
	},
};

static int __init nvt_printk_test_init(void)
{
	int i;
	int ret;
	struct platform_device *pdev;

	pdev = nvt_platform_bundle_simple(&nvt_printk_test_driver0);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	nvt_printk_register(&pdev->dev);
	g_pdev[0] = pdev;

	pdev = nvt_platform_bundle_simple(&nvt_printk_test_driver1);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	nvt_printk_register(&pdev->dev);
	g_pdev[1] = pdev;

	pdev = nvt_platform_bundle_simple(&nvt_printk_test_driver2);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	nvt_printk_register(&pdev->dev);
	g_pdev[2] = pdev;

	pdev = g_pdev[0];

	for (i = 0; i < 4; i++)
		nvt_notice_probe(&pdev->dev, "notice_probe %d\n", i);

	for (i = 0; i < 4; i++)
		nvt_info_probe(&pdev->dev, "info_probe %d\n", i);

	for (i = 0; i < 4; i++)
		nvt_notice_free(&pdev->dev, "notice_free %d\n", i);

	for (i = 0; i < 4; i++)
		nvt_info_free(&pdev->dev, "info_free %d\n", i);

	for (i = 0; i < 5; i++)
		nvt_dbg_profile(&pdev->dev, "dbg_profile %d\n", i);

	ret = nvt_printk_test_init_debugfs();
	if (ret)
		return ret;

	/* nvt_printk_unregister(&pdev[0]->dev); */
	/* nvt_printk_unregister(&pdev[1]->dev); */
	/* nvt_printk_unregister(&pdev[2]->dev); */

	return 0;
}
device_initcall(nvt_printk_test_init);

#if 0
static const struct of_device_id nvt_printk_of_match[] = {
	{ .compatible = "nvt,nvt-printk", },
	{ /* sentinel */ },
};
MODULE_DEVICE_TABLE(of, nvt_printk_of_match);

static int nvt_printk_probe(struct platform_device *pdev)
{
	const struct of_device_id *match;
	int ret;

	match = of_match_device(nvt_printk_of_match, &pdev->dev);
	if (!match)
		return -ENODEV;

	nvt_printk_register(&pdev->dev);

	nvt_notice(&pdev->dev, "probe begin\n");

	ret = nvt_printk_test_init_debugfs();
	if (ret)
		return ret;

	nvt_notice(&pdev->dev, "probe end\n");

	g_pdev = pdev;
	return 0;
}

static int nvt_printk_remove(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver nvt_printk_driver_dts = {
	.driver = {
		.name = "prk",
		.owner = THIS_MODULE,
		.of_match_table = of_match_ptr(nvt_printk_of_match),
	},
	.probe = nvt_printk_probe,
	.remove = nvt_printk_remove,
};
module_platform_driver(nvt_printk_driver_dts);
#endif
