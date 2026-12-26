/*
 * drv_riu_recorder.c- Sgs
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

#include <linux/of.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of_address.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include <linux/clk.h>
#include <linux/cdev.h>
#include <linux/dma-mapping.h>

#include <registers.h>
#include <ms_msys.h>
#include <hal_riu_recorder.h>
#include "ms_platform.h"
#include "drv_riu_recorder.h"
#include "ms_platform.h"

extern void Chip_Inv_Cache_Range(void *pAddr, unsigned long u32Size);

#define RIU_BIN_ATTR_MAX_SIZE 0x100000

enum action_t
{
    ACTION_NONE   = 0x00,
    ACTION_PRINT  = 0x01,
    ACTION_BUG_ON = 0x02,
};

struct riu_recorder_t
{
    u8    action;
    bool  enable;
    bool  dirty;
    bool  setup;
    void *addr_base;
    u32   setup_size;

    struct cdev               cdev;
    struct mutex              mutex;
    struct clk *              clock;
    struct fasync_struct *    async;
    struct riu_irq_info       irq_info;
    struct hal_riu_recorder_t hal;
};

static struct riu_recorder_t riu_recorder;

static irqreturn_t sgs_riu_recorder_interrupt(int irq, void *dev_id)
{
    char bridge[10]  = {0};
    char capture[10] = {0};

    struct riu_recorder_snapshot_t snapshot;

    hal_riu_recorder_interrupt(&riu_recorder.hal);
    hal_riu_recorder_get_snapshot(&riu_recorder.hal, &snapshot);
    if (snapshot.irq_type == RIU_RECORD_IRQ)
    {
        if (riu_recorder.action & ACTION_PRINT)
        {
            if (snapshot.bridge >= HAL_RIU_BRIDGE_NUM)
            {
                snprintf(bridge, sizeof(bridge), "[unknow]");
            }
            else
            {
                snprintf(bridge, sizeof(bridge), "%d", snapshot.bridge);
            }

            if (snapshot.capture >= HAL_RIU_CAPTUER_NUM)
            {
                snprintf(capture, sizeof(capture), "[unknow]");
            }
            else
            {
                snprintf(capture, sizeof(capture), "%d", snapshot.capture);
            }
            pr_alert("[riu debug] bridge %s capture %s\n", bridge, capture);
        }

        if (riu_recorder.action & ACTION_BUG_ON)
        {
            BUG();
        }
        riu_recorder.irq_info.bridge  = snapshot.bridge;
        riu_recorder.irq_info.capture = snapshot.capture;
        kill_fasync(&riu_recorder.async, SIGIO, POLL_IN);
    }
    else if (snapshot.irq_type == RIU_RECORD_WDMA_BUSY_IRQ)
    {
        if (riu_recorder.action & ACTION_PRINT)
        {
            if (snapshot.bridge >= HAL_RIU_BRIDGE_NUM)
            {
                snprintf(bridge, sizeof(bridge), "[unknow]");
            }
            else
            {
                snprintf(bridge, sizeof(bridge), "%d", snapshot.bridge);
            }

            pr_alert("[riu debug] bridge %s wdma busy\n", bridge);
        }

        if (riu_recorder.action & ACTION_BUG_ON)
        {
            BUG();
        }
    }

    return IRQ_HANDLED;
}

static int __init sgs_riu_recorder_setup(char *str)
{
    char *token = 0;

    while ((token = strsep(&str, ",")))
    {
        if (!strcmp(token, "enable"))
        {
            riu_recorder.enable = true;
        }
        else if (sscanf(token, "0x%X", &riu_recorder.setup_size) == 1)
        {
            riu_recorder.setup = true;
        }
    }

    return 0;
}
__setup("riu_recorder=", sgs_riu_recorder_setup);

static bool riu_filter_check(u8 bridge, u16 bank_start, u16 bank_end)
{
    u8 i;

    for (i = 0; i < riu_recorder.hal.filt_num[bridge]; i++)
    {
        if ((bank_start == riu_recorder.hal.filt_start[bridge][i])
            && (bank_end == riu_recorder.hal.filt_end[bridge][i]))
        {
            return false;
        }
    }

    return true;
}

static int __init sgs_riu_filter_setup(char *str)
{
    int   ret;
    char *token = 0;
    u16   bank_start;
    u16   bank_end;

    while ((token = strsep(&str, ",")))
    {
        sscanf(token, "0x%hx-0x%hx", &bank_start, &bank_end);
        ret = hal_riu_bank_to_bridge(bank_start);
        if ((ret >= 0) && (ret == hal_riu_bank_to_bridge(bank_end)))
        {
            if (riu_recorder.hal.filt_num[ret] < HAL_RIU_FILTER_NUM)
            {
                if (riu_filter_check(ret, bank_start, bank_end))
                {
                    riu_recorder.hal.filt_start[ret][riu_recorder.hal.filt_num[ret]] = bank_start;
                    riu_recorder.hal.filt_end[ret][riu_recorder.hal.filt_num[ret]]   = bank_end;
                    riu_recorder.hal.filt_num[ret]++;
                }
            }
        }
    }

    return 0;
}
__setup("filter=", sgs_riu_filter_setup);

static bool riu_capture_check(u8 bridge, u16 bank, u8 offset, u32 data, u8 mask)
{
    u8 i;

    for (i = 0; i < riu_recorder.hal.cap_num[bridge]; i++)
    {
        if ((bank == riu_recorder.hal.cap_bank[bridge][i]) && (offset == riu_recorder.hal.cap_offset[bridge][i])
            && (data == riu_recorder.hal.cap_data[bridge][i]) && (mask == riu_recorder.hal.cap_mask[bridge][i]))
        {
            return false;
        }
    }

    return true;
}

static int __init sgs_riu_capture_setup(char *str)
{
    int   ret;
    u16   bank;
    u8    offset;
    u32   data;
    u8    mask;
    char *token = 0;

    while ((token = strsep(&str, ",")))
    {
        sscanf(token, "0x%hx-0x%hhx-0x%x-0x%hhx", &bank, &offset, &data, &mask);
        ret = hal_riu_bank_to_bridge(bank);
        if (ret >= 0)
        {
            if (riu_recorder.hal.cap_num[ret] < HAL_RIU_CAPTUER_NUM)
            {
                if (riu_capture_check(ret, bank, offset, data, mask))
                {
                    riu_recorder.hal.cap_bank[ret][riu_recorder.hal.cap_num[ret]]   = bank;
                    riu_recorder.hal.cap_offset[ret][riu_recorder.hal.cap_num[ret]] = offset;
                    riu_recorder.hal.cap_data[ret][riu_recorder.hal.cap_num[ret]]   = data;
                    riu_recorder.hal.cap_mask[ret][riu_recorder.hal.cap_num[ret]]   = mask;
                    riu_recorder.hal.cap_num[ret]++;
                }
            }
        }
    }

    return 0;
}
__setup("capture=", sgs_riu_capture_setup);

static ssize_t filter_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8   i;
    u8   bridge;
    bool header_showed = 0;

    char *str = buf;
    char *end = buf + PAGE_SIZE;

    mutex_lock(&riu_recorder.mutex);

    for (bridge = 0; bridge < HAL_RIU_BRIDGE_NUM; bridge++)
    {
        for (i = 0; i < riu_recorder.hal.filt_num[bridge]; i++)
        {
            if (!header_showed)
            {
                str += scnprintf(str, end - str, " bridge numb  from   to\n");
                str += scnprintf(str, end - str, " -----------------------\n");
                header_showed = 1;
            }

            str += scnprintf(str, end - str, "  [%1d]   [%1d]   %04x  %04x\n", bridge, i,
                             riu_recorder.hal.filt_start[bridge][i], riu_recorder.hal.filt_end[bridge][i]);
        }
    }

    mutex_unlock(&riu_recorder.mutex);

    return (str - buf);
}

static ssize_t filter_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int ret;
    u16 bank_start;
    u16 bank_end;

    if (buf != NULL)
    {
        ret = sscanf(buf, "0x%hx 0x%hx", &bank_start, &bank_end);
        if (ret == 2)
        {
            ret = hal_riu_bank_to_bridge(bank_start);
            if ((ret >= 0) && (ret == hal_riu_bank_to_bridge(bank_end)))
            {
                mutex_lock(&riu_recorder.mutex);

                if (riu_recorder.hal.filt_num[ret] < HAL_RIU_FILTER_NUM)
                {
                    if (riu_filter_check(ret, bank_start, bank_end))
                    {
                        riu_recorder.hal.filt_start[ret][riu_recorder.hal.filt_num[ret]] = bank_start;
                        riu_recorder.hal.filt_end[ret][riu_recorder.hal.filt_num[ret]]   = bank_end;
                        riu_recorder.hal.filt_num[ret]++;
                        riu_recorder.dirty = true;
                    }
                }

                mutex_unlock(&riu_recorder.mutex);
            }
            return n;
        }
    }

    return -EINVAL;
}

DEVICE_ATTR_RW(filter);

static ssize_t capture_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u8 i;
    u8 bridge;
    u8 header_showed = 0;

    char *str = buf;
    char *end = buf + PAGE_SIZE;

    mutex_lock(&riu_recorder.mutex);

    for (bridge = 0; bridge < HAL_RIU_BRIDGE_NUM; bridge++)
    {
        for (i = 0; i < riu_recorder.hal.cap_num[bridge]; i++)
        {
            if (!header_showed)
            {
                str += scnprintf(str, end - str, " bridge numb  bank offset  data   mask\n");
                str += scnprintf(str, end - str, " --------------------------------------\n");
                header_showed = 1;
            }

            str += scnprintf(str, end - str, "  [%1d]   [%1d]   %04x   %02x  %08x  %1x\n", bridge, i,
                             riu_recorder.hal.cap_bank[bridge][i], riu_recorder.hal.cap_offset[bridge][i],
                             riu_recorder.hal.cap_data[bridge][i], riu_recorder.hal.cap_mask[bridge][i]);
        }
    }

    mutex_unlock(&riu_recorder.mutex);

    return (str - buf);
}

static ssize_t capture_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int ret;
    u16 bank;
    u8  offset;
    u32 data;
    u8  mask;

    if (buf != NULL)
    {
        ret = sscanf(buf, "0x%hx 0x%hhx 0x%x 0x%hhx", &bank, &offset, &data, &mask);
        if (ret == 4)
        {
            ret = hal_riu_bank_to_bridge(bank);
            if (ret >= 0)
            {
                mutex_lock(&riu_recorder.mutex);

                if (riu_recorder.hal.cap_num[ret] < HAL_RIU_CAPTUER_NUM)
                {
                    if (riu_capture_check(ret, bank, offset, data, mask))
                    {
                        riu_recorder.hal.cap_bank[ret][riu_recorder.hal.cap_num[ret]]   = bank;
                        riu_recorder.hal.cap_offset[ret][riu_recorder.hal.cap_num[ret]] = offset;
                        riu_recorder.hal.cap_data[ret][riu_recorder.hal.cap_num[ret]]   = data;
                        riu_recorder.hal.cap_mask[ret][riu_recorder.hal.cap_num[ret]]   = mask;
                        riu_recorder.hal.cap_num[ret]++;
                        riu_recorder.dirty = true;
                    }
                }

                mutex_unlock(&riu_recorder.mutex);
            }
            return n;
        }
    }

    return -EINVAL;
}

DEVICE_ATTR_RW(capture);

static ssize_t clear_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    u8    i;
    int   ret;
    u8    bridge;
    char *cmd;

    if (buf != NULL)
    {
        cmd = vzalloc(n);
        ret = sscanf(buf, "%s %hhd", cmd, &bridge);
        if (ret == 1)
        {
            if (strcmp(cmd, "all") == 0)
            {
                for (i = 0; i < HAL_RIU_BRIDGE_NUM; i++)
                {
                    mutex_lock(&riu_recorder.mutex);
                    riu_recorder.hal.filt_num[i] = 0;
                    riu_recorder.hal.cap_num[i]  = 0;
                    riu_recorder.dirty           = true;
                    mutex_unlock(&riu_recorder.mutex);
                }
                vfree(cmd);
                return n;
            }
            else if (strcmp(cmd, "filter") == 0)
            {
                for (i = 0; i < HAL_RIU_BRIDGE_NUM; i++)
                {
                    mutex_lock(&riu_recorder.mutex);
                    riu_recorder.hal.filt_num[i] = 0;
                    riu_recorder.dirty           = true;
                    mutex_unlock(&riu_recorder.mutex);
                }
                vfree(cmd);
                return n;
            }
            else if (strcmp(cmd, "capture") == 0)
            {
                for (i = 0; i < HAL_RIU_BRIDGE_NUM; i++)
                {
                    mutex_lock(&riu_recorder.mutex);
                    riu_recorder.hal.cap_num[i] = 0;
                    riu_recorder.dirty          = true;
                    mutex_unlock(&riu_recorder.mutex);
                }
                vfree(cmd);
                return n;
            }
        }
        else if (ret == 2)
        {
            if (bridge < HAL_RIU_BRIDGE_NUM)
            {
                if (strcmp(cmd, "filter") == 0)
                {
                    mutex_lock(&riu_recorder.mutex);
                    riu_recorder.hal.filt_num[bridge] = 0;
                    riu_recorder.dirty                = true;
                    mutex_unlock(&riu_recorder.mutex);
                    vfree(cmd);
                    return n;
                }
                else if (strcmp(cmd, "capture") == 0)
                {
                    mutex_lock(&riu_recorder.mutex);
                    riu_recorder.hal.cap_num[bridge] = 0;
                    riu_recorder.dirty               = true;
                    mutex_unlock(&riu_recorder.mutex);
                    vfree(cmd);
                    return n;
                }
            }
        }
        vfree(cmd);
    }

    return -EINVAL;
}

DEVICE_ATTR_WO(clear);

static ssize_t state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    mutex_lock(&riu_recorder.mutex);

    if (riu_recorder.enable)
    {
        if (riu_recorder.dirty)
        {
            str += scnprintf(str, end - str, " enable (dity)\n");
        }
        else
        {
            str += scnprintf(str, end - str, " enable\n");
        }
    }
    else
    {
        str += scnprintf(str, end - str, " disable\n");
    }

    mutex_unlock(&riu_recorder.mutex);

    return (str - buf);
}

static ssize_t state_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int ret;
    u8  enable;

    if (buf != NULL)
    {
        ret = sscanf(buf, "%hhd", &enable);
        if (ret == 1)
        {
            mutex_lock(&riu_recorder.mutex);

            if (enable == 1)
            {
                if (riu_recorder.enable)
                {
                    if (riu_recorder.dirty)
                    {
                        hal_riu_recorder_enable(&riu_recorder.hal, false);
                        hal_riu_recorder_init(&riu_recorder.hal);
                        hal_riu_recorder_enable(&riu_recorder.hal, true);
                        riu_recorder.dirty = false;
                    }
                }
                else
                {
                    hal_riu_recorder_init(&riu_recorder.hal);
                    hal_riu_recorder_enable(&riu_recorder.hal, true);
                    riu_recorder.dirty  = false;
                    riu_recorder.enable = true;
                }
            }
            else if (enable == 0)
            {
                hal_riu_recorder_enable(&riu_recorder.hal, false);
                riu_recorder.enable = false;
            }

            mutex_unlock(&riu_recorder.mutex);
            return n;
        }
    }

    return -EINVAL;
}

DEVICE_ATTR_RW(state);

static ssize_t record_read(struct file *filp, struct kobject *kobj, struct bin_attribute *attr, char *buf,
                           loff_t offset, size_t n)
{
    char *data;

    if (offset >= riu_recorder.hal.addr_size)
    {
        return 0;
    }
    else if ((offset + n) > riu_recorder.hal.addr_size)
    {
        n = riu_recorder.hal.addr_size - offset;
    }

    mutex_lock(&riu_recorder.mutex);

    data = riu_recorder.addr_base + offset;
    Chip_Inv_Cache_Range(data, n);
    memcpy(buf, data, n);

    mutex_unlock(&riu_recorder.mutex);

    return n;
}

BIN_ATTR_RO(record, RIU_BIN_ATTR_MAX_SIZE);

ssize_t sgs_riu_dev_read(struct file *file, char __user *buf, size_t n, loff_t *offset)
{
    char *data;

    mutex_lock(&riu_recorder.mutex);

    data = riu_recorder.addr_base + *offset;
    Chip_Inv_Cache_Range(data, n);

    mutex_unlock(&riu_recorder.mutex);

    return copy_to_user(buf, data, n);
}

static long sgs_riu_dev_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    int          ret  = 0;
    void __user *argp = (void __user *)arg;

    mutex_lock(&riu_recorder.mutex);

    switch (cmd)
    {
        case RIU_GET_IRQ_INFO:
            ret = copy_to_user(argp, &riu_recorder.irq_info, sizeof(struct riu_irq_info)) ? -EFAULT : 0;
            break;
    }

    mutex_unlock(&riu_recorder.mutex);

    return ret;
}

static int sgs_riu_dev_fasync(int fd, struct file *file, int on)
{
    return fasync_helper(fd, file, on, &riu_recorder.async);
}

static struct file_operations sgs_riu_ops = {
    .owner          = THIS_MODULE,
    .read           = sgs_riu_dev_read,
    .unlocked_ioctl = sgs_riu_dev_ioctl,
    .fasync         = sgs_riu_dev_fasync,
};

static int riu_node_create(void)
{
    int            ret;
    dev_t          dev;
    struct device *device;

    ret = alloc_chrdev_region(&dev, 0, 1, "riu");
    if (0 != ret)
    {
        return ret;
    }

    cdev_init(&riu_recorder.cdev, &sgs_riu_ops);
    ret = cdev_add(&riu_recorder.cdev, dev, 1);
    if (ret)
    {
        return ret;
    }

    device = device_create(msys_get_sysfs_class(), NULL, dev, NULL, "riu");
    if (IS_ERR(device))
    {
        return -ENODEV;
    }

    ret = device_create_file(device, &dev_attr_filter);
    if (ret)
    {
        return ret;
    }
    ret = device_create_file(device, &dev_attr_capture);
    if (ret)
    {
        return ret;
    }
    ret = device_create_file(device, &dev_attr_clear);
    if (ret)
    {
        return ret;
    }
    ret = device_create_file(device, &dev_attr_state);
    if (ret)
    {
        return ret;
    }
    ret = device_create_bin_file(device, &bin_attr_record);
    if (ret)
    {
        return ret;
    }

    return 0;
}

static int sgs_riu_recorder_probe(struct platform_device *pdev)
{
    u32             i;
    int             ret      = 0;
    char *          irq_name = 0;
    u32             num_reg  = 0;
    dma_addr_t      dma_addr;
    struct resource res;

    while (of_address_to_resource(pdev->dev.of_node, num_reg, &res) == 0)
        num_reg++;

    riu_recorder.hal.num_bank = num_reg;
    riu_recorder.hal.banks    = devm_kzalloc(&pdev->dev, num_reg * sizeof(u64), GFP_KERNEL);

    irq_name = devm_kzalloc(&pdev->dev, 32 * sizeof(char), GFP_KERNEL);
    for (i = 0; i < num_reg; i++)
    {
        ret = of_address_to_resource(pdev->dev.of_node, i, &res);
        if (ret == 0)
        {
            riu_recorder.hal.banks[i] = (u64)IO_ADDRESS(res.start);
        }
        else
        {
            return ret;
        }
    }

    ret = of_irq_get(pdev->dev.of_node, 0);
    if (ret <= 0)
    {
        return ret;
    }

    snprintf(irq_name, 32 * sizeof(char), "riu recorder");
    ret = devm_request_irq(&pdev->dev, ret, sgs_riu_recorder_interrupt, IRQF_TRIGGER_HIGH, irq_name, NULL);
    if (ret)
    {
        goto record_err;
    }

    if (riu_recorder.setup)
    {
        riu_recorder.hal.addr_size = riu_recorder.setup_size;
    }
    else
    {
        riu_recorder.hal.addr_size = RIU_BIN_ATTR_MAX_SIZE;
    }

    riu_recorder.addr_base = dma_alloc_coherent(&pdev->dev, riu_recorder.hal.addr_size, &dma_addr, GFP_KERNEL);
    if (!riu_recorder.addr_base)
    {
        pr_err("riu recorder: alloc failed\r\n");
        ret = -ENOMEM;
        goto record_err;
    }
    riu_recorder.hal.addr_base = (u32)(dma_addr - MIU0_BASE);
    // print out the MIU address of RIU recorder for user convenience
    dev_info(&pdev->dev, "recorder 0x%X@0x%X\r\n", riu_recorder.hal.addr_size, riu_recorder.hal.addr_base);

    if (riu_recorder.hal.addr_size > RIU_BIN_ATTR_MAX_SIZE)
    {
        pr_warn("memory for riu recorder is too large limit to 0x%x\n", RIU_BIN_ATTR_MAX_SIZE);
        riu_recorder.hal.addr_size = RIU_BIN_ATTR_MAX_SIZE;
    }

    if (of_property_read_bool(pdev->dev.of_node, "print-on"))
    {
        riu_recorder.action = ACTION_PRINT;
    }

    if (of_property_read_bool(pdev->dev.of_node, "bug-on"))
    {
        riu_recorder.action |= ACTION_BUG_ON;
    }

    riu_recorder.clock = of_clk_get(pdev->dev.of_node, 0);
    if (IS_ERR(riu_recorder.clock))
    {
        return PTR_ERR(riu_recorder.clock);
    }
    ret = clk_prepare_enable(riu_recorder.clock);
    if (ret)
    {
        goto record_err;
    }

    hal_riu_recorder_init(&riu_recorder.hal);

    if (riu_recorder.enable)
    {
        hal_riu_recorder_enable(&riu_recorder.hal, true);
    }

    ret = riu_node_create();

record_err:
    if (ret)
    {
        if (riu_recorder.addr_base)
        {
            dma_free_coherent(&pdev->dev, riu_recorder.hal.addr_size, riu_recorder.addr_base, dma_addr);
        }
        if (!IS_ERR(riu_recorder.clock))
        {
            clk_disable_unprepare(riu_recorder.clock);
        }
        if (riu_recorder.enable)
        {
            hal_riu_recorder_enable(&riu_recorder.hal, false);
            riu_recorder.enable = false;
        }
        return ret;
    }

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int sgs_riu_recorder_suspend(struct device *dev)
{
    clk_disable_unprepare(riu_recorder.clock);
    return 0;
}

static int sgs_riu_recorder_resume(struct device *dev)
{
    int ret;

    ret = clk_prepare_enable(riu_recorder.clock);
    if (ret)
    {
        return ret;
    }
    if (riu_recorder.enable)
    {
        hal_riu_recorder_init(&riu_recorder.hal);
        hal_riu_recorder_enable(&riu_recorder.hal, true);
        riu_recorder.dirty = false;
    }
    return 0;
}
#else
#define sgs_riu_recorder_suspend NULL
#define sgs_riu_recorder_resume  NULL
#endif

static const struct of_device_id riu_recorder_of_device_id[] = {{
                                                                    .compatible = "sgs,riu-recorder",
                                                                },
                                                                {}};
MODULE_DEVICE_TABLE(of, riu_recorder_of_device_id);

static const struct dev_pm_ops riu_recorder_dev_pm_ops = {
    .suspend_noirq = sgs_riu_recorder_suspend,
    .resume_noirq  = sgs_riu_recorder_resume,
};

static struct platform_driver riu_recorder_platform_driver = {
    .driver =
        {
            .name           = "sgs,riu-recorder",
            .owner          = THIS_MODULE,
            .pm             = &riu_recorder_dev_pm_ops,
            .of_match_table = riu_recorder_of_device_id,
        },
    .probe = sgs_riu_recorder_probe,
};

static int __init sgs_riu_recorder_init(void)
{
    return platform_driver_register(&riu_recorder_platform_driver);
}

core_initcall(sgs_riu_recorder_init);
