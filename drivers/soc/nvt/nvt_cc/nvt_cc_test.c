#ifdef CONFIG_NVT_CC_TEST
/**
 * @file nvt_cc_test.c
 * @author Clarence Yu (Clarence_Yu@novatek.com.tw)
 * @brief SW test driver on CC hw
 * @version 1.0
 * @date 2025-06-25
 *
 * @note This file is licensed under the terms of the GNU General Public
 * License version 2. This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 *
 * @copyright Copyright (c) 2025 - Novatek Microelectronics Corp.
 *
 */
#include <linux/dma-mapping.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include "nvt_cc_int.h"
#include <plat/hardware.h>
#include <plat/nvt_cc.h>

#define DRV_VERSION "1.00.000"
#define MODULE_NAME "nvt_cc_test"
#define MODULE_MINOR_COUNT 1

#define MAX_CMD_LENGTH (32U)

static int nvt_cc_test_proc_cmd_show(struct seq_file *sfile, void *v)
{
    seq_printf(sfile, "This is an entry of nvt_cc module test command\n"
                      "Usage:\n"
                      "  echo 1 > /proc/nvt_cc_test/cmd   =>  run nvt_cc test once\n"
                      "  echo 2 > /proc/nvt_cc_test/cmd   =>  run nvt_cc test twice\n");
    return 0;
}

static int nvt_cc_test_open(struct inode *inode, struct file *file)
{
    return single_open(file, nvt_cc_test_proc_cmd_show, NULL);
}

static ssize_t nvt_cc_test_write(struct file *file, const char __user *data, size_t size, loff_t *off)
{
    int ret = -EINVAL;
    int len = size;
    char cmd_line[MAX_CMD_LENGTH] = {0};
    long run_times = 0;

    if (len > (MAX_CMD_LENGTH - 1)) {
        printk("command length is too long! %d > %u (%d)\n", len, MAX_CMD_LENGTH, ret);
        goto exit;
    }

    ret = copy_from_user(cmd_line, data, len);
    if (0 != ret) {
        printk("copy failed (%d)\n", ret);
        goto exit;
    }

    if (len == 0) {
        ret = 0;
        goto exit;
    }

    ret = kstrtol(cmd_line, 10, &run_times);
    if (0 != ret) {
        printk("cmd parsing failed: %d\n", ret);
        goto exit;
    }

    ret = nvt_cc_test(run_times);
    if (0 != ret) {
        printk("cc test failed: %d\n", ret);
    }

exit:
    return size;
}

static struct proc_ops proc_cc_test_fops = {
    .proc_open = nvt_cc_test_open,
    .proc_release = single_release,
    .proc_read = seq_read,
    .proc_lseek = seq_lseek,
    .proc_write = nvt_cc_test_write,
};

typedef struct _nvt_cc_test_proc_info {
    // proc entries
    struct proc_dir_entry *root_entry;
    struct proc_dir_entry *cmd_entry;
    // struct proc_dir_entry *param_entry;
} nvt_cc_test_proc_info, *pnvt_cc_test_proc_info;

static nvt_cc_test_proc_info cc_proc;
static int nvt_cc_test_probe(struct platform_device *pdev)
{
    int ret = 0;

    printk("%s: driver probed\r\n", __func__);

    /* proc root create */
    cc_proc.root_entry = proc_mkdir(MODULE_NAME, NULL);
    if (NULL == cc_proc.root_entry) {
        printk("%s: proc dir create failed\n", __func__);
        ret = -ENOENT;
        goto exit;
    }

    /* proc create */
    cc_proc.cmd_entry = proc_create("cmd", S_IRUGO | S_IXUGO, cc_proc.root_entry, &proc_cc_test_fops);
    if (NULL == cc_proc.cmd_entry) {
        printk("%s: proc create cmd failed\n", __func__);
        ret = -ENOENT;
        goto param_cmd;
    }

    // cc_proc.param_entry = proc_create("param", S_IRUGO | S_IXUGO, cc_proc.root_entry, &proc_cc_test_fops);
    // if (NULL == cc_proc.param_entry) {
    //     printk("%s: proc create param failed\n", __func__);
    //     ret = -ENOENT;
    //     goto param_failed;
    // }

    return ret;

param_failed:
    if (cc_proc.cmd_entry) {
        proc_remove(cc_proc.cmd_entry);
    }
param_cmd:
    if (cc_proc.root_entry) {
        proc_remove(cc_proc.root_entry);
    }

exit:
    return ret;
}

static int nvt_cc_test_remove(struct platform_device *pdev)
{
    if (cc_proc.cmd_entry) {
        proc_remove(cc_proc.cmd_entry);
    }
    // if (cc_proc.param_entry) {
    //     proc_remove(cc_proc.param_entry);
    // }
    if (cc_proc.root_entry) {
        proc_remove(cc_proc.root_entry);
    }

    return 0;
}

static const struct of_device_id nvt_cc_of_match[] = {
    {
        .compatible = "nvt," MODULE_NAME,
    },
    {},
};
MODULE_DEVICE_TABLE(of, nvt_cc_of_match);

static struct platform_driver nvt_cc_test_driver = {
    .probe = nvt_cc_test_probe,
    .remove = nvt_cc_test_remove,
    .driver = {
        .name = MODULE_NAME,
        .owner = THIS_MODULE,
        .of_match_table = nvt_cc_of_match,
    },
};

// module_platform_driver(nvt_cc_driver);
int __init nvt_cc_test_module_init(void)
{
    int ret;

    printk("%s entry\n", __func__);

    ret = platform_driver_register(&nvt_cc_test_driver);

    return 0;
}

void __exit nvt_cc_test_module_exit(void)
{
    platform_driver_unregister(&nvt_cc_test_driver);
}

module_init(nvt_cc_test_module_init);
module_exit(nvt_cc_test_module_exit);

MODULE_VERSION(DRV_VERSION);
MODULE_LICENSE("GPL v2");
#endif