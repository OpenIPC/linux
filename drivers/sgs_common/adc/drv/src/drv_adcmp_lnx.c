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

#include <linux/clk.h>
#include <linux/cdev.h>
#include <linux/of_irq.h>
#include <linux/module.h>
#include <linux/irq_work.h>
#include <linux/interrupt.h>
#include <linux/miscdevice.h>
#include <linux/clk-provider.h>
#include <linux/platform_device.h>
#include <linux/iio/iio.h>
#include <linux/iio/buffer.h>
#include <linux/iio/trigger.h>
#include <linux/iio/trigger_consumer.h>
#include <linux/iio/triggered_buffer.h>
#include <ms_msys.h>
#include <ms_platform.h>
#include <drv_gpio.h>
#include <drv_puse.h>
#include <drv_padmux.h>
#include <hal_adcmp.h>
#include <drv_adcmp.h>

struct adcmp_cb
{
    adcmp_cb_t       cb_t;
    u8               group;
    struct list_head cb_node;
};

struct iio_control
{
    struct device         dev;
    struct irq_work       work;
    struct iio_info       info;
    struct iio_trigger *  trig;
    struct iio_chan_spec *channels;
    struct iio_dev *      indio_dev;
    char                  dev_name[16];
};

struct adcmp_control
{
    int                      irq;
    u32                      int_en;
    struct device *          sysdev;
    u8                       workrun;
    u32                      clock_en;
    struct iio_control *     iio_ctrl;
    struct work_struct       dma_work;
    struct semaphore         dma_semp;
    struct completion        user_done;
    spinlock_t               trig_lock;
    struct clk_hw *          parent_hw;
    struct hal_adcmp_dev     adcmp_dev;
    struct clk *             adcmp_clk;
    struct file_operations   adcmp_fops;
    struct cdev              adcmp_cdev;
    struct list_head         group_node;
    dev_t                    adcmp_dev_t;
    struct fasync_struct *   async_queue;
    u8                       last_dat_ch;
    u8                       last_vol_ch;
    u8                       last_res_ch;
    u8                       last_wdg_ch;
    char                     irq_name[16];
    char                     dev_name[16];
    struct completion        callback_done;
    struct workqueue_struct *dma_workqueue;
    u16                      data_list[HAL_ADCMP_MAX_CH];
};

static LIST_HEAD(adcmp_group_list);
static LIST_HEAD(adcmp_callback_list);

static void drv_adcmp_dma_workquene(struct work_struct *work)
{
    struct adcmp_cb *     cb_pos     = NULL;
    struct adcmp_control *adcmp_ctrl = container_of(work, struct adcmp_control, dma_work);

    while (adcmp_ctrl->workrun)
    {
        wait_for_completion_interruptible(&adcmp_ctrl->callback_done);

        if (!adcmp_ctrl->workrun)
        {
            return;
        }

        list_for_each_entry(cb_pos, &adcmp_callback_list, cb_node)
        {
            if ((cb_pos->group == adcmp_ctrl->adcmp_dev.group) && (cb_pos->cb_t))
            {
                cb_pos->cb_t(cb_pos->group);
            }
        }
    }
}

static irqreturn_t drv_adcmp_int_handler(int irq, void *dev_id)
{
    u32                     i;
    enum hal_adcmp_int_type type;
    u32                     chan_mask;
    struct adcmp_control *  adcmp_ctrl = (struct adcmp_control *)dev_id;

    type = hal_adcmp_int_status(&adcmp_ctrl->adcmp_dev);
    switch (type)
    {
        case HAL_ADCMP_WDG_INT:
            chan_mask = hal_adcmp_wdg_data_check(&adcmp_ctrl->adcmp_dev);
            for (i = 0; i < HAL_ADCMP_MAX_CH; i++)
            {
                if ((0x1 << i) & chan_mask)
                {
                    adcmp_dbg("adcmp%u channel[%u] data error\n", adcmp_ctrl->adcmp_dev.group, i);
                    hal_adcmp_wdg_en(&adcmp_ctrl->adcmp_dev, i, 0);
                    hal_adcmp_wdg_range(&adcmp_ctrl->adcmp_dev, i, 0xFFFF, 0);
                    kill_fasync(&adcmp_ctrl->async_queue, SIGIO, POLL_IN);
                }
            }
            hal_adcmp_int_clear(&adcmp_ctrl->adcmp_dev, HAL_ADCMP_WDG_INT);
            break;

        case HAL_ADCMP_DMA_INT:
            hal_adcmp_dma_en(&adcmp_ctrl->adcmp_dev, 0);
            hal_adcmp_regular_dma_trigger(&adcmp_ctrl->adcmp_dev, 0);
            hal_adcmp_inject_dma_trigger(&adcmp_ctrl->adcmp_dev, 0);
            hal_adcmp_int_clear(&adcmp_ctrl->adcmp_dev, HAL_ADCMP_DMA_INT);
            complete(&adcmp_ctrl->callback_done);
            complete(&adcmp_ctrl->user_done);
            break;

        default:
            break;
    }

    return IRQ_HANDLED;
}

static irqreturn_t drv_adcmp_iio_trigger_handler(int irq, void *p)
{
    int i, j = 0;
    struct
    {
        u16     values[HAL_ADCMP_MAX_CH];
        int64_t timestamp;
    } data;
    struct iio_poll_func *pf         = p;
    struct iio_dev *      indio_dev  = pf->indio_dev;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    mutex_lock(&indio_dev->mlock);
    for_each_set_bit(i, indio_dev->active_scan_mask, indio_dev->masklength)
    {
        const struct iio_chan_spec *chan = &indio_dev->channels[i];
        hal_adcmp_channel_data(&adcmp_ctrl->adcmp_dev, chan->channel, &data.values[j]);
        j++;
    }
    iio_push_to_buffers_with_timestamp(indio_dev, &data, iio_get_time_ns(indio_dev));
    mutex_unlock(&indio_dev->mlock);

    iio_trigger_notify_done(indio_dev->trig);

    return IRQ_HANDLED;
}

static void drv_adcmp_iio_trigger_work(struct irq_work *work)
{
    struct iio_control *control = container_of(work, struct iio_control, work);
    struct iio_trigger *trig    = control->trig;

    iio_trigger_poll(trig);
}

static ssize_t trigger_now_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct iio_trigger *  trig       = to_iio_trigger(dev);
    struct iio_dev *      indio_dev  = iio_trigger_get_drvdata(trig);
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    irq_work_queue(&adcmp_ctrl->iio_ctrl->work);

    return count;
}
static DEVICE_ATTR(trigger_now, S_IWUSR, NULL, trigger_now_store);

static ssize_t inject_trigger_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct iio_trigger *  trig       = to_iio_trigger(dev);
    struct iio_dev *      indio_dev  = iio_trigger_get_drvdata(trig);
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    str += scnprintf(str, end - str,
                     "mode    :   %hhu\n"
                     "enable  :   %hhu\n",
                     adcmp_ctrl->adcmp_dev.inje_cfg.trig_mode, adcmp_ctrl->adcmp_dev.inje_cfg.enable);

    return (str - buf);
}

static ssize_t inject_trigger_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u8                    mode       = 0;
    u8                    enable     = 0;
    struct iio_trigger *  trig       = to_iio_trigger(dev);
    struct iio_dev *      indio_dev  = iio_trigger_get_drvdata(trig);
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    ret = sscanf(buf, "%hhu %hhu", &mode, &enable);
    if (ret != 2)
    {
        adcmp_err("invalid argument, correct format: echo [trigger mode] [enable] > inject\n");
        goto out;
    }

    ret = hal_adcmp_inject_trig_mode(&adcmp_ctrl->adcmp_dev, mode);
    if (ret)
    {
        goto out;
    }

    if (enable)
    {
        if (!adcmp_ctrl->clock_en)
        {
            ret = clk_prepare_enable(adcmp_ctrl->adcmp_clk);
            if (ret)
            {
                adcmp_err("fail to enable adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
                goto out;
            }
            adcmp_ctrl->clock_en++;
        }
        adcmp_ctrl->adcmp_dev.inje_cfg.enable = 1;
    }
    else
    {
        hal_adcmp_inject_enable(&adcmp_ctrl->adcmp_dev, 0);
        if ((adcmp_ctrl->clock_en) && (!adcmp_ctrl->adcmp_dev.regu_cfg.enable))
        {
            clk_disable_unprepare(adcmp_ctrl->adcmp_clk);
            adcmp_ctrl->clock_en--;
        }
    }

out:
    return count;
}
static DEVICE_ATTR_RW(inject_trigger);

static ssize_t regular_trigger_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct iio_trigger *  trig       = to_iio_trigger(dev);
    struct iio_dev *      indio_dev  = iio_trigger_get_drvdata(trig);
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    str += scnprintf(str, end - str,
                     "mode    :   %hhu\n"
                     "enable  :   %hhu\n",
                     adcmp_ctrl->adcmp_dev.regu_cfg.trig_mode, adcmp_ctrl->adcmp_dev.regu_cfg.enable);

    return (str - buf);
}

static ssize_t regular_trigger_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u8                    mode       = 0;
    u8                    enable     = 0;
    struct iio_trigger *  trig       = to_iio_trigger(dev);
    struct iio_dev *      indio_dev  = iio_trigger_get_drvdata(trig);
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    ret = sscanf(buf, "%hhu %hhu", &mode, &enable);
    if (ret != 2)
    {
        adcmp_err("invalid argument, correct format: echo [trigger mode] [enable] > regular\n");
        goto out;
    }

    ret = hal_adcmp_regular_trig_mode(&adcmp_ctrl->adcmp_dev, mode);
    if (ret)
    {
        goto out;
    }

    if (enable)
    {
        if (!adcmp_ctrl->clock_en)
        {
            ret = clk_prepare_enable(adcmp_ctrl->adcmp_clk);
            if (ret)
            {
                adcmp_err("fail to enable adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
                goto out;
            }
            adcmp_ctrl->clock_en++;
        }
        adcmp_ctrl->adcmp_dev.regu_cfg.enable = 1;
    }
    else
    {
        hal_adcmp_regular_enable(&adcmp_ctrl->adcmp_dev, 0);
        if ((adcmp_ctrl->clock_en) && (!adcmp_ctrl->adcmp_dev.inje_cfg.enable))
        {
            clk_disable_unprepare(adcmp_ctrl->adcmp_clk);
            adcmp_ctrl->clock_en--;
        }
    }

out:
    return count;
}
static DEVICE_ATTR_RW(regular_trigger);

static struct attribute *adcmp_iio_trigger_attrs[] = {
    &dev_attr_regular_trigger.attr,
    &dev_attr_inject_trigger.attr,
    &dev_attr_trigger_now.attr,
    NULL,
};

static const struct attribute_group adcmp_iio_trigger_attr_group = {
    .attrs = adcmp_iio_trigger_attrs,
};

static int drv_adcmp_iio_trigger_validate(struct iio_trigger *trig, struct iio_dev *indio_dev)
{
    if (strcmp(trig->name, indio_dev->name) != 0)
    {
        adcmp_err("trigger does not match the bound device\n");
        return -EINVAL;
    }

    return 0;
}

static const struct iio_trigger_ops adcmp_iio_trigger_ops = {.validate_device = drv_adcmp_iio_trigger_validate};

static const struct attribute_group *adcmp_iio_trigger_attr_groups[] = {&adcmp_iio_trigger_attr_group, NULL};

static int drv_adcmp_iio_read_raw(struct iio_dev *indio_dev, struct iio_chan_spec const *channel, int *val, int *val2,
                                  long mask)
{
    int                   ret        = 0;
    u16                   ch_data    = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    if (!adcmp_ctrl)
    {
        return -ENOMEM;
    }

    switch (mask)
    {
        case IIO_CHAN_INFO_RAW:
#ifdef CONFIG_SGS_ADCMP_FILTER
            hal_adcmp_channel_data_filter(&adcmp_ctrl->adcmp_dev, channel->channel, &ch_data);
#else
            hal_adcmp_channel_data(&adcmp_ctrl->adcmp_dev, channel->channel, &ch_data);
#endif
            *val = ch_data;
            ret  = IIO_VAL_INT;
            break;

        case IIO_CHAN_INFO_SCALE:
            *val  = adcmp_ctrl->adcmp_dev.ref_vol[0] / 4095;
            *val2 = ((u64)(adcmp_ctrl->adcmp_dev.ref_vol[0] % 4095) * 1000000000LL) / 4095;
            ret   = IIO_VAL_INT_PLUS_NANO;
            break;

        case IIO_CHAN_INFO_ENABLE:
            if (adcmp_ctrl->adcmp_dev.regu_cfg.seq_len)
            {
                *val = adcmp_ctrl->adcmp_dev.regu_cfg.enable;
            }
            if (adcmp_ctrl->adcmp_dev.inje_cfg.seq_len)
            {
                *val = (*val) | adcmp_ctrl->adcmp_dev.inje_cfg.enable;
            }
            ret = IIO_VAL_INT;
            break;

        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}

static int drv_adcmp_iio_write_raw(struct iio_dev *indio_dev, struct iio_chan_spec const *chan, int val, int val2,
                                   long mask)
{
    int                   ret        = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(indio_dev->dev.parent);

    if (!adcmp_ctrl)
    {
        return -ENOMEM;
    }

    switch (mask)
    {
        case IIO_CHAN_INFO_ENABLE:
            if (val)
            {
                if (!adcmp_ctrl->clock_en)
                {
                    ret = clk_prepare_enable(adcmp_ctrl->adcmp_clk);
                    if (ret)
                    {
                        adcmp_err("fail to enable adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
                        return ret;
                    }
                    adcmp_ctrl->clock_en++;
                }
            }
            else
            {
                if (adcmp_ctrl->clock_en)
                {
                    clk_disable_unprepare(adcmp_ctrl->adcmp_clk);
                    adcmp_ctrl->clock_en--;
                }
            }

            ret = hal_adcmp_regular_trig_mode(&adcmp_ctrl->adcmp_dev, HAL_ADCMP_FREEERUN);
            if (ret)
            {
                return -EINVAL;
            }

            ret = hal_adcmp_inject_trig_mode(&adcmp_ctrl->adcmp_dev, HAL_ADCMP_SW_TRIGGER);
            if (ret)
            {
                return -EINVAL;
            }

            if (adcmp_ctrl->adcmp_dev.regu_cfg.seq_len)
            {
                adcmp_ctrl->adcmp_dev.regu_cfg.enable = (u8)val;
            }
            if (adcmp_ctrl->adcmp_dev.inje_cfg.seq_len)
            {
                adcmp_ctrl->adcmp_dev.inje_cfg.enable = (u8)val;
            }
            ret = 0;
            break;

        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}

static int drv_adcmp_iio_init(struct platform_device *pdev, struct adcmp_control *adcmp_ctrl)
{
    u8                  i;
    int                 ret;
    u8                  ch_idx;
    size_t              num_channels;
    struct iio_trigger *trig      = NULL;
    struct iio_dev *    indio_dev = NULL;

    indio_dev = devm_iio_device_alloc(&pdev->dev, sizeof(struct iio_control));
    if (!indio_dev)
    {
        adcmp_err("fail to allocate an iio device for adcmp%u\n", adcmp_ctrl->adcmp_dev.group);
        return -ENOMEM;
    }
    dev_set_name(&indio_dev->dev, "iio:adcmp%hhu", adcmp_ctrl->adcmp_dev.group);
    adcmp_ctrl->iio_ctrl                 = iio_priv(indio_dev);
    adcmp_ctrl->iio_ctrl->info.read_raw  = drv_adcmp_iio_read_raw;
    adcmp_ctrl->iio_ctrl->info.write_raw = drv_adcmp_iio_write_raw;

    num_channels = adcmp_ctrl->adcmp_dev.regu_cfg.seq_len + adcmp_ctrl->adcmp_dev.inje_cfg.seq_len;
    adcmp_ctrl->iio_ctrl->channels =
        devm_kcalloc(&indio_dev->dev, num_channels, sizeof(struct iio_chan_spec), GFP_KERNEL);
    if (!adcmp_ctrl->iio_ctrl->channels)
    {
        adcmp_err("fail to allocate an iio channel for adcmp%u\n", adcmp_ctrl->adcmp_dev.group);
        return -ENOMEM;
    }
    for (i = 0; i < num_channels; i++)
    {
        if (i < adcmp_ctrl->adcmp_dev.inje_cfg.seq_len)
        {
            ch_idx = adcmp_ctrl->adcmp_dev.inje_cfg.ch_list[i];
        }
        else
        {
            ch_idx =
                adcmp_ctrl->adcmp_dev.regu_cfg.ch_list[adcmp_ctrl->adcmp_dev.regu_cfg.seq_len - (num_channels - i)];
        }

        adcmp_ctrl->iio_ctrl->channels[i].type               = IIO_VOLTAGE;
        adcmp_ctrl->iio_ctrl->channels[i].channel            = ch_idx;
        adcmp_ctrl->iio_ctrl->channels[i].indexed            = 1;
        adcmp_ctrl->iio_ctrl->channels[i].info_mask_separate = BIT(IIO_CHAN_INFO_RAW);
        adcmp_ctrl->iio_ctrl->channels[i].info_mask_shared_by_type =
            BIT(IIO_CHAN_INFO_SCALE) | BIT(IIO_CHAN_INFO_ENABLE);
        adcmp_ctrl->iio_ctrl->channels[i].scan_index            = i;
        adcmp_ctrl->iio_ctrl->channels[i].scan_type.sign        = 'u';
        adcmp_ctrl->iio_ctrl->channels[i].scan_type.realbits    = 12;
        adcmp_ctrl->iio_ctrl->channels[i].scan_type.storagebits = 16;
    }

    ret = snprintf(adcmp_ctrl->iio_ctrl->dev_name, sizeof(adcmp_ctrl->dev_name), "iio:adcmp%u",
                   adcmp_ctrl->adcmp_dev.group);
    if (ret < 0)
    {
        adcmp_err("fail to name adcmp%u iio device\n", adcmp_ctrl->adcmp_dev.group);
        return ret;
    }
    indio_dev->name         = adcmp_ctrl->iio_ctrl->dev_name;
    indio_dev->dev.parent   = &pdev->dev;
    indio_dev->modes        = INDIO_DIRECT_MODE;
    indio_dev->num_channels = num_channels;
    indio_dev->info         = &adcmp_ctrl->iio_ctrl->info;
    indio_dev->channels     = adcmp_ctrl->iio_ctrl->channels;

    trig = devm_iio_trigger_alloc(&pdev->dev, "iio:adcmp%u", adcmp_ctrl->adcmp_dev.group);
    if (!trig)
    {
        ret = -ENOMEM;
        return ret;
    }
    trig->dev.groups = adcmp_iio_trigger_attr_groups;
    trig->ops        = &adcmp_iio_trigger_ops;
    iio_trigger_set_drvdata(trig, indio_dev);

    adcmp_ctrl->iio_ctrl->trig      = trig;
    adcmp_ctrl->iio_ctrl->indio_dev = indio_dev;

    init_irq_work(&adcmp_ctrl->iio_ctrl->work, drv_adcmp_iio_trigger_work);

    ret = devm_iio_trigger_register(&pdev->dev, trig);
    if (ret)
    {
        adcmp_err("fail to register an iio trigger for adcmp%u\n", adcmp_ctrl->adcmp_dev.group);
        return ret;
    }

    ret = devm_iio_triggered_buffer_setup(&pdev->dev, indio_dev, NULL, drv_adcmp_iio_trigger_handler, NULL);
    if (ret)
    {
        return ret;
    }

    devm_iio_device_register(&pdev->dev, indio_dev);

    return 0;
}

static int drv_adcmp_open(struct inode *node, struct file *file)
{
    int                   ret;
    struct adcmp_control *adcmp_ctrl =
        (struct adcmp_control *)container_of(file->f_op, struct adcmp_control, adcmp_fops);

    if (!adcmp_ctrl->clock_en)
    {
        ret = clk_prepare_enable(adcmp_ctrl->adcmp_clk);
        if (ret)
        {
            adcmp_err("fail to enable adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
            return ret;
        }
        adcmp_ctrl->clock_en++;
    }

    return 0;
}

static int drv_adcmp_release(struct inode *node, struct file *file)
{
    struct adcmp_control *adcmp_ctrl =
        (struct adcmp_control *)container_of(file->f_op, struct adcmp_control, adcmp_fops);

    if (adcmp_ctrl->clock_en)
    {
        clk_disable_unprepare(adcmp_ctrl->adcmp_clk);
        adcmp_ctrl->clock_en--;
    }

    return 0;
}

static int drv_adcmp_fasync(int fd, struct file *file, int on)
{
    struct adcmp_control *adcmp_ctrl = container_of(file->f_op, struct adcmp_control, adcmp_fops);

    return fasync_helper(fd, file, on, &adcmp_ctrl->async_queue);
}

static long drv_adcmp_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    int                   ret = 0;
    struct adcmp_info     info;
    struct adcmp_bound    adcmp_bd;
    struct adcmp_config   adcmp_cfg;
    struct adcmp_control *adcmp_ctrl;

    /*
     * extract the type and number bitfields, and don't decode
     * wrong cmds: return ENOTTY (inappropriate ioctl) before access_ok()
     */
    if ((ADCMP_IOC_MAGIC != _IOC_TYPE(cmd)) || (_IOC_NR(cmd) > ADCMP_IOC_MAXNR))
    {
        return -ENOTTY;
    }

    /*
     * the direction is a bitmask. `Type' is user-oriented, while
     * access_ok is kernel-oriented, so the concept of "read" and
     * "write" is reversed
     */
    if (_IOC_DIR(cmd) & _IOC_READ)
    {
        ret = !access_ok((void __user *)arg, _IOC_SIZE(cmd));
    }
    else if (_IOC_DIR(cmd) & _IOC_WRITE)
    {
        ret = !access_ok((void __user *)arg, _IOC_SIZE(cmd));
    }
    if (ret)
    {
        return -EFAULT;
    }

    adcmp_ctrl = (struct adcmp_control *)container_of(file->f_op, struct adcmp_control, adcmp_fops);

    switch (cmd)
    {
        case IOCTL_ADCMP_SET_BOUND:
            if (copy_from_user(&adcmp_bd, (struct adcmp_bound __user *)arg, sizeof(struct adcmp_bound)))
            {
                return -EFAULT;
            }

            ret = hal_adcmp_wdg_en(&adcmp_ctrl->adcmp_dev, adcmp_bd.channel, adcmp_bd.bound_en);
            if (ret)
            {
                return -EINVAL;
            }

            hal_adcmp_wdg_range(&adcmp_ctrl->adcmp_dev, adcmp_bd.channel, adcmp_bd.upper_bd, adcmp_bd.lower_bd);

            break;

        case IOCTL_ADCMP_SET_CONFIG:
            if (copy_from_user(&adcmp_cfg, (struct adcmp_config __user *)arg, sizeof(struct adcmp_config)))
            {
                return -EFAULT;
            }

            if (adcmp_cfg.regu_en)
            {
                ret = hal_adcmp_regular_trig_mode(&adcmp_ctrl->adcmp_dev, adcmp_cfg.regu_mod);
                if (ret)
                {
                    return -EINVAL;
                }

                if (adcmp_cfg.regu_mod == HAL_ADCMP_FREEERUN)
                {
                    ret = hal_adcmp_freerun(&adcmp_ctrl->adcmp_dev, adcmp_cfg.avg_cnt, adcmp_cfg.sample_time);
                    if (ret)
                    {
                        return -EINVAL;
                    }
                }

                adcmp_ctrl->adcmp_dev.regu_cfg.enable = 1;
            }
            else
            {
                hal_adcmp_regular_enable(&adcmp_ctrl->adcmp_dev, 0);
            }

            if (adcmp_cfg.inje_en)
            {
                ret = hal_adcmp_inject_trig_mode(&adcmp_ctrl->adcmp_dev, adcmp_cfg.inje_mod);
                if (ret)
                {
                    return -EINVAL;
                }
                hal_adcmp_inject_trig_delay(&adcmp_ctrl->adcmp_dev, adcmp_cfg.p_delay, adcmp_cfg.n_delay);
                adcmp_ctrl->adcmp_dev.inje_cfg.enable = 1;
            }
            else
            {
                hal_adcmp_inject_enable(&adcmp_ctrl->adcmp_dev, 0);
            }

            break;

        case IOCTL_ADCMP_GET_CONFIG:
            if (copy_from_user(&adcmp_cfg, (struct adcmp_config __user *)arg, sizeof(struct adcmp_config)))
            {
                return -EFAULT;
            }

            adcmp_cfg.regu_en     = adcmp_ctrl->adcmp_dev.regu_cfg.enable;
            adcmp_cfg.regu_mod    = adcmp_ctrl->adcmp_dev.regu_cfg.trig_mode;
            adcmp_cfg.avg_cnt     = adcmp_ctrl->adcmp_dev.regu_cfg.avg_cnt;
            adcmp_cfg.sample_time = adcmp_ctrl->adcmp_dev.regu_cfg.sample_time;
            adcmp_cfg.inje_en     = adcmp_ctrl->adcmp_dev.inje_cfg.enable;
            adcmp_cfg.inje_mod    = adcmp_ctrl->adcmp_dev.inje_cfg.trig_mode;
            adcmp_cfg.p_delay     = adcmp_ctrl->adcmp_dev.inje_cfg.p_delay;
            adcmp_cfg.n_delay     = adcmp_ctrl->adcmp_dev.inje_cfg.n_delay;

            if (copy_to_user((struct adcmp_config __user *)arg, &adcmp_cfg, sizeof(struct adcmp_config)))
            {
                return -EFAULT;
            }

            break;

        case IOCTL_ADCMP_CHANNEL_READ:
            if (copy_from_user(&info, (struct adcmp_info __user *)arg, sizeof(struct adcmp_info)))
            {
                return -EFAULT;
            }

#ifdef CONFIG_SGS_ADCMP_FILTER
            hal_adcmp_channel_data_filter(&adcmp_ctrl->adcmp_dev, info.channel, &info.ch_data);
#else
            hal_adcmp_channel_data(&adcmp_ctrl->adcmp_dev, info.channel, &info.ch_data);
#endif

            if (copy_to_user((struct adcmp_info __user *)arg, &info, sizeof(struct adcmp_info)))
            {
                return -EFAULT;
            }

            break;

        case IOCTL_ADCMP_SEQUENCE_READ:
            if (copy_from_user(&info, (struct adcmp_info __user *)arg, sizeof(struct adcmp_info)))
            {
                return -EFAULT;
            }

#ifdef CONFIG_SGS_ADCMP_FILTER
            ret = hal_adcmp_sequence_data_filter(&adcmp_ctrl->adcmp_dev, info.seq_data);
            if (ret)
            {
                return ret;
            }
#else
            ret = hal_adcmp_sequence_data(&adcmp_ctrl->adcmp_dev, info.seq_data);
            if (ret)
            {
                return ret;
            }
#endif

            if (copy_to_user((struct adcmp_info __user *)arg, &info, sizeof(struct adcmp_info)))
            {
                return -EFAULT;
            }

            break;

        case IOCTL_ADCMP_DMA_READ:
            if (copy_from_user(&info, (struct adcmp_info __user *)arg, sizeof(struct adcmp_info)))
            {
                return -EFAULT;
            }

            if (!adcmp_ctrl->adcmp_dev.dma_en)
            {
                adcmp_err("adcmp dma read must enable dma first\n");
                return -EINVAL;
            }

            spin_lock(&adcmp_ctrl->trig_lock);
            reinit_completion(&adcmp_ctrl->user_done);
            ret = hal_adcmp_dma_sample_enable(&adcmp_ctrl->adcmp_dev, 1);
            if (ret)
            {
                adcmp_err("adcmp dma sample trigger fail\n");
                spin_unlock(&adcmp_ctrl->trig_lock);
                return -EINVAL;
            }
            spin_unlock(&adcmp_ctrl->trig_lock);

            ret = wait_for_completion_interruptible_timeout(&adcmp_ctrl->user_done, msecs_to_jiffies(5000));
            if (ret > 0)
            {
                hal_adcmp_dma_data_handing(&adcmp_ctrl->adcmp_dev);
                if (info.dma_data)
                {
                    memcpy(info.dma_data, adcmp_ctrl->adcmp_dev.dma_data, adcmp_ctrl->adcmp_dev.dma_size);
                }
                else
                {
                    adcmp_err("null pointer detected\n");
                    return -EINVAL;
                }
            }
            else
            {
                adcmp_err("adcmp dma sample time out\n");
                return -EINVAL;
            }

            if (copy_to_user((struct adcmp_info __user *)arg, &info, sizeof(struct adcmp_info)))
            {
                return -EFAULT;
            }

            break;

        default:
            adcmp_err("unsupported command\n");
            return -EINVAL;
    }

    return 0;
}

static ssize_t ref_voltage_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                    ch_idx     = 0;
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    if (adcmp_ctrl->adcmp_dev.regu_cfg.seq_len)
    {
        ch_idx = adcmp_ctrl->adcmp_dev.regu_cfg.ch_list[0];
    }
    else if (adcmp_ctrl->adcmp_dev.inje_cfg.seq_len)
    {
        ch_idx = adcmp_ctrl->adcmp_dev.inje_cfg.ch_list[0];
    }
    else
    {
        adcmp_err("adcmp%hhu channel layout fail\n", adcmp_ctrl->adcmp_dev.group);
        return -EINVAL;
    }

    str += scnprintf(str, end - str, "%hu\n", hal_adcmp_get_ref_vol(&adcmp_ctrl->adcmp_dev, ch_idx));

    return (str - buf);
}
static DEVICE_ATTR_RO(ref_voltage);

static ssize_t data_list_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                    i          = 0;
    u8                    j          = 0;
    int                   ret        = 0;
    u8                    ch_idx     = 0;
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    if (adcmp_ctrl->adcmp_dev.dma_en)
    {
        spin_lock(&adcmp_ctrl->trig_lock);
        reinit_completion(&adcmp_ctrl->user_done);
        ret = hal_adcmp_dma_sample_enable(&adcmp_ctrl->adcmp_dev, 1);
        if (ret)
        {
            str += scnprintf(str, end - str, "adcmp%u dma sample trigger fail\n", adcmp_ctrl->adcmp_dev.group);
            spin_unlock(&adcmp_ctrl->trig_lock);
            return (str - buf);
        }
        spin_unlock(&adcmp_ctrl->trig_lock);

        ret = wait_for_completion_interruptible_timeout(&adcmp_ctrl->user_done, msecs_to_jiffies(5000));
        if (ret > 0)
        {
            hal_adcmp_dma_data_handing(&adcmp_ctrl->adcmp_dev);
            for (i = 0; i < (adcmp_ctrl->adcmp_dev.dma_size / 2); i++)
            {
                str += scnprintf(str, end - str, "index:%hhu value:%hu\n", i, adcmp_ctrl->adcmp_dev.dma_data[i]);
            }
        }
        else
        {
            str += scnprintf(str, end - str, "adcmp%u dma sample time out\n", adcmp_ctrl->adcmp_dev.group);
        }
    }
    else
    {
#ifdef CONFIG_SGS_ADCMP_FILTER
        hal_adcmp_sequence_data_filter(&adcmp_ctrl->adcmp_dev, adcmp_ctrl->data_list);
#else
        hal_adcmp_sequence_data(&adcmp_ctrl->adcmp_dev, adcmp_ctrl->data_list);
#endif

        if (adcmp_ctrl->adcmp_dev.regu_cfg.enable && adcmp_ctrl->adcmp_dev.inje_cfg.enable)
        {
            for (i = 0; i < adcmp_ctrl->adcmp_dev.inje_cfg.seq_len; i++)
            {
                ch_idx = adcmp_ctrl->adcmp_dev.inje_cfg.ch_list[i];
                str += scnprintf(str, end - str, "ch:%hhu value:%hu\n", ch_idx, adcmp_ctrl->data_list[i]);
            }

            for (j = 0; j < adcmp_ctrl->adcmp_dev.regu_cfg.seq_len; j++)
            {
                ch_idx = adcmp_ctrl->adcmp_dev.regu_cfg.ch_list[j];
                str += scnprintf(str, end - str, "ch:%hhu value:%hu\n", ch_idx, adcmp_ctrl->data_list[i + j]);
            }
        }
        else if (adcmp_ctrl->adcmp_dev.regu_cfg.enable && !adcmp_ctrl->adcmp_dev.inje_cfg.enable)
        {
            for (i = 0; i < adcmp_ctrl->adcmp_dev.regu_cfg.seq_len; i++)
            {
                ch_idx = adcmp_ctrl->adcmp_dev.regu_cfg.ch_list[i];
                str += scnprintf(str, end - str, "ch:%hhu value:%hu\n", ch_idx, adcmp_ctrl->data_list[i]);
            }
        }
        else if (!adcmp_ctrl->adcmp_dev.regu_cfg.enable && adcmp_ctrl->adcmp_dev.inje_cfg.enable)
        {
            for (i = 0; i < adcmp_ctrl->adcmp_dev.inje_cfg.seq_len; i++)
            {
                ch_idx = adcmp_ctrl->adcmp_dev.inje_cfg.ch_list[i];
                str += scnprintf(str, end - str, "ch:%hhu value:%hu\n", ch_idx, adcmp_ctrl->data_list[i]);
            }
        }
        else
        {
            str += scnprintf(str, end - str, "adcmp must be enabled before sampling\n");
        }
    }

    return (str - buf);
}
static DEVICE_ATTR_RO(data_list);

static ssize_t data_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

#ifdef CONFIG_SGS_ADCMP_FILTER
    hal_adcmp_channel_data_filter(&adcmp_ctrl->adcmp_dev, adcmp_ctrl->last_dat_ch,
                                  &adcmp_ctrl->data_list[adcmp_ctrl->last_dat_ch]);
#else
    hal_adcmp_channel_data(&adcmp_ctrl->adcmp_dev, adcmp_ctrl->last_dat_ch,
                           &adcmp_ctrl->data_list[adcmp_ctrl->last_dat_ch]);
#endif

    str += scnprintf(str, end - str, "%hu\n", adcmp_ctrl->data_list[adcmp_ctrl->last_dat_ch]);

    return (str - buf);
}

static ssize_t data_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u8                    channel    = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    ret = kstrtou8(buf, 0, &channel);
    if (ret)
    {
        adcmp_err("invalid argument, correct format: echo [channel] > data\n");
        goto out;
    }

    adcmp_ctrl->last_dat_ch = channel;

out:
    return count;
}
static DEVICE_ATTR_RW(data);

static ssize_t threshold_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str,
                     "upper bound  :   %hu\n"
                     "lower bound  :   %hu\n",
                     adcmp_ctrl->adcmp_dev.upper_bd[adcmp_ctrl->last_wdg_ch],
                     adcmp_ctrl->adcmp_dev.lower_bd[adcmp_ctrl->last_wdg_ch]);

    return (str - buf);
}

static ssize_t threshold_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u8                    channel    = 0;
    u16                   upper_bd   = 0;
    u16                   lower_bd   = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    ret = sscanf(buf, "%hhu %hu %hu", &channel, &upper_bd, &lower_bd);
    if (ret != 3)
    {
        adcmp_err("invalid argument, correct format: echo [channel] [upper bound] [lower bound]> threshold\n");
        goto out;
    }

    ret = hal_adcmp_wdg_en(&adcmp_ctrl->adcmp_dev, channel, 1);
    if (ret)
    {
        goto out;
    }

    hal_adcmp_wdg_range(&adcmp_ctrl->adcmp_dev, channel, upper_bd, lower_bd);
    adcmp_ctrl->last_wdg_ch = channel;

out:
    return count;
}
static DEVICE_ATTR_RW(threshold);

static ssize_t trig_delay_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str,
                     "p_delay  :   %u\n"
                     "n_delay  :   %u\n",
                     adcmp_ctrl->adcmp_dev.inje_cfg.p_delay, adcmp_ctrl->adcmp_dev.inje_cfg.n_delay);

    return (str - buf);
}

static ssize_t trig_delay_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u32                   p_delay    = 0;
    u32                   n_delay    = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    ret = sscanf(buf, "%u %u", &p_delay, &n_delay);
    if (ret != 2)
    {
        adcmp_err("invalid argument, correct format: echo [p_delay] [n_delay]> trig_delay\n");
        goto out;
    }

    hal_adcmp_inject_trig_delay(&adcmp_ctrl->adcmp_dev, p_delay, n_delay);

out:
    return count;
}
static DEVICE_ATTR_RW(trig_delay);

static ssize_t freerun_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str,
                     "average count  :   %hhu\n"
                     "sample time    :   %hu\n",
                     adcmp_ctrl->adcmp_dev.regu_cfg.avg_cnt, adcmp_ctrl->adcmp_dev.regu_cfg.sample_time);

    return (str - buf);
}

static ssize_t freerun_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret         = 0;
    u8                    avg_cnt     = 0;
    u16                   sample_time = 0;
    struct adcmp_control *adcmp_ctrl  = (struct adcmp_control *)dev_get_drvdata(dev);

    ret = sscanf(buf, "%hhu %hu", &avg_cnt, &sample_time);
    if (ret != 2)
    {
        adcmp_err("invalid argument, correct format: echo [average count] [sample time] > freerun\n");
        goto out;
    }

    hal_adcmp_freerun(&adcmp_ctrl->adcmp_dev, avg_cnt, sample_time);

out:
    return count;
}
static DEVICE_ATTR_RW(freerun);

static ssize_t inject_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str,
                     "mode    :   %hhu\n"
                     "enable  :   %hhu\n",
                     adcmp_ctrl->adcmp_dev.inje_cfg.trig_mode, adcmp_ctrl->adcmp_dev.inje_cfg.enable);

    return (str - buf);
}

static ssize_t inject_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u8                    mode       = 0;
    u8                    enable     = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    ret = sscanf(buf, "%hhu %hhu", &mode, &enable);
    if (ret != 2)
    {
        adcmp_err("invalid argument, correct format: echo [trigger mode] [enable] > inject\n");
        goto out;
    }

    ret = hal_adcmp_inject_trig_mode(&adcmp_ctrl->adcmp_dev, mode);
    if (ret)
    {
        goto out;
    }

    if (enable)
    {
        if (!adcmp_ctrl->clock_en)
        {
            ret = clk_prepare_enable(adcmp_ctrl->adcmp_clk);
            if (ret)
            {
                adcmp_err("fail to enable adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
                goto out;
            }
            adcmp_ctrl->clock_en++;
        }
        adcmp_ctrl->adcmp_dev.inje_cfg.enable = 1;
    }
    else
    {
        hal_adcmp_inject_enable(&adcmp_ctrl->adcmp_dev, 0);
        if ((adcmp_ctrl->clock_en) && (!adcmp_ctrl->adcmp_dev.regu_cfg.enable))
        {
            clk_disable_unprepare(adcmp_ctrl->adcmp_clk);
            adcmp_ctrl->clock_en--;
        }
    }

out:
    return count;
}
static DEVICE_ATTR_RW(inject);

static ssize_t regular_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                str        = buf;
    char *                end        = buf + PAGE_SIZE;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str,
                     "mode    :   %hhu\n"
                     "enable  :   %hhu\n",
                     adcmp_ctrl->adcmp_dev.regu_cfg.trig_mode, adcmp_ctrl->adcmp_dev.regu_cfg.enable);

    return (str - buf);
}

static ssize_t regular_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                   ret        = 0;
    u8                    mode       = 0;
    u8                    enable     = 0;
    struct adcmp_control *adcmp_ctrl = (struct adcmp_control *)dev_get_drvdata(dev);

    ret = sscanf(buf, "%hhu %hhu", &mode, &enable);
    if (ret != 2)
    {
        adcmp_err("invalid argument, correct format: echo [trigger mode] [enable] > regular\n");
        goto out;
    }

    ret = hal_adcmp_regular_trig_mode(&adcmp_ctrl->adcmp_dev, mode);
    if (ret)
    {
        goto out;
    }

    if (enable)
    {
        if (!adcmp_ctrl->clock_en)
        {
            ret = clk_prepare_enable(adcmp_ctrl->adcmp_clk);
            if (ret)
            {
                adcmp_err("fail to enable adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
                goto out;
            }
            adcmp_ctrl->clock_en++;
        }
        adcmp_ctrl->adcmp_dev.regu_cfg.enable = 1;
    }
    else
    {
        hal_adcmp_regular_enable(&adcmp_ctrl->adcmp_dev, 0);
        if ((adcmp_ctrl->clock_en) && (!adcmp_ctrl->adcmp_dev.inje_cfg.enable))
        {
            clk_disable_unprepare(adcmp_ctrl->adcmp_clk);
            adcmp_ctrl->clock_en--;
        }
    }

out:
    return count;
}
static DEVICE_ATTR_RW(regular);

static int drv_adcmp_sysfs_file(struct adcmp_control *adcmp_ctrl)
{
    int ret = 0;

    ret = snprintf(adcmp_ctrl->dev_name, sizeof(adcmp_ctrl->dev_name), "adcmp%u", adcmp_ctrl->adcmp_dev.group);
    if (ret < 0)
    {
        adcmp_err("fail to name adcmp%u device\n", adcmp_ctrl->adcmp_dev.group);
        return ret;
    }

    adcmp_ctrl->sysdev =
        device_create(msys_get_sysfs_class(), NULL, adcmp_ctrl->adcmp_dev_t, NULL, "%s", adcmp_ctrl->dev_name);
    if (IS_ERR_OR_NULL(adcmp_ctrl->sysdev))
    {
        adcmp_err("fail to creates adcmp%u device and registers it with sysfs\n", &adcmp_ctrl->adcmp_dev.group);
        return -ENODEV;
    }
    dev_set_drvdata(adcmp_ctrl->sysdev, (void *)adcmp_ctrl);

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_regular);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u regular sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_inject);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u inject sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_freerun);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u freerun sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_trig_delay);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u trigger delay sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_threshold);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u watchdog range sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_data);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u data sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_data_list);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u data list sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    ret = device_create_file(adcmp_ctrl->sysdev, &dev_attr_ref_voltage);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u reference voltage sysfs file\n", adcmp_ctrl->adcmp_dev.group);
        goto err;
    }

    return 0;

err:
    device_destroy(msys_get_sysfs_class(), adcmp_ctrl->adcmp_dev_t);
    return ret;
}

static int drv_adcmp_dma_config(struct adcmp_control *adcmp_ctrl)
{
    int                        ret = 0;
    MSYS_DMEM_INFO             adc_info;
    struct hal_adcmp_dma_addr *dma_addr;

    dma_addr = &adcmp_ctrl->adcmp_dev.dma_addr;
    if (adcmp_ctrl->adcmp_dev.dma_en && (!dma_addr->virt_addr))
    {
        adc_info.length = adcmp_ctrl->adcmp_dev.dma_size;
        scnprintf(adc_info.name, sizeof(adc_info.name), "SGS ADCMP%u DMA", adcmp_ctrl->adcmp_dev.group);
        ret = msys_request_dmem(&adc_info);
        if (ret)
        {
            adcmp_err("fail to alloc mem for adcmp%u dma \n", adcmp_ctrl->adcmp_dev.group);
            goto out;
        }
        dma_addr->virt_addr = adc_info.kvirt;
        dma_addr->phys_addr = adc_info.phys;
        dma_addr->miu_addr  = (u64)Chip_Phys_to_MIU((ss_phys_addr_t)dma_addr->phys_addr);
    }

out:
    return ret;
}

static void drv_adcmp_clock_release(struct adcmp_control *adcmp_ctrl)
{
    adcmp_ctrl->parent_hw = clk_hw_get_parent_by_index(__clk_get_hw(adcmp_ctrl->adcmp_clk), 0);
    clk_set_parent(adcmp_ctrl->adcmp_clk, adcmp_ctrl->parent_hw->clk);
    clk_put(adcmp_ctrl->adcmp_clk);
}

static int drv_adcmp_clock_set(struct platform_device *pdev, struct adcmp_control *adcmp_ctrl)
{
    int ret       = 0;
    u32 clk_level = 0;

    ret = of_property_read_u32(pdev->dev.of_node, "clk-select", &clk_level);
    if (ret < 0)
    {
        adcmp_err("fail to get adcmp%u clock select from dts\n", adcmp_ctrl->adcmp_dev.group);
        return ret;
    }

    adcmp_ctrl->adcmp_clk = of_clk_get(pdev->dev.of_node, 0);
    if (IS_ERR_OR_NULL(adcmp_ctrl->adcmp_clk))
    {
        adcmp_err("fail to allocate and link adcmp%u clk to clk_core\n", adcmp_ctrl->adcmp_dev.group);
        return PTR_ERR(adcmp_ctrl->adcmp_clk);
    }

    adcmp_ctrl->parent_hw = clk_hw_get_parent_by_index(__clk_get_hw(adcmp_ctrl->adcmp_clk), clk_level);
    if (IS_ERR_OR_NULL(adcmp_ctrl->parent_hw))
    {
        adcmp_err("failed to get adcmp%u hw parent clk by index\n", adcmp_ctrl->adcmp_dev.group);
        return PTR_ERR(adcmp_ctrl->parent_hw);
    }

    ret = clk_set_parent(adcmp_ctrl->adcmp_clk, adcmp_ctrl->parent_hw->clk);
    if (ret)
    {
        adcmp_err("fail to switch adcmp%u clk\n", adcmp_ctrl->adcmp_dev.group);
        return ret;
    }

    adcmp_ctrl->adcmp_dev.clk_rate = clk_get_rate(adcmp_ctrl->adcmp_clk);
    if (!adcmp_ctrl->adcmp_dev.clk_rate)
    {
        adcmp_err("fail to get adcmp%u clk rate\n", adcmp_ctrl->adcmp_dev.group);
        return -EINVAL;
    }

    return 0;
}

static int drv_adcmp_probe(struct platform_device *pdev)
{
    int                   i          = 0;
    int                   ret        = 0;
    u32                   method     = 0;
    u32                   channel    = 0;
    u32                   dma_cnt    = 0;
    u32                   ref_vol    = 0;
    struct resource *     res        = NULL;
    struct adcmp_control *adcmp_ctrl = NULL;

    adcmp_ctrl = devm_kzalloc(&pdev->dev, sizeof(*adcmp_ctrl), GFP_KERNEL);
    if (adcmp_ctrl == NULL)
    {
        adcmp_err("fail to allocate memory\n");
        return -ENOMEM;
    }

    ret = of_property_read_u32(pdev->dev.of_node, "group", &adcmp_ctrl->adcmp_dev.group);
    if (ret < 0)
    {
        adcmp_err("fail to get adcmp group from dts\n");
        return ret;
    }

    for (i = 0; i < HAL_ADCMP_BANK_NUM; i++)
    {
        res = platform_get_resource(pdev, IORESOURCE_MEM, i);
        if ((!res) || (!res->start))
        {
            adcmp_err("fail to get a resource from adcmp%u device\n", adcmp_ctrl->adcmp_dev.group);
            return PTR_ERR(res);
        }
        adcmp_ctrl->adcmp_dev.bank_base[i] = IO_ADDRESS(res->start);
    }

    ret = drv_adcmp_clock_set(pdev, adcmp_ctrl);
    if (ret)
    {
        goto out1;
    }

    adcmp_ctrl->int_en = of_property_read_bool(pdev->dev.of_node, "interrupts-enable");
    if (adcmp_ctrl->int_en)
    {
        adcmp_ctrl->irq = irq_of_parse_and_map(pdev->dev.of_node, 0);
        if (!adcmp_ctrl->irq)
        {
            adcmp_err("fail to parse and map adcmp%u interrupt into linux virq space\n", adcmp_ctrl->adcmp_dev.group);
            goto out2;
        }

        init_completion(&adcmp_ctrl->callback_done);
        init_completion(&adcmp_ctrl->user_done);

        adcmp_ctrl->adcmp_dev.dma_en = of_property_read_bool(pdev->dev.of_node, "dma-enable");
        if (adcmp_ctrl->adcmp_dev.dma_en)
        {
            adcmp_dbg("adcmp%u use dma mode sample data\n", adcmp_ctrl->adcmp_dev.group);
            ret = of_property_read_u32(pdev->dev.of_node, "dma-count", &dma_cnt);
            if (ret < 0)
            {
                adcmp_err("fail to get adcmp%u dma count from dts\n", adcmp_ctrl->adcmp_dev.group);
                goto out2;
            }
            else
            {
                adcmp_ctrl->adcmp_dev.dma_size = dma_cnt * 2;
            }

            adcmp_ctrl->adcmp_dev.dma_data =
                devm_kzalloc(&pdev->dev, (adcmp_ctrl->adcmp_dev.dma_size) * sizeof(u8), GFP_KERNEL);
            if (adcmp_ctrl->adcmp_dev.dma_data == NULL)
            {
                adcmp_err("fail to allocate adcmp%u dma memory\n", adcmp_ctrl->adcmp_dev.group);
                ret = -ENOMEM;
                goto out2;
            }

            ret = drv_adcmp_dma_config(adcmp_ctrl);
            if (ret)
            {
                goto out2;
            }

            adcmp_ctrl->workrun       = 1;
            adcmp_ctrl->dma_workqueue = create_workqueue("adcmp_workqueue");
            INIT_WORK(&adcmp_ctrl->dma_work, drv_adcmp_dma_workquene);
            queue_work(adcmp_ctrl->dma_workqueue, &adcmp_ctrl->dma_work);
            sema_init(&adcmp_ctrl->dma_semp, 1);
        }
    }

    ret = of_property_read_u32(pdev->dev.of_node, "ref-voltage", &ref_vol);
    if (ret < 0)
    {
        ref_vol = HAL_ADCMP_VOL_1P8;
    }

    for (i = 0; i < HAL_ADCMP_MAX_CH; i++)
    {
        adcmp_ctrl->adcmp_dev.ref_vol[i] = ref_vol;

        ret = of_property_read_u32_index(pdev->dev.of_node, "external-res", i, &adcmp_ctrl->adcmp_dev.exter_res[i]);
        if (ret)
        {
            adcmp_ctrl->adcmp_dev.exter_res[i] = 0;
        }

        ret = of_property_read_u32_index(pdev->dev.of_node, "upper-bound", i, &adcmp_ctrl->adcmp_dev.upper_bd[i]);
        if (ret)
        {
            adcmp_ctrl->adcmp_dev.upper_bd[i] = 0x3FF;
        }

        ret = of_property_read_u32_index(pdev->dev.of_node, "lower-bound", i, &adcmp_ctrl->adcmp_dev.lower_bd[i]);
        if (ret)
        {
            adcmp_ctrl->adcmp_dev.lower_bd[i] = 0;
        }
    }

    ret = of_property_read_u32(pdev->dev.of_node, "regular-method", &method);
    if (ret < 0)
    {
        adcmp_dbg("fail to get adcmp regular method from dts\n");
        adcmp_ctrl->adcmp_dev.regu_cfg.trig_method = 0;
    }
    else
    {
        adcmp_ctrl->adcmp_dev.regu_cfg.trig_method = method;
    }

    ret = of_property_read_u32(pdev->dev.of_node, "inject-method", &method);
    if (ret < 0)
    {
        adcmp_dbg("fail to get adcmp inject method from dts\n");
        adcmp_ctrl->adcmp_dev.inje_cfg.trig_method = 0;
    }
    else
    {
        adcmp_ctrl->adcmp_dev.inje_cfg.trig_method = method;
    }

    for (i = 0; i <= HAL_ADCMP_REGU_CH; i++)
    {
        ret = of_property_read_u32_index(pdev->dev.of_node, "regular-ch", i, &channel);
        if ((!ret) && (i != HAL_ADCMP_REGU_CH))
        {
            adcmp_ctrl->adcmp_dev.regu_cfg.ch_list[i] = channel;
        }
        else
        {
            adcmp_ctrl->adcmp_dev.regu_cfg.seq_len = i;
            break;
        }
    }

    for (i = 0; i <= HAL_ADCMP_INJE_CH; i++)
    {
        ret = of_property_read_u32_index(pdev->dev.of_node, "inject-ch", i, &channel);
        if ((!ret) && (i != HAL_ADCMP_INJE_CH))
        {
            adcmp_ctrl->adcmp_dev.inje_cfg.ch_list[i] = channel;
        }
        else
        {
            adcmp_ctrl->adcmp_dev.inje_cfg.seq_len = i;
            break;
        }
    }

    ret = alloc_chrdev_region(&adcmp_ctrl->adcmp_dev_t, 0, 1, "adcmp");
    if (ret)
    {
        adcmp_err("fail to alloc adcmp%u char device\n", adcmp_ctrl->adcmp_dev.group);
        goto out3;
    }

    adcmp_ctrl->adcmp_fops.owner          = THIS_MODULE;
    adcmp_ctrl->adcmp_fops.open           = drv_adcmp_open;
    adcmp_ctrl->adcmp_fops.release        = drv_adcmp_release;
    adcmp_ctrl->adcmp_fops.fasync         = drv_adcmp_fasync;
    adcmp_ctrl->adcmp_fops.unlocked_ioctl = drv_adcmp_ioctl;
    cdev_init(&adcmp_ctrl->adcmp_cdev, &adcmp_ctrl->adcmp_fops);

    ret = cdev_add(&adcmp_ctrl->adcmp_cdev, MKDEV(MAJOR(adcmp_ctrl->adcmp_dev_t), MINOR(adcmp_ctrl->adcmp_dev_t)), 1);
    if (ret)
    {
        adcmp_err("fail to add adcmp%u char device to the system\n", adcmp_ctrl->adcmp_dev.group);
        goto out4;
    }

    ret = drv_adcmp_sysfs_file(adcmp_ctrl);
    if (ret)
    {
        goto out5;
    }

    ret = drv_adcmp_iio_init(pdev, adcmp_ctrl);
    if (ret)
    {
        goto out6;
    }

    platform_set_drvdata(pdev, adcmp_ctrl);
    INIT_LIST_HEAD(&adcmp_ctrl->group_node);
    list_add(&adcmp_ctrl->group_node, &adcmp_group_list);
    spin_lock_init(&adcmp_ctrl->trig_lock);
    ret = hal_adcmp_init(&adcmp_ctrl->adcmp_dev);
    if (ret)
    {
        goto out6;
    }

    if (adcmp_ctrl->int_en)
    {
        ret = snprintf(adcmp_ctrl->irq_name, sizeof(adcmp_ctrl->irq_name), "adcmp-%u", adcmp_ctrl->adcmp_dev.group);
        if (ret < 0)
        {
            adcmp_err("fail to name adcmp%u irq\n", adcmp_ctrl->adcmp_dev.group);
            goto out6;
        }

        ret = devm_request_irq(&pdev->dev, adcmp_ctrl->irq, drv_adcmp_int_handler, IRQF_SHARED,
                               (const char *)adcmp_ctrl->irq_name, adcmp_ctrl);
        if (ret < 0)
        {
            adcmp_err("fail to request adcmp%u irq\n", adcmp_ctrl->adcmp_dev.group);
            goto out6;
        }
    }

#if defined(CONFIG_SGS_PADMUX) && defined(CONFIG_SGS_GPIO)
    for (i = 0; i < HAL_ADCMP_TTL_CH; i++)
    {
        drv_gpio_pull_off(drv_padmux_getpad(drv_padmux_getpuse(PUSE_PWMADC, i, PWMADC_NA)));
    }
#endif

    return 0;

out6:
    device_destroy(msys_get_sysfs_class(), adcmp_ctrl->adcmp_dev_t);
out5:
    cdev_del(&adcmp_ctrl->adcmp_cdev);
out4:
    unregister_chrdev_region(adcmp_ctrl->adcmp_dev_t, 1);
out3:
    if (adcmp_ctrl->adcmp_dev.dma_en && adcmp_ctrl->int_en)
    {
        adcmp_ctrl->workrun = 0;
        complete(&adcmp_ctrl->callback_done);
        destroy_workqueue(adcmp_ctrl->dma_workqueue);
    }
out2:
    drv_adcmp_clock_release(adcmp_ctrl);
out1:
    return ret;
}

static int drv_adcmp_remove(struct platform_device *pdev)
{
    int                        ret;
    MSYS_DMEM_INFO             adc_info;
    struct hal_adcmp_dma_addr *dma_addr;
    struct adcmp_control *     pos        = NULL;
    struct adcmp_control *     tmp        = NULL;
    struct adcmp_control *     adcmp_ctrl = platform_get_drvdata(pdev);

    hal_adcmp_deinit(&adcmp_ctrl->adcmp_dev);

    list_for_each_entry_safe(pos, tmp, &adcmp_group_list, group_node)
    {
        list_del(&pos->group_node);
    }

    device_destroy(msys_get_sysfs_class(), adcmp_ctrl->adcmp_dev_t);
    cdev_del(&adcmp_ctrl->adcmp_cdev);
    unregister_chrdev_region(adcmp_ctrl->adcmp_dev_t, 1);

    dma_addr = &adcmp_ctrl->adcmp_dev.dma_addr;
    if (adcmp_ctrl->adcmp_dev.dma_en && adcmp_ctrl->int_en)
    {
        adc_info.length = adcmp_ctrl->adcmp_dev.dma_size;
        scnprintf(adc_info.name, sizeof(adc_info.name), "SGS ADCMP%u DMA", adcmp_ctrl->adcmp_dev.group);
        adc_info.kvirt = dma_addr->virt_addr;
        adc_info.phys  = dma_addr->phys_addr;
        ret            = msys_release_dmem(&adc_info);
        if (ret)
        {
            adcmp_err("fail to release adcmp%u dma memory\n", adcmp_ctrl->adcmp_dev.group);
        }
        dma_addr->miu_addr = 0x0;

        adcmp_ctrl->workrun = 0;
        complete(&adcmp_ctrl->callback_done);
        destroy_workqueue(adcmp_ctrl->dma_workqueue);
    }

    drv_adcmp_clock_release(adcmp_ctrl);

    return 0;
}

s32 drv_adcmp_get_ref_vol(u8 group, u32 *voltage)
{
    u8                    chan = 0;
    struct adcmp_control *pos  = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            if (pos->adcmp_dev.regu_cfg.seq_len)
            {
                chan = pos->adcmp_dev.regu_cfg.ch_list[0];
            }
            else if (pos->adcmp_dev.inje_cfg.seq_len)
            {
                chan = pos->adcmp_dev.inje_cfg.ch_list[0];
            }
            else
            {
                adcmp_err("adcmp%hhu channel layout fail\n", group);
                return -EINVAL;
            }

            *voltage = hal_adcmp_get_ref_vol(&pos->adcmp_dev, chan);

            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_get_ref_vol);

s32 drv_adcmp_sample_channel(u8 group, u8 channel, u16 *value)
{
    int                   ret = 0;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
#ifdef CONFIG_SGS_ADCMP_FILTER
            ret = hal_adcmp_channel_data_filter(&pos->adcmp_dev, channel, value);
#else
            ret = hal_adcmp_channel_data(&pos->adcmp_dev, channel, value);
#endif
            return ret;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_sample_channel);

s32 drv_adcmp_sample_sequence(u8 group, u16 *value)
{
    s32                   ret = 0;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
#ifdef CONFIG_SGS_ADCMP_FILTER
            ret = hal_adcmp_sequence_data_filter(&pos->adcmp_dev, value);
#else
            ret = hal_adcmp_sequence_data(&pos->adcmp_dev, value);
#endif
            return ret;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_sample_sequence);

s32 drv_adcmp_set_bound(struct adcmp_bound *adcmp_bd, u8 group)
{
    s32                   ret;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            ret = hal_adcmp_wdg_en(&pos->adcmp_dev, adcmp_bd->channel, 1);
            if (ret)
            {
                return ret;
            }

            hal_adcmp_wdg_range(&pos->adcmp_dev, adcmp_bd->channel, adcmp_bd->upper_bd, adcmp_bd->lower_bd);
            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_set_bound);

s32 drv_adcmp_set_config(struct adcmp_config *adcmp_cfg, u8 group)
{
    s32                   ret;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            if (adcmp_cfg->regu_en)
            {
                if (!pos->clock_en)
                {
                    ret = clk_prepare_enable(pos->adcmp_clk);
                    if (ret)
                    {
                        adcmp_err("fail to enable adcmp%u clk\n", pos->adcmp_dev.group);
                        return ret;
                    }
                    pos->clock_en++;
                }

                ret = hal_adcmp_regular_trig_mode(&pos->adcmp_dev, adcmp_cfg->regu_mod);
                if (ret)
                {
                    return ret;
                }

                if (adcmp_cfg->regu_mod == HAL_ADCMP_FREEERUN)
                {
                    ret = hal_adcmp_freerun(&pos->adcmp_dev, adcmp_cfg->avg_cnt, adcmp_cfg->sample_time);
                    if (ret)
                    {
                        return ret;
                    }
                }
                pos->adcmp_dev.regu_cfg.enable = 1;
            }
            else
            {
                hal_adcmp_regular_enable(&pos->adcmp_dev, 0);
                if ((pos->clock_en) && (!pos->adcmp_dev.inje_cfg.enable))
                {
                    clk_disable_unprepare(pos->adcmp_clk);
                    pos->clock_en--;
                }
            }

            if (adcmp_cfg->inje_en)
            {
                if (!pos->clock_en)
                {
                    ret = clk_prepare_enable(pos->adcmp_clk);
                    if (ret)
                    {
                        adcmp_err("fail to enable adcmp%u clk\n", pos->adcmp_dev.group);
                        return ret;
                    }
                    pos->clock_en++;
                }

                ret = hal_adcmp_inject_trig_mode(&pos->adcmp_dev, adcmp_cfg->inje_mod);
                if (ret)
                {
                    return ret;
                }

                hal_adcmp_inject_trig_delay(&pos->adcmp_dev, adcmp_cfg->p_delay, adcmp_cfg->n_delay);
                pos->adcmp_dev.inje_cfg.enable = 1;
            }
            else
            {
                hal_adcmp_inject_enable(&pos->adcmp_dev, 0);
                if ((pos->clock_en) && (!pos->adcmp_dev.regu_cfg.enable))
                {
                    clk_disable_unprepare(pos->adcmp_clk);
                    pos->clock_en--;
                }
            }

            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_set_config);

s32 drv_adcmp_get_config(struct adcmp_config *adcmp_cfg, u8 group)
{
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            adcmp_cfg->regu_en     = pos->adcmp_dev.regu_cfg.enable;
            adcmp_cfg->regu_mod    = pos->adcmp_dev.regu_cfg.trig_mode;
            adcmp_cfg->avg_cnt     = pos->adcmp_dev.regu_cfg.avg_cnt;
            adcmp_cfg->sample_time = pos->adcmp_dev.regu_cfg.sample_time;
            adcmp_cfg->inje_en     = pos->adcmp_dev.inje_cfg.enable;
            adcmp_cfg->inje_mod    = pos->adcmp_dev.inje_cfg.trig_mode;
            adcmp_cfg->p_delay     = pos->adcmp_dev.inje_cfg.p_delay;
            adcmp_cfg->n_delay     = pos->adcmp_dev.inje_cfg.n_delay;
            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_get_config);

s32 drv_adcmp_dma_sample_trigger(u8 group)
{
    s32                   ret = 0;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            spin_lock(&pos->trig_lock);
            reinit_completion(&pos->callback_done);
            ret = hal_adcmp_dma_sample_enable(&pos->adcmp_dev, 1);
            if (ret)
            {
                adcmp_err("adcmp%u dma sample trigger fail\n", group);
                spin_unlock(&pos->trig_lock);
                return ret;
            }
            spin_unlock(&pos->trig_lock);
            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_dma_sample_trigger);

s32 drv_adcmp_dma_sample_stop(u8 group)
{
    s32                   ret = 0;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            ret = hal_adcmp_dma_sample_enable(&pos->adcmp_dev, 0);
            if (ret)
            {
                adcmp_err("adcmp%u dma sample trigger fail\n", group);
                return ret;
            }

            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_dma_sample_stop);

s32 drv_adcmp_dma_sample_data(u8 group, u16 *value)
{
    s32                   ret = 0;
    struct adcmp_control *pos = NULL;

    list_for_each_entry(pos, &adcmp_group_list, group_node)
    {
        if (pos->adcmp_dev.group == group)
        {
            if (pos->adcmp_dev.dma_en)
            {
                down(&pos->dma_semp);
                hal_adcmp_dma_data_handing(&pos->adcmp_dev);
                memcpy(value, pos->adcmp_dev.dma_data, pos->adcmp_dev.dma_size);
                up(&pos->dma_semp);
            }
            else
            {
                adcmp_err("adcmp%hhu need to enable DMA first\n", group);
                ret = -EINVAL;
            }
            return ret;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_dma_sample_data);

s32 drv_adcmp_register_callback(u8 group, adcmp_cb_t cb_t)
{
    struct adcmp_cb *cb_pos = NULL;
    struct adcmp_cb *cb_hub = NULL;

    list_for_each_entry(cb_pos, &adcmp_callback_list, cb_node)
    {
        if ((cb_pos->cb_t == cb_t) && (cb_pos->group == group))
        {
            adcmp_err("adcmp%hhu callback function has been registered\n", group);
            return -EINVAL;
        }
    }

    cb_hub = CamOsMemAlloc(sizeof(struct adcmp_cb));
    if (!cb_hub)
    {
        adcmp_err("fail to alloc adcmp%hhu callback function memory\n", group);
        return -ENOMEM;
    }
    INIT_LIST_HEAD(&cb_hub->cb_node);
    list_add(&cb_hub->cb_node, &adcmp_callback_list);
    cb_hub->group = group;
    cb_hub->cb_t  = cb_t;

    return 0;
}
EXPORT_SYMBOL(drv_adcmp_register_callback);

s32 drv_adcmp_unregister_callback(u8 group, adcmp_cb_t cb_t)
{
    struct adcmp_cb *cb_pos = NULL;

    list_for_each_entry(cb_pos, &adcmp_callback_list, cb_node)
    {
        if ((cb_pos->cb_t == cb_t) && (cb_pos->group == group))
        {
            list_del(&cb_pos->cb_node);
            cb_pos->cb_t = NULL;
            CamOsMemRelease(cb_pos);
            return 0;
        }
    }

    adcmp_err("unsupported adcmp%hhu device\n", group);
    return -EINVAL;
}
EXPORT_SYMBOL(drv_adcmp_unregister_callback);

#ifdef CONFIG_PM_SLEEP
static int drv_adcmp_suspend(struct platform_device *pdev, pm_message_t state)
{
    struct adcmp_control *adcmp_ctrl = platform_get_drvdata(pdev);
    struct hal_adcmp_dev *adcmp_dev  = &adcmp_ctrl->adcmp_dev;

    hal_adcmp_analog_disable(adcmp_dev);

    return 0;
}

static int drv_adcmp_resume(struct platform_device *pdev)
{
    int                   i          = 0;
    int                   ret        = 0;
    struct adcmp_control *adcmp_ctrl = platform_get_drvdata(pdev);
    struct hal_adcmp_dev *adcmp_dev  = &adcmp_ctrl->adcmp_dev;

#if defined(CONFIG_SGS_PADMUX) && defined(CONFIG_SGS_GPIO)
    for (i = 0; i < HAL_ADCMP_TTL_CH; i++)
    {
        drv_gpio_pull_off(drv_padmux_getpad(drv_padmux_getpuse(PUSE_PWMADC, i, PWMADC_NA)));
    }
#endif

    hal_adcmp_init(adcmp_dev);
    if (adcmp_dev->inje_cfg.seq_len)
    {
        hal_adcmp_inject_trig_delay(adcmp_dev, adcmp_dev->inje_cfg.p_delay, adcmp_dev->inje_cfg.n_delay);
    }
    hal_adcmp_inject_trig_mode(adcmp_dev, adcmp_dev->inje_cfg.trig_mode);
    hal_adcmp_regular_trig_mode(adcmp_dev, adcmp_dev->regu_cfg.trig_mode);
    if (adcmp_dev->regu_cfg.trig_mode == HAL_ADCMP_FREEERUN)
    {
        hal_adcmp_freerun(adcmp_dev, adcmp_dev->regu_cfg.avg_cnt, adcmp_dev->regu_cfg.sample_time);
    }

    return ret;
}
#endif /* CONFIG_PM_SLEEP */

static const struct of_device_id sgs_adcmp_of_match_table[] = {{.compatible = "sgs,adcmp"}, {}};

MODULE_DEVICE_TABLE(of, sgs_adcmp_of_match_table);

static struct platform_driver sgs_adcmp_driver = {
    .probe  = drv_adcmp_probe,
    .remove = drv_adcmp_remove,
#ifdef CONFIG_PM_SLEEP
    .suspend = drv_adcmp_suspend,
    .resume  = drv_adcmp_resume,
#endif
    .driver =
        {
            .name           = "sgs-adc-mp",
            .owner          = THIS_MODULE,
            .of_match_table = sgs_adcmp_of_match_table,
        },
};

module_platform_driver(sgs_adcmp_driver);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS Medium Precision ADC Driver");
MODULE_LICENSE("GPL v2");
