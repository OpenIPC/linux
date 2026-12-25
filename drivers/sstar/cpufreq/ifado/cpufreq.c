/*
 * cpufreq.c- Sigmastar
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
#include <opp.h>

#include "ms_types.h"
#include "ms_platform.h"
#include "registers.h"
#include "voltage_ctrl.h"

static struct device *                 cpu;
static struct cpufreq_frequency_table *freq_table;
typedef enum
{
    E_IC_SS, // ss
    E_IC_FF, // ff
} IC_TYPE_E;

typedef struct
{
    unsigned int SIDD;
    unsigned int SIDDThreshold_QFN128;
    unsigned int SIDDThreshold_QFN88;

    unsigned int OSC;
    unsigned int OSCThreshold_QFN128;
    unsigned int OSCThreshold_QFN88;
    unsigned int ICType;
} SS_IC_INFO;

SS_IC_INFO icInfo = {0, 90, 88, 0, 331, 333, E_IC_SS};

int ms_get_temp(void)
{
    int vbe_code_ft;
    int vbe_code;

    CLRREG16(BASE_REG_PMSAR_PA + REG_ID_19, BIT6); // ch7 reference voltage select to 2.0V
    CLRREG16(BASE_REG_PMSAR_PA + REG_ID_10, BIT0); // reg_pm_dmy
    SETREG16(BASE_REG_PMSLEEP_PA + REG_ID_64, BIT10);
    SETREG16(BASE_REG_PMSLEEP_PA + REG_ID_2F, BIT2);
    OUTREG16(BASE_REG_PMSAR_PA + REG_ID_00, 0xA20);
    SETREG16(BASE_REG_PMSAR_PA + REG_ID_00, BIT14);
    vbe_code    = INREG16(BASE_REG_PMSAR_PA + REG_ID_46);
    vbe_code_ft = INREGMSK16(BASE_REG_OTP3_PA + REG_ID_40, 0x7FE0) >> 5;

    if (vbe_code_ft == 0) // if no trim info
        vbe_code_ft = 396;

    // calculate temperature
    return (1340 * (vbe_code_ft - vbe_code) + 26000) / 1000;
}
EXPORT_SYMBOL(ms_get_temp);

static void ms_cpufreq_update_ic_type(void)
{
    unsigned int OSCThreshold;
    unsigned int SIDDThreshold;
    u16          board_id;

    board_id = INREG16(BASE_REG_CHIPTOP_PA + REG_ID_48) & 0x30;

    switch (board_id)
    {
        case 0x20: // QFN128
            OSCThreshold  = icInfo.OSCThreshold_QFN128;
            SIDDThreshold = icInfo.SIDDThreshold_QFN128;
            break;
        case 0x10: // QFN88
            OSCThreshold  = icInfo.OSCThreshold_QFN128;
            SIDDThreshold = icInfo.SIDDThreshold_QFN128;
            break;
        default: // QFN68
            icInfo.ICType = E_IC_SS;
            return;
    }

    if ((icInfo.OSC > OSCThreshold) && (icInfo.SIDD > SIDDThreshold))
    {
        icInfo.ICType = E_IC_FF;
    }
    else
    {
        icInfo.ICType = E_IC_SS;
    }
}

static unsigned long pm_opp_get_min_voltage(struct dev_pm_opp *opp)
{
    if (IS_ERR_OR_NULL(opp))
    {
        pr_err("%s: Invalid parameters\n", __func__);
        return 0;
    }

    return opp->supplies[0].u_volt_min;
}

static int sstar_cpufreq_target_index(struct cpufreq_policy *policy, unsigned int index)
{
    struct cpufreq_freqs freqs;
    int                  ret;
    struct dev_pm_opp *  opp;
    unsigned long        new_freq;
    u32                  opp_voltage_mV;
#if defined(CONFIG_SSTAR_VOLTAGE_CTRL) || defined(CONFIG_SSTAR_VOLTAGE_IDAC_CTRL)
    u32 voltage_mV;
#endif

    freqs.old = policy->cur;
    freqs.new = freq_table[index].frequency;
    new_freq  = freqs.new * 1000;

    opp = dev_pm_opp_find_freq_ceil(cpu, &new_freq);
    if (IS_ERR(opp))
    {
        pr_err("[%s] %d not found in OPP\n", __func__, freqs.new);
        return -EINVAL;
    }

    if (icInfo.ICType == E_IC_FF)
        opp_voltage_mV = (pm_opp_get_min_voltage(opp) ? pm_opp_get_min_voltage(opp) / 1000 : 0);
    else
        opp_voltage_mV = (dev_pm_opp_get_voltage(opp) ? dev_pm_opp_get_voltage(opp) / 1000 : 0);

#if defined(CONFIG_SSTAR_VOLTAGE_CTRL) || defined(CONFIG_SSTAR_VOLTAGE_IDAC_CTRL)
    if (!get_core_voltage("core_power", &voltage_mV) && opp_voltage_mV > voltage_mV)
    {
        set_core_voltage("cpu_power", VOLTAGE_DEMANDER_CPUFREQ, opp_voltage_mV);
        udelay(100); // delay 100us to wait voltage stable (from low to high).
        ret = clk_set_rate(policy->clk, new_freq);
    }
    else
    {
        ret = clk_set_rate(policy->clk, new_freq);
        set_core_voltage("core_power", VOLTAGE_DEMANDER_CPUFREQ, opp_voltage_mV);
    }
#else
    ret = clk_set_rate(policy->clk, new_freq);
#endif

    return ret;
}

static ssize_t show_cpufreq_testout(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str       = buf;
    char *end       = buf + PAGE_SIZE;
    u16   reg_value = 0;
    u32   freq      = 0;

    if ((INREG8(BASE_REG_RIU_PA + (0x102216 << 1)) & BIT0) != BIT0)
    {
        OUTREG8(BASE_REG_RIU_PA + (0x102216 << 1), 0x01);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEE << 1), 0x04);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1), 0x04);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEA << 1) + 1, 0x40);
        OUTREG8(BASE_REG_RIU_PA + (0x101EEC << 1), 0x01);
        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x00);
        OUTREG8(BASE_REG_RIU_PA + (0x101EE0 << 1) + 1, 0x80);
        udelay(1000);
    }
    reg_value = (INREG8(BASE_REG_RIU_PA + (0x101EE2 << 1)) | (INREG8(BASE_REG_RIU_PA + (0x101EE2 << 1) + 1) << 8));
    // freq = (reg_value * 4000)/83333;
    freq = reg_value * 48000;

    str += scnprintf(str, end - str, "%d\n", freq);

    return (str - buf);
}

define_one_global_ro(cpufreq_testout);

static ssize_t show_temp_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str  = buf;
    char *end  = buf + PAGE_SIZE;
    int   temp = ms_get_temp();

    str += scnprintf(str, end - str, "Temp=%d\n", temp);

    return (str - buf);
}
define_one_global_ro(temp_out);

static ssize_t show_ic_type_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%s\n", icInfo.ICType ? "FF" : "SS");

    return (str - buf);
}
define_one_global_ro(ic_type_out);

// #define __DEBUG_SIDD__
#ifndef __DEBUG_SIDD__
static ssize_t show_sidd_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", icInfo.SIDD);

    return (str - buf);
}
define_one_global_ro(sidd_out);
#else

static ssize_t show_sidd_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", icInfo.SIDD);

    return (str - buf);
}

static ssize_t store_sidd_out(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    u32 value;
    if (sscanf(buf, "%d", &value) <= 0)
        return 0;
    icInfo.SIDD = value;
    ms_cpufreq_update_ic_type();
    return count;
}
define_one_global_rw(sidd_out);
#endif

// #define __DEBUG_OSC__
#ifndef __DEBUG_OSC__
static ssize_t show_osc_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", icInfo.OSC);

    return (str - buf);
}
define_one_global_ro(osc_out);

#else

static ssize_t show_osc_out(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "%d\n", icInfo.OSC);

    return (str - buf);
}

static ssize_t store_osc_out(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    u32 value;
    if (sscanf(buf, "%d", &value) <= 0)
        return 0;
    icInfo.OSC = value;
    ms_cpufreq_update_ic_type();
    return count;
}

define_one_global_rw(osc_out);
#endif

static ssize_t show_osc_threshold(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "QFN128:%d\nQFN88:%d\n", icInfo.OSCThreshold_QFN128, icInfo.OSCThreshold_QFN88);

    return (str - buf);
}

define_one_global_ro(osc_threshold);

static ssize_t show_sidd_threshold(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    char *str = buf;
    char *end = buf + PAGE_SIZE;

    str += scnprintf(str, end - str, "QFN128:%d\nQFN88:%d\n", icInfo.SIDDThreshold_QFN128, icInfo.SIDDThreshold_QFN88);

    return (str - buf);
}

define_one_global_ro(sidd_threshold);

static int sstar_cpufreq_init(struct cpufreq_policy *policy)
{
    int ret;

    if (policy->cpu != 0)
        return -EINVAL;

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

    icInfo.SIDD = INREG16(BASE_REG_OTP2_PA + REG_ID_0A);
    icInfo.OSC  = INREG16(BASE_REG_OTP2_PA + REG_ID_0B);
    ms_cpufreq_update_ic_type();

    ms_get_temp(); // We will update temperature after 1sec. Drop first value due to one adc need cost 8ch*8.9usec.

    pr_info("[%s] Current clk=%lu\n", __func__, clk_get_rate(policy->clk));

    return ret;
}

static int sstar_cpufreq_exit(struct cpufreq_policy *policy)
{
    dev_pm_opp_free_cpufreq_table(cpu, &freq_table);

    return 0;
}

static struct cpufreq_driver sstar_cpufreq_driver = {
    .verify       = cpufreq_generic_frequency_table_verify,
    .attr         = cpufreq_generic_attr,
    .target_index = sstar_cpufreq_target_index,
    .get          = cpufreq_generic_get,
    .init         = sstar_cpufreq_init,
    .exit         = sstar_cpufreq_exit,
    .name         = "Sstar cpufreq",
};

static int sstar_cpufreq_probe(struct platform_device *pdev)
{
    int ret;

    cpu = get_cpu_device(0);
    if (dev_pm_opp_of_add_table(cpu))
    {
        pr_err("[%s] add OPP fail\n", __func__);
        return -EINVAL;
    }

#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 4, 0)
    ret = cpufreq_sysfs_create_file(&cpufreq_testout.attr);
    ret |= cpufreq_sysfs_create_file(&temp_out.attr);
    ret |= cpufreq_sysfs_create_file(&sidd_out.attr);
    ret |= cpufreq_sysfs_create_file(&sidd_threshold.attr);
    ret |= cpufreq_sysfs_create_file(&osc_out.attr);
    ret |= cpufreq_sysfs_create_file(&osc_threshold.attr);
#else
    ret = sysfs_create_file(cpufreq_global_kobject, &cpufreq_testout.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &temp_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &ic_type_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &sidd_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &sidd_threshold.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &osc_out.attr);
    ret |= sysfs_create_file(cpufreq_global_kobject, &osc_threshold.attr);
#endif

    if (ret)
    {
        pr_err("[%s] create file fail\n", __func__);
    }

    return cpufreq_register_driver(&sstar_cpufreq_driver);
}

static int sstar_cpufreq_remove(struct platform_device *pdev)
{
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 4, 0)
    cpufreq_sysfs_remove_file(&cpufreq_testout.attr);
    cpufreq_sysfs_remove_file(&temp_out.attr);
    cpufreq_sysfs_remove_file(&sidd_out.attr);
    cpufreq_sysfs_remove_file(&sidd_threshold.attr);
    cpufreq_sysfs_remove_file(&osc_out.attr);
    cpufreq_sysfs_remove_file(&osc_threshold.attr);
#else
    sysfs_remove_file(cpufreq_global_kobject, &cpufreq_testout.attr);
    sysfs_remove_file(cpufreq_global_kobject, &temp_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &ic_type_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &sidd_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &sidd_threshold.attr);
    sysfs_remove_file(cpufreq_global_kobject, &osc_out.attr);
    sysfs_remove_file(cpufreq_global_kobject, &osc_threshold.attr);
#endif
    return cpufreq_unregister_driver(&sstar_cpufreq_driver);
}

static const struct of_device_id sstar_cpufreq_of_match_table[] = {{.compatible = "sstar,infinity-cpufreq"}, {}};
MODULE_DEVICE_TABLE(of, sstar_cpufreq_of_match_table);

static struct platform_driver sstar_cpufreq_platdrv = {
    .driver =
        {
            .name           = "sstar_cpufreq",
            .owner          = THIS_MODULE,
            .of_match_table = sstar_cpufreq_of_match_table,
        },
    .probe  = sstar_cpufreq_probe,
    .remove = sstar_cpufreq_remove,
};

module_platform_driver(sstar_cpufreq_platdrv);
