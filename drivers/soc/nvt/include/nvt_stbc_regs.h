/*
 *  arch/arm/include/asm/mach-nvt72668/nvt72668_stbc_regs.h
 *
 *  Author:	Z Y Chai
 *  Created:	Oct 10, 2013
 *  Copyright:	Novatek Inc.
 *
 */
#ifndef __NVT72668_STBC_REGS_H__
#define __NVT72668_STBC_REGS_H__

#define __REG(x)  (x)

#define REG_STBC_BASE			0xFC040000
#define REG_STBC_DOWNLOAD	__REG(REG_STBC_BASE)
#define REG_STBC_UPLOAD		__REG((REG_STBC_BASE + 4))
#define REG_STBC_INT_STAT		__REG((REG_STBC_BASE + 8))

#define REG_STBC_RTC_BASE_REG		__REG((REG_STBC_BASE + 0x100))
#define REG_STBC_RTC_SEC_REG		__REG((REG_STBC_BASE + 0x104))
#define REG_STBC_RTC_DAY_REG		__REG((REG_STBC_BASE + 0x108))
#define REG_STBC_RTC_CTRL_REG		__REG((REG_STBC_BASE + 0x114))
#define REG_STBC_RTC_SWITCH_REG		__REG((REG_STBC_BASE + 0x200))
#define REG_STBC_BOOTSTAP_REG		__REG((REG_STBC_BASE + 0x210))

#define REG_STBC_END			0xFC040288

#define REG_STBC_SRAM_BASE_REG		__REG((REG_STBC_BASE + 0x1000))
#define STBC_SRAM_SIZE				0x2000

#define STBC_CMD_SHIFT			24
#define STBC_DATA_SHIFT			16
#define STBC_DATA1_SHIFT		8
#define STBC_WDOG_TIME_SHIFT		8
#define STBC_CMD_DATA_MASK		0xFF
#define STBC_TIME_HOUR_SHIFT		16
#define STBC_TIME_MIN_SHIFT		8
#define STBC_TIME_SEC_SHIFT		0

#define KER_STBC_IPC_CMD_ACK_CMD                         (0xF1)
#define KER_STBC_IPC_CMD_ACK_READ_REG                    (0x41000000)
#define KER_STBC_IPC_CMD_ACK_WRITE_REG                   (0xF1420000)

#define STBC_IPC_INT_STATUS    (0x00000100)
#define STBC_IPC_EN_INT        (0x00000001)


#define REG_STBC_PATTERN			__REG((REG_STBC_BASE + 0x204))
#define STBC_PATT_START					0x72682
#define STBC_PATT_END						0x28627

#define REG_STBC_KEYPASS			__REG((REG_STBC_BASE + 0x208))
#define STBC_KEY_PASS_EN					(1 << 0)

/*stbc reg offset define for dts base addr*/
/*stbc related reg offset*/
#define STBCREG_KEYPASS1 0x204
#define STBCREG_KEYPASS2 0x208
#define STBCREG_MAILBOX 0x210

/*stbc ipc reg offset*/
#define STBCREG_IPC_DOWNLOAD 0x0
#define STBCREG_IPC_UPLOAD 0x4
#define STBCREG_IPC_IRQ_ST 0x8

/*stbc rtc reg offset*/
#define STBCREG_RTC_TM_BASE 0x100
#define STBCREG_RTC_SEC_CNT 0x104
#define STBCREG_RTC_DAT_CNT 0x108
#define STBCREG_RTC_CTRL 0x114
#define STBCREG_RTC_SWITCH 0x200

#endif
