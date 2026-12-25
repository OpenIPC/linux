/*
 * cpufreq.c- Sgs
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
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/cpufreq.h>
#include <linux/cpu.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/version.h>
#include <linux/pm_opp.h>
#include <linux/kthread.h>
#include <linux/thermal.h>

#include <drv_voltage.h>
#include "drv_types.h"
#include "ms_platform.h"
#include "registers.h"
#include "opp.h"

static struct device *                 cpu;
static struct cpufreq_frequency_table *freq_table;
static int                             last_freq;
static int                             last_voltage_mv;
static struct clk *                    cpu_clk;
static int                             g_s_current_temp_thresh_lo = 40;
static int                             g_s_current_temp_thresh_hi = 60;
struct timer_list                      timer_temp;

typedef enum
{
    E_IC_SS, // ss
    E_IC_FF, // ff
} ic_type_e;

typedef struct
{
    unsigned int SIDD;
    unsigned int SIDDThreshold;

    unsigned int OSC;
    unsigned int OSCThreshold;
    unsigned int ICType;
} ss_ic_info;

ss_ic_info ic_info = {0, 195, 0, 180, E_IC_SS};

static unsigned long pm_opp_get_min_voltage(struct dev_pm_opp *opp)
{
    if (IS_ERR_OR_NULL(opp))
    {
        pr_err("%s: Invalid parameters\n", __func__);
        return 0;
    }

    return opp->supplies[0].u_volt_min;
}

#ifdef CONFIG_SGS_CPU_FREQ_THROTTLER
static unsigned int      g_HPCRunning   = 0;                  // unit: ms
static unsigned int      g_HPCThreshold = 2 * 60 * 60 * 1000; // 2 hours
static struct timespec64 g_HPCLastTimeSpec;

static void hpc_timer(struct timer_list *unused);
static DEFINE_TIMER(g_HPCTimer, hpc_timer);

static ssize_t show_hpc_account(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", g_HPCRunning);

    return (str - buf);
}
define_one_global_ro(hpc_account);

static inline unsigned int hpc_freq_high(void)
{
    return 1500000;
}

static inline unsigned int hpc_freq_low(void)
{
    return 1400000;
}

static inline bool hpc_timeout(void)
{
    if (g_HPCRunning >= g_HPCThreshold)
        return true;
    return false;
}

static int hpc_freq_constraint(bool high)
{
    struct cpufreq_policy *policy;
    int                    ret;

    policy = cpufreq_cpu_get(0x0);
    ret    = freq_qos_update_request(policy->max_freq_req, high ? hpc_freq_high() : hpc_freq_low());
    if (ret < 0)
    {
        pr_err("Failed to change the freq constraint!\n");
    }
    return ret;
}

static bool hpc_audit(void)
{
    struct timespec64 now;
    struct timespec64 delta;

    if (hpc_timeout())
    {
        hpc_freq_constraint(false);
        return false;
    }

    ktime_get_raw_ts64(&now);
    delta             = timespec64_sub(now, g_HPCLastTimeSpec);
    g_HPCLastTimeSpec = now;

    g_HPCRunning += delta.tv_sec * 1000 + delta.tv_nsec / 1000000;

    if (hpc_timeout())
    {
        hpc_freq_constraint(false);
        return false;
    }

    return true;
}

static void hpc_timer(struct timer_list *unused)
{
    if (hpc_audit())
        mod_timer(&g_HPCTimer, jiffies + HZ);
}

#endif

#define FAKE_SOC_TEMP (35)
int sgs_get_temp(void)
{
    struct thermal_zone_device *tzd;
    int                         soc_temp;

    tzd = thermal_zone_get_zone_by_name("soc-thermal");
    if (IS_ERR(tzd) || thermal_zone_get_temp(tzd, &soc_temp))
    {
        return FAKE_SOC_TEMP;
    }

    return (soc_temp / 1000);
}
EXPORT_SYMBOL(sgs_get_temp);

static int sgs_cpufreq_target_index(struct cpufreq_policy *policy, unsigned int index)
{
    struct cpufreq_freqs freqs;
    int                  ret;
    struct dev_pm_opp *  opp;
    unsigned long        new_freq;
    int                  opp_voltage_mv;
#ifdef CONFIG_SGS_VOLTAGE
    struct voltage_core *cpu_power;
    int                  voltage_mv;
#endif

    freqs.old = policy->cur;
    freqs.new = freq_table[index].frequency;
#ifdef CONFIG_SGS_CPU_FREQ_THROTTLER
    if (freqs.new == hpc_freq_high())
    {
        if (hpc_timeout())
            freqs.new = hpc_freq_low();

        ktime_get_raw_ts64(&g_HPCLastTimeSpec);
        mod_timer(&g_HPCTimer, jiffies + HZ);
    }
    else
    {
        struct timespec64 now;
        unsigned int      delta;

        del_timer_sync(&g_HPCTimer);

        if (freqs.old == hpc_freq_high() && (!hpc_timeout()))
        {
            ktime_get_raw_ts64(&now);
            if (timespec64_compare(&now, &g_HPCLastTimeSpec) > 0)
            {
                delta = ((s64)now.tv_sec - g_HPCLastTimeSpec.tv_sec) * 1000
                        + ((s64)now.tv_nsec - g_HPCLastTimeSpec.tv_nsec) / 1000000;
                // Only increase it, don't call hpc_audit() here to
                // avoid recursive calling of freq update API.
                g_HPCRunning += delta;
            }
        }
    }
#endif
    new_freq = freqs.new * 1000;

    rcu_read_lock();
    opp = dev_pm_opp_find_freq_ceil(cpu, &new_freq);
    if (IS_ERR(opp))
    {
        rcu_read_unlock();
        pr_err("[%s] %d not found in OPP\n", __func__, freqs.new);
        return -EINVAL;
    }

    if (ic_info.ICType == E_IC_FF)
    {
        opp_voltage_mv = (pm_opp_get_min_voltage(opp) ? pm_opp_get_min_voltage(opp) / 1000 : 0);
    }
    else
    {
        opp_voltage_mv = (dev_pm_opp_get_voltage(opp) ? dev_pm_opp_get_voltage(opp) / 1000 : 0);
    }
    rcu_read_unlock();

#ifdef CONFIG_SGS_VOLTAGE
    cpu_power = drv_voltage_get_core("cpu_power");
    if (!cpu_power)
    {
        pr_err("[%s] fail to get core 'cpu_power':%ld\n", __func__, PTR_ERR(cpu_power));
        return -EINVAL;
    }

    ret = drv_voltage_get(cpu_power, &voltage_mv);
    if (ret < 0)
    {
        pr_err("[%s] fail to get 'cpu_power' voltage:%d\n", __func__, ret);
        return voltage_mv;
    }

    if (opp_voltage_mv > voltage_mv)
    {
        drv_voltage_set(cpu_power, VOLTAGE_DEMANDER_CPUFREQ, opp_voltage_mv);
        udelay(100); // delay 100us to wait voltage stable (from low to high).
        ret = clk_set_rate(policy->clk, new_freq);
    }
    else
    {
        ret = clk_set_rate(policy->clk, new_freq);
        drv_voltage_set(cpu_power, VOLTAGE_DEMANDER_CPUFREQ, opp_voltage_mv);
    }
#else
    ret = clk_set_rate(policy->clk, new_freq);
#endif

    last_voltage_mv = opp_voltage_mv;

    if (!ret)
    {
        last_freq = new_freq;
    }

    return ret;
}

static ssize_t show_cpufreq_testout(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str       = buf;
    char *end       = buf + PAGE_SIZE;
    u16   reg_value = 0;
    u32   freq      = 0;

    // test bus enable (add for power saving)
    OUTREG8(BASE_REG_RIU_PA + (0x10221a << 1) + 1, 0x80);
    udelay(1000);

    if ((INREG8(BASE_REG_RIU_PA + (0x102216 << 1)) & BIT0) != BIT0)
    {
        OUTREG8(BASE_REG_RIU_PA + (0x102216 << 1), 0x01);
        OUTREG8(BASE_REG_RIU_PA + (0x10205E << 1) + 1, 0x0E);

        OUTREG8(BASE_REG_RIU_PA + (0x101EEE << 1), 0x04);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1) + 1, 0x40);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1), 0x43);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEC << 1), 0x01);

        CLRREG8(BASE_REG_RIU_PA + (0x101EE0 << 1), BIT0);
        SETREG8(BASE_REG_RIU_PA + (0x101EE0 << 1), BIT0);

        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x80);
        udelay(100);
    }
    reg_value = (INREG8(BASE_REG_RIU_PA + (0x101EE2 << 1)) | (INREG8(BASE_REG_RIU_PA + (0x101EE2 << 1) + 1) << 8));
    // freq = (reg_value * 4000)/83333;
    freq = reg_value * 48000;

    str += scnprintf(str, end - str, "%d\n", freq);

    // disable testout_sel
    OUTREG8(BASE_REG_RIU_PA + (0x102216 << 1), 0x00);

    // test bus disable (add for power saving)
    OUTREG8(BASE_REG_RIU_PA + (0x10221a << 1) + 1, 0x00);

    return (str - buf);
}

static ssize_t store_cpufreq_testout(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    u32 enable;
    if (sscanf(buf, "%d", &enable) <= 0)
    {
        return 0;
    }

    if (enable)
    {
        pr_info("[CPUFREQ] Freq testout ON\n");
        OUTREG8(BASE_REG_RIU_PA + (0x102216 << 1), 0x01);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEE << 1), 0x04);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1), 0x04);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1) + 1, 0x40);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEC << 1), 0x01);
        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x80);
    }
    else
    {
        pr_info("[CPUFREQ] Freq testout OFF\n");
        OUTREG8(BASE_REG_RIU_PA + (0x102216 << 1), 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEE << 1), 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1), 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1) + 1, 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEC << 1), 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x00);
    }

    return count;
}
define_one_global_rw(cpufreq_testout);

static ssize_t show_temp_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "Temp=%d\n", sgs_get_temp());

    return (str - buf);
}
define_one_global_ro(temp_out);

static ssize_t show_sidd_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", ic_info.SIDD);

    return (str - buf);
}
define_one_global_ro(sidd_out);

// #define __DEBUG_OSC__
static ssize_t show_osc_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", ic_info.OSC);

    return (str - buf);
}
#ifndef __DEBUG_OSC__
define_one_global_ro(osc_out);
#else
static ssize_t store_osc_out(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    u32 value;
    if (sscanf(buf, "%d", &value) <= 0)
        return 0;
    ic_info.OSC = value;
    return count;
}
define_one_global_rw(osc_out);
#endif

static ssize_t show_osc_threshold(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", ic_info.OSCThreshold);

    return (str - buf);
}

static ssize_t store_osc_threshold(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    u32 value;
    if (sscanf(buf, "%d", &value) <= 0)
    {
        return 0;
    }
    ic_info.OSCThreshold = value;
    return count;
}
define_one_global_rw(osc_threshold);

static ssize_t show_temp_adjust_threshold_lo(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", g_s_current_temp_thresh_lo);

    return (str - buf);
}
static ssize_t store_temp_adjust_threshold_lo(struct kobject *kobj, struct kobj_attribute *attr, const char *buf,
                                              size_t count)
{
    u32 value;
    if (sscanf(buf, "%d", &value) <= 0)
    {
        return 0;
    }
    g_s_current_temp_thresh_lo = value;
    return count;
}
define_one_global_rw(temp_adjust_threshold_lo);

static ssize_t show_temp_adjust_threshold_hi(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", g_s_current_temp_thresh_hi);

    return (str - buf);
}
static ssize_t store_temp_adjust_threshold_hi(struct kobject *kobj, struct kobj_attribute *attr, const char *buf,
                                              size_t count)
{
    u32 value;
    if (sscanf(buf, "%d", &value) <= 0)
    {
        return 0;
    }
    g_s_current_temp_thresh_hi = value;
    return count;
}
define_one_global_rw(temp_adjust_threshold_hi);

static int monitor_temp_thread_handler(void *data)
{
#ifdef CONFIG_SGS_VOLTAGE
    // int voltage_mV;
#endif
    int soc_temp;

    while (!kthread_should_stop())
    {
        msleep_interruptible(1000);
        soc_temp = sgs_get_temp();
    }

    return 0;
}

static int sgs_cpufreq_init(struct cpufreq_policy *policy)
{
    int                 ret;
    struct task_struct *thr = NULL;

    if (policy->cpu != 0)
    {
        return -EINVAL;
    }

    policy->clk = devm_clk_get(cpu, 0);
    if (IS_ERR(policy->clk))
    {
        pr_err("[%s] get cpu clk fail\n", __func__);
        return PTR_ERR(policy->clk);
    }

    ret = dev_pm_opp_init_cpufreq_table(cpu, &freq_table);
    if (ret)
    {
        pr_err("[%s] init OPP fail\n", __func__);
        return ret;
    }

    cpufreq_generic_init(policy, freq_table, 100000);

    ic_info.SIDD = INREG16(BASE_REG_OTP2_PA + REG_ID_0A);
    ic_info.OSC  = INREG16(BASE_REG_OTP2_PA + REG_ID_0B);

    pr_info("SIDD:%#x OSC:%#x\n", ic_info.SIDD, ic_info.OSC);
    pr_info("SIDDThres:%#x OSCThres:%#x\n", ic_info.SIDDThreshold, ic_info.OSCThreshold);

    if ((ic_info.OSC > ic_info.OSCThreshold) && (ic_info.SIDD > ic_info.SIDDThreshold))
    {
        ic_info.ICType = E_IC_FF;
    }
    else
    {
        ic_info.ICType = E_IC_SS;
    }

    thr = kthread_run(monitor_temp_thread_handler, NULL, "monitor_temp");
    if (!thr)
    {
        pr_err("[%s] kthread_run fail\n", __func__);
    }

    pr_info("[%s] Current clk=%lu\n", __func__, clk_get_rate(policy->clk));

    return ret;
}

static int sgs_cpufreq_exit(struct cpufreq_policy *policy)
{
    dev_pm_opp_free_cpufreq_table(cpu, &freq_table);

    return 0;
}

static struct cpufreq_driver sgs_cpufreq_driver = {
    .flags        = CPUFREQ_IS_COOLING_DEV,
    .verify       = cpufreq_generic_frequency_table_verify,
    .attr         = cpufreq_generic_attr,
    .target_index = sgs_cpufreq_target_index,
    .get          = cpufreq_generic_get,
    .init         = sgs_cpufreq_init,
    .exit         = sgs_cpufreq_exit,
    .name         = "sgs cpufreq",
};

static int sgs_cpufreq_probe(struct platform_device *pdev)
{
    int            ret;
    struct clk *   clk;
    struct clk_hw *hw_parent;

    cpu = get_cpu_device(0);
    if (dev_pm_opp_of_add_table(cpu))
    {
        pr_err("[%s] add OPP fail\n", __func__);
        return -EINVAL;
    }

    cpu_clk = devm_clk_get(cpu, 0);
    if (IS_ERR(cpu_clk))
    {
        pr_err("[%s] get cpu clk fail\n", __func__);
        return PTR_ERR(cpu_clk);
    }

    clk = of_clk_get(pdev->dev.of_node, 0);
    if (IS_ERR(clk))
    {
        ret = PTR_ERR(clk);
        return ret;
    }

    hw_parent = clk_hw_get_parent_by_index(__clk_get_hw(clk), 0); // select mux 0
    if (!hw_parent)
    {
        return -ENXIO;
    }

    ret = clk_set_parent(clk, hw_parent->clk);
    if (ret)
    {
        return ret;
    }

    ret = clk_prepare_enable(clk);
    if (ret)
    {
        return ret;
    }

    platform_set_drvdata(pdev, clk);

#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 4, 0)
    ret = cpufreq_sysfs_create_file(&cpufreq_testout.attr);
    ret |= cpufreq_sysfs_create_file(&temp_adjust_threshold_lo.attr);
    ret |= cpufreq_sysfs_create_file(&temp_adjust_threshold_hi.attr);
    ret |= cpufreq_sysfs_create_file(&temp_out.attr);
    ret |= cpufreq_sysfs_create_file(&sidd_out.attr);
    ret |= cpufreq_sysfs_create_file(&osc_out.attr);
    ret |= cpufreq_sysfs_create_file(&osc_threshold.attr);
#ifdef CONFIG_SGS_CPU_FREQ_THROTTLER
    ret |= cpufreq_sysfs_create_file(&hpc_account.attr);
#endif
#else
    ret = sysfs_create_file(cpufreq_global_kobject, &cpufreq_testout.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &temp_adjust_threshold_lo.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &temp_adjust_threshold_hi.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &temp_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &sidd_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &osc_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &osc_threshold.attr);
#ifdef CONFIG_SGS_CPU_FREQ_THROTTLER
    ret |= sysfs_create_file(cpufreq_global_kobject, &hpc_account.attr);
#endif
#endif

    if (ret)
    {
        pr_err("[%s] create file fail\n", __func__);
    }

    return cpufreq_register_driver(&sgs_cpufreq_driver);
}

static int sgs_cpufreq_remove(struct platform_device *pdev)
{
    struct clk *clk = platform_get_drvdata(pdev);

    clk_disable_unprepare(clk);

#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 4, 0)
    cpufreq_sysfs_remove_file(&cpufreq_testout.attr);
    cpufreq_sysfs_remove_file(&temp_adjust_threshold_lo.attr);
    cpufreq_sysfs_remove_file(&temp_adjust_threshold_hi.attr);
    cpufreq_sysfs_remove_file(&temp_out.attr);
    cpufreq_sysfs_remove_file(&sidd_out.attr);
    cpufreq_sysfs_remove_file(&osc_out.attr);
    cpufreq_sysfs_remove_file(&osc_threshold.attr);
#else
    sysfs_remove_file(cpufreq_global_kobject, &cpufreq_testout.attr);
    sysfs_remove_file(cpufreq_global_kobject, &temp_adjust_threshold_lo.attr);
    sysfs_remove_file(cpufreq_global_kobject, &temp_adjust_threshold_hi.attr);
    sysfs_remove_file(cpufreq_global_kobject, &temp_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &sidd_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &osc_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &osc_threshold.attr);
#endif
    return cpufreq_unregister_driver(&sgs_cpufreq_driver);
}

#ifdef CONFIG_PM_SLEEP
static int sgs_cpufreq_suspend(struct platform_device *pdev, pm_message_t state)
{
#ifdef CONFIG_SGS_CPU_FREQ_THROTTLER
    g_HPCRunning = 0;
    hpc_freq_constraint(true);
#endif
    return 0;
}

static int sgs_cpufreq_resume(struct platform_device *pdev)
{
    int cur_freq;
    int ret = 0;

    cur_freq = clk_get_rate(cpu_clk);
    if ((cur_freq != last_freq) && (last_freq != 0x0))
    {
#ifdef CONFIG_SGS_VOLTAGE
        int                  voltage_mv;
        struct voltage_core *cpu_power;

        cpu_power = drv_voltage_get_core("cpu_power");
        if (!drv_voltage_get(cpu_power, &voltage_mv) && last_voltage_mv > voltage_mv)
        {
            drv_voltage_set(cpu_power, VOLTAGE_DEMANDER_CPUFREQ, last_voltage_mv);
            udelay(100); // delay 100us to wait voltage stable (from low to high).
            ret = clk_set_rate(cpu_clk, last_freq);
        }
        else
        {
            ret = clk_set_rate(cpu_clk, last_freq);
            drv_voltage_set(cpu_power, VOLTAGE_DEMANDER_CPUFREQ, last_voltage_mv);
        }
#else
        ret = clk_set_rate(cpu_clk, last_freq);
#endif
    }
    return ret;
}
#endif /* CONFIG_PM_SLEEP */

static const struct of_device_id sgs_cpufreq_of_match_table[] = {{.compatible = "sgs,cpufreq"}, {}};
MODULE_DEVICE_TABLE(of, sgs_cpufreq_of_match_table);

static struct platform_driver sgs_cpufreq_platdrv = {
    .driver =
        {
            .name           = "sgs_cpufreq",
            .owner          = THIS_MODULE,
            .of_match_table = sgs_cpufreq_of_match_table,
        },
    .probe  = sgs_cpufreq_probe,
    .remove = sgs_cpufreq_remove,
#ifdef CONFIG_PM_SLEEP
    .suspend = sgs_cpufreq_suspend,
    .resume  = sgs_cpufreq_resume,
#endif
};

module_platform_driver(sgs_cpufreq_platdrv);
