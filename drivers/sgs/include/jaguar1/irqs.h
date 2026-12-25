/*
 * irqs.h- Sgs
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
/*------------------------------------------------------------------------------

------------------------------------------------------------------------------*/

#ifndef __IRQS_H
#define __IRQS_H

#include "gpi-irqs.h"
//#include "pmsleep-irqs.h"

/* [GIC irqchip]
        ID   0 -  15 : SGI
        ID  16 -  31 : PPI
        ID  32 -  63 : SPI:ARM_INTERNAL
        ID  64 - 127 : SPI:MS_IRQ (GIC_HWIRQ_MS_START)
        ID 128 - 159 : SPI:MS_FIQ
   [PMSLEEP irqchip]
        ID   0 -  31 : MS_PM_IRQ    */

#define GIC_SGI_NR              16
#define GIC_PPI_NR              16
#define GIC_SPI_ARM_INTERNAL_NR 32
#define GIC_HWIRQ_MS_START      (GIC_SGI_NR + GIC_PPI_NR + GIC_SPI_ARM_INTERNAL_NR)

#define INTR_CTLR0_0_IRQ_NR 64
/*  The folloing list are used in dtsi and get number by of_irq,
if need to get the interrupt number for request_irq(), manual calculate the number is
GIC_SGI_NR+GIC_PPI_NR+X=32+X        */

// NOTE(Spade): We count from GIC_SPI_ARM_INTERNAL because interrupt delcaration in dts is from SPI 0
/* MS_NON_PM_IRQ 32-127 */
#define GIC_SPI_MS_IRQ_START          GIC_SPI_ARM_INTERNAL_NR
#define INT_IRQ_RESERVED_00           (GIC_SPI_MS_IRQ_START + 0)
#define INT_IRQ_PM_SLEEP              (GIC_SPI_MS_IRQ_START + 1)
#define INT_IRQ_SAR_ADC               (GIC_SPI_MS_IRQ_START + 2)
#define INT_IRQ_RTC0                  (GIC_SPI_MS_IRQ_START + 3)
#define INT_IRQ_MIU                   (GIC_SPI_MS_IRQ_START + 4)
#define INT_IRQ_FLAG_POC              (GIC_SPI_MS_IRQ_START + 5)
#define INT_IRQ_RTC_ISO_FAIL_TIMEOUT  (GIC_SPI_MS_IRQ_START + 6)
#define INT_IRQ_PWRGD_DBG             (GIC_SPI_MS_IRQ_START + 7) // rtc0
#define INT_IRQ_SAR_ADC_WAKEUP        (GIC_SPI_MS_IRQ_START + 8)
#define INT_IRQ_SAR_GPIO_ALL          (GIC_SPI_MS_IRQ_START + 9)
#define INT_IRQ_PM_RIU_BRIDGE_ERR     (GIC_SPI_MS_IRQ_START + 10)
#define INT_IRQ_RESERVED_11           (GIC_SPI_MS_IRQ_START + 11)
#define INT_IRQ_IMI_TOP               (GIC_SPI_MS_IRQ_START + 12)
#define INT_IRQ_ROT                   (GIC_SPI_MS_IRQ_START + 13)
#define INT_IRQ_MMU                   (GIC_SPI_MS_IRQ_START + 14)
#define INT_IRQ_OTP                   (GIC_SPI_MS_IRQ_START + 15)
#define INT_IRQ_IRQ_FRM_PM            (GIC_SPI_MS_IRQ_START + 16)
#define INT_IRQ_CMDQ                  (GIC_SPI_MS_IRQ_START + 17)
#define INT_IRQ_SD                    (GIC_SPI_MS_IRQ_START + 18)
#define INT_IRQ_SDIO                  (GIC_SPI_MS_IRQ_START + 19)
#define INT_IRQ_SC_TOP_0              (GIC_SPI_MS_IRQ_START + 20)
#define INT_IRQ_REG_WAKEUP_XTAL       (GIC_SPI_MS_IRQ_START + 21)
#define INT_IRQ_PS                    (GIC_SPI_MS_IRQ_START + 22)
#define INT_IRQ_WADR_ERR              (GIC_SPI_MS_IRQ_START + 23)
#define INT_IRQ_ISP0_DMA              (GIC_SPI_MS_IRQ_START + 24)
#define INT_IRQ_ISP0                  (GIC_SPI_MS_IRQ_START + 25)
#define INT_IRQ_MHE0                  (GIC_SPI_MS_IRQ_START + 26)
#define INT_IRQ_HEMCU_LEVEL           (GIC_SPI_MS_IRQ_START + 27)
#define INT_IRQ_MIIC4                 (GIC_SPI_MS_IRQ_START + 28)
#define INT_IRQ_JPE                   (GIC_SPI_MS_IRQ_START + 29)
#define INT_IRQ_USB_P0                (GIC_SPI_MS_IRQ_START + 30)
#define INT_IRQ_UHC_P0                (GIC_SPI_MS_IRQ_START + 31)
#define INT_IRQ_OTG_P0                (GIC_SPI_MS_IRQ_START + 32)
#define INT_IRQ_MIPI_CSI2             (GIC_SPI_MS_IRQ_START + 33)
#define INT_IRQ_FUART0                (GIC_SPI_MS_IRQ_START + 34)
#define INT_IRQ_UART0_MERGE           (GIC_SPI_MS_IRQ_START + 35)
#define INT_IRQ_MIIC                  (GIC_SPI_MS_IRQ_START + 36)
#define INT_IRQ_FUART1                (GIC_SPI_MS_IRQ_START + 37)
#define INT_IRQ_MSPI0                 (GIC_SPI_MS_IRQ_START + 38)
#define INT_IRQ_TZIMI                 (GIC_SPI_MS_IRQ_START + 39)
#define INT_IRQ_BDMA                  (GIC_SPI_MS_IRQ_START + 40) // bdma in interrupt table start with 1
#define INT_IRQ_BDMA2                 (GIC_SPI_MS_IRQ_START + 41)
#define INT_IRQ_AU_SYSTEM             (GIC_SPI_MS_IRQ_START + 42)
#define INT_IRQ_MHE1                  (GIC_SPI_MS_IRQ_START + 43)
#define INT_IRQ_EMAC                  (GIC_SPI_MS_IRQ_START + 44)
#define INT_IRQ_CMDQ1                 (GIC_SPI_MS_IRQ_START + 45)
#define INT_IRQ_RESERVED_46           (GIC_SPI_MS_IRQ_START + 46)
#define INT_IRQ_FUART                 (GIC_SPI_MS_IRQ_START + 47)
#define INT_IRQ_UART_MERGE            (GIC_SPI_MS_IRQ_START + 48)
#define INT_IRQ_MIU0                  (GIC_SPI_MS_IRQ_START + 49)
#define INT_IRQ_WOL2PM_WOL            (GIC_SPI_MS_IRQ_START + 50)
#define INT_IRQ_SC_TOP_4              (GIC_SPI_MS_IRQ_START + 51)
#define INT_IRQ_TZEMI                 (GIC_SPI_MS_IRQ_START + 52)
#define INT_IRQ_IPU2TOP0              (GIC_SPI_MS_IRQ_START + 53) // ipu2top_irq0
#define INT_IRQ_XZ_DEC                (GIC_SPI_MS_IRQ_START + 54)
#define INT_IRQ_IVE                   (GIC_SPI_MS_IRQ_START + 55)
#define INT_IRQ_GPI_OUT               (GIC_SPI_MS_IRQ_START + 56)
#define INT_IRQ_ISP0_VIF              (GIC_SPI_MS_IRQ_START + 57) // isq0_vif_int
#define INT_IRQ_SC_TOP_1              (GIC_SPI_MS_IRQ_START + 58)
#define INT_IRQ_PWM_GROUP0            (GIC_SPI_MS_IRQ_START + 59)
#define INT_IRQ_PWM_GROUP1            (GIC_SPI_MS_IRQ_START + 60)
#define INT_IRQ_PWM_GROUP2            (GIC_SPI_MS_IRQ_START + 61)
#define INT_IRQ_UART1_MERGE           (GIC_SPI_MS_IRQ_START + 62)
#define INT_IRQ_RESERVED_63           (GIC_SPI_MS_IRQ_START + 63)
#define INT_IRQ_LDC_CPU               (GIC_SPI_MS_IRQ_START + 64)
#define INT_IRQ_RIU_RECORDING_IRQ_OUT (GIC_SPI_MS_IRQ_START + 65)
#define INT_IRQ_VDEC                  (GIC_SPI_MS_IRQ_START + 66)
#define INT_IRQ_RESERVED_67           (GIC_SPI_MS_IRQ_START + 67)
#define INT_IRQ_ISP0_CMDQ_1           (GIC_SPI_MS_IRQ_START + 68)
#define INT_IRQ_MSPI1                 (GIC_SPI_MS_IRQ_START + 69)
#define INT_IRQ_UART2_MERGE           (GIC_SPI_MS_IRQ_START + 70)
#define INT_IRQ_FUART2                (GIC_SPI_MS_IRQ_START + 71)
#define INT_IRQ_RESERVED_72           (GIC_SPI_MS_IRQ_START + 72)
#define INT_IRQ_JPD                   (GIC_SPI_MS_IRQ_START + 73)
#define INT_IRQ_FCIE                  (GIC_SPI_MS_IRQ_START + 74)
#define INT_IRQ_RESERVED_75           (GIC_SPI_MS_IRQ_START + 75)
#define INT_IRQ_RESERVED_76           (GIC_SPI_MS_IRQ_START + 76)
#define INT_IRQ_RESERVED_77           (GIC_SPI_MS_IRQ_START + 77)
#define INT_IRQ_UTMI_P0               (GIC_SPI_MS_IRQ_START + 78)
#define INT_IRQ_RESERVED_79           (GIC_SPI_MS_IRQ_START + 79)
#define INT_IRQ_DSI0_B                (GIC_SPI_MS_IRQ_START + 80)
#define INT_IRQ_USB30_DRD_GP2TOP      (GIC_SPI_MS_IRQ_START + 81) // isp0_dma_int
#define INT_IRQ_UART3_MERGE           (GIC_SPI_MS_IRQ_START + 82)
#define INT_IRQ_FUART3                (GIC_SPI_MS_IRQ_START + 83)
#define INT_IRQ_MSPI2                 (GIC_SPI_MS_IRQ_START + 84)
#define INT_IRQ_MSPI3                 (GIC_SPI_MS_IRQ_START + 85)
#define INT_IRQ_BDMA3                 (GIC_SPI_MS_IRQ_START + 86)
#define INT_IRQ_PM_TIMER_ALL          (GIC_SPI_MS_IRQ_START + 87) // cmdq1
#define INT_IRQ_NONPM_TIMER0          (GIC_SPI_MS_IRQ_START + 88)
#define INT_IRQ_NONPM_TIMER1          (GIC_SPI_MS_IRQ_START + 89)
#define INT_IRQ_NONPM_TIMER2          (GIC_SPI_MS_IRQ_START + 90)
#define INT_IRQ_NONPM_TIMER3          (GIC_SPI_MS_IRQ_START + 91)
#define INT_IRQ_GE                    (GIC_SPI_MS_IRQ_START + 92)
#define INT_IRQ_DISP_0                (GIC_SPI_MS_IRQ_START + 93)
#define INT_IRQ_DISP_1                (GIC_SPI_MS_IRQ_START + 94)
#define INT_IRQ_DISP_2                (GIC_SPI_MS_IRQ_START + 95)
#define INT_IRQ_DISP_3                (GIC_SPI_MS_IRQ_START + 96)
#define INT_IRQ_DISP_4                (GIC_SPI_MS_IRQ_START + 97)
#define INT_IRQ_RESERVED_98           (GIC_SPI_MS_IRQ_START + 98)
#define INT_IRQ_DISP_6                (GIC_SPI_MS_IRQ_START + 99)
#define INT_IRQ_DISP_7                (GIC_SPI_MS_IRQ_START + 100)
#define INT_IRQ_DISP_8                (GIC_SPI_MS_IRQ_START + 101)
#define INT_IRQ_DISP_9                (GIC_SPI_MS_IRQ_START + 102)
#define INT_IRQ_DISP_10               (GIC_SPI_MS_IRQ_START + 103)
#define INT_IRQ_UART4_MERGE           (GIC_SPI_MS_IRQ_START + 104)
#define INT_IRQ_FUART4                (GIC_SPI_MS_IRQ_START + 105)
#define INT_IRQ_UART5_MERGE           (GIC_SPI_MS_IRQ_START + 106)
#define INT_IRQ_FUART5                (GIC_SPI_MS_IRQ_START + 107)
#define INT_IRQ_UART6_MERGE           (GIC_SPI_MS_IRQ_START + 108)
#define INT_IRQ_FUART6                (GIC_SPI_MS_IRQ_START + 109)
#define INT_IRQ_RESERVED_110          (GIC_SPI_MS_IRQ_START + 110)
#define INT_IRQ_RESERVED_111          (GIC_SPI_MS_IRQ_START + 111)
#define INT_IRQ_RESERVED_112          (GIC_SPI_MS_IRQ_START + 112)
#define INT_IRQ_RESERVED_113          (GIC_SPI_MS_IRQ_START + 113)
#define INT_IRQ_RESERVED_114          (GIC_SPI_MS_IRQ_START + 114)
#define INT_IRQ_RESERVED_115          (GIC_SPI_MS_IRQ_START + 115)
#define INT_IRQ_RESERVED_116          (GIC_SPI_MS_IRQ_START + 116)
#define INT_IRQ_RESERVED_117          (GIC_SPI_MS_IRQ_START + 117)
#define INT_IRQ_RESERVED_118          (GIC_SPI_MS_IRQ_START + 118)
#define INT_IRQ_RESERVED_119          (GIC_SPI_MS_IRQ_START + 119)
#define INT_IRQ_RESERVED_120          (GIC_SPI_MS_IRQ_START + 120)
#define INT_IRQ_RESERVED_121          (GIC_SPI_MS_IRQ_START + 121)
#define INT_IRQ_NONPM_FSP             (GIC_SPI_MS_IRQ_START + 122)
#define INT_IRQ_GMAC0                 (GIC_SPI_MS_IRQ_START + 123)
#define INT_IRQ_GMAC1                 (GIC_SPI_MS_IRQ_START + 124)
#define INT_IRQ_GMAC2                 (GIC_SPI_MS_IRQ_START + 125)
#define INT_IRQ_RESERVED_126          (GIC_SPI_MS_IRQ_START + 126)
#define INT_IRQ_RESERVED_127          (GIC_SPI_MS_IRQ_START + 127)
#define GIC_SPI_MS_IRQ_END            (GIC_SPI_MS_IRQ_START + 128)
#define GIC_SPI_MS_IRQ_NR             (GIC_SPI_MS_IRQ_END - GIC_SPI_MS_IRQ_START)
#define INT_IRQ_BANK2_BASE            (64)

/* MS_NON_PM_FIQ 128-159 */
#define GIC_SPI_MS_FIQ_START    GIC_SPI_MS_IRQ_END
#define INT_FIQ_RESERVED_00     (GIC_SPI_MS_FIQ_START + 0)
#define INT_FIQ_WDT             (GIC_SPI_MS_FIQ_START + 1)
#define INT_FIQ_IR_NONPM0_RC    (GIC_SPI_MS_FIQ_START + 2) // for ir nec protocol & sw mode
#define INT_FIQ_CPU0TO2         (GIC_SPI_MS_FIQ_START + 3) // for cm4 and ca53 communication
#define INT_FIQ_PM_XIU_TIMEOUT  (GIC_SPI_MS_FIQ_START + 4)
#define INT_FIQ_SAR_GPIO3       (GIC_SPI_MS_FIQ_START + 5) // trigger on pad_sar input high level
#define INT_FIQ_SAR_GPIO2       (GIC_SPI_MS_FIQ_START + 6) // trigger on pad_sar input high level
#define INT_FIQ_SAR_GPIO1       (GIC_SPI_MS_FIQ_START + 7)
#define INT_FIQ_SAR_GPIO0       (GIC_SPI_MS_FIQ_START + 8)
#define INT_FIQ_IR_NONPM0       (GIC_SPI_MS_FIQ_START + 9) // for ir rc protocol
#define INT_FIQ_PWR_NO_GOOD     (GIC_SPI_MS_FIQ_START + 10)
#define INT_FIQ_RTC_ISO_FIAL    (GIC_SPI_MS_FIQ_START + 11)
#define INT_FIQ_HST_0           (GIC_SPI_MS_FIQ_START + 12) // host0: CM4 host1: null
#define INT_FIQ_HST_1           (GIC_SPI_MS_FIQ_START + 13) // host2: ca53
#define INT_FIQ_HST_2           (GIC_SPI_MS_FIQ_START + 14) // HSTx: host except host2 such as host 0 1 6 ...
#define INT_FIQ_HST_6           (GIC_SPI_MS_FIQ_START + 15)
#define INT_FIQ_RESERVED_16     (GIC_SPI_MS_FIQ_START + 16)
#define INT_FIQ_HST_7           (GIC_SPI_MS_FIQ_START + 17)
#define INT_FIQ_MIU0_BWLA       (GIC_SPI_MS_FIQ_START + 18)
#define INT_FIQ_PAD2SDIO_SD_CDZ (GIC_SPI_MS_FIQ_START + 19)
#define INT_FIQ_XIU_XIU_TIMEOUT (GIC_SPI_MS_FIQ_START + 20)
#define INT_FIQ_LAN_ESD         (GIC_SPI_MS_FIQ_START + 21)
#define INT_FIQ_XIU_TIMEOUT     (GIC_SPI_MS_FIQ_START + 22)
#define INT_FIQ_PAD2SD_SD_CDZ   (GIC_SPI_MS_FIQ_START + 23)
#define INT_FIQ_ERROR_RESP      (GIC_SPI_MS_FIQ_START + 24)
#define INT_FIQ_PAD2FCIE_SD_CDZ (GIC_SPI_MS_FIQ_START + 25)
#define INT_FIQ_SAR_GPIO4       (GIC_SPI_MS_FIQ_START + 26)
#define INT_FIQ_RESERVED_27     (GIC_SPI_MS_FIQ_START + 27)
#define INT_FIQ_RESERVED_28     (GIC_SPI_MS_FIQ_START + 28)
#define INT_FIQ_RESERVED_29     (GIC_SPI_MS_FIQ_START + 29)
#define INT_FIQ_RESERVED_30     (GIC_SPI_MS_FIQ_START + 30)
#define INT_FIQ_RESERVED_31     (GIC_SPI_MS_FIQ_START + 31)
#define GIC_SPI_MS_FIQ_END      (GIC_SPI_MS_FIQ_START + 32)
#define GIC_SPI_MS_FIQ_NR       (GIC_SPI_MS_FIQ_END - GIC_SPI_MS_FIQ_START)

#endif // __ARCH_ARM_ASM_IRQS_H
