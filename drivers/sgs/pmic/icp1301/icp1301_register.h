/*
 * icp1301_register.h - Sgs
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

#ifndef __LINUX_ICP_REGISTER_H
#define __LINUX_ICP_REGISTER_H

#define ICP1301_REG_CHIP_INFO    0x00 // Default =0XC2
#define ICP1301_REG_SYS_CFG      0x01 // Default =0X10
#define ICP1301_REG_I2C_ADDR_CFG 0x02 // Default =0X00
#define ICP1301_REG_PWR_NOR_CONA 0x03 // Default =0X0F
#define ICP1301_REG_PWR_NOR_CONB 0x04 // Default =0X0F
#define ICP1301_REG_PWR_NOR_CONC 0x05 // Default =0X0D
#define ICP1301_REG_PWR_NOR_COND 0x06 // Default =0X0F
#define ICP1301_REG_PWR_SLP_CONA 0x07 // Default =0X07
#define ICP1301_REG_PWR_SLP_CONB 0x08 // Default =0X00
#define ICP1301_REG_PWR_SLP_CONC 0x09 // Default =0X01
#define ICP1301_REG_PWR_SLP_COND 0x0A // Default =0X00
#define ICP1301_REG_PWR_DIS_CONA 0x0B // Default =0XFF
#define ICP1301_REG_PWR_DIS_CONB 0x0C // Default =0X1F
//`define    0xD
#define ICP1301_REG_PWR_STS0 0x0E // Default =0X00
#define ICP1301_REG_PWR_STS1 0x0F // Default =0X00
#define ICP1301_REG_PWR_STS2 0x10 // Default =0X00
#define ICP1301_REG_PWR_STS3 0x11 // Default =0X00
//`define    0x12
#define ICP1301_REG_BUCK1_NOR_VO 0x13 // Default =0X23
#define ICP1301_REG_BUCK2_NOR_VO 0x14 // Default =0X5A
#define ICP1301_REG_BUCK3_NOR_VO 0x15 // Default =0X6E
#define ICP1301_REG_BUCK4_NOR_VO 0x16 // Default =0X46
#define ICP1301_REG_LDO1_NOR_VO  0x17 // Default =0X46
#define ICP1301_REG_LDO2_NOR_VO  0x18 // Default =0X46
#define ICP1301_REG_LDO3_NOR_VO  0x19 // Default =0X78
#define ICP1301_REG_LDO4_NOR_VO  0x1A // Default =0X50
#define ICP1301_REG_LDO5_NOR_VO  0x1B // Default =0X50
//`define    0x1C
#define ICP1301_REG_BUCK1_SLP_VO 0x1D // Default =0X1E
#define ICP1301_REG_BUCK2_SLP_VO 0x1E // Default =0X55
#define ICP1301_REG_BUCK3_SLP_VO 0x1F // Default =0X69
#define ICP1301_REG_BUCK4_SLP_VO 0x20 // Default =0X41
#define ICP1301_REG_LDO1_SLP_VO  0x21 // Default =0X41
#define ICP1301_REG_LDO2_SLP_VO  0x22 // Default =0X41
#define ICP1301_REG_LDO3_SLP_VO  0x23 // Default =0X73
#define ICP1301_REG_LDO4_SLP_VO  0x24 // Default =0X4B
#define ICP1301_REG_LDO5_SLP_VO  0x25 // Default =0X4B
#define ICP1301_REG_ON_SEQ0      0x26 // Default =0X00
#define ICP1301_REG_ON_SEQ1      0x27 // Default =0X01
#define ICP1301_REG_ON_SEQ2      0x28 // Default =0X02
#define ICP1301_REG_ON_SEQ3      0x29 // Default =0X07
#define ICP1301_REG_ON_SEQ4      0x2A // Default =0X06
#define ICP1301_REG_ON_SEQ5      0x2B // Default =0X0A
#define ICP1301_REG_ON_SEQ6      0x2C // Default =0X09
#define ICP1301_REG_ON_SEQ7      0x2D // Default =0X0B
#define ICP1301_REG_ON_SEQ8      0x2E // Default =0X03
#define ICP1301_REG_ON_SEQ9      0x2F // Default =0X05
#define ICP1301_REG_ON_SEQ10     0x30 // Default =0X04
#define ICP1301_REG_ON_SEQ11     0x31 // Default =0X08
#define ICP1301_REG_ON_SEQ12     0x32 // Default =0X0C
#define ICP1301_REG_ON_SEQ13     0x33 // Default =0X0D
#define ICP1301_REG_ON_SEQ14     0x34 // Default =0X0E
//`define    0x35
#define ICP1301_REG_SLP_SEQ0 0x36 // Default =0XBC
#define ICP1301_REG_SLP_SEQ1 0x37 // Default =0X6A
#define ICP1301_REG_SLP_SEQ2 0x38 // Default =0X37
#define ICP1301_REG_SLP_SEQ3 0x39 // Default =0X24
#define ICP1301_REG_SLP_SEQ4 0x3A // Default =0X8A
#define ICP1301_REG_SLP_SEQ5 0x3B // Default =0X59
#define ICP1301_REG_SLP_SEQ6 0x3C // Default =0X01
//`define    0x3D
#define ICP1301_REG_OFF_SEQ0 0x3E // Default =0XBC
#define ICP1301_REG_OFF_SEQ1 0x3F // Default =0X6A
#define ICP1301_REG_OFF_SEQ2 0x40 // Default =0X37
#define ICP1301_REG_OFF_SEQ3 0x41 // Default =0X24
#define ICP1301_REG_OFF_SEQ4 0x42 // Default =0X8A
#define ICP1301_REG_OFF_SEQ5 0x43 // Default =0X59
#define ICP1301_REG_OFF_SEQ6 0x44 // Default =0X01
//`define    0x45
#define ICP1301_REG_BUCK_CFG0  0x46 // Default =0X00
#define ICP1301_REG_BUCK_CFG1  0x47 // Default =0X00
#define ICP1301_REG_BUCK_CFG2  0x48 // Default =0X00
#define ICP1301_REG_BUCK_CFG3  0x49 // Default =0X00
#define ICP1301_REG_BUCK_CFG4  0x4A // Default =0X00
#define ICP1301_REG_BUCK_CFG5  0x4B // Default =0X00
#define ICP1301_REG_BUCK_CFG6  0x4C // Default =0X00
#define ICP1301_REG_BUCK_CFG7  0x4D // Default =0X00
#define ICP1301_REG_BUCK_CFG8  0x4E // Default =0X00
#define ICP1301_REG_BUCK_CFG9  0x4F // Default =0X00
#define ICP1301_REG_BUCK_CFG10 0x50 // Default =0X00
#define ICP1301_REG_BUCK_CFG11 0x51 // Default =0X00
#define ICP1301_REG_BUCK_CFG12 0x52 // Default =0X00
#define ICP1301_REG_LDO_CFG0   0x53 // Default =0X00
#define ICP1301_REG_LDO_CFG1   0x54 // Default =0X00
//`define    0x55
#define ICP1301_REG_CHRG_CON0 0x56 // Default =0X24
#define ICP1301_REG_CHRG_CON1 0x57 // Default =0X0A
#define ICP1301_REG_SYS_CFG0  0x58 // Default =0XBE
#define ICP1301_REG_SYS_CFG1  0x59 // Default =0X37
#define ICP1301_REG_SYS_CFG2  0x5A // Default =0X40
#define ICP1301_REG_SYS_CFG3  0x5B // Default =0X00
//`define    0x5C
#define ICP1301_REG_ON_SOURCE  0x5D // Default =0X00
#define ICP1301_REG_OFF_SOURCE 0x5E // Default =0X00
#define ICP1301_REG_SYS_STS0   0x5F // Default =0X00
#define ICP1301_REG_SYS_STS1   0x60 // Default =0X00
#define ICP1301_REG_SYS_STS2   0x61 // Default =0X00
//`define    0x62
#define ICP1301_REG_PWRKEYCON     0x63 // Default =0X00
#define ICP1301_REG_GPIO_VDD_CON  0x64 // Default =0X00
#define ICP1301_REG_GPIOA_INT_CON 0x65 // Default =0X00
#define ICP1301_REG_GPIOB_INT_CON 0x66 // Default =0X00
#define ICP1301_REG_GPIO_CR0      0x67 // Default =0X02
#define ICP1301_REG_GPIO_CR1      0x68 // Default =0X02
#define ICP1301_REG_GPIO_CR2      0x69 // Default =0X02
#define ICP1301_REG_GPIO_CR3      0x6A // Default =0X02
#define ICP1301_REG_GPIO_CR4      0x6B // Default =0X02
#define ICP1301_REG_GPIO_CR5      0x6C // Default =0X40
#define ICP1301_REG_GPIO_CR6      0x6D // Default =0X00
#define ICP1301_REG_GPIO_CR7      0x6E // Default =0X02
#define ICP1301_REG_GPIO_CR8      0x6F // Default =0X02
#define ICP1301_REG_GPIO_CR9      0x70 // Default =0X02
#define ICP1301_REG_GPIO_CR10     0x71 // Default =0X02
#define ICP1301_REG_GPIO_CR11     0x72 // Default =0X40
#define ICP1301_REG_GPIO_CR12     0x73 // Default =0X40
#define ICP1301_REG_GPIO_CR13     0x74 // Default =0X40
//`define    0x75
#define ICP1301_REG_INT_MSK0 0x76 // Default =0X00
#define ICP1301_REG_INT_MSK1 0x77 // Default =0X00
#define ICP1301_REG_INT_MSK2 0x78 // Default =0X00
#define ICP1301_REG_INT_MSK3 0x79 // Default =0X00
#define ICP1301_REG_INT_MSK4 0x7A // Default =0X00
#define ICP1301_REG_INT_MSK5 0x7B // Default =0X00
#define ICP1301_REG_INT_MSK6 0x7c
//`define    0x7C
#define ICP1301_REG_INT_STS0 0x7D // Default =0X00
#define ICP1301_REG_INT_STS1 0x7E // Default =0X00
#define ICP1301_REG_INT_STS2 0x7F // Default =0X00
#define ICP1301_REG_INT_STS3 0x80 // Default =0X00
#define ICP1301_REG_INT_STS4 0x81 // Default =0X00
#define ICP1301_REG_INT_STS5 0x82 // Default =0X00
//`define    0x83
#define ICP1301_REG_SECONDS       0x84 // Default =0X23
#define ICP1301_REG_MINUTES       0x85 // Default =0X45
#define ICP1301_REG_HOURS         0x86 // Default =0X08
#define ICP1301_REG_DAYS          0x87 // Default =0X08
#define ICP1301_REG_MONTHS        0x88 // Default =0X08
#define ICP1301_REG_YEARS         0x89 // Default =0X22
#define ICP1301_REG_WEEKS         0x8A // Default =0X1
#define ICP1301_REG_ALARM_SECONDS 0x8B // Default =0X00
#define ICP1301_REG_ALARM_MINUTES 0x8C // Default =0X00
#define ICP1301_REG_ALARM_HOURS   0x8D // Default =0X00
#define ICP1301_REG_ALARM_DAYS    0x8E // Default =0X01
#define ICP1301_REG_ALARM_MONTHS  0x8F // Default =0X01
#define ICP1301_REG_ALARM_YEARS   0x90 // Default =0X00
#define ICP1301_REG_RTC_CTRL      0x91 // Default =0X00
#define ICP1301_REG_RTC_STATUS    0x92 // Default =0X82
#define ICP1301_REG_RTC_INT       0x93 // Default =0X00
#define ICP1301_REG_RTC_COMP_LSB  0x94 // Default =0X00
#define ICP1301_REG_RTC_COMP_MSB  0x95 // Default =0X00
#define ICP1301_REG_WDT_CON       0x96 // Default =0X00
#define ICP1301_REG_WDT_TIM       0x97 // Default =0X00
//`define    0x98
#define ICP1301_REG_ADC_CR0      0x99 // Default =0X07
#define ICP1301_REG_ADC_CR1      0x9A // Default =0X3F
#define ICP1301_REG_ADC_IBAT_DH  0x9B // Default =0X00
#define ICP1301_REG_ADC_IBAT_DL  0x9C // Default =0X00
#define ICP1301_REG_ADC_VBAT_DH  0x9D // Default =0X00
#define ICP1301_REG_ADC_VBAT_DL  0x9E // Default =0X00
#define ICP1301_REG_ADC_VBUS_DH  0x9F // Default =0X00
#define ICP1301_REG_ADC_VBUS_DL  0xA0 // Default =0X00
#define ICP1301_REG_ADC_PMID_DH  0xA1 // Default =0X00
#define ICP1301_REG_ADC_PMID_DL  0xA2 // Default =0X00
#define ICP1301_REG_ADC_TS_HI_DH 0xA3 // Default =0X00
#define ICP1301_REG_ADC_TS_HI_DL 0xA4 // Default =0X00
#define ICP1301_REG_ADC_TS_LO_DH 0xA5 // Default =0X00
#define ICP1301_REG_ADC_TS_LO_DL 0xA6 // Default =0X00
#define ICP1301_REG_ADC_AIN0_DH  0xA7 // Default =0X00
#define ICP1301_REG_ADC_AIN0_DL  0xA8 // Default =0X00
#define ICP1301_REG_ADC_AIN1_DH  0xA9 // Default =0X00
#define ICP1301_REG_ADC_AIN1_DL  0xAA // Default =0X00
#define ICP1301_REG_PWRON_VOL_H  0xAB // Default =0X00
#define ICP1301_REG_PWRON_VOL_L  0xAC // Default =0X00
#define ICP1301_REG_PWRON_CUR_H  0xAD // Default =0X00
#define ICP1301_REG_PWRON_CUR_L  0xAE // Default =0X00
#define ICP1301_REG_PWR_OFF_CNT  0xAF // Default =0X00
#define ICP1301_REG_BAT_HT_THR   0xB0 // Default =0X00
#define ICP1301_REG_BAT_LT_THR   0xB1 // Default =0XFF
//`define    0xB2
#define ICP1301_REG_RESV_DATA0 0xB3 // Default =0X00
#define ICP1301_REG_RESV_DATA1 0xB4 // Default =0X00
#define ICP1301_REG_RESV_DATA2 0xB5 // Default =0X00
#define ICP1301_REG_RESV_DATA3 0xB6 // Default =0X00
#define ICP1301_REG_RESV_DATA4 0xB7 // Default =0X00
#define ICP1301_REG_RESV_DATA5 0xB8 // Default =0X00
#define ICP1301_REG_RESV_DATA6 0xB9 // Default =0X00
#define ICP1301_REG_RESV_DATA7 0xBA // Default =0X00

#endif
