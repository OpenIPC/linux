/*
 * pmsleep-irqs.h - Sgs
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

#ifndef _PMSLEEP_IRQS_H_
#define _PMSLEEP_IRQS_H_

/* Not used in dtsi. If need to get the interrupt number for request_irq(),
 * please use gpio_to_irq() to obtain irq number.
 * Or use the formula listed below to calculate the number manually:
 * GIC_SGI_NR + GIC_PPI_NR + GIC_SPI_ARM_INTERNAL_NR + GIC_SPI_SS_IRQ_NR + GIC_SPI_SS_FIQ_NR + X = 224 + X
 */
#define PMSLEEP_FIQ_START               0
#define INT_PMSLEEP_FIQ_DUMMY_0         (PMSLEEP_FIQ_START + 0)
#define INT_PMSLEEP_FIQ_DUMMY_1         (PMSLEEP_FIQ_START + 1)
#define INT_PMSLEEP_FIQ_WDT             (PMSLEEP_FIQ_START + 2)
#define INT_PMSLEEP_FIQ_WDT1            (PMSLEEP_FIQ_START + 3)
#define INT_PMSLEEP_FIQ_IR_RC           (PMSLEEP_FIQ_START + 4)
#define INT_PMSLEEP_FIQ_CPU0TO2         (PMSLEEP_FIQ_START + 5)
#define INT_PMSLEEP_FIQ_PM_XIU_TIMEOUT  (PMSLEEP_FIQ_START + 6)
#define INT_PMSLEEP_FIQ_SAR_GPIO_3      (PMSLEEP_FIQ_START + 7)
#define INT_PMSLEEP_FIQ_SAR_GPIO_2      (PMSLEEP_FIQ_START + 8)
#define INT_PMSLEEP_FIQ_SAR_GPIO_1      (PMSLEEP_FIQ_START + 9)
#define INT_PMSLEEP_FIQ_SAR_GPIO_0      (PMSLEEP_FIQ_START + 10)
#define INT_PMSLEEP_FIQ_IR              (PMSLEEP_FIQ_START + 11)
#define INT_PMSLEEP_FIQ_POWER_NO_GOOD_0 (PMSLEEP_FIQ_START + 12)
#define INT_PMSLEEP_FIQ_DUMMY_13        (PMSLEEP_FIQ_START + 13)
#define INT_PMSLEEP_FIQ_DUMMY_14        (PMSLEEP_FIQ_START + 14)
#define INT_PMSLEEP_FIQ_DUMMY_15        (PMSLEEP_FIQ_START + 15)
#define INT_PMSLEEP_FIQ_DUMMY_16        (PMSLEEP_FIQ_START + 16)
#define INT_PMSLEEP_FIQ_DUMMY_17        (PMSLEEP_FIQ_START + 17)
#define INT_PMSLEEP_FIQ_DUMMY_18        (PMSLEEP_FIQ_START + 18)
#define INT_PMSLEEP_FIQ_DUMMY_19        (PMSLEEP_FIQ_START + 19)
#define INT_PMSLEEP_FIQ_DUMMY_20        (PMSLEEP_FIQ_START + 20)
#define INT_PMSLEEP_FIQ_DUMMY_21        (PMSLEEP_FIQ_START + 21)
#define INT_PMSLEEP_FIQ_SAR_GPIO_4      (PMSLEEP_FIQ_START + 22)
#define INT_PMSLEEP_FIQ_HST1TO0         (PMSLEEP_FIQ_START + 23)
#define INT_PMSLEEP_FIQ_DUMMY_24        (PMSLEEP_FIQ_START + 24)
#define INT_PMSLEEP_FIQ_ISO_FAIL        (PMSLEEP_FIQ_START + 25)
#define INT_PMSLEEP_FIQ_ADC             (PMSLEEP_FIQ_START + 26)
#define INT_PMSLEEP_FIQ_DUMMY_27        (PMSLEEP_FIQ_START + 27)
#define INT_PMSLEEP_FIQ_DUMMY_28        (PMSLEEP_FIQ_START + 28)
#define INT_PMSLEEP_FIQ_DUMMY_29        (PMSLEEP_FIQ_START + 29)
#define INT_PMSLEEP_FIQ_DUMMY_30        (PMSLEEP_FIQ_START + 30)
#define INT_PMSLEEP_FIQ_DUMMY_31        (PMSLEEP_FIQ_START + 31)
#define INT_PMSLEEP_FIQ_DUMMY_32        (PMSLEEP_FIQ_START + 32)
#define INT_PMSLEEP_FIQ_DUMMY_33        (PMSLEEP_FIQ_START + 33)
#define INT_PMSLEEP_FIQ_DUMMY_34        (PMSLEEP_FIQ_START + 34)
#define INT_PMSLEEP_FIQ_DUMMY_35        (PMSLEEP_FIQ_START + 35)
#define INT_PMSLEEP_FIQ_DUMMY_36        (PMSLEEP_FIQ_START + 36)
#define INT_PMSLEEP_FIQ_DUMMY_37        (PMSLEEP_FIQ_START + 37)
#define INT_PMSLEEP_FIQ_DUMMY_38        (PMSLEEP_FIQ_START + 38)
#define INT_PMSLEEP_FIQ_DUMMY_39        (PMSLEEP_FIQ_START + 39)
#define INT_PMSLEEP_FIQ_DUMMY_40        (PMSLEEP_FIQ_START + 40)
#define INT_PMSLEEP_FIQ_DUMMY_41        (PMSLEEP_FIQ_START + 41)
#define INT_PMSLEEP_FIQ_DUMMY_42        (PMSLEEP_FIQ_START + 42)
#define INT_PMSLEEP_FIQ_DUMMY_43        (PMSLEEP_FIQ_START + 43)
#define INT_PMSLEEP_FIQ_DUMMY_44        (PMSLEEP_FIQ_START + 44)
#define INT_PMSLEEP_FIQ_DUMMY_45        (PMSLEEP_FIQ_START + 45)
#define INT_PMSLEEP_FIQ_DUMMY_46        (PMSLEEP_FIQ_START + 46)
#define INT_PMSLEEP_FIQ_DUMMY_47        (PMSLEEP_FIQ_START + 47)
#define PMSLEEP_FIQ_END                 (PMSLEEP_FIQ_START + 48)
#define PMSLEEP_FIQ_NR                  (PMSLEEP_FIQ_END - PMSLEEP_FIQ_START)

#define PMSLEEP_IRQ_START                               PMSLEEP_FIQ_END
#define INT_PMSLEEP_IRQ_IRQ2HST0                        (PMSLEEP_IRQ_START + 0)
#define INT_PMSLEEP_IRQ_FIQ_OUT_PM                      (PMSLEEP_IRQ_START + 1)
#define INT_PMSLEEP_IRQ_PM_SLEEP                        (PMSLEEP_IRQ_START + 2)
#define INT_PMSLEEP_IRQ_FIQ2HST0                        (PMSLEEP_IRQ_START + 3)
#define INT_PMSLEEP_IRQ_RTC_PWRGD                       (PMSLEEP_IRQ_START + 4)
#define INT_PMSLEEP_IRQ_PM_UART                         (PMSLEEP_IRQ_START + 5)
#define INT_PMSLEEP_IRQ_SAR_1                           (PMSLEEP_IRQ_START + 6)
#define INT_PMSLEEP_IRQ_RTC_0                           (PMSLEEP_IRQ_START + 7)
#define INT_PMSLEEP_IRQ_FALG_POC                        (PMSLEEP_IRQ_START + 8)
#define INT_PMSLEEP_IRQ_RISCV2CPU                       (PMSLEEP_IRQ_START + 9)
#define INT_PMSLEEP_IRQ_TIMER_OR                        (PMSLEEP_IRQ_START + 10)
#define INT_PMSLEEP_IRQ_MIIC_0                          (PMSLEEP_IRQ_START + 11)
#define INT_PMSLEEP_IRQ_RTC_GEN_ISO_FAIL                (PMSLEEP_IRQ_START + 12)
#define INT_PMSLEEP_IRQ_UART2MCU                        (PMSLEEP_IRQ_START + 13)
#define INT_PMSLEEP_IRQ_DUMMY_14                        (PMSLEEP_IRQ_START + 14)
#define INT_PMSLEEP_IRQ_PM_ARB                          (PMSLEEP_IRQ_START + 15)
#define INT_PMSLEEP_IRQ_DUMMY_16                        (PMSLEEP_IRQ_START + 16)
#define INT_PMSLEEP_IRQ_CHIP_TOP_POWERGOOD_DEGLITCH_MUX (PMSLEEP_IRQ_START + 17)
#define INT_PMSLEEP_IRQ_DUMMY_18                        (PMSLEEP_IRQ_START + 18)
#define INT_PMSLEEP_IRQ_SAR_KP                          (PMSLEEP_IRQ_START + 19)
#define INT_PMSLEEP_IRQ_SAR_GPIO_WK                     (PMSLEEP_IRQ_START + 20)
#define INT_PMSLEEP_IRQ_PM_ERROR_RESP                   (PMSLEEP_IRQ_START + 21)
#define INT_PMSLEEP_IRQ_DUMMY_22                        (PMSLEEP_IRQ_START + 22)
#define INT_PMSLEEP_IRQ_UART12MCU                       (PMSLEEP_IRQ_START + 23)
#define INT_PMSLEEP_IRQ_UART1_MERGE                     (PMSLEEP_IRQ_START + 24)
#define INT_PMSLEEP_IRQ_DUMMY_25                        (PMSLEEP_IRQ_START + 25)
#define INT_PMSLEEP_IRQ_DUMMY_26                        (PMSLEEP_IRQ_START + 26)
#define INT_PMSLEEP_IRQ_SEC                             (PMSLEEP_IRQ_START + 27)
#define INT_PMSLEEP_IRQ_NSEC                            (PMSLEEP_IRQ_START + 28)
#define INT_PMSLEEP_IRQ_IMI_TOP                         (PMSLEEP_IRQ_START + 29)
#define INT_PMSLEEP_IRQ_DUMMY_30                        (PMSLEEP_IRQ_START + 30)
#define INT_PMSLEEP_IRQ_DUMMY_31                        (PMSLEEP_IRQ_START + 31)
#define INT_PMSLEEP_IRQ_DUMMY_32                        (PMSLEEP_IRQ_START + 32)
#define INT_PMSLEEP_IRQ_DUMMY_33                        (PMSLEEP_IRQ_START + 33)
#define INT_PMSLEEP_IRQ_DUMMY_34                        (PMSLEEP_IRQ_START + 34)
#define INT_PMSLEEP_IRQ_DUMMY_35                        (PMSLEEP_IRQ_START + 35)
#define INT_PMSLEEP_IRQ_DUMMY_36                        (PMSLEEP_IRQ_START + 36)
#define INT_PMSLEEP_IRQ_DUMMY_37                        (PMSLEEP_IRQ_START + 37)
#define INT_PMSLEEP_IRQ_DUMMY_38                        (PMSLEEP_IRQ_START + 38)
#define INT_PMSLEEP_IRQ_DUMMY_39                        (PMSLEEP_IRQ_START + 39)
#define INT_PMSLEEP_IRQ_DUMMY_40                        (PMSLEEP_IRQ_START + 40)
#define INT_PMSLEEP_IRQ_DUMMY_41                        (PMSLEEP_IRQ_START + 41)
#define INT_PMSLEEP_IRQ_DUMMY_42                        (PMSLEEP_IRQ_START + 42)
#define INT_PMSLEEP_IRQ_DUMMY_43                        (PMSLEEP_IRQ_START + 43)
#define INT_PMSLEEP_IRQ_DUMMY_44                        (PMSLEEP_IRQ_START + 44)
#define INT_PMSLEEP_IRQ_DUMMY_45                        (PMSLEEP_IRQ_START + 45)
#define INT_PMSLEEP_IRQ_DUMMY_46                        (PMSLEEP_IRQ_START + 46)
#define INT_PMSLEEP_IRQ_DUMMY_47                        (PMSLEEP_IRQ_START + 47)
#define PMSLEEP_IRQ_END                                 (PMSLEEP_IRQ_START + 48)
#define PMSLEEP_IRQ_NR                                  (PMSLEEP_IRQ_END - PMSLEEP_IRQ_START)

#endif /* _PMSLEEP_IRQS_H_ */
