#include <linux/input.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/suspend.h>
#include <linux/slab.h>

static struct input_dev *input_dev;

#if defined(CONFIG_MACH_NVT_N62002_ANDROID_O_A64_72673)
#define RESUME_KEY KEY_WAKEUP
#else
#define RESUME_KEY KEY_POWER
#endif

static int sendkey(struct notifier_block *this, unsigned long event, void *ptr)
{
	switch (event) {
		case PM_POST_SUSPEND:
			printk(KERN_NOTICE "%s: Send key %d\n", __func__, RESUME_KEY);
			input_report_key(input_dev, RESUME_KEY, 1);
			input_sync(input_dev);
			input_report_key(input_dev, RESUME_KEY, 0);
			input_sync(input_dev);
		default:
			return NOTIFY_DONE;
	}
}

static struct notifier_block notifier = {
	.notifier_call = sendkey,
};

static int __init nvt_resume_sendkey_init(void)
{
	int error;

	input_dev = input_allocate_device();
	if (!input_dev) {
		printk(KERN_ERR "%s: Not enough memory\n", __func__);
		error = -ENOMEM;
		goto err;
	}

	input_dev->name = kmalloc(1024, GFP_KERNEL);
	if(input_dev->name)
		strncpy((char*)input_dev->name, "nvt_virt_sendkey", 1024);

	input_dev->evbit[0] = BIT_MASK(EV_KEY);
	input_dev->keybit[BIT_WORD(RESUME_KEY)] = BIT_MASK(RESUME_KEY);

	error = input_register_device(input_dev);
	if (error) {
		printk(KERN_ERR "%s: Failed to register device\n", __func__);
		goto err_free_dev;
	}

	error = register_pm_notifier(&notifier);
	if (error) {
		printk(KERN_ERR "%s: Failed to register notifier\n", __func__);
		goto err_free_dev;
	}

	printk(KERN_INFO "%s: done register\n", __func__);
	return 0;

err_free_dev:
	input_free_device(input_dev);
err:
	return error;
}

static void __exit nvt_resume_sendkey_exit(void)
{
	if(input_dev->name)
		kfree(input_dev->name);
	unregister_pm_notifier(&notifier);
	input_unregister_device(input_dev);
}

module_init(nvt_resume_sendkey_init);
module_exit(nvt_resume_sendkey_exit);
MODULE_LICENSE("GPL");
