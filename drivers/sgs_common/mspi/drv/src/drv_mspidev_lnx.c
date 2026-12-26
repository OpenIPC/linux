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

#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/list.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/compat.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/acpi.h>
#include <linux/spi/spi.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <drv_mspi.h>

struct mspidev_data
{
    dev_t        devt;
    struct mutex buf_lock;
    unsigned     users;
    spinlock_t   spi_lock;
    u8 *         tx_buffer;
    u8 *         rx_buffer;

    struct spi_device *spi;
    struct list_head   device_entry;
    u32                speed_hz;
};

#define SGS_SPI_MODE_MASK                                                                                         \
    (SPI_CS_HIGH | SPI_CPOL | SPI_CPHA | SPI_3WIRE | SPI_NO_CS | SPI_LOOP | SPI_READY | SPI_TX_DUAL | SPI_RX_QUAD \
     | SPI_TX_QUAD | SPI_RX_DUAL | SPI_LSB_FIRST)

static DEFINE_MUTEX(sgs_spidev_list_lock);
static LIST_HEAD(sgs_spidev_list);

static unsigned sgs_bufsize = 4096;
module_param(sgs_bufsize, uint, S_IRUGO);
MODULE_PARM_DESC(sgs_bufsize, "MSPI supports maximum number of transmitted bytes");

static ssize_t drv_mspidev_sync(struct mspidev_data *data, struct spi_message *msg)
{
    int                ret;
    struct spi_device *dev;

    spin_lock_irq(&data->spi_lock);
    dev = data->spi;
    spin_unlock_irq(&data->spi_lock);

    if (dev == NULL)
    {
        ret = -ESHUTDOWN;
    }
    else
    {
        ret = spi_sync(dev, msg);
    }

    if (ret == 0)
    {
        ret = msg->actual_length;
    }

    return ret;
}

static inline ssize_t drv_mspidev_sync_write(struct mspidev_data *data, size_t size)
{
    struct spi_message  msg;
    struct spi_transfer transfer = {
        .tx_buf   = data->tx_buffer,
        .len      = size,
        .speed_hz = data->speed_hz,
    };

    spi_message_init(&msg);
    spi_message_add_tail(&transfer, &msg);
    return drv_mspidev_sync(data, &msg);
}

static inline ssize_t drv_mspidev_sync_read(struct mspidev_data *data, size_t size)
{
    struct spi_message  msg;
    struct spi_transfer transfer = {
        .rx_buf   = data->rx_buffer,
        .len      = size,
        .speed_hz = data->speed_hz,
    };

    spi_message_init(&msg);
    spi_message_add_tail(&transfer, &msg);
    return drv_mspidev_sync(data, &msg);
}

ssize_t drv_spidev_read(struct mspidev_data *data, char *buf, size_t count)
{
    ssize_t ret = 0;

    if (count > sgs_bufsize)
    {
        return -EMSGSIZE;
    }

    mutex_lock(&data->buf_lock);
    ret = drv_mspidev_sync_read(data, count);
    if (ret > 0)
    {
        memcpy((void *)buf, (void *)data->rx_buffer, ret);
    }
    mutex_unlock(&data->buf_lock);

    return ret;
}

ssize_t drv_spidev_write(struct mspidev_data *data, const char *buf, size_t count)
{
    ssize_t ret = 0;

    /* chipselect only toggles at start or end of operation */
    if (count > sgs_bufsize)
    {
        return -EMSGSIZE;
    }

    mutex_lock(&data->buf_lock);
    memcpy((void *)data->tx_buffer, (void *)buf, count);
    ret = drv_mspidev_sync_write(data, count);
    mutex_unlock(&data->buf_lock);

    return ret;
}

int drv_spidev_xfer(struct mspidev_data *data, mspi_tfr *m_xfers, unsigned n_xfers)
{
    struct spi_message   msg;
    struct spi_transfer *k_xfers;
    struct spi_transfer *k_tmp;
    mspi_tfr *           m_tmp;
    unsigned             n, total, tx_total, rx_total;
    u8 *                 tx_buf, *rx_buf;
    int                  ret = -EFAULT;

    mutex_lock(&data->buf_lock);
    spi_message_init(&msg);
    k_xfers = kcalloc(n_xfers, sizeof(*k_tmp), GFP_KERNEL);
    if (k_xfers == NULL)
    {
        return -ENOMEM;
    }

    tx_buf   = data->tx_buffer;
    rx_buf   = data->rx_buffer;
    total    = 0;
    tx_total = 0;
    rx_total = 0;
    for (n = n_xfers, k_tmp = k_xfers, m_tmp = m_xfers; n; n--, k_tmp++, m_tmp++)
    {
        k_tmp->len = m_tmp->len;

        total += k_tmp->len;
        /* Since the function returns the total length of transfers
         * on success, restrict the total to positive int values to
         * avoid the return value looking like an error.  Also check
         * each transfer length to avoid arithmetic overflow.
         */
        if (total > INT_MAX || k_tmp->len > INT_MAX)
        {
            ret = -EMSGSIZE;
            goto done;
        }

        if (m_tmp->rx_buf)
        {
            /* this transfer needs space in RX bounce buffer */
            rx_total += k_tmp->len;
            if (rx_total > sgs_bufsize)
            {
                ret = -EMSGSIZE;
                goto done;
            }
            k_tmp->rx_buf = rx_buf;
            rx_buf += k_tmp->len;
        }
        if (m_tmp->tx_buf)
        {
            /* this transfer needs space in TX bounce buffer */
            tx_total += k_tmp->len;
            if (tx_total > sgs_bufsize)
            {
                ret = -EMSGSIZE;
                goto done;
            }
            k_tmp->tx_buf = tx_buf;
            memcpy((void *)tx_buf, (const void *)m_tmp->tx_buf, m_tmp->len);
            tx_buf += k_tmp->len;
        }

        k_tmp->cs_change     = !!m_tmp->cs_change;
        k_tmp->tx_nbits      = m_tmp->tx_nbits;
        k_tmp->rx_nbits      = m_tmp->rx_nbits;
        k_tmp->bits_per_word = m_tmp->bits_per_word;
        k_tmp->speed_hz      = m_tmp->speed_hz;
        if (!k_tmp->speed_hz)
        {
            k_tmp->speed_hz = data->speed_hz;
        }
        spi_message_add_tail(k_tmp, &msg);
    }

    ret = drv_mspidev_sync(data, &msg);
    if (ret < 0)
    {
        goto done;
    }

    /* copy any rx data out of bounce buffer */
    rx_buf = data->rx_buffer;
    for (n = n_xfers, m_tmp = m_xfers; n; n--, m_tmp++)
    {
        if (m_tmp->rx_buf)
        {
            memcpy((void *)m_tmp->rx_buf, (const void *)rx_buf, m_tmp->len);
            rx_buf += m_tmp->len;
        }
    }
    ret = total;

done:
    mutex_unlock(&data->buf_lock);
    kfree(k_xfers);
    return ret;
}

int drv_spidev_setup(struct mspidev_data *data, mspidev_cfg *cfg)
{
    int                ret = 0;
    u32                save;
    u32                tmp;
    struct spi_device *spi;

    spin_lock_irq(&data->spi_lock);
    spi = spi_dev_get(data->spi);
    spin_unlock_irq(&data->spi_lock);
    if (spi == NULL)
    {
        return -ESHUTDOWN;
    }

    mutex_lock(&data->buf_lock);
    if (cfg->mode & ~SGS_SPI_MODE_MASK)
    {
        ret = -EINVAL;
        goto out;
    }
    else
    {
        save      = spi->mode;
        tmp       = (cfg->mode | (spi->mode & ~SGS_SPI_MODE_MASK));
        spi->mode = tmp;
        ret       = spi_setup(spi);
        if (ret < 0)
        {
            spi->mode = save;
            goto out;
        }
        else
        {
            dev_dbg(&spi->dev, "spi mode %x\n", cfg->mode);
        }
    }
    save               = spi->bits_per_word;
    spi->bits_per_word = cfg->bits_per_word;
    ret                = spi_setup(spi);
    if (ret < 0)
    {
        spi->bits_per_word = save;
        goto out;
    }
    else
    {
        dev_dbg(&spi->dev, "%d bits per word\n", cfg->bits_per_word);
    }
    save              = spi->max_speed_hz;
    spi->max_speed_hz = cfg->max_speed_hz;
    ret               = spi_setup(spi);
    if (ret >= 0)
    {
        data->speed_hz = cfg->max_speed_hz;
    }
    else
    {
        dev_dbg(&spi->dev, "%d Hz (max)\n", cfg->max_speed_hz);
    }
    spi->max_speed_hz = save;

out:
    mutex_unlock(&data->buf_lock);
    spi_dev_put(spi);
    return ret;
}

struct mspidev_data *drv_spidev_open(int nr)
{
    struct mspidev_data *data;
    int                  ret = -ENXIO;

    mutex_lock(&sgs_spidev_list_lock);

    list_for_each_entry(data, &sgs_spidev_list, device_entry)
    {
        if (data->spi->master->bus_num == nr)
        {
            ret = 0;
            break;
        }
    }

    if (ret)
    {
        pr_debug("spidev: can't find spidev %d\n", nr);
        goto err_find_dev;
    }

    if (!data->tx_buffer)
    {
        data->tx_buffer = kmalloc(sgs_bufsize, GFP_KERNEL);
        if (!data->tx_buffer)
        {
            dev_dbg(&data->spi->dev, "open/ENOMEM\n");
            goto err_find_dev;
        }
    }

    if (!data->rx_buffer)
    {
        data->rx_buffer = kmalloc(sgs_bufsize, GFP_KERNEL);
        if (!data->rx_buffer)
        {
            dev_dbg(&data->spi->dev, "open/ENOMEM\n");
            goto err_alloc_rx_buf;
        }
    }

    data->users++;
    mutex_unlock(&sgs_spidev_list_lock);
    return data;

err_alloc_rx_buf:
    kfree(data->tx_buffer);
    data->tx_buffer = NULL;
err_find_dev:
    mutex_unlock(&sgs_spidev_list_lock);
    return NULL;
}

int drv_spidev_release(struct mspidev_data *data)
{
    int                  dofree;
    struct mspidev_data *spidev;

    mutex_lock(&sgs_spidev_list_lock);
    spidev = data;
    data   = NULL;

    spidev->users--;
    if (!spidev->users)
    {
        kfree(spidev->tx_buffer);
        spidev->tx_buffer = NULL;

        kfree(spidev->rx_buffer);
        spidev->rx_buffer = NULL;

        spin_lock_irq(&spidev->spi_lock);
        if (spidev->spi)
        {
            spidev->speed_hz = spidev->spi->max_speed_hz;
        }

        dofree = (spidev->spi == NULL);
        spin_unlock_irq(&spidev->spi_lock);

        if (dofree)
        {
            kfree(spidev);
        }
    }

    mutex_unlock(&sgs_spidev_list_lock);
    return 0;
}

static int drv_spidev_probe(struct spi_device *spi)
{
    struct mspidev_data *data;

    WARN(spi->dev.of_node && of_device_is_compatible(spi->dev.of_node, "spidev"),
         "%pOF: buggy DT: spidev listed directly in DT\n", spi->dev.of_node);

    /* Allocate driver data */
    data = kzalloc(sizeof(*data), GFP_KERNEL);
    if (!data)
    {
        return -ENOMEM;
    }

    /* Initialize the driver data */
    data->spi = spi;
    spin_lock_init(&data->spi_lock);
    mutex_init(&data->buf_lock);
    INIT_LIST_HEAD(&data->device_entry);
    list_add(&data->device_entry, &sgs_spidev_list);
    data->speed_hz = spi->max_speed_hz;
    spi_set_drvdata(spi, data);

    return 0;
}

#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 1, 0)
static int drv_spidev_remove(struct spi_device *spi)
#else
static void drv_spidev_remove(struct spi_device *spi)
#endif
{
    struct mspidev_data *data = spi_get_drvdata(spi);

    spin_lock_irq(&data->spi_lock);
    data->spi = NULL;
    spin_unlock_irq(&data->spi_lock);

    list_del(&data->device_entry);
    if (data->users == 0)
    {
        kfree(data);
    }
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 1, 0)
    return 0;
#endif
}

static const struct of_device_id spidev_match[] = {{
                                                       .compatible = "sgs,mspidev",
                                                   },
                                                   {}};
MODULE_DEVICE_TABLE(of, spidev_match);

static struct spi_driver mspidev_driver = {
    .driver =
        {
            .name           = "sgs-mspidev",
            .owner          = THIS_MODULE,
            .of_match_table = spidev_match,
        },
    .probe  = drv_spidev_probe,
    .remove = drv_spidev_remove,
};

static int __init drv_spidev_init(void)
{
    int ret;

    ret = spi_register_driver(&mspidev_driver);
    if (ret < 0)
    {
        printk("sgs spi device init fail/n");
        return ret;
    }

    return 0;
}
module_init(drv_spidev_init);

static void __exit drv_spidev_exit(void)
{
    spi_unregister_driver(&mspidev_driver);
}
module_exit(drv_spidev_exit);

s32 drv_mspi_open(mspi_handle *handle, u32 nr)
{
#if defined(__KERNEL__)
    handle->data = (void *)drv_spidev_open(nr);
    if (handle->data)
    {
        return 0;
    }
    return -1;
#endif
}

s32 drv_mspi_rel(mspi_handle *handle)
{
#if defined(__KERNEL__)
    return drv_spidev_release((struct mspidev_data *)handle->data);
#endif
}

s32 drv_mspi_set(mspi_handle *handle, mspidev_cfg *cfg)
{
#if defined(__KERNEL__)
    return drv_spidev_setup((struct mspidev_data *)handle->data, cfg);
#endif
}

s32 drv_mspi_write(mspi_handle *handle, u8 *buf, u32 count)
{
#if defined(__KERNEL__)
    return drv_spidev_write((struct mspidev_data *)handle->data, buf, count);
#endif
}
s32 drv_mspi_read(mspi_handle *handle, u8 *buf, u32 count)
{
#if defined(__KERNEL__)
    return drv_spidev_read((struct mspidev_data *)handle->data, buf, count);
#endif
}
s32 drv_mspi_transfer(mspi_handle *handle, mspi_tfr *xfer, u32 n_xfers)
{
#if defined(__KERNEL__)
    return drv_spidev_xfer((struct mspidev_data *)handle->data, xfer, n_xfers);
#endif
}

#if defined(__KERNEL__)
EXPORT_SYMBOL(drv_mspi_open);
EXPORT_SYMBOL(drv_mspi_rel);
EXPORT_SYMBOL(drv_mspi_set);
EXPORT_SYMBOL(drv_mspi_write);
EXPORT_SYMBOL(drv_mspi_read);
EXPORT_SYMBOL(drv_mspi_transfer);
#endif

MODULE_DESCRIPTION("SPI device driver for Sgs");
MODULE_AUTHOR("Sgs");
MODULE_LICENSE("GPL v2");
