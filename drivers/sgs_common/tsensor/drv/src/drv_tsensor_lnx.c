/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 *
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/clk-provider.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/version.h>
#include <linux/kthread.h>
#include <linux/thermal.h>
#include <hal_tsensor.h>
#include <ms_platform.h>

#define SGS_THERMAL_CRITICAL_THRESHOLD (120000)

struct sgs_thermal_priv
{
    struct hal_tsensor_data     hal_data;
    struct thermal_zone_device *tzd;
    struct mutex                lock;
    struct device *             dev;
    bool                        warmup;
};

static int sgs_thermal_get_temp(void *data, int *temp)
{
    struct sgs_thermal_priv *priv = data;

    if (!priv->tzd)
        return -EAGAIN;

    mutex_lock(&priv->lock);
    *temp = hal_tsensor_get_temp(&priv->hal_data) * 1000;
    mutex_unlock(&priv->lock);

    return 0;
}

static const struct thermal_zone_of_device_ops sgs_of_thermal_ops = {
    .get_temp = sgs_thermal_get_temp,
};

static int sgs_thermal_probe(struct platform_device *pdev)
{
    struct sgs_thermal_priv *priv;
    struct clk *             clk = NULL;
    struct resource          res;
    int                      trip;
    int                      trip_temp = 0;
    enum thermal_trip_type   type;
    int                      ret;

    priv = devm_kzalloc(&pdev->dev, sizeof(*priv), GFP_KERNEL);
    if (!priv)
        return -ENOMEM;

    ret = of_address_to_resource(pdev->dev.of_node, 0, &res);
    if (ret == 0)
        priv->hal_data.reg_base_pmsar = (u64)IO_ADDRESS(res.start);
    else
        goto err;

    ret = of_address_to_resource(pdev->dev.of_node, 1, &res);
    if (ret == 0)
        priv->hal_data.reg_base_pmsleep = (u64)IO_ADDRESS(res.start);
    else
        goto err;

    ret = of_address_to_resource(pdev->dev.of_node, 2, &res);
    if (ret == 0)
        priv->hal_data.reg_base_otp = (u64)IO_ADDRESS(res.start);
    else
        goto err;

    clk = of_clk_get((&pdev->dev)->of_node, 0);
    if (!IS_ERR_OR_NULL(clk) && !__clk_is_enabled(clk))
    {
        clk_prepare_enable(clk);
    }

    mutex_init(&priv->lock);

    priv->tzd = thermal_zone_of_sensor_register(&pdev->dev, 0, priv, &sgs_of_thermal_ops);

    if (IS_ERR(priv->tzd))
    {
        ret = PTR_ERR(priv->tzd);
        dev_err(&pdev->dev, "failed to register sensor: %d\n", ret);
        goto err;
    }

    if (priv->tzd->tzp->slope == 0)
    {
        thermal_zone_of_sensor_unregister(&pdev->dev, priv->tzd);
        dev_err(&pdev->dev, "coefficients of sensor is invalid\n");
        ret = -EINVAL;
        goto err;
    }

    for (trip = 0; trip < priv->tzd->trips; trip++)
    {
        priv->tzd->ops->get_trip_temp(priv->tzd, trip, &trip_temp);
        priv->tzd->ops->get_trip_type(priv->tzd, trip, &type);

        if (type == THERMAL_TRIP_CRITICAL && trip_temp > SGS_THERMAL_CRITICAL_THRESHOLD)
        {
            panic("ERROR: CRITICAL temperature over %d C!!!\n", SGS_THERMAL_CRITICAL_THRESHOLD / 1000);
        }
    }

    priv->dev = &pdev->dev;
    platform_set_drvdata(pdev, priv);

    return 0;

err:
    return ret;
}

static int sgs_thermal_exit(struct platform_device *pdev)
{
    // struct sgs_thermal_priv *priv = platform_get_drvdata(pdev);

    return 0;
}

static const struct of_device_id sgs_thermal_id_table[] = {{.compatible = "sgs,thermal"}, {}};
MODULE_DEVICE_TABLE(of, sgs_thermal_id_table);

#ifdef CONFIG_PM_SLEEP
static int sgs_thermal_suspend(struct device *dev)
{
    // struct sgs_thermal_priv *priv = dev_get_drvdata(dev);
    return 0;
}

static int sgs_thermal_resume(struct device *dev)
{
    int                      temp;
    struct sgs_thermal_priv *priv = dev_get_drvdata(dev);

    // Drop first value due to one adc need cost 8ch*8.9usec.
    sgs_thermal_get_temp(priv, &temp);

    return 0;
}
#endif

static SIMPLE_DEV_PM_OPS(sgs_thermal_pm_ops, sgs_thermal_suspend, sgs_thermal_resume);

static struct platform_driver sgs_thermal_driver = {
    .probe  = sgs_thermal_probe,
    .remove = sgs_thermal_exit,
    .driver =
        {
            .name           = "sgs_thermal",
            .of_match_table = sgs_thermal_id_table,
            .pm             = &sgs_thermal_pm_ops,
        },
};
module_platform_driver(sgs_thermal_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Sgs thermal driver");
MODULE_AUTHOR("SGS");
