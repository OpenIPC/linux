/*
 * Novatek thermal driver.
 *
 * Copyright (C) 2018 Novatek Microelectronics Corp.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 */

#include <linux/clk.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/thermal.h>
#include <plat/efuse_protected.h>
#include <plat/thermal_int.h>
#include <linux/slab.h>
#include <linux/soc/nvt/rcw_macro.h>
#ifdef CONFIG_PM
#include <linux/soc/nvt/nvt-info.h>
#endif

static void __iomem *thermal_regbase = NULL;
static unsigned long thermal_trim = 0;

struct nvt_thermal_dev {
	void __iomem    *reg_base;
	struct clk      *clk;
	unsigned long   trim_value;
};

static const struct of_device_id nvt_thermal_id_table[] = {
	{ .compatible = "nvt,thermal" },
	{}
};
MODULE_DEVICE_TABLE(of, nvt_thermal_id_table);

#define THERMAL_CONFIG_REG_OFS  0x00
#define THERMAL_CONTROL_REG_OFS 0x04
#define THERMAL_DATA_REG_OFS    0x08
#define THERMAL_ACTIVE_BITMASK  0x0B
#define THERMAL_CHOPPER_BIT     0x05

#if (defined CONFIG_NVT_IVOT_PLAT_NA51102 || defined CONFIG_NVT_IVOT_PLAT_NS02201)
//530, 690
#define TEMP_MULTI        954
#define TEMP_BASE         30
#define EXTRACT_BIT_MASK  0xFF
#define HIGH_THRESHOLD    110
#define LOW_THRESHOLD     70
#elif (defined CONFIG_NVT_IVOT_PLAT_NS02301 || defined CONFIG_NVT_IVOT_PLAT_NS02501) 
//567
#define TEMP_MULTI        500
#define TEMP_BASE         30
#define EXTRACT_BIT_MASK  0x1FF
#define HIGH_THRESHOLD    221
#define LOW_THRESHOLD     161
#else
//331, 336
#define TEMP_MULTI        1319
#define TEMP_BASE         30
#define EXTRACT_BIT_MASK  0x3FF
#define HIGH_THRESHOLD    271
#define LOW_THRESHOLD     191
#endif
static BOOL useChopper = FALSE;

#if IS_BUILTIN(CONFIG_NVTIVOT_THERMAL)
EXPORT_SYMBOL(nvt_thermal_get_temp);

int nvt_thermal_get_temp(int *temp)
{
    long long temp_value;
    
	temp_value = ioread32(thermal_regbase + THERMAL_DATA_REG_OFS);
	if (temp_value < 0) {
		pr_err("thermal get tmp error: read invalid temp value\r\n");
        return -ENODEV;
    }

	temp_value = temp_value - thermal_trim;
    
    *temp = temp_value * TEMP_MULTI;
	*temp = *temp / 1000 + TEMP_BASE;

	temp_value = 0;
	return 0;
}
#endif

static int thermal_get_temp(struct thermal_zone_device *thml_zdev, int *temp)
{
	struct nvt_thermal_dev *stdev;
	long long temp_value;

	stdev = thml_zdev->devdata;
	if (!stdev) {
		pr_err("thermal get temp error: stdev is null\r\n");
		return -1;
	}

	temp_value = ioread32(stdev->reg_base + THERMAL_DATA_REG_OFS);
	if (temp_value < 0) {
		stdev = NULL;
		pr_err("thermal get tmp error: read invalid temp value\r\n");
        return -ENODEV;
    }

	temp_value = temp_value - stdev->trim_value;

    *temp = temp_value * TEMP_MULTI;
	*temp = *temp / 1000 + TEMP_BASE;

	stdev = NULL;
	return 0;
}

static struct thermal_zone_device_ops ops = {
	.get_temp = thermal_get_temp,
};


static int thermal_enable(struct thermal_zone_device *thml_zdev, BOOL en)
{
	struct nvt_thermal_dev *stdev;

	stdev = thml_zdev->devdata;
	if (!stdev) {
		pr_err("set thermal enable error: stdev is null\r\n");
		return -1;
	}

	if (en) {
		iowrite32(THERMAL_ACTIVE_BITMASK | (useChopper << THERMAL_CHOPPER_BIT), stdev->reg_base + THERMAL_CONTROL_REG_OFS);
	} else {
		iowrite32(0x0, stdev->reg_base + THERMAL_CONTROL_REG_OFS);
	}

	stdev = NULL;
	return 0;
}

static int thermal_is_enable(struct thermal_zone_device *thml_zdev)
{
	struct nvt_thermal_dev *stdev;
	int ret;

	stdev = thml_zdev->devdata;
	if (!stdev) {
		pr_err("chk thermal enable error: stdev is null\r\n");
		return -1;
	}
	ret = 0;

	((ioread32(stdev->reg_base + THERMAL_CONTROL_REG_OFS)) & THERMAL_ACTIVE_BITMASK) ? (ret = 1) : (ret = 0);

	stdev = NULL;
	return ret;
}

static int nvt_thermal_probe(struct platform_device *pdev)
{
	struct thermal_zone_device *thml_zdev; 
	struct nvt_thermal_dev *stdev;
	struct resource *resource;
	u32 default_trim;
	s32 result;
	u16 data;
	int ret;

	thml_zdev = NULL;
	stdev = NULL;
	resource = NULL;
	default_trim = 0;
	result = EFUSE_INVALIDATE_ERR;
	data = 0;
	ret = 0;

	stdev = devm_kzalloc(&pdev->dev, sizeof(*stdev), GFP_KERNEL);
	if (!stdev) {
		dev_err(&pdev->dev, "%s: stdev malloc fail\r\n", __func__);
		return -ENOMEM;
	}

	ret = of_property_read_u32(pdev->dev.of_node, "default_trim", &default_trim);
	if (ret) {
		pr_warn("%s: %s not found default_trim dts node\r\n", __func__, dev_name(&pdev->dev));
	}

	resource = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!resource) {
		dev_err(&pdev->dev, "%s: no mem resource\r\n", __func__);
		ret = -ENODEV;
		goto FAIL_FREE_BUF;
	}

	stdev->reg_base = devm_ioremap_resource(&pdev->dev, resource);
	if (IS_ERR(stdev->reg_base)) {
		dev_err(&pdev->dev, "%s: ioremap error\n", __func__);
		ret = PTR_ERR(stdev->reg_base);
		goto FAIL_FREE_REMAP;
	}
    thermal_regbase = (stdev->reg_base);

	// efuse flow
	#ifdef CONFIG_NVT_OTP_SUPPORT
	result = efuse_readParamOps(EFUSE_THERMAL_TRIM_DATA, &data);
	#else
	pr_alert("CONFIG_NVT_OTP_SUPPORT is disabled, use default trim\r\n");
	result = -1;
	#endif
	if (result == EFUSE_SUCCESS) {
		data = data & EXTRACT_BIT_MASK;
		if (data > HIGH_THRESHOLD || data < LOW_THRESHOLD) {
			pr_err(" Thermal Trim data range error THERMAL > %d or THERMAL < %d ==> [%d]\r\n", (int)HIGH_THRESHOLD, (int)LOW_THRESHOLD, (int)data);
			#if (defined CONFIG_NVT_IVOT_PLAT_NS02301 || defined CONFIG_NVT_IVOT_PLAT_NS02501) 
			pr_err(" Use chopper mode\r\n");
			useChopper = TRUE;
			stdev->trim_value = 191;
			#else
			stdev->trim_value = default_trim;
			pr_err(" Use default trim = %d\r\n", stdev->trim_value);
			#endif
		} else {
			pr_err(" Thermal trim ok = [%d]\r\n", (int)data);
			stdev->trim_value = data ;
		}
	} else {
		#if (defined CONFIG_NVT_IVOT_PLAT_NS02301 || defined CONFIG_NVT_IVOT_PLAT_NS02501) 
		pr_err(" Not found out thermal trim, use chopper mode\r\n");
		useChopper = TRUE;
		stdev->trim_value = 191;
		#else
		pr_err(" Not found out thermal trim, use default = %d\r\n", default_trim);
		stdev->trim_value = default_trim;
		#endif
	}
    thermal_trim = stdev->trim_value;

	// register thermal subsystem
	thml_zdev = thermal_zone_device_register("nvt_thermal", 0, 0, stdev, &ops, NULL, 0, 0);
	if (IS_ERR(thml_zdev)) {
		dev_err(&pdev->dev, "%s: thermal zone device register error\n", __func__);
		ret = PTR_ERR(thml_zdev);
		
		goto FAIL_FREE_REMAP;
	}

	// enable thermal clock
	stdev->clk = clk_get(&pdev->dev, dev_name(&pdev->dev));
	if (!IS_ERR(stdev->clk)) {
		clk_prepare(stdev->clk);
		clk_enable(stdev->clk);
	} else {
		pr_err("%s: %s clk not found\n", __func__, dev_name(&pdev->dev));
		goto FAIL_CLK_GET;
	}

	// start thermal
	thermal_enable(thml_zdev, TRUE);

	platform_set_drvdata(pdev, thml_zdev);
	dev_info(&thml_zdev->device, "thermal_ctrl = 0x%08x\r\n", ioread32(stdev->reg_base + THERMAL_CONTROL_REG_OFS));
	dev_info(&thml_zdev->device, "tempature    = 0x%08x\r\n", ioread32(stdev->reg_base + THERMAL_DATA_REG_OFS));
	return 0;

FAIL_CLK_GET:
	thermal_enable(thml_zdev, FALSE);
	thermal_zone_device_unregister(thml_zdev);
	
FAIL_FREE_REMAP:
	release_mem_region(resource->start, resource_size(resource));
	
FAIL_FREE_BUF:
	thml_zdev = NULL;
	stdev = NULL;
	resource = NULL;
	thermal_regbase = NULL;
	return ret;
}

static int nvt_thermal_remove(struct platform_device *pdev)
{
	struct thermal_zone_device *thml_zdev;
	struct nvt_thermal_dev	   *stdev;

	thml_zdev = platform_get_drvdata(pdev);
	if (!thml_zdev) {
		pr_err("nvt thermal thml_zdev is null !!\r\n");
        return -ENODEV;
	}

	stdev = thml_zdev->devdata;
	if (!stdev) {
		thml_zdev = NULL;
		pr_err("nvt thermal stdev is null !!\r\n");
		return -ENODEV;
	}

	if (thermal_is_enable(thml_zdev) == 1) {
		//thermal disable 
		thermal_enable(thml_zdev , FALSE);
		clk_disable(stdev->clk);
	} 
	clk_unprepare(stdev->clk);

	thermal_zone_device_unregister(thml_zdev);
	thml_zdev = NULL;
	stdev = NULL;
	thermal_regbase = NULL;
	return 0;
}

#ifdef CONFIG_PM
static int nvt_thermal_suspend(struct device *dev)
{
	struct thermal_zone_device *thml_zdev; 
	struct nvt_thermal_dev	   *stdev;

	thml_zdev = dev_get_drvdata(dev);
	if (!thml_zdev) {
        pr_err("nvt thermal thml_zdev is null !!\r\n");
        return -ENODEV;
    }

	stdev = thml_zdev->devdata;
	if (!stdev) {
		thml_zdev = NULL;
		pr_err("nvt thermal stdev is null !!\r\n");
		return -ENODEV;
	}

	//pr_err("thermal suspend start\n");
	if (!nvt_get_suspend_mode()) {
		goto SUSPEND_FINISH;
	}

	if (thermal_is_enable(thml_zdev) == 1) {
		//thermal disable 
		thermal_enable(thml_zdev , FALSE);
		clk_disable(stdev->clk);
	} 
	clk_unprepare(stdev->clk);

SUSPEND_FINISH:
	thml_zdev = NULL;
	stdev = NULL;
	//pr_err("thermal suspend finish\n");
	return 0;
}

static int nvt_thermal_resume(struct device *dev)
{
	struct thermal_zone_device *thml_zdev;
	struct nvt_thermal_dev	   *stdev;

	thml_zdev = dev_get_drvdata(dev); 
	if (!thml_zdev) {
        pr_err("nvt thermal thml_zdev is null !!\r\n");
        return -ENODEV;
    }

	stdev = thml_zdev->devdata;
	if (!stdev) {
		thml_zdev = NULL;
		pr_err("nvt thermal stdev is null !!\r\n");
		return -ENODEV;
	}

	//pr_err("thermal resume start\n");
	if (!nvt_get_suspend_mode()) {
		goto RESUME_FINISH;
	}

	//thermal enable 
	clk_prepare(stdev->clk);
	clk_enable(stdev->clk);
	thermal_enable(thml_zdev , TRUE);

RESUME_FINISH:
	thml_zdev = NULL;
	stdev = NULL;
	//pr_err("thermal resume finish\n");
	return 0;
}
static const struct dev_pm_ops nvt_thermal_pm = {
	.suspend        = nvt_thermal_suspend,
	.resume         = nvt_thermal_resume,
};

#define nvt_thermal_pm_ops (&nvt_thermal_pm)
#else
#define nvt_thermal_pm_ops NULL
#endif


static struct platform_driver nvt_thermal_driver = {
	.probe = nvt_thermal_probe,
	.remove = nvt_thermal_remove,
	.driver = {
		.name = "nvt_thermal",
		.of_match_table = nvt_thermal_id_table,
		.pm             = nvt_thermal_pm_ops,
	},
};

module_platform_driver(nvt_thermal_driver);

MODULE_AUTHOR("Steven Wang");
MODULE_DESCRIPTION("Novatek thermal driver");
MODULE_LICENSE("GPL");
MODULE_VERSION("01.00.17");