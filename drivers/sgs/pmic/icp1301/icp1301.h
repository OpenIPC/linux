/*
 * icp1301.h - Sgs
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

#ifndef __LINUX_ICP_CORE_H
#define __LINUX_ICP_CORE_H

#include "icp1301_register.h"

#define icp_err(fmt, args...)  printk(KERN_ERR fmt, ##args)
#define icp_info(fmt, args...) printk(KERN_INFO fmt, ##args)

/*ADC trim*/
#define ICP_1301_VBAT_TRIM_0   0xF0
#define ICP_1301_VBAT_TRIM_1   0xF1
#define ICP_1301_VBAT_TRIM_2   0xF2
#define ICP_1301_IBAT_TRIM_0   0xF3
#define ICP_1301_IBAT_TRIM_1   0xF4
#define ICP_1301_IBAT_TRIM_2   0xF5
#define ICP_1301_NTC_TRIM_10K  0xF6
#define ICP_1301_NTC_TRIM_100K 0xF7
#define ICP_1301_CUR_ZERO_30   0xF8
#define ICP_1301_CUR_ZERO_42   0xF9

#define ICP1301_MAX_REGISTER 0xF9

/*GPIO CR0~13*/
#define ICP1301_GPIO_GP 0x01
#define ICP1301_GPIO_PD 0x02
#define ICP1301_GPIO_PU 0x04
#define ICP1301_GPIO_OD 0x08
#define ICP1301_GPIO_IE 0x10
#define ICP1301_GPIO_OE 0x20
#define ICP1301_GPIO_AF 0x40

struct icp_dev
{
    struct device *         dev;
    struct i2c_client *     i2c_client;
    struct platform_device *pdev;
    struct mutex            lock;
    struct regmap *         regmap;
    int (*write_regs)(unsigned int, unsigned short, unsigned int *);
    int (*read_regs)(unsigned int, unsigned short, unsigned int *);
    unsigned int (*get_adc)(unsigned int);
    unsigned int charge_param[5];
    unsigned int gpio_af[14];

    // adc calibration
    int vk;
    int vb;
    int ck;
    int cb;
};

enum
{
    ICP1301_ADC_IBAT,
    ICP1301_ADC_VBAT,
    ICP1301_ADC_VBUS,
    ICP1301_ADC_PMID,
    ICP1301_ADC_TSHI,
    ICP1301_ADC_TSLO,
    ICP1301_ADC_AIN0,
    ICP1301_ADC_AIN1,
    ICP1301_ADC_MAX,
};

#endif
