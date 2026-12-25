/*
 * gyro_spi.c- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
 *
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
 */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spi/spi.h>
#include <linux/of.h>
#include "gyro_core.h"
#include "gyro.h"

static struct gyro_dev *tmp_gyro_dev;

int gyro_spi_read_regs(struct gyro_dev *dev, u8 reg, void *val, int len)
{
    struct spi_device * spi = container_of(dev->transfer_dev, struct spi_device, dev);
    struct spi_message  msg;
    u8                  tx_reg = 0x80 | reg;
    struct spi_transfer t[]    = {{.rx_buf = NULL, .tx_buf = &tx_reg, .len = 1},
                               {.rx_buf = val, .tx_buf = NULL, .len = len}};
    int                 ret;
    spi_message_init(&msg);
    spi_message_add_tail(&t[0], &msg);
    spi_message_add_tail(&t[1], &msg);
    ret = spi_sync(spi, &msg);
    return ret;
}

int gyro_spi_read_reg(struct gyro_dev *dev, u8 reg, u8 *val)
{
    return gyro_spi_read_regs(dev, reg, val, 1);
}

int gyro_spi_write_reg(struct gyro_dev *dev, u8 reg, u8 val)
{
    struct spi_device * spi = container_of(dev->transfer_dev, struct spi_device, dev);
    struct spi_message  msg;
    struct spi_transfer t[] = {{.rx_buf = NULL, .tx_buf = &reg, .len = 1}, {.rx_buf = NULL, .tx_buf = &val, .len = 1}};
    int                 ret;
    spi_message_init(&msg);
    spi_message_add_tail(&t[0], &msg);
    spi_message_add_tail(&t[1], &msg);
    ret = spi_sync(spi, &msg);
    return ret;
}

static struct gyro_reg_ops spi_reg_ops = {
    .read_regs = gyro_spi_read_regs,
    .read_reg  = gyro_spi_read_reg,
    .write_reg = gyro_spi_write_reg,
};

static int gyro_spi_probe(struct spi_device *spi)
{
    int ret = 0;

    ret = spi_setup(spi);
    if (ret != 0)
    {
        GYRO_ERR("gyro spi_setup failed.");
        return ret;
    }
    tmp_gyro_dev->transfer_dev = &spi->dev;

    GYRO_DBG("spi clk setting [%u]Hz\n", spi->max_speed_hz);
    GYRO_DBG("gyro spi probe");
    return 0;
}

static int gyro_spi_remove(struct spi_device *spi)
{
    tmp_gyro_dev->transfer_dev = NULL;
    GYRO_DBG("gyro spi remove");
    return 0;
}

static const struct spi_device_id gyro_spi_id[] = {
    {"gyro", 0},
    {},
};
MODULE_DEVICE_TABLE(spi, gyro_spi_id);

static const struct of_device_id gyro_spi_of_match[] = {
    {.compatible = "sstar,gyro_spi"},
    {},
};
MODULE_DEVICE_TABLE(of, gyro_spi_of_match);

static struct spi_driver gyro_spi_driver = {
    .probe  = gyro_spi_probe,
    .remove = gyro_spi_remove,
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "gyro",
            .of_match_table = of_match_ptr(gyro_spi_of_match),
        },
    .id_table = gyro_spi_id,
};

int gyro_transfer_init(struct gyro_dev *dev)
{
    int ret      = 0;
    tmp_gyro_dev = dev;

    ret = spi_register_driver(&gyro_spi_driver);
    if (0 != ret)
    {
        GYRO_ERR("Spi Register driver error.");
        goto err_spi_register_driver;
    }

    dev->reg_ops = &spi_reg_ops;
    GYRO_DBG("Gyro spi init");
    return 0;

err_spi_register_driver:
    return ret;
}

void gyro_transfer_deinit(struct gyro_dev *dev)
{
    dev->reg_ops = NULL;
    spi_unregister_driver(&gyro_spi_driver);
    tmp_gyro_dev = NULL;
    GYRO_DBG("Gyro spi deinit");
}

MODULE_LICENSE("GPL");
