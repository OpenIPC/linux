/**
    GPIO IOCTL driver
    To handle GPIO io-control driver

    Copyright Novatek Microelectronics Corp. 2018. All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/
#include <linux/module.h>
#include <linux/gpio.h>
#include <linux/miscdevice.h>
#include <linux/ioctl.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/bitmap.h>
#include <linux/slab.h>

#define INIT_CMD_MAGIC  0xdc
#define RESET_CMD_MAGIC 0xdd
#define GET_CMD_MAGIC   0xde
#define SET_CMD_MAGIC   0xdf
#define GET_CMD         _IOWR(GET_CMD_MAGIC, 0, unsigned int)
#define SET_CMD         _IOW(SET_CMD_MAGIC, 0, unsigned int)
#define INIT_CMD        _IOWR(INIT_CMD_MAGIC, 0, unsigned int)
#define RESET_CMD       _IOW(RESET_CMD_MAGIC, 0, unsigned int)
/*
 * Xiongmai's NA51068 kernels (the AHB80N04R-MH's, AHB80N16T-LM-V2's and
 * AHB88N04R-LM's) take two more, which their Sofia uses: _IOWR on 0xdd
 * requests the pin and makes it an input (value 0) or drives it (else) --
 * gpio_readbit_83XX sends it before every GET -- and _IOW on 0xdb makes a
 * pin an input.
 */
#define DIR_CMD_XM      _IOWR(RESET_CMD_MAGIC, 0, unsigned int)
#define INPUT_CMD_XM    _IOW(0xdb, 0, unsigned int)

struct gpio_ioctl_data{
	int gpio_num;
	int value;
};

/* The pins this open file has requested; they are freed when it is closed. */
struct gpio_ctrl_file {
	DECLARE_BITMAP(claimed, ARCH_NR_GPIOS);
};

static void gpio_ctrl_request(struct file *filp, int gpio)
{
	struct gpio_ctrl_file *f = filp->private_data;

	if (!gpio_is_valid(gpio) || test_bit(gpio, f->claimed))
		return;
	if (!gpio_request(gpio, "GPIOCTRL"))
		set_bit(gpio, f->claimed);
}

static int gpio_ctrl_open(struct inode *inode, struct file *filp)
{
	filp->private_data = kzalloc(sizeof(struct gpio_ctrl_file), GFP_KERNEL);
	return filp->private_data ? 0 : -ENOMEM;
}

static int gpio_ctrl_release(struct inode *inode, struct file *filp)
{
	struct gpio_ctrl_file *f = filp->private_data;
	int gpio;

	for_each_set_bit(gpio, f->claimed, ARCH_NR_GPIOS)
		gpio_free(gpio);
	kfree(f);
	return 0;
}

static long gpio_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct gpio_ioctl_data val;
	switch(cmd) {
		case SET_CMD:
			if (copy_from_user(&val, (struct gpio_ioctl_data *)arg, \
				sizeof(struct gpio_ioctl_data)))
				return -EFAULT;

			gpio_ctrl_request(filp, val.gpio_num);
			gpio_direction_output(val.gpio_num, val.value);
			break;
		case GET_CMD:
			if(copy_from_user(&val, (struct gpio_ioctl_data *)arg, \
				sizeof(struct gpio_ioctl_data)))
				return -EFAULT;

                        val.value = gpio_get_value(val.gpio_num);
                        if(copy_to_user((struct gpio_ioctl_data *)arg, &val, \
				sizeof(struct gpio_ioctl_data)))
				return -EFAULT;
			break;
		case INIT_CMD:
			if(copy_from_user(&val, (struct gpio_ioctl_data *)arg, \
				sizeof(struct gpio_ioctl_data)))
				return -EFAULT;

			gpio_ctrl_request(filp, val.gpio_num);
			break;
		case RESET_CMD:
			if (copy_from_user(&val, (struct gpio_ioctl_data *)arg, \
				sizeof(struct gpio_ioctl_data)))
                                return -EFAULT;

			gpio_direction_input(val.gpio_num);
			break;
		case DIR_CMD_XM:
			if (copy_from_user(&val, (struct gpio_ioctl_data *)arg, \
				sizeof(struct gpio_ioctl_data)))
				return -EFAULT;

			gpio_ctrl_request(filp, val.gpio_num);
			if (val.value)
				gpio_direction_output(val.gpio_num, val.value);
			else
				gpio_direction_input(val.gpio_num);
			break;
		case INPUT_CMD_XM:
			if (copy_from_user(&val, (struct gpio_ioctl_data *)arg, \
				sizeof(struct gpio_ioctl_data)))
				return -EFAULT;

			gpio_direction_input(val.gpio_num);
			break;
		default:
			return -EINVAL;
	}
	return 0;
}

static const struct file_operations gpio_fops = {
	.owner          = THIS_MODULE,
	.open           = gpio_ctrl_open,
	.release        = gpio_ctrl_release,
	.unlocked_ioctl	= gpio_ioctl,
};

static struct miscdevice gpio_miscdev = {
	.minor          = MISC_DYNAMIC_MINOR,
	.name           = "gpio_ctrl",
	.fops           = &gpio_fops,
};

static int __init gpio_ctrl_init(void)
{
	int ret;

	ret = misc_register(&gpio_miscdev);
	if (ret) {
		pr_err("misc_register fail, ret = %d\n", ret);
		return ret;
	}

	return 0;
}

static void __exit gpio_ctrl_dev_exit(void)
{
	misc_deregister(&gpio_miscdev);
}

module_init(gpio_ctrl_init);
module_exit(gpio_ctrl_dev_exit);

MODULE_AUTHOR("Novatek Microelectronics Corp.");
MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("GPIO IOCTL driver");