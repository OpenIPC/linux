/*
 * pmic.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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

#include <linux/module.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/regulator/of_regulator.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/debugfs.h>
#include "voltage_ctrl_demander.h"

#include <linux/rtc.h>
#include <linux/bcd.h>

//#define SGS_PMIC_DEBUG 1
#ifdef SGS_PMIC_DEBUG
#define pmic_dbg printk
#else
#define pmic_dbg(fmt, ...)
#endif
#define pmic_err printk

#define SGS_PWR_NUM 2

struct voltage_ctrl
{
    const char *            name;
    u32                     current_voltage;
    u8                      voltage_gpio_inited;
    struct device           dev_core;
    u8                      enable_scaling_voltage;
    struct platform_device *pdev;
    struct mutex            voltage_mutex;
    u32                     gpio_vid_pin;
    u32                     regulator_max_voltage;
    u32                     regulator_min_voltage;
    u32                     regulator_base_voltage;
    u32                     voltage_demander_request_value[VOLTAGE_DEMANDER_MAX];
    struct list_head        list;
};

const char *voltage_demander_name_bak[] = FOREACH_DEMANDER(GENERATE_STRING);

struct voltage_ctrl sgs_voltage_ctrl[SGS_PWR_NUM] = {{
                                                         .name = "cpu_power",
                                                     },
                                                     {
                                                         .name = "core_power",
                                                     }};

int sgs_pmic_set_voltage(const char *name, unsigned int min_uV, unsigned int max_uV)
{
    struct regulator *my_regulator;

    pmic_dbg("%s %d: name = %s min_uV = %d max_uV = %d\n", __func__, __LINE__, name, min_uV, max_uV);
    if (name == NULL)
    {
        pmic_err("%s: input name is NULL\n", __func__);
        return -1;
    }

    my_regulator = regulator_get(NULL, name);
    if (IS_ERR(my_regulator))
    {
        pmic_err("%s: no found %s regulator\n", __func__, name);
        return -1;
    }

    pmic_dbg("%s .%d min_uV = %d max_uV = %d\n", __func__, __LINE__, min_uV, max_uV);
    regulator_set_voltage(my_regulator, min_uV, max_uV);
    regulator_put(my_regulator);

    return 0;
}

int sgs_pmic_get_voltage(const char *name, unsigned int *uV)
{
    struct regulator *my_regulator;

    pmic_dbg("%s %d: name = %s \n", __func__, __LINE__, name);
    if (name == NULL)
    {
        pmic_dbg("%s: input name is NULL\n", __func__);
        return -1;
    }

    my_regulator = regulator_get(NULL, name);
    if (IS_ERR(my_regulator))
    {
        pmic_dbg("%s: no found %s regulator\n", __func__, name);
        return -1;
    }

    *uV = regulator_get_voltage(my_regulator);
    regulator_put(my_regulator);
    pmic_dbg("%s %d: name = %s uV = %d\n", __func__, __LINE__, name, *uV);

    return 0;
}

int sgs_voltage_ctrl_init(void)
{
    int i = 0;
    int j = 0;

    for (i = 0; i < SGS_PWR_NUM; i++)
    {
        if (sgs_voltage_ctrl[i].name == NULL)
        {
            continue;
        }
        for (j = 0; j < VOLTAGE_DEMANDER_MAX; j++)
        {
            sgs_voltage_ctrl[i].voltage_demander_request_value[j] = 0;
        }
        mutex_init(&sgs_voltage_ctrl[i].voltage_mutex);
    }

    return 0;
}

static struct voltage_ctrl *get_pmic_ctrl(const char *name)
{
    int i = 0;

    for (i = 0; i < SGS_PWR_NUM; i++)
    {
        if (!strcmp(sgs_voltage_ctrl[i].name, name))
        {
            return &sgs_voltage_ctrl[i];
        }
    }
    return NULL;
}

int set_core_voltage(const char *name, VOLTAGE_DEMANDER_E demander, u32 mV)
{
    struct voltage_ctrl *ctrl;
    u32                  vcore_max = 0;
    int                  i         = 0;

    pmic_dbg("%s: name = %s  mV = %d mv\n", __FUNCTION__, name, mV);
    if (demander >= VOLTAGE_DEMANDER_MAX)
    {
        pmic_err("[Core Voltage] %s: demander number is out of range (%d)\n", __FUNCTION__, demander);
        return -EINVAL;
    }

    ctrl = get_pmic_ctrl(name);
    if (!ctrl)
    {
        pmic_err("[Core Voltage] %s: volage ctrl is null (%s)\n", __FUNCTION__, name);
        return -EINVAL;
    }

    mutex_lock(&ctrl->voltage_mutex);
    ctrl->voltage_demander_request_value[demander] = mV;
    pmic_dbg("[Core Voltage] %s: %s request %dmV\n", __FUNCTION__, voltage_demander_name_bak[demander], mV);

    for (i = 0; i < VOLTAGE_DEMANDER_MAX; i++)
    {
        vcore_max = max(vcore_max, ctrl->voltage_demander_request_value[i]);
    }

    vcore_max = vcore_max * 1000; /* mv -> uv */

    sgs_pmic_set_voltage(ctrl->name, vcore_max, vcore_max);
    ctrl->current_voltage = vcore_max / 1000; /*uv -> *mv*/

    pmic_dbg("%s:Now %s voltage is = %d mv\n", __FUNCTION__, name, vcore_max);

    mutex_unlock(&ctrl->voltage_mutex);

    return 0;
}

EXPORT_SYMBOL(set_core_voltage);

int get_core_voltage(const char *name, u32 *mV)
{
    struct voltage_ctrl *ctrl;
    u32                  vcore_max = 0;

    pmic_dbg("%s: name = %s\n", __FUNCTION__, name);
    ctrl = get_pmic_ctrl(name);
    if (!ctrl)
    {
        pmic_dbg("[Core Voltage] %s: volage ctrl is null (%s)\n", __FUNCTION__, name);
        return -EINVAL;
    }

    mutex_lock(&ctrl->voltage_mutex);

    sgs_pmic_get_voltage(name, &vcore_max);
    ctrl->current_voltage = vcore_max / 1000; /*uv -> *mv*/
    *mV                   = vcore_max / 1000;

    pmic_dbg("%s:Now %s voltage is = %d mv\n", __FUNCTION__, name, vcore_max);

    mutex_unlock(&ctrl->voltage_mutex);

    return 0;
}
EXPORT_SYMBOL(get_core_voltage);

static int sgs_pmic_debug_open(struct inode *inode, struct file *file)
{
    pmic_dbg("%s .%d\n", __func__, __LINE__);
    return 0;
}

static ssize_t sgs_pmic_debug_write(struct file *file, const char __user *data, size_t len, loff_t *ppos)
{
    char buf[100];
    char name[50];
    int  voltage  = 0;
    int  demander = 0;
    int  n        = 0;
    int  ret      = -1;

    pmic_dbg("%s .%d\n", __func__, __LINE__);

    if (copy_from_user(buf, data, len))
    {
        pmic_err("copy_from_user error %s\n", __func__);
        goto OUT;
    }
    n = sscanf(buf, "%s %d %d", (char *)&name, (unsigned int *)&voltage, (unsigned int *)&demander);
    if (n != 3)
    {
        printk("input: [name] [voltage] [demander]\n");
        printk("        name : cpu_power/core_power/\n");
        printk("        voltage:  unit mv\n");
        printk("        demander: 0 - VOLTAGE_DEMANDER_INIT\n");
        printk("                  1 - VOLTAGE_DEMANDER_CPUFREQ\n");
        printk("                  2 - VOLTAGE_DEMANDER_TEMPERATURE\n");
        printk("                  3 - VOLTAGE_DEMANDER_USER\n");
        goto OUT;
    }

    printk("[%s] : %s request %dmV\n", name, voltage_demander_name_bak[demander], voltage);

    ret = set_core_voltage(name, demander, voltage);

    get_core_voltage(name, &voltage);
    printk("Now  %s voltage is: %10d  mv \n\n", name, voltage);
OUT:
    return len;
}

static ssize_t sgs_pmic_debug_read(struct file *filp, char __user *to, size_t len, loff_t *ppos)
{
    int i       = 0;
    int voltage = 0;
    int ret     = 0;

    for (i = 0; i < SGS_PWR_NUM - 1; i++)
    {
        if (sgs_voltage_ctrl[i].name == NULL)
            continue;
        voltage = 0;
        ret     = get_core_voltage(sgs_voltage_ctrl[i].name, &voltage);
        if (ret != 0)
            continue;

        printk("-------------------------------------------   ---------\n");
        printk("       Regulator: %10s             now Voltage is: %10d  mv \n\n", sgs_voltage_ctrl[i].name, voltage);
        printk("                 VOLTAGE_DEMANDER_INIT        -- %10d\n",
               sgs_voltage_ctrl[i].voltage_demander_request_value[0]);
        printk("                 VOLTAGE_DEMANDER_CPUFREQ     -- %10d\n",
               sgs_voltage_ctrl[i].voltage_demander_request_value[1]);
        printk("                 VOLTAGE_DEMANDER_TEMPERATURE -- %10d\n",
               sgs_voltage_ctrl[i].voltage_demander_request_value[2]);
        printk("                 VOLTAGE_DEMANDER_USER        -- %10d\n",
               sgs_voltage_ctrl[i].voltage_demander_request_value[3]);
    }

    return 0;
}

static const struct file_operations sgs_pmic_debug_fops = {
    .open  = sgs_pmic_debug_open,
    .write = sgs_pmic_debug_write,
    .read  = sgs_pmic_debug_read,
};

static int sgs_pmic_open(struct inode *inode, struct file *file)
{
    pmic_dbg("%s .%d\n", __func__, __LINE__);
    return 0;
}

static ssize_t sgs_pmic_write(struct file *file, const char __user *data, size_t len, loff_t *ppos)
{
    pmic_dbg("%s .%d\n", __func__, __LINE__);
    return 0;
}

static ssize_t sgs_pmic_read(struct file *filp, char __user *to, size_t len, loff_t *ppos)
{
    pmic_dbg("%s .%d\n", __func__, __LINE__);
    return 0;
}

static const struct file_operations sgs_pmic_fops = {
    .open  = sgs_pmic_open,
    .write = sgs_pmic_write,
    .read  = sgs_pmic_read,
};

static const struct file_operations pmic_fops = {
    .owner = THIS_MODULE,
};

static struct miscdevice pmic_miscdev = {
    .minor = MISC_DYNAMIC_MINOR, // 动态分配次设备号
    .name  = "sgs_pmic",         // 设备节点名
    .fops  = &sgs_pmic_fops      // 设备文件操作
};

static int __init pmic_init(void)
{
    int ret;

    ret = misc_register(&pmic_miscdev);
    if (ret)
    {
        pmic_err(KERN_ERR "pmic_dev: misc_register failed\n");
        return ret;
    }
    sgs_voltage_ctrl_init();
    debugfs_create_file("sgs_pmic", S_IFREG | S_IRUGO, NULL, NULL, &sgs_pmic_debug_fops);
    return 0;
}

static void __exit pmic_exit(void)
{
    misc_deregister(&pmic_miscdev);
    pmic_dbg(KERN_INFO "pmic_dev: unregistered\n");
}

module_init(pmic_init);
module_exit(pmic_exit);

MODULE_LICENSE("GPL");
