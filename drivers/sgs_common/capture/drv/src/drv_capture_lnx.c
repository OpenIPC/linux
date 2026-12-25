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
#include <linux/of_irq.h>
#include <linux/module.h>
#include <linux/interrupt.h>
#include <linux/miscdevice.h>
#include <linux/sched/clock.h>
#include <linux/clk-provider.h>
#include <linux/platform_device.h>
#include <ms_msys.h>
#include <ms_platform.h>
#include <drv_capture.h>
#include <hal_capture.h>

struct capture_control
{
    int                    irq;
    u64                    base;
    u8                     group;
    u8                     cap_ch;
    struct hal_capture_dev cap_dev;
    struct miscdevice      miscdev;
    struct clk *           cap_clk;
    u32                    clock_en;
    struct file_operations cap_fops;
    u32                    clk_freq;
    struct device *        chan_dev;
    struct clk_hw *        parent_hw;
    struct device *        group_dev;
    char                   irq_name[16];
    struct fasync_struct * async_queue;
};

static struct device *capture_basic_dev = NULL;

static int drv_capture_open(struct inode *node, struct file *file)
{
    int                     ret;
    struct capture_control *capture_ctrl =
        (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);

    if (!capture_ctrl->clock_en)
    {
        ret = clk_prepare_enable(capture_ctrl->cap_clk);
        if (ret)
        {
            capture_err("fail to enable capture%hhu clk\n", capture_ctrl->group);
            return ret;
        }
        capture_ctrl->clock_en++;
    }

    return 0;
}

static int drv_capture_release(struct inode *node, struct file *file)
{
    struct capture_control *capture_ctrl =
        (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);

    if (capture_ctrl->clock_en)
    {
        clk_disable_unprepare(capture_ctrl->cap_clk);
        capture_ctrl->clock_en--;
    }

    return 0;
}

static int drv_capture_fasync(int fd, struct file *file, int on)
{
    struct capture_control *capture_ctrl =
        (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);

    return fasync_helper(fd, file, on, &capture_ctrl->async_queue);
}

static irqreturn_t drv_capture_int_handler(int irq, void *dev_id)
{
    u16                     flag         = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_id;

    flag = hal_capture_int_flag(&capture_ctrl->cap_dev);
    if (flag)
    {
        hal_capture_pulse_cal_en(&capture_ctrl->cap_dev, 0);
        hal_capture_pulse_cal_en(&capture_ctrl->cap_dev, 1);
        kill_fasync(&capture_ctrl->async_queue, SIGIO, POLL_IN);
        hal_capture_int_clear(&capture_ctrl->cap_dev);
    }

    flag = hal_capture_timer_int_flag(&capture_ctrl->cap_dev);
    if (flag)
    {
        hal_capture_timer_int_clear(&capture_ctrl->cap_dev);
    }

    return IRQ_HANDLED;
}

u64 drv_capture_get_sys_time(void)
{
    return sched_clock();
}

static long drv_capture_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    u8                      i            = 0;
    int                     ret          = 0;
    u8                      chan_idx     = 0;
    struct capture_info     info         = {0};
    struct capture_config   cap_cfg      = {0};
    struct capture_control *capture_ctrl = NULL;

    if ((CAPTURE_IOC_MAGIC != _IOC_TYPE(cmd)) || (_IOC_NR(cmd) > CAPTURE_IOC_MAXNR))
    {
        return -ENOTTY;
    }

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

    switch (cmd)
    {
        case IOCTL_CAPTURE_SET_CONFIG:
            if (copy_from_user(&cap_cfg, (struct capture_config __user *)arg, sizeof(struct capture_config)))
            {
                return -EFAULT;
            }

            capture_ctrl = (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);

            if (cap_cfg.cap_enable)
            {
                ret = hal_capture_cap_edge_sel(&capture_ctrl->cap_dev, cap_cfg.channel, cap_cfg.cap_edge);
                if (ret)
                {
                    return -EINVAL;
                }
                hal_capture_enable(&capture_ctrl->cap_dev, 1);
            }
            else
            {
                hal_capture_enable(&capture_ctrl->cap_dev, 0);
            }

            if (cap_cfg.pul_enable)
            {
                ret = hal_capture_pulse_cal_edge(&capture_ctrl->cap_dev, cap_cfg.channel, cap_cfg.pul_edge);
                if (ret)
                {
                    return -EINVAL;
                }
                hal_capture_pulse_cal_en(&capture_ctrl->cap_dev, 1);
                hal_capture_pulse_bound(&capture_ctrl->cap_dev, cap_cfg.quad_pul_up, cap_cfg.quad_pul_dn);
            }
            else
            {
                hal_capture_pulse_cal_en(&capture_ctrl->cap_dev, 0);
            }

            for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
            {
                if (capture_ctrl->cap_dev.chan_idx[i] == cap_cfg.channel)
                {
                    if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (cap_cfg.channel % 2))
                    {
                        chan_idx = 1;
                    }
                    else
                    {
                        chan_idx = 0;
                    }

                    capture_ctrl->cap_dev.time_out[chan_idx] = cap_cfg.timeout;
                    return 0;
                }
            }

            break;

        case IOCTL_CAPTURE_GET_CONFIG:
            if (copy_from_user(&cap_cfg, (struct capture_config __user *)arg, sizeof(struct capture_config)))
            {
                return -EFAULT;
            }

            capture_ctrl = (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);
            if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (cap_cfg.channel % 2))
            {
                chan_idx = 1;
            }
            else
            {
                chan_idx = 0;
            }

            cap_cfg.cap_enable  = capture_ctrl->cap_dev.cap_en;
            cap_cfg.pul_enable  = capture_ctrl->cap_dev.pul_en;
            cap_cfg.quad_pul_up = capture_ctrl->cap_dev.pulse_cnt_up;
            cap_cfg.quad_pul_dn = capture_ctrl->cap_dev.pulse_cnt_dn;
            cap_cfg.cap_edge    = capture_ctrl->cap_dev.cap_edge[chan_idx];
            cap_cfg.pul_edge    = capture_ctrl->cap_dev.pul_edge[chan_idx];
            cap_cfg.timeout     = capture_ctrl->cap_dev.time_out[chan_idx];
            if (copy_to_user((struct capture_config __user *)arg, &cap_cfg, sizeof(struct capture_config)))
            {
                return -EFAULT;
            }
            break;

        case IOCTL_CAPTURE_RD_PERIOD:
            if (copy_from_user(&info, (struct capture_info __user *)arg, sizeof(struct capture_info)))
            {
                return -EFAULT;
            }

            capture_ctrl = (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);

            hal_capture_period(&capture_ctrl->cap_dev, info.channel);

            if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (info.channel % 2))
            {
                chan_idx = 1;
            }
            else
            {
                chan_idx = 0;
            }
            info.period = capture_ctrl->cap_dev.period[chan_idx];
            info.duty_i = capture_ctrl->cap_dev.duty_i[chan_idx];
            info.duty_d = capture_ctrl->cap_dev.duty_d[chan_idx];

            if (copy_to_user((struct capture_info __user *)arg, &info, sizeof(struct capture_info)))
            {
                return -EFAULT;
            }
            break;

        case IOCTL_CAPTURE_RD_PULSE:
            if (copy_from_user(&info, (struct capture_info __user *)arg, sizeof(struct capture_info)))
            {
                return -EFAULT;
            }

            capture_ctrl = (struct capture_control *)container_of(file->f_op, struct capture_control, cap_fops);

            if (capture_ctrl->cap_dev.pulse_cal_ch != info.channel)
            {
                capture_err("capture%hhu pulses must use the specified channel\n", capture_ctrl->group);
                return -EINVAL;
            }

            hal_capture_pulse(&capture_ctrl->cap_dev, info.channel);

            if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (info.channel % 2))
            {
                chan_idx = 1;
            }
            else
            {
                chan_idx = 0;
            }

            info.dir = hal_capture_direction(&capture_ctrl->cap_dev);
            if (capture_ctrl->cap_dev.pul_edge[chan_idx] == HAL_CAPTURE_BOTH_EDGE)
            {
                info.pulse = capture_ctrl->cap_dev.pulse_cnt[chan_idx].pulse_num / 2;
            }
            else
            {
                info.pulse = capture_ctrl->cap_dev.pulse_cnt[chan_idx].pulse_num;
            }

            if (copy_to_user((struct capture_info __user *)arg, &info, sizeof(struct capture_info)))
            {
                return -EFAULT;
            }
            break;
    }

    return 0;
}

static void drv_capture_dev_release(struct device *dev)
{
    kfree(dev);
}

static ssize_t timeout_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                      i            = 0;
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
    {
        str += scnprintf(str, end - str, "channel:%hhu, time:%llu ns\n", capture_ctrl->cap_dev.chan_idx[i],
                         capture_ctrl->cap_dev.time_out[i]);
    }

    return (str - buf);
}

static ssize_t timeout_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    u8                      i            = 0;
    int                     arg          = 0;
    u8                      channel      = 0;
    u8                      chan_idx     = 0;
    u64                     time_out     = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    arg = sscanf(buf, "%hhu %llu", &channel, &time_out);
    if (arg != 2)
    {
        capture_err("invalid argument, echo [channel] [time ns] > time_out\n");
        goto out;
    }

    for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
    {
        if (capture_ctrl->cap_dev.chan_idx[i] == channel)
        {
            if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (channel % 2))
            {
                chan_idx = 1;
            }
            else
            {
                chan_idx = 0;
            }

            capture_ctrl->cap_dev.time_out[chan_idx] = time_out;
            goto out;
        }
    }

    capture_err("capture channel do not support\n");

out:
    return count;
}
static DEVICE_ATTR_RW(timeout);

static ssize_t pulse_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                      chan_idx     = 0;
    u32                     pulse_num    = 0;
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    hal_capture_pulse(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.pulse_cal_ch);

    if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (capture_ctrl->cap_dev.pulse_cal_ch % 2))
    {
        chan_idx = 1;
    }
    else
    {
        chan_idx = 0;
    }

    if (capture_ctrl->cap_dev.pul_edge[chan_idx] == HAL_CAPTURE_BOTH_EDGE)
    {
        pulse_num = capture_ctrl->cap_dev.pulse_cnt[chan_idx].pulse_num / 2;
    }
    else
    {
        pulse_num = capture_ctrl->cap_dev.pulse_cnt[chan_idx].pulse_num;
    }

    str += scnprintf(str, end - str, "%u \n", capture_ctrl->cap_dev.pulse_cnt[chan_idx].pulse_num);

    return (str - buf);
}
static DEVICE_ATTR_RO(pulse);

static ssize_t pulse_bound_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    str +=
        scnprintf(str, end - str, "%hu %hu\n", capture_ctrl->cap_dev.pulse_cnt_up, capture_ctrl->cap_dev.pulse_cnt_dn);

    return (str - buf);
}

static ssize_t pulse_bound_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                     ret          = 0;
    int                     arg          = 0;
    u16                     max          = 0;
    u16                     min          = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    arg = sscanf(buf, "%hu %hu", &max, &min);
    if (arg != 2)
    {
        capture_err("invalid argument, correct format: echo [max] [min] > pulse_bound\n");
        goto out;
    }

    ret = hal_capture_pulse_bound(&capture_ctrl->cap_dev, max, min);
    if (ret)
    {
        capture_err("pulse bound is only supported in quad mode\n");
    }

out:
    return count;
}
static DEVICE_ATTR_RW(pulse_bound);

static ssize_t direction_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                      dir          = 0;
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    dir = hal_capture_direction(&capture_ctrl->cap_dev);

    str += scnprintf(str, end - str, "%hhu\n", dir);

    return (str - buf);
}
static DEVICE_ATTR_RO(direction);

static ssize_t pulse_edge_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                      chan_idx     = 0;
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (capture_ctrl->cap_dev.pulse_cal_ch % 2))
    {
        chan_idx = 1;
    }
    else
    {
        chan_idx = 0;
    }

    str += scnprintf(str, end - str, "%hhu\n", capture_ctrl->cap_dev.pul_edge[chan_idx]);

    return (str - buf);
}

static ssize_t pulse_edge_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                     ret          = 0;
    u8                      edge         = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    ret = kstrtou8(buf, 0, &edge);
    if ((ret) || (edge > HAL_CAPTURE_BOTH_EDGE))
    {
        capture_err("invalid argument, correct format: echo [edge] > pulse_edge\n");
        goto out;
    }

    hal_capture_pulse_cal_edge(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.pulse_cal_ch, edge);

out:
    return count;
}
static DEVICE_ATTR_RW(pulse_edge);

static ssize_t pulse_enable_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str, "%hhu\n", capture_ctrl->cap_dev.pul_en);

    return (str - buf);
}

static ssize_t pulse_enable_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                     ret          = 0;
    u8                      enable       = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    ret = kstrtou8(buf, 0, &enable);
    if (ret)
    {
        capture_err("invalid argument, correct format: echo [enable] > pulse_enable\n");
        goto out;
    }

    if (enable)
    {
        if (!capture_ctrl->clock_en)
        {
            ret = clk_prepare_enable(capture_ctrl->cap_clk);
            if (ret)
            {
                capture_err("fail to enable capture%hhu clk\n", capture_ctrl->group);
                return ret;
            }
            capture_ctrl->clock_en++;
        }
    }
    else
    {
        if (capture_ctrl->clock_en)
        {
            clk_disable_unprepare(capture_ctrl->cap_clk);
            capture_ctrl->clock_en--;
        }
    }

    hal_capture_pulse_cal_en(&capture_ctrl->cap_dev, enable);

out:
    return count;
}
static DEVICE_ATTR_RW(pulse_enable);

static ssize_t capture_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                      chan_idx     = 0;
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    hal_capture_period(&capture_ctrl->cap_dev, capture_ctrl->cap_ch);

    if ((!(capture_ctrl->cap_dev.chan_num % 2)) && (capture_ctrl->cap_ch % 2))
    {
        chan_idx = 1;
    }
    else
    {
        chan_idx = 0;
    }

    str += scnprintf(str, end - str,
                     "period  :   %llu ns\n"
                     "duty    :   %llu.%02llu %%\n",
                     capture_ctrl->cap_dev.period[chan_idx], capture_ctrl->cap_dev.duty_i[chan_idx],
                     capture_ctrl->cap_dev.duty_d[chan_idx]);

    return (str - buf);
}

static ssize_t capture_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                     ret          = 0;
    u8                      channel      = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    ret = kstrtou8(buf, 0, &channel);
    if (ret)
    {
        capture_err("invalid argument, correct format: echo [channel] > capture\n");
        goto out;
    }

    capture_ctrl->cap_ch = channel;

out:
    return count;
}
static DEVICE_ATTR_RW(capture);

static ssize_t cap_edge_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8                      i            = 0;
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
    {
        str += scnprintf(str, end - str, "channel:%hhu, cap edge:%hhu\n", capture_ctrl->cap_dev.chan_idx[i],
                         capture_ctrl->cap_dev.cap_edge[i]);
    }

    return (str - buf);
}

static ssize_t cap_edge_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                     arg          = 0;
    u8                      edge         = 0;
    u8                      channel      = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    arg = sscanf(buf, "%hhu %hhu", &channel, &edge);
    if ((arg != 2) || (edge > HAL_CAPTURE_BOTH_EDGE))
    {
        capture_err("invalid argument, correct format: echo [channel] [edge] > cap_edge\n");
        goto out;
    }

    hal_capture_cap_edge_sel(&capture_ctrl->cap_dev, channel, edge);

out:
    return count;
}
static DEVICE_ATTR_RW(cap_edge);

static ssize_t cap_enable_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *                  str          = buf;
    char *                  end          = buf + PAGE_SIZE;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    str += scnprintf(str, end - str, "%hhu\n", capture_ctrl->cap_dev.cap_en);

    return (str - buf);
}

static ssize_t cap_enable_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    int                     ret          = 0;
    u8                      enable       = 0;
    struct capture_control *capture_ctrl = (struct capture_control *)dev_get_drvdata(dev);

    ret = kstrtou8(buf, 0, &enable);
    if (ret)
    {
        capture_err("invalid argument, correct format: echo [enable] > cap_enable\n");
        goto out;
    }

    if (enable)
    {
        if (!capture_ctrl->clock_en)
        {
            ret = clk_prepare_enable(capture_ctrl->cap_clk);
            if (ret)
            {
                capture_err("fail to enable capture%hhu clk\n", capture_ctrl->group);
                return ret;
            }
            capture_ctrl->clock_en++;
        }
    }
    else
    {
        if (capture_ctrl->clock_en)
        {
            clk_disable_unprepare(capture_ctrl->cap_clk);
            capture_ctrl->clock_en--;
        }
    }

    hal_capture_enable(&capture_ctrl->cap_dev, enable);

out:
    return count;
}
static DEVICE_ATTR_RW(cap_enable);

static int drv_capture_create_group_file(struct device *parent, struct capture_control *capture_ctrl)
{
    int   ret;
    char *group_prop[2];

    struct attribute *func_attrs[] = {
        &dev_attr_cap_enable.attr, &dev_attr_cap_edge.attr,
        &dev_attr_capture.attr,    &dev_attr_pulse_enable.attr,
        &dev_attr_pulse_edge.attr, &dev_attr_direction.attr,
        &dev_attr_pulse.attr,      &dev_attr_pulse_bound.attr,
        &dev_attr_timeout.attr,    NULL,
    };

    struct attribute_group func_group = {
        .attrs = func_attrs,
    };

    struct attribute_group *func_groups[] = {
        &func_group,
        NULL,
    };

    capture_ctrl->group_dev = (struct device *)kzalloc(sizeof(struct device), GFP_KERNEL);
    if (!capture_ctrl->group_dev)
    {
        capture_err("capture%hhu device can not be allocated memory\n", capture_ctrl->group);
        return -ENOMEM;
    }

    capture_ctrl->group_dev->release = drv_capture_dev_release;
    capture_ctrl->group_dev->parent  = parent;
    capture_ctrl->group_dev->devt    = MKDEV(0, 0);
    capture_ctrl->group_dev->groups  = (const struct attribute_group **)func_groups;
    dev_set_name(capture_ctrl->group_dev, "capture%hhu", capture_ctrl->group);
    dev_set_drvdata(capture_ctrl->group_dev, (void *)capture_ctrl);

    ret = device_register(capture_ctrl->group_dev);
    if (ret)
    {
        capture_err("fail to register capture%hhu device\n", capture_ctrl->group);
        put_device(capture_ctrl->group_dev);
        return ret;
    }

    group_prop[0] = kasprintf(GFP_KERNEL, "EXPORT=capture%hhu", capture_ctrl->group);
    group_prop[1] = NULL;
    kobject_uevent_env(&parent->kobj, KOBJ_CHANGE, group_prop);
    kfree(group_prop[0]);

    return 0;
}

static int drv_capture_create_bus_file(struct capture_control *capture_ctrl)
{
    struct device *dev = NULL;

    dev = device_create(msys_get_sysfs_class(), NULL, MKDEV(0, 0), NULL, "capture");
    if (IS_ERR_OR_NULL(dev))
    {
        capture_err("fail to creates capture%hhu device and registers it with sysfs\n", capture_ctrl->group);
        return -ENODEV;
    }
    dev_set_drvdata(dev, (void *)capture_ctrl);
    capture_basic_dev = dev;

    return 0;
}

static int drv_capture_create_sys_file(struct capture_control *capture_ctrl)
{
    int ret = 0;

    if (!capture_basic_dev)
    {
        ret = drv_capture_create_bus_file(capture_ctrl);
        if (ret < 0)
        {
            return ret;
        }
    }

    ret = drv_capture_create_group_file(capture_basic_dev, capture_ctrl);
    if (ret < 0)
    {
        return ret;
    }

    return 0;
}

static void drv_capture_clock_release(struct capture_control *capture_ctrl)
{
    capture_ctrl->parent_hw = clk_hw_get_parent_by_index(__clk_get_hw(capture_ctrl->cap_clk), 0);
    clk_set_parent(capture_ctrl->cap_clk, capture_ctrl->parent_hw->clk);
    clk_put(capture_ctrl->cap_clk);
}

static int drv_capture_clock_set(struct platform_device *pdev, struct capture_control *capture_ctrl)
{
    u32 i            = 0;
    int ret          = 0;
    u32 num_parent   = 0;
    u32 current_rate = 0;

    capture_ctrl->cap_clk = of_clk_get(pdev->dev.of_node, 0);
    if (IS_ERR_OR_NULL(capture_ctrl->cap_clk))
    {
        capture_err("fail to allocate and link capture%hhu clk to clk_core\n", capture_ctrl->group);
        return PTR_ERR(capture_ctrl->cap_clk);
    }

    num_parent = clk_hw_get_num_parents(__clk_get_hw(capture_ctrl->cap_clk));
    for (i = 0; i < num_parent; i++)
    {
        capture_ctrl->parent_hw = clk_hw_get_parent_by_index(__clk_get_hw(capture_ctrl->cap_clk), i);
        if (IS_ERR_OR_NULL(capture_ctrl->parent_hw))
        {
            capture_err("fail to get capture%hhu parent\n", capture_ctrl->group);
            return PTR_ERR(capture_ctrl->parent_hw);
        }

        ret = clk_set_parent(capture_ctrl->cap_clk, capture_ctrl->parent_hw->clk);
        if (ret)
        {
            capture_err("fail to switch capture%hhu clk\n", capture_ctrl->group);
            return ret;
        }

        current_rate = clk_get_rate(capture_ctrl->cap_clk);
        if (current_rate > capture_ctrl->clk_freq)
        {
            capture_ctrl->clk_freq = current_rate;
        }
    }

    ret = clk_set_rate(capture_ctrl->cap_clk, capture_ctrl->clk_freq);
    if (ret)
    {
        capture_err("fail to set capture%hhu clock rate\n", capture_ctrl->group);
        return ret;
    }

    capture_ctrl->cap_dev.clk_freq = capture_ctrl->clk_freq;

    return 0;
}

static int drv_capture_of_dts(struct platform_device *pdev, struct capture_control *capture_ctrl)
{
    u8  i                        = 0;
    int ret                      = 0;
    u32 group                    = 0;
    int array_size               = 0;
    u32 pulse_cal_mode           = 0;
    u32 pulse_cal_chan           = 0;
    u32 chan[HAL_CAPTURE_MAX_CH] = {0};

    ret = of_property_read_u32(pdev->dev.of_node, "group", &group);
    if (ret < 0)
    {
        capture_err("fail to get group index from dts\n");
        return ret;
    }
    capture_ctrl->group = (u8)group;

    array_size = of_property_count_elems_of_size(pdev->dev.of_node, "channel", sizeof(u32));
    if ((array_size < 0) || (array_size > HAL_CAPTURE_MAX_CH))
    {
        capture_err("fail to get the capture%hhu valid channel number from dts\n", capture_ctrl->group);
        return array_size;
    }
    capture_ctrl->cap_dev.chan_num = array_size;

    ret = of_property_read_u32_array(pdev->dev.of_node, "channel", chan, array_size);
    if (ret < 0)
    {
        capture_err("fail to get the capture%hhu valid channel from dts\n", capture_ctrl->group);
        return ret;
    }
    for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
    {
        capture_ctrl->cap_dev.chan_idx[i] = (u8)chan[i];
    }
    capture_ctrl->cap_ch = capture_ctrl->cap_dev.chan_idx[0];

    ret = of_property_read_u32(pdev->dev.of_node, "pulse-cal-mode", &pulse_cal_mode);
    if (ret < 0)
    {
        capture_dbg("fail to get capture%hhu pulse calculate mode from dts, use normal mode by default\n",
                    capture_ctrl->group);
        capture_ctrl->cap_dev.pulse_cal_mod = HAL_CAPTURE_PUL_NORMAL_MODE;
    }
    capture_ctrl->cap_dev.pulse_cal_mod = (u8)pulse_cal_mode;

    ret = of_property_read_u32(pdev->dev.of_node, "pulse-cal-chan", &pulse_cal_chan);
    if (ret < 0)
    {
        capture_dbg("fail to get capture%hhu pulse calculate channel from dts, use channel %hhu by default\n",
                    capture_ctrl->group, capture_ctrl->cap_dev.chan_idx[0]);
        capture_ctrl->cap_dev.pulse_cal_ch = capture_ctrl->cap_dev.chan_idx[0];
    }
    capture_ctrl->cap_dev.pulse_cal_ch = (u8)pulse_cal_chan;

    ret = of_property_read_u32(pdev->dev.of_node, "deglitch", &capture_ctrl->cap_dev.deglitch);
    if (ret < 0)
    {
        capture_dbg("fail to get the capture%hhu deglitch from dts, use 0 by default\n", capture_ctrl->group);
        capture_ctrl->cap_dev.deglitch = 0;
    }

    return 0;
}

static int drv_capture_probe(struct platform_device *pdev)
{
    u8                      i                = 0;
    int                     ret              = 0;
    struct resource *       res              = NULL;
    char                    miscdev_name[16] = {0};
    struct capture_control *capture_ctrl     = NULL;

    capture_ctrl = devm_kzalloc(&pdev->dev, sizeof(*capture_ctrl), GFP_KERNEL);
    if (capture_ctrl == NULL)
    {
        capture_err("fail to allocate memory\n");
        return -ENOMEM;
    }

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if ((!res) || (!res->start))
    {
        capture_err("fail to get a resource from capture device\n");
        return PTR_ERR(res);
    }
    capture_ctrl->base                        = (IO_ADDRESS(res->start));
    capture_ctrl->cap_dev.base                = capture_ctrl->base;
    capture_ctrl->cap_dev.calbak_get_sys_time = drv_capture_get_sys_time;

    ret = drv_capture_of_dts(pdev, capture_ctrl);
    if (ret < 0)
    {
        return ret;
    }

    ret = drv_capture_clock_set(pdev, capture_ctrl);
    if (ret < 0)
    {
        return ret;
    }

    capture_ctrl->cap_fops.fasync         = drv_capture_fasync;
    capture_ctrl->cap_fops.open           = drv_capture_open;
    capture_ctrl->cap_fops.release        = drv_capture_release;
    capture_ctrl->cap_fops.unlocked_ioctl = drv_capture_ioctl;
    capture_ctrl->miscdev.minor           = MISC_DYNAMIC_MINOR;
    capture_ctrl->miscdev.fops            = &capture_ctrl->cap_fops;
    if ((snprintf(miscdev_name, sizeof(miscdev_name), "capture%hhu", capture_ctrl->group) >= 0))
    {
        capture_ctrl->miscdev.name = (const char *)(char *)miscdev_name;
    }
    ret = misc_register(&capture_ctrl->miscdev);
    if (ret < 0)
    {
        capture_err("fail to register capture%hhu miscellaneous device\n", capture_ctrl->group);
        goto out1;
    }

    ret = drv_capture_create_sys_file(capture_ctrl);
    if (ret < 0)
    {
        goto out2;
    }

    if (capture_ctrl->cap_dev.pulse_cal_mod == HAL_CAPTURE_PUL_QUAD_MODE)
    {
        capture_ctrl->irq = irq_of_parse_and_map(pdev->dev.of_node, 0);
        if (!capture_ctrl->irq)
        {
            capture_err("fail to parse and map capture%hhu interrupt into linux virq space\n", capture_ctrl->group);
            goto out2;
        }
        ret = snprintf(capture_ctrl->irq_name, sizeof(capture_ctrl->irq_name), "capture%hhu", capture_ctrl->group);
        if (ret < 0)
        {
            capture_err("fail to name capture%hhu interrupt\n", capture_ctrl->group);
            goto out2;
        }
        ret = request_irq(capture_ctrl->irq, drv_capture_int_handler, IRQF_SHARED, (const char *)capture_ctrl->irq_name,
                          capture_ctrl);
        if (ret < 0)
        {
            capture_err("fail to request capture%hhu irq, errno %d\n", capture_ctrl->group, ret);
            goto out2;
        }
    }

    platform_set_drvdata(pdev, capture_ctrl);

    for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
    {
        capture_ctrl->cap_dev.time_out[i] = 10000000000;
    }

    ret = hal_capture_init(&capture_ctrl->cap_dev);
    if (ret)
    {
        capture_err("fail to init capture%hhu device\n", capture_ctrl->group);
        goto out3;
    }

    return 0;

out3:
    if (capture_ctrl->cap_dev.pulse_cal_mod == HAL_CAPTURE_PUL_QUAD_MODE)
    {
        free_irq(capture_ctrl->irq, (void *)capture_ctrl);
    }
out2:
    misc_deregister(&capture_ctrl->miscdev);
out1:
    drv_capture_clock_release(capture_ctrl);
    return ret;
}

static int drv_capture_remove(struct platform_device *pdev)
{
    struct capture_control *capture_ctrl = dev_get_drvdata(&pdev->dev);

    hal_capture_deinit(&capture_ctrl->cap_dev);
    if (capture_ctrl->cap_dev.pulse_cal_mod == HAL_CAPTURE_PUL_QUAD_MODE)
    {
        free_irq(capture_ctrl->irq, (void *)capture_ctrl);
    }

    if (capture_basic_dev)
    {
        device_unregister(capture_basic_dev);
        capture_basic_dev = NULL;
    }

    misc_deregister(&capture_ctrl->miscdev);
    drv_capture_clock_release(capture_ctrl);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int drv_capture_suspend(struct platform_device *pdev, pm_message_t state)
{
    return 0;
}

static int drv_capture_resume(struct platform_device *pdev)
{
    u8                      i            = 0;
    int                     ret          = 0;
    struct capture_control *capture_ctrl = platform_get_drvdata(pdev);

    capture_ctrl->cap_dev.clk_freq = clk_get_rate(capture_ctrl->cap_clk);
    if (!capture_ctrl->cap_dev.clk_freq)
    {
        capture_err("fail to get capture%hhu clock rate\n", capture_ctrl->group);
        return -EINVAL;
    }

    ret = of_property_read_u32(pdev->dev.of_node, "deglitch", &capture_ctrl->cap_dev.deglitch);
    if (ret < 0)
    {
        capture_dbg("fail to get the capture%hhu deglitch from dts, use 0 by default\n", capture_ctrl->group);
        capture_ctrl->cap_dev.deglitch = 0;
    }

    ret = hal_capture_init(&capture_ctrl->cap_dev);
    if (ret < 0)
    {
        return ret;
    }

    hal_capture_pulse_bound(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.pulse_cnt_up,
                            capture_ctrl->cap_dev.pulse_cnt_dn);
    for (i = 0; i < capture_ctrl->cap_dev.chan_num; i++)
    {
        hal_capture_cap_edge_sel(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.chan_idx[i],
                                 capture_ctrl->cap_dev.cap_edge[i]);
        hal_capture_pulse_cal_edge(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.chan_idx[i],
                                   capture_ctrl->cap_dev.pul_edge[i]);
    }

    hal_capture_enable(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.cap_en);
    hal_capture_pulse_cal_en(&capture_ctrl->cap_dev, capture_ctrl->cap_dev.pul_en);

    return 0;
}
#endif /* CONFIG_PM_SLEEP */

static const struct of_device_id sgs_capture_of_match_table[] = {{.compatible = "sgs,capture"}, {}};

MODULE_DEVICE_TABLE(of, sgs_capture_of_match_table);

static struct platform_driver sgs_capture_driver = {
    .remove = drv_capture_remove,
    .probe  = drv_capture_probe,
#ifdef CONFIG_PM_SLEEP
    .suspend = drv_capture_suspend,
    .resume  = drv_capture_resume,
#endif
    .driver =
        {
            .name           = "sgs-capture",
            .owner          = THIS_MODULE,
            .of_match_table = sgs_capture_of_match_table,
        },
};

module_platform_driver(sgs_capture_driver);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("Sgs Capture Driver");
MODULE_LICENSE("GPL v2");
