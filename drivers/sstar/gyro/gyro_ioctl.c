/*
 * gyro_ioctl.c- Sigmastar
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
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/export.h>
#include <linux/of.h>
#include <linux/printk.h>
#include <linux/fs.h>
#include <linux/slab.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/irq.h>
#include <linux/of_irq.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/interrupt.h>
#include <linux/kthread.h>
#include <linux/sched.h>
#include <linux/wait.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>

#include <asm/string.h>
#include "asm-generic/int-ll64.h"
#include "cam_os_wrapper.h"
#include "gyro.h"
#include "gyro_core.h"
#include "gyro_internal.h"
#include "gyro_ioctl.h"

#define PARAM_SAFE(attr, ill_value) CHECK_SUCCESS(attr, ill_value, "parameter is illega")
#define CHECK_SUCCESS(attr, ill_value, err_log) \
    do                                          \
    {                                           \
        if (attr == ill_value)                  \
        {                                       \
            GYRO_ERR("%s\n", err_log);          \
            return -1;                          \
        }                                       \
    } while (0);

static dev_t       devid;
static struct cdev cdev;
static struct class *class;
static struct device *device;

static int _gyro_ioctl_cmd_set_sample_rate(struct gyro_dev *dev, void *uarg)
{
    struct gyro_arg_sample_rate arg = {};
    if (copy_from_user(&arg, uarg, sizeof(arg)))
    {
        return -EFAULT;
    }
    return gyro_set_sample_rate(arg);
}

static int _gyro_ioctl_cmd_set_gyro_range(struct gyro_dev *dev, void *uarg)
{
    struct gyro_arg_gyro_range arg = {};
    if (copy_from_user(&arg, uarg, sizeof(arg)))
    {
        return -EFAULT;
    }
    return gyro_set_gyro_range(arg);
}

static int _gyro_ioctl_cmd_set_accel_range(struct gyro_dev *dev, void *uarg)
{
    struct gyro_arg_accel_range arg = {};
    if (copy_from_user(&arg, uarg, sizeof(arg)))
    {
        return -EFAULT;
    }
    return gyro_set_accel_range(arg);
}

static int _gyro_ioctl_cmd_get_sample_rate(struct gyro_dev *dev, void *uarg)
{
    int                         ret = 0;
    struct gyro_arg_sample_rate arg = {};
    ret                             = gyro_get_sample_rate(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_get_sample_rate %u\n", arg.rate);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_get_gyro_range(struct gyro_dev *dev, void *uarg)
{
    int                        ret = 0;
    struct gyro_arg_gyro_range arg = {};
    ret                            = gyro_get_gyro_range(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_get_gyro_range %u\n", arg.range);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_get_gyro_sensitivity(struct gyro_dev *dev, void *uarg)
{
    int                         ret = 0;
    struct gyro_arg_sensitivity arg = {};
    ret                             = gyro_get_gyro_sensitivity(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("_gyro_ioctl_cmd_get_gyro_sensitivity %u %u\n", arg.num, arg.den);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_get_accel_range(struct gyro_dev *dev, void *uarg)
{
    int                         ret = 0;
    struct gyro_arg_accel_range arg = {};
    ret                             = gyro_get_accel_range(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_get_accel_range %u\n", arg.range);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_get_accel_sensitivity(struct gyro_dev *dev, void *uarg)
{
    int                         ret = 0;
    struct gyro_arg_sensitivity arg = {};
    ret                             = gyro_get_gyro_sensitivity(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_get_gyro_sensitivity %u %u\n", arg.num, arg.den);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_read_fifocnt(struct gyro_dev *dev, void *uarg)
{
    int ret = 0;
    u16 arg = 0;
    ret     = gyro_read_fifocnt(&arg);
    if (ret != 0)
    {
        return ret;
    }

    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_read_fifodata(struct gyro_dev *dev, void *uarg)
{
    __u8 *                pfifo_data = NULL;
    int                   ret        = 0;
    gyro_fifo_data_info_t arg        = {};

    ret = copy_from_user(&arg, uarg, sizeof(arg));
    if (ret != 0)
    {
        goto err_copy_to_user;
    }

    if (unlikely(arg.pfifo_data == NULL))
    {
        GYRO_ERR("ill attr: pfifo_data[0x0]\n");
        return -EFAULT;
    }

    pfifo_data = kzalloc(arg.data_cnt, GFP_KERNEL | GFP_DMA);
    if (pfifo_data == NULL)
    {
        GYRO_ERR("no mem\n");
        return -ENOMEM;
    }

    ret = gyro_read_fifodata(pfifo_data, arg.data_cnt);
    if (ret != 0)
    {
        goto err_read_fifdata;
    }

    ret = copy_to_user(arg.pfifo_data, pfifo_data, arg.data_cnt);
    if (ret != 0)
    {
        goto err_copy_to_user;
    }

err_copy_to_user:
err_read_fifdata:
    kfree(pfifo_data);
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_read_gyro_xyz(struct gyro_dev *dev, void *uarg)
{
    int                      ret = 0;
    struct gyro_arg_gyro_xyz arg = {};
    ret                          = gyro_read_gyro_xyz(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_read_gyro_xyz %u %u %u\n", arg.x, arg.y, arg.z);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_read_accel_xyz(struct gyro_dev *dev, void *uarg)
{
    int                       ret = 0;
    struct gyro_arg_accel_xyz arg = {};
    ret                           = gyro_read_accel_xyz(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_read_accel_xyz %u %u %u\n", arg.x, arg.y, arg.z);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_read_temp(struct gyro_dev *dev, void *uarg)
{
    int                  ret = 0;
    struct gyro_arg_temp arg = {};
    ret                      = gyro_read_temp(&arg);
    if (ret != 0)
    {
        return ret;
    }
    GYRO_INFO("gyro_read_temp %u\n", arg.temp);
    ret = copy_to_user(uarg, &arg, sizeof(arg));
    return ret ? -EFAULT : 0;
}

static int _gyro_ioctl_cmd_whoami_verify(struct gyro_dev *dev, void *uarg)
{
    return gyro_whoami_verify();
}

static int _gyro_ioctl_cmd_set_dev_mode(struct gyro_dev *dev, void *uarg)
{
    int                      ret = 0;
    gyro_arg_dev_mode_info_t arg = {};

    if (copy_from_user(&arg, uarg, sizeof(arg)))
    {
        return -EFAULT;
    }

    ret = gyro_set_dev_mode(arg.dev_mode, &arg.fifo_info);
    if (ret != 0)
    {
        return ret;
    }

    if (copy_to_user(&((gyro_arg_dev_mode_info_t *)uarg)->fifo_info, &arg.fifo_info, sizeof(arg.fifo_info)))
    {
        GYRO_ERR("copy the fifo info to user fali\n");
        return -EFAULT;
    }

    return 0;
}

static int _gyro_ioctl_cmd_reset_fifo(struct gyro_dev *dev, void *uarg)
{
    return gyro_reset_fifo();
}

static int _gyro_file_open(struct inode *pinode, struct file *pfile)
{
    PARAM_SAFE(pfile, NULL);

    pfile->private_data = (void *)gyro_get_device();
    PARAM_SAFE(pfile->private_data, NULL);
    return gyro_enable();
}

static int _gyro_file_release(struct inode *pinode, struct file *pfile)
{
    return gyro_disable();
}

static long _gyro_file_ioctl(struct file *pfile, unsigned int cmd, unsigned long arg)
{
    struct gyro_dev *dev  = (struct gyro_dev *)pfile->private_data;
    void *           uarg = (void *)arg;
    u8               nr   = 0;

    /* !!! Warnning, Don't change the order of the array @cmd_ops members!! */
    static int (*cmd_ops[E_GYRO_IOC_CMD_COUNT])(struct gyro_dev *, void *) = {
        /* set config or info */
        _gyro_ioctl_cmd_set_sample_rate,
        _gyro_ioctl_cmd_set_gyro_range,
        _gyro_ioctl_cmd_set_accel_range,
        _gyro_ioctl_cmd_set_dev_mode,

        /* get config or info */
        _gyro_ioctl_cmd_get_sample_rate,
        _gyro_ioctl_cmd_get_gyro_range,
        _gyro_ioctl_cmd_get_gyro_sensitivity,
        _gyro_ioctl_cmd_get_accel_range,
        _gyro_ioctl_cmd_get_accel_sensitivity,
        _gyro_ioctl_cmd_read_fifocnt,
        _gyro_ioctl_cmd_read_fifodata,
        _gyro_ioctl_cmd_read_gyro_xyz,
        _gyro_ioctl_cmd_read_accel_xyz,
        _gyro_ioctl_cmd_read_temp,
        _gyro_ioctl_cmd_whoami_verify,

        /* hw ops */
        _gyro_ioctl_cmd_reset_fifo,
    };

    if (_IOC_TYPE(cmd) != GYRO_IOC_MAGIC)
    {
        GYRO_ERR("command type %x, need %x", _IOC_TYPE(cmd), GYRO_IOC_MAGIC);
        return -EINVAL;
    }

    nr = _IOC_NR(cmd);
    if (nr >= E_GYRO_IOC_CMD_COUNT)
    {
        GYRO_ERR("command nr %d, need %d ~ %d", nr, 0, E_GYRO_IOC_CMD_COUNT - 1);
        return -EINVAL;
    }

    return cmd_ops[nr](dev, uarg);
}

static struct file_operations gyro_ops = {
    .owner          = THIS_MODULE,
    .open           = _gyro_file_open,
    .release        = _gyro_file_release,
    .unlocked_ioctl = _gyro_file_ioctl,
};

int gyro_cdev_init(struct gyro_dev *dev)
{
    int ret = 0;
    /* alloc char device numbers */
    ret = alloc_chrdev_region(&devid, 0, GYRO_IOC_DEV_COUNT, GYRO_IOC_DEVICNAME);
    if (ret < 0)
    {
        GYRO_ERR("alloc devid failed");
        goto err_alloc_chrdev;
    }

    /* init cdev */
    cdev_init(&cdev, &gyro_ops);
    cdev.owner = THIS_MODULE;
    ret        = cdev_add(&cdev, devid, GYRO_IOC_DEV_COUNT);
    if (ret < 0)
    {
        GYRO_ERR("cdev_add failed");
        goto err_cdev_add;
    }

    /* create device node */
    class = class_create(THIS_MODULE, GYRO_IOC_DEVICNAME);
    if (IS_ERR(class))
    {
        GYRO_ERR("class create failed");
        goto err_class_create;
    }
    device = device_create(class, NULL, devid, NULL, GYRO_IOC_DEVICNAME);
    if (IS_ERR(device))
    {
        GYRO_ERR("device create failed");
        goto err_device_create;
    }

    GYRO_DBG("gyro_cdev init");
    return 0;

err_device_create:
    class_destroy(class);
err_class_create:
    cdev_del(&cdev);
err_cdev_add:
    unregister_chrdev_region(devid, 1);
err_alloc_chrdev:
    return ret;
}

void gyro_cdev_deinit(struct gyro_dev *dev)
{
    device_destroy(class, devid);
    class_destroy(class);
    cdev_del(&cdev);
    unregister_chrdev_region(devid, GYRO_IOC_DEV_COUNT);
    GYRO_DBG("gyro_cdev deinit");
}

MODULE_LICENSE("GPL");
