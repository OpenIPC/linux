/*
 * irqs.h - Sgs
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

#ifndef _IRQS_H_
#define _IRQS_H_

/*
 * [GIC irqchip]
 *      ID   0 -  15 : SGI
 *      ID  16 -  31 : PPI
 *      ID  32 -  63 : SPI:ARM_INTERNAL
 *      ID  64 - 191 : SPI:SS_IRQ (GIC_HWIRQ_SS_START)
 *      ID 192 - 223 : SPI:SS_FIQ
 */

#define GIC_SGI_NR              16
#define GIC_PPI_NR              16
#define GIC_SPI_ARM_INTERNAL_NR 32
#define GIC_HWIRQ_SS_START      (GIC_SGI_NR + GIC_PPI_NR + GIC_SPI_ARM_INTERNAL_NR)

/*
 * The folloing list are used in dtsi and get number by of_irq, if need to get the
 * interrupt number for request_irq(), manually calculate the number is
 * GIC_SGI_NR + GIC_PPI_NR + X = 32 + X
 */

// NOTE(Spade): We count from GIC_SPI_ARM_INTERNAL because interrupt delcaration in dts is from SPI 0
/* SS_NON_PM_IRQ 32-159 */
#define GIC_SPI_SS_IRQ_START        GIC_SPI_ARM_INTERNAL_NR
#define INT_IRQ_DUMMY_0             (GIC_SPI_SS_IRQ_START + 0)
#define INT_IRQ_IRQ_SRC_PM_1        (GIC_SPI_SS_IRQ_START + 1)
#define INT_IRQ_PM_SLEEP            (GIC_SPI_SS_IRQ_START + 2)
#define INT_IRQ_DUMMY_3             (GIC_SPI_SS_IRQ_START + 3)
#define INT_IRQ_PROTECT             (GIC_SPI_SS_IRQ_START + 4)
#define INT_IRQ_IRQ_SRC_PM_5        (GIC_SPI_SS_IRQ_START + 5)
#define INT_IRQ_IRQ_SRC_PM_6        (GIC_SPI_SS_IRQ_START + 6)
#define INT_IRQ_IRQ_SRC_PM_7        (GIC_SPI_SS_IRQ_START + 7)
#define INT_IRQ_IRQ_SRC_PM_8        (GIC_SPI_SS_IRQ_START + 8)
#define INT_IRQ_IRQ_SRC_PM_9        (GIC_SPI_SS_IRQ_START + 9)
#define INT_IRQ_PM_TIMER_OR         (GIC_SPI_SS_IRQ_START + 10)
#define INT_IRQ_IRQ_SRC_PM_11       (GIC_SPI_SS_IRQ_START + 11)
#define INT_IRQ_IRQ_SRC_PM_12       (GIC_SPI_SS_IRQ_START + 12)
#define INT_IRQ_DUMMY_13            (GIC_SPI_SS_IRQ_START + 13)
#define INT_IRQ_MMU                 (GIC_SPI_SS_IRQ_START + 14)
#define INT_IRQ_OTP                 (GIC_SPI_SS_IRQ_START + 15)
#define INT_IRQ_IRQ_FROM_PM         (GIC_SPI_SS_IRQ_START + 16)
#define INT_IRQ_CMDQ                (GIC_SPI_SS_IRQ_START + 17)
#define INT_IRQ_SD                  (GIC_SPI_SS_IRQ_START + 18)
#define INT_IRQ_EMAC                (GIC_SPI_SS_IRQ_START + 19)
#define INT_IRQ_SC_TOP              (GIC_SPI_SS_IRQ_START + 20)
#define INT_IRQ_REG_WAKEUP_XTAL_IRQ (GIC_SPI_SS_IRQ_START + 21)
#define INT_IRQ_PS                  (GIC_SPI_SS_IRQ_START + 22)
#define INT_IRQ_WADR_ERR            (GIC_SPI_SS_IRQ_START + 23)
#define INT_IRQ_ISP0_DMA            (GIC_SPI_SS_IRQ_START + 24)
#define INT_IRQ_ISP_0               (GIC_SPI_SS_IRQ_START + 25)
#define INT_IRQ_FCIE                (GIC_SPI_SS_IRQ_START + 26)
#define INT_IRQ_HEMCU               (GIC_SPI_SS_IRQ_START + 27)
#define INT_IRQ_BDMA_3              (GIC_SPI_SS_IRQ_START + 28)
#define INT_IRQ_DUMMY_29            (GIC_SPI_SS_IRQ_START + 29)
#define INT_IRQ_USB                 (GIC_SPI_SS_IRQ_START + 30)
#define INT_IRQ_UHC                 (GIC_SPI_SS_IRQ_START + 31)
#define INT_IRQ_OTG                 (GIC_SPI_SS_IRQ_START + 32)
#define INT_IRQ_MIPI_CSI2           (GIC_SPI_SS_IRQ_START + 33)
#define INT_IRQ_FUART_0             (GIC_SPI_SS_IRQ_START + 34)
#define INT_IRQ_UART0_MERGE         (GIC_SPI_SS_IRQ_START + 35)
#define INT_IRQ_MIIC                (GIC_SPI_SS_IRQ_START + 36)
#define INT_IRQ_FUART_1             (GIC_SPI_SS_IRQ_START + 37)
#define INT_IRQ_MSPI_0              (GIC_SPI_SS_IRQ_START + 38)
#define INT_IRQ_EMAC1_SCATTER_DMA   (GIC_SPI_SS_IRQ_START + 39)
#define INT_IRQ_BDMA_1              (GIC_SPI_SS_IRQ_START + 40)
#define INT_IRQ_BDMA_2              (GIC_SPI_SS_IRQ_START + 41)
#define INT_IRQ_BACH                (GIC_SPI_SS_IRQ_START + 42)
#define INT_IRQ_DUMMY_43            (GIC_SPI_SS_IRQ_START + 43)
#define INT_IRQ_EMAC_SCATTER_DMA    (GIC_SPI_SS_IRQ_START + 44)
#define INT_IRQ_DUMMY_45            (GIC_SPI_SS_IRQ_START + 45)
#define INT_IRQ_DUMMY_46            (GIC_SPI_SS_IRQ_START + 46)
#define INT_IRQ_FUART               (GIC_SPI_SS_IRQ_START + 47)
#define INT_IRQ_UART_MERGE          (GIC_SPI_SS_IRQ_START + 48)
#define INT_IRQ_MIU0                (GIC_SPI_SS_IRQ_START + 49)
#define INT_IRQ_DUMMY_50            (GIC_SPI_SS_IRQ_START + 50)
#define INT_IRQ_RIU_ERROR_RESP      (GIC_SPI_SS_IRQ_START + 51)
#define INT_IRQ_IMI_TOP             (GIC_SPI_SS_IRQ_START + 52)
#define INT_IRQ_DLA_TOP_0           (GIC_SPI_SS_IRQ_START + 53)
#define INT_IRQ_MSPI_1              (GIC_SPI_SS_IRQ_START + 54)
#define INT_IRQ_IVE                 (GIC_SPI_SS_IRQ_START + 55)
#define INT_IRQ_GPI_OUT             (GIC_SPI_SS_IRQ_START + 56)
#define INT_IRQ_ISP0_VIF            (GIC_SPI_SS_IRQ_START + 57)
#define INT_IRQ_DUMMY_58            (GIC_SPI_SS_IRQ_START + 58)
#define INT_IRQ_DUMMY_59            (GIC_SPI_SS_IRQ_START + 59)
#define INT_IRQ_UART1_MERGE         (GIC_SPI_SS_IRQ_START + 60)
#define INT_IRQ_SC3_TOP_INT         (GIC_SPI_SS_IRQ_START + 61)
#define INT_IRQ_EMAC_1              (GIC_SPI_SS_IRQ_START + 62)
#define INT_IRQ_RIU_RECORDING       (GIC_SPI_SS_IRQ_START + 63)
#define INT_IRQ_USB_INT_P1          (GIC_SPI_SS_IRQ_START + 64)
#define INT_IRQ_UHC_INT_P1          (GIC_SPI_SS_IRQ_START + 65)
#define INT_IRQ_OTG_INT_P1          (GIC_SPI_SS_IRQ_START + 66)
#define INT_IRQ_DSI0_DIG_IRQ_B      (GIC_SPI_SS_IRQ_START + 67)
#define INT_IRQ_DISP_0              (GIC_SPI_SS_IRQ_START + 68)
#define INT_IRQ_DISP_1              (GIC_SPI_SS_IRQ_START + 69)
#define INT_IRQ_DISP_2              (GIC_SPI_SS_IRQ_START + 70)
#define INT_IRQ_DISP_3              (GIC_SPI_SS_IRQ_START + 71)
#define INT_IRQ_DISP_4              (GIC_SPI_SS_IRQ_START + 72)
#define INT_IRQ_DISP_5              (GIC_SPI_SS_IRQ_START + 73)
#define INT_IRQ_DISP_6              (GIC_SPI_SS_IRQ_START + 74)
#define INT_IRQ_DISP_7              (GIC_SPI_SS_IRQ_START + 75)
#define INT_IRQ_DISP_8              (GIC_SPI_SS_IRQ_START + 76)
#define INT_IRQ_DISP_9              (GIC_SPI_SS_IRQ_START + 77)
#define INT_IRQ_DISP_10             (GIC_SPI_SS_IRQ_START + 78)
#define INT_IRQ_FUART_2             (GIC_SPI_SS_IRQ_START + 79)
#define INT_IRQ_UART2_MERGE         (GIC_SPI_SS_IRQ_START + 80)
#define INT_IRQ_FUART_3             (GIC_SPI_SS_IRQ_START + 81)
#define INT_IRQ_UART3_MERGE         (GIC_SPI_SS_IRQ_START + 82)
#define INT_IRQ_FUART_4             (GIC_SPI_SS_IRQ_START + 83)
#define INT_IRQ_UART4_MERGE         (GIC_SPI_SS_IRQ_START + 84)
#define INT_IRQ_FUART_5             (GIC_SPI_SS_IRQ_START + 85)
#define INT_IRQ_UART5_MERGE         (GIC_SPI_SS_IRQ_START + 86)
#define INT_IRQ_FUART_6             (GIC_SPI_SS_IRQ_START + 87)
#define INT_IRQ_UART6_MERGE         (GIC_SPI_SS_IRQ_START + 88)
#define INT_IRQ_FUART_7             (GIC_SPI_SS_IRQ_START + 89)
#define INT_IRQ_UART7_MERGE         (GIC_SPI_SS_IRQ_START + 90)
#define INT_IRQ_FUART_8             (GIC_SPI_SS_IRQ_START + 91)
#define INT_IRQ_UART8_MERGE         (GIC_SPI_SS_IRQ_START + 92)
#define INT_IRQ_PSPI02HOST          (GIC_SPI_SS_IRQ_START + 93)
#define INT_IRQ_PSPI12HOST          (GIC_SPI_SS_IRQ_START + 94)
#define INT_IRQ_PWM_GROUP0          (GIC_SPI_SS_IRQ_START + 95)
#define INT_IRQ_PWM_GROUP1          (GIC_SPI_SS_IRQ_START + 96)
#define INT_IRQ_PWM_GROUP2          (GIC_SPI_SS_IRQ_START + 97)
#define INT_IRQ_PWM_GROUP3          (GIC_SPI_SS_IRQ_START + 98)
#define INT_IRQ_CAPTURE             (GIC_SPI_SS_IRQ_START + 99)
#define INT_IRQ_GE                  (GIC_SPI_SS_IRQ_START + 100)
#define INT_IRQ_KEYPAD              (GIC_SPI_SS_IRQ_START + 101)
#define INT_IRQ_NONPM_TIMER_0       (GIC_SPI_SS_IRQ_START + 102)
#define INT_IRQ_NONPM_TIMER_1       (GIC_SPI_SS_IRQ_START + 103)
#define INT_IRQ_NONPM_TIMER_2       (GIC_SPI_SS_IRQ_START + 104)
#define INT_IRQ_NONPM_TIMER_3       (GIC_SPI_SS_IRQ_START + 105)
#define INT_IRQ_ROT                 (GIC_SPI_SS_IRQ_START + 106)
#define INT_IRQ_NONPM_FSP           (GIC_SPI_SS_IRQ_START + 107)
#define INT_IRQ_NONPM_FSP2          (GIC_SPI_SS_IRQ_START + 108)
#define INT_IRQ_SAFETY_RESET        (GIC_SPI_SS_IRQ_START + 109)
#define INT_IRQ_UTMI_INT_P0         (GIC_SPI_SS_IRQ_START + 110)
#define GIC_SPI_SS_IRQ_END          (GIC_SPI_SS_IRQ_START + 128)
#define GIC_SPI_SS_IRQ_NR           (GIC_SPI_SS_IRQ_END - GIC_SPI_SS_IRQ_START)
#define INT_IRQ_BANK2_BASE          (INT_IRQ_USB_INT_P1 - GIC_SPI_SS_IRQ_START)

/* SS_NON_PM_FIQ 160-191 */
#define GIC_SPI_SS_FIQ_START    (GIC_SPI_SS_IRQ_END)
#define INT_FIQ_FIQ_SRC_PM_0    (GIC_SPI_SS_FIQ_START + 0)
#define INT_FIQ_WDT             (GIC_SPI_SS_FIQ_START + 1)
#define INT_FIQ_IR_0            (GIC_SPI_SS_FIQ_START + 2)
#define INT_FIQ_FIQ_SRC_PM_3    (GIC_SPI_SS_FIQ_START + 3)
#define INT_FIQ_PM_XIU_TIMEOUT  (GIC_SPI_SS_FIQ_START + 4)
#define INT_FIQ_FIQ_SRC_PM_5    (GIC_SPI_SS_FIQ_START + 5)
#define INT_FIQ_FIQ_SRC_PM_6    (GIC_SPI_SS_FIQ_START + 6)
#define INT_FIQ_FIQ_SRC_PM_7    (GIC_SPI_SS_FIQ_START + 7)
#define INT_FIQ_FIQ_SRC_PM_8    (GIC_SPI_SS_FIQ_START + 8)
#define INT_FIQ_IR_RC_0         (GIC_SPI_SS_FIQ_START + 9)
#define INT_FIQ_FIQ_SRC_PM_10   (GIC_SPI_SS_FIQ_START + 10)
#define INT_FIQ_FIQ_SRC_PM_11   (GIC_SPI_SS_FIQ_START + 11)
#define INT_FIQ_REG_XX_TO_HST0  (GIC_SPI_SS_FIQ_START + 12)
#define INT_FIQ_REG_XX_TO_HST1  (GIC_SPI_SS_FIQ_START + 13)
#define INT_FIQ_REG_XX_TO_HST2  (GIC_SPI_SS_FIQ_START + 14)
#define INT_FIQ_REG_XX_TO_HST6  (GIC_SPI_SS_FIQ_START + 15)
#define INT_FIQ_FIQ_FROM_PM     (GIC_SPI_SS_FIQ_START + 16)
#define INT_FIQ_REG_XX_TO_HST7  (GIC_SPI_SS_FIQ_START + 17)
#define INT_FIQ_MIU0_BWLA       (GIC_SPI_SS_FIQ_START + 18)
#define INT_FIQ_IR_1            (GIC_SPI_SS_FIQ_START + 19)
#define INT_FIQ_IR_2            (GIC_SPI_SS_FIQ_START + 20)
#define INT_FIQ_IR_3            (GIC_SPI_SS_FIQ_START + 21)
#define INT_FIQ_XIU_TIMEOUT     (GIC_SPI_SS_FIQ_START + 22)
#define INT_FIQ_SD_CDZ_IN_0     (GIC_SPI_SS_FIQ_START + 23)
#define INT_FIQ_IR_4            (GIC_SPI_SS_FIQ_START + 24)
#define INT_FIQ_HST0_TO_HST1    (GIC_SPI_SS_FIQ_START + 25)
#define INT_FIQ_FIQ_SRC_PM_13   (GIC_SPI_SS_FIQ_START + 26)
#define INT_FIQ_DUMMY_27        (GIC_SPI_SS_FIQ_START + 27)
#define INT_FIQ_DUMMY_28        (GIC_SPI_SS_FIQ_START + 28)
#define INT_FIQ_DUMMY_29        (GIC_SPI_SS_FIQ_START + 29)
#define INT_FIQ_PAD2FCIE_SD_CDZ (GIC_SPI_SS_FIQ_START + 30)
#define INT_FIQ_ADCMP           (GIC_SPI_SS_FIQ_START + 31)
#define GIC_SPI_SS_FIQ_END      (GIC_SPI_SS_FIQ_START + 32)
#define GIC_SPI_SS_FIQ_NR       (GIC_SPI_SS_FIQ_END - GIC_SPI_SS_FIQ_START)

#endif /* _IRQS_H_ */
