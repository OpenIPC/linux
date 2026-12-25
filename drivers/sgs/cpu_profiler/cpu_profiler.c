/*
 * cpu_profiler.c- Sgs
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

#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/fs.h>
#include "cam_device_wrapper.h"
#include "ms_msys.h"
#include <clocksource/arm_arch_timer.h>
#include "drv_dualos.h"
#include <linux/delay.h>

#define MAX_PID_MONITOR_CNT 32

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("CPU profiler driver");
MODULE_LICENSE("GPL");

static int _cpu_profiler_open(struct inode *inode, struct file *filp);
static int _cpu_profiler_release(struct inode *inode, struct file *filp);

typedef struct
{
    u16      pid;
    uint64_t running_time[CONFIG_NR_CPUS];
} Pid;

typedef struct
{
    u8  pid_cnt;
    Pid astPids[MAX_PID_MONITOR_CNT];
} PidMonitor;

typedef struct
{ // total time = linux_time + isr_time + rtk_time;
    uint64_t rtk_time;
    uint64_t linux_time;
    uint64_t isr_time;
} CpuUsageTime;

CpuUsageTime idle_time[CONFIG_NR_CPUS]        = {0};
CpuUsageTime busy_time[CONFIG_NR_CPUS]        = {0};
uint64_t     isr_time[CONFIG_NR_CPUS]         = {0};
int          cpu_profiler_measure_interval_ms = 3000;
PidMonitor   gstPidMonitor                    = {.pid_cnt = 0};

static struct file_operations cpu_profiler_fops = {
    .owner   = THIS_MODULE,
    .open    = _cpu_profiler_open,
    .release = _cpu_profiler_release,
};

struct miscdevice cpu_profiler_dev = {
    .name = "cpu_profiler",
    .fops = &cpu_profiler_fops,
};

static int _cpu_profiler_open(struct inode *inode, struct file *filp)
{
    return 0;
}

static int _cpu_profiler_release(struct inode *inode, struct file *filp)
{
    return 0;
}

static uint64_t _get_rtk_time(int cpu_id)
{
#if defined(CONFIG_LH_RTOS)
    rtkinfo_t *pstRtkInfo = get_rtkinfo();
    return (pstRtkInfo && cpu_id == pstRtkInfo->main_code) ? pstRtkInfo->spent : 0;
#elif defined(CONFIG_LINUX_ON_SGS_HYPERVISOR)
    return 0;
#else
    return 0;
#endif
}

static inline void _cpu_usage_add_time(CpuUsageTime *pstCpuUsageTime, uint64_t total_time, uint64_t isr_time,
                                       uint64_t rtk_time)
{
    pstCpuUsageTime->isr_time += isr_time;
    pstCpuUsageTime->rtk_time += rtk_time;
    pstCpuUsageTime->linux_time += total_time - isr_time - rtk_time;
}

void cpu_profiler_switch_in(int pid)
{
    int             cpu_id                          = smp_processor_id();
    int             i                               = 0;
    uint64_t        cur_time                        = arch_timer_read_counter();
    uint64_t        cur_rtk_time                    = _get_rtk_time(cpu_id);
    static uint64_t task_start_time[CONFIG_NR_CPUS] = {0};
    static uint64_t rtk_start_time[CONFIG_NR_CPUS]  = {0};
    static int      last_pid                        = -1;

    // First task start
    if (last_pid == -1)
    {
        memset(&idle_time, 0, sizeof(CpuUsageTime));
        memset(&busy_time, 0, sizeof(CpuUsageTime));
    }
    else
    {
        if (last_pid == 0)
            _cpu_usage_add_time(&idle_time[cpu_id], cur_time - task_start_time[cpu_id], isr_time[cpu_id],
                                cur_rtk_time - rtk_start_time[cpu_id]);
        else
        {
            _cpu_usage_add_time(&busy_time[cpu_id], cur_time - task_start_time[cpu_id], isr_time[cpu_id],
                                cur_rtk_time - rtk_start_time[cpu_id]);
            for (i = 0; i < gstPidMonitor.pid_cnt; i++)
            {
                if (last_pid == gstPidMonitor.astPids[i].pid)
                {
                    gstPidMonitor.astPids[i].running_time[cpu_id] +=
                        cur_time - task_start_time[cpu_id] - isr_time[cpu_id] - (cur_rtk_time - rtk_start_time[cpu_id]);
                    break;
                }
            }
        }
    }

    task_start_time[cpu_id] = cur_time;
    last_pid                = pid;
    rtk_start_time[cpu_id]  = cur_rtk_time;
    isr_time[cpu_id]        = 0;
    return;
}

void cpu_profiler_isr(int is_start)
{
    static uint64_t isr_start_time[CONFIG_NR_CPUS] = {0};
    int             cpu_id                         = smp_processor_id();
    uint64_t        cur_time                       = arch_timer_read_counter();
    uint64_t        cur_rtk_time                   = _get_rtk_time(cpu_id);
    static uint64_t rtk_start_time[CONFIG_NR_CPUS] = {0};

    if (is_start)
    {
        isr_start_time[cpu_id] = cur_time;
        rtk_start_time[cpu_id] = cur_rtk_time;
    }
    else
    {
        if (isr_start_time[cpu_id] != 0)
            isr_time[cpu_id] += (cur_time - isr_start_time[cpu_id]) - (cur_rtk_time - rtk_start_time[cpu_id]);
    }
}

static ssize_t cpu_profile_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    if (NULL != buf)
    {
        cpu_profiler_measure_interval_ms = simple_strtol(buf, NULL, 10);

        if (cpu_profiler_measure_interval_ms < 1000)
            cpu_profiler_measure_interval_ms = 1000;
    }

    return n;
}

static ssize_t cpu_profile_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *       str = buf;
    char *       end = buf + PAGE_SIZE;
    int          cpu_id;
    CpuUsageTime start_idle_time[CONFIG_NR_CPUS], end_idle_time[CONFIG_NR_CPUS];
    CpuUsageTime start_busy_time[CONFIG_NR_CPUS], end_busy_time[CONFIG_NR_CPUS];
    PidMonitor   stStartPidMonitor, stEndPidMonitor;

    memcpy(start_idle_time, idle_time, sizeof(start_idle_time));
    memcpy(start_busy_time, busy_time, sizeof(start_busy_time));
    memcpy(&stStartPidMonitor, &gstPidMonitor, sizeof(stStartPidMonitor));

    msleep(cpu_profiler_measure_interval_ms);

    memcpy(end_idle_time, idle_time, sizeof(start_idle_time));
    memcpy(end_busy_time, busy_time, sizeof(start_busy_time));
    memcpy(&stEndPidMonitor, &gstPidMonitor, sizeof(stEndPidMonitor));

    str += scnprintf(str, end - str, "Measure Interval: %d ms\n", cpu_profiler_measure_interval_ms);
    str += scnprintf(str, end - str, "CPU Usage:\n");
    for (cpu_id = 0; cpu_id < CONFIG_NR_CPUS; cpu_id++)
    {
        uint64_t total_busy_time = end_busy_time[cpu_id].linux_time - start_busy_time[cpu_id].linux_time;
        uint64_t total_idle_time = end_idle_time[cpu_id].linux_time - start_idle_time[cpu_id].linux_time;
        uint64_t total_isr_time  = (end_busy_time[cpu_id].isr_time - start_busy_time[cpu_id].isr_time)
                                  + (end_idle_time[cpu_id].isr_time - start_idle_time[cpu_id].isr_time);
        uint64_t total_rtos_time = (end_busy_time[cpu_id].rtk_time - start_busy_time[cpu_id].rtk_time)
                                   + (end_idle_time[cpu_id].rtk_time - start_idle_time[cpu_id].rtk_time);
        uint64_t total_linux_time = total_busy_time + total_idle_time + total_isr_time;
        uint64_t total_time       = total_linux_time + total_rtos_time;
        int      busy_percentage  = (int)div64_u64(total_busy_time * 10000, total_time);
        int      idle_percentage  = (int)div64_u64(total_idle_time * 10000, total_time);
        int      isr_percentage   = (int)div64_u64(total_isr_time * 10000, total_time);
        int      linux_percentage = (int)div64_u64(total_linux_time * 10000, total_time);
        int      rtos_percentage  = (int)div64_u64(total_rtos_time * 10000, total_time);
        int      i                = 0;

        if (!total_time)
            continue;

        str += scnprintf(str, end - str,
                         "  [CPU%d] Linux %u.%02u%%(busy %u.%02u%%, idle %u.%02u%%, isr %u.%02u%%), RTOS %u.%02u%%\n",
                         cpu_id, linux_percentage / 100, linux_percentage % 100, busy_percentage / 100,
                         busy_percentage % 100, idle_percentage / 100, idle_percentage % 100, isr_percentage / 100,
                         isr_percentage % 100, rtos_percentage / 100, rtos_percentage % 100);
        for (i = 0; i < gstPidMonitor.pid_cnt; i++)
        {
            uint64_t total_pid_time =
                stEndPidMonitor.astPids[i].running_time[cpu_id] - stStartPidMonitor.astPids[i].running_time[cpu_id];
            int pid_busy_percentage = (int)div64_u64(total_pid_time * 10000, total_time);
            str += scnprintf(str, end - str, "\t[PID_%u] %u.%02u%%\n", gstPidMonitor.astPids[i].pid,
                             pid_busy_percentage / 100, pid_busy_percentage % 100);
        }
    }

    return (str - buf);
}

DEVICE_ATTR(cpu_profile, 0644, cpu_profile_show, cpu_profile_store);

static ssize_t _monitor_pid_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    int i = 0, n = 0;
    for (i = 0; i < gstPidMonitor.pid_cnt; i++)
        n += sprintf(buf + n, "%u\n", gstPidMonitor.astPids[i].pid);

    return n;
}

static ssize_t _monitor_pid_set(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int i = 0;

    if (buf)
    {
        memset(&gstPidMonitor, 0, sizeof(gstPidMonitor));
        while (i < n)
        {
            gstPidMonitor.astPids[gstPidMonitor.pid_cnt++].pid = simple_strtol(buf + i, NULL, 10);
            while (i < n && buf[i++] != ' ')
                ;
        }
    }

    return n;
}

DEVICE_ATTR(monitor_pid, 0644, _monitor_pid_show, _monitor_pid_set);

static int __init cpu_profiler_init(void)
{
    int   ret;
    dev_t devid;

    ret = alloc_chrdev_region(&devid, 0, 1, "cpu_profiler");
    if (ret != 0)
        printk(KERN_ERR "cannot register cpu_profiler  (err=%d)\n", ret);

    cpu_profiler_dev.this_device = device_create(msys_get_sysfs_class(), NULL, devid, NULL, "cpu_profiler");

    device_create_file(cpu_profiler_dev.this_device, &dev_attr_cpu_profile);
    device_create_file(cpu_profiler_dev.this_device, &dev_attr_monitor_pid);

    return 0;
}

subsys_initcall(cpu_profiler_init);
