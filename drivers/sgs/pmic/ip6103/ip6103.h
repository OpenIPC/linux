/*
 * ip6103.h - Sgs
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

/******************************************************************************/
/*                            Registers_Address_Definition                    */
/******************************************************************************/

#define IP6103_I2C_ADDR (0x30)

/*!< Control */
#define IP6103_WAKE_FLAG    (0x00)
#define IP6103_WAKE_CTL     (0x01)
#define IP6103_STATUS_CTL   (0x02)
#define IP6103_PROTECT_CTL0 (0x03)
#define IP6103_PROTECT_CTL1 (0x04)
#define IP6103_POWER_FLAG0  (0x05)
#define IP6103_POWER_FLAG1  (0x06)
#define IP6103_SL_PWR_CTL0  (0x07)
#define IP6103_SL_PWR_CTL1  (0x08)

/*!< DCDC */
#define IP6103_DCDC_CTL (0x20)
#define IP6103_DC0_VSEL (0x21)
#define IP6103_DC0_CTL1 (0x22)
#define IP6103_DC0_CTL2 (0x23)
#define IP6103_DC0_CTL3 (0x24)
#define IP6103_DC0_CTL4 (0x25)
#define IP6103_DC0_CTL5 (0x26)
#define IP6103_DC0_CTL6 (0x27)
#define IP6103_DC1_VSEL (0x28)
#define IP6103_DC1_CTL1 (0x29)
#define IP6103_DC1_CTL2 (0x2A)
#define IP6103_DC1_CTL3 (0x2B)
#define IP6103_DC1_CTL4 (0x2C)
#define IP6103_DC1_CTL5 (0x2D)
#define IP6103_DC1_CTL6 (0x2E)
#define IP6103_DC2_VSEL (0x2F)
#define IP6103_DC2_CTL1 (0x30)
#define IP6103_DC2_CTL2 (0x31)
#define IP6103_DC2_CTL3 (0x32)
#define IP6103_DC2_CTL4 (0x33)
#define IP6103_DC2_CTL5 (0x34)
#define IP6103_DC2_CTL6 (0x35)
#define IP6103_DC3_VSEL (0x36)
#define IP6103_DC3_CTL1 (0x37)
#define IP6103_DC3_CTL2 (0x38)
#define IP6103_DC3_CTL3 (0x39)
#define IP6103_DC3_CTL4 (0x3A)
#define IP6103_DC3_CTL5 (0x3B)
#define IP6103_DC3_CTL6 (0x3C)

/*!< LDO */
#define IP6103_SW_EN     (0x40)
#define IP6103_LDO_EN    (0x41)
#define IP6103_LDO0_VSEL (0x42)
#define IP6103_LDO0_CTL1 (0x43)
#define IP6103_LDO1_VSEL (0x44)
#define IP6103_LDO1_CTL1 (0x45)
#define IP6103_LDO2_VSEL (0x46)
#define IP6103_LDO2_CTL1 (0x47)
#define IP6103_LDO4_VSEL (0x4A)
#define IP6103_LDO4_CTL1 (0x4B)
#define IP6103_LDO5_VSEL (0x4C)
#define IP6103_LDO5_CTL1 (0x4D)
#define IP6103_LDO6_VSEL (0x4E)
#define IP6103_LDO6_CTL1 (0x4F)
#define IP6103_SVCC_CTL  (0x51)

/*!< INT */
#define IP6103_INTS_CTL0  (0x60)
#define IP6103_INTS_CTL1  (0x61)
#define IP6103_INTS_FLAG0 (0x62)
#define IP6103_INTS_FLAG1 (0x63)

/*!< RTC */
#define IP6103_RTC_CTL      (0x70)
#define IP6103_RTC_SEC_ALM  (0x71)
#define IP6103_RTC_MIN_ALM  (0x72)
#define IP6103_RTC_HOUR_ALM (0x73)
#define IP6103_RTC_DATE_ALM (0x74)
#define IP6103_RTC_MON_ALM  (0x75)
#define IP6103_RTC_YEAR_ALM (0x76)
#define IP6103_RTC_SEC      (0x77)
#define IP6103_RTC_MIN      (0x78)
#define IP6103_RTC_HOUR     (0x79)
#define IP6103_RTC_DATE     (0x7A)
#define IP6103_RTC_MON      (0x7B)
#define IP6103_RTC_YEAR     (0x7C)

/*!< MFP */
#define IP6103_MFP_CTL0 (0x80)
#define IP6103_MFP_CTL1 (0x81)
#define IP6103_MFP_CTL2 (0x82)
#define IP6103_MFP_CTL3 (0x83)
#define IP6103_MFP_CTL4 (0x84)
#define IP6103_MFP_CTL5 (0x85)
#define IP6103_MFP_CTL6 (0x86)

enum regulator_id
{
    IP6103_ID_ddc0,      // vcore
    IP6103_ID_cpu_power, // vcpu
    IP6103_ID_ddc2,
    IP6103_ID_ddc3,
    IP6103_ID_ldo0,
    IP6103_ID_ldo1,
    IP6103_ID_ldo2,
    IP6103_ID_ldo4,
    IP6103_ID_ldo5,
    IP6103_ID_ldo6, // camera
};

#endif
