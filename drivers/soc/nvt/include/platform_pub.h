/*!
********************************************************************************
*  Copyright (c) Novatek Microelectronics Corp., Ltd. All Rights Reserved.
*    file       :   platform_pub.h
*    brief     :   platform header file
*    note     :   pub define the stuct that platform and chip use
*    note     :
*    author  :   HK Xin
*    date     :   06/13/2017
********************************************************************************
*/

#ifndef __PLATFORM_PUB_H__
#define __PLATFORM_PUB_H__

#include <linux/kernel.h>
#include <linux/delay.h>          /*! mdelay, udelay */

//#define DEG_PRINTK printk
#define DEG_PRINTK(x, args...) //printk(KERN_ERR "\r\n[%s:%d]" x " ", __FUNCTION__, __LINE__, ##args)

typedef unsigned int   u32;
typedef unsigned int   uint;
typedef unsigned char  u8;
typedef unsigned short u16;
typedef signed short   s16; /*!< 2 bytes, range: -32768 to 32767 */
typedef signed int     s32; /*!< 4 bytes, range: -2G to 2G */

#define TRUE 1
#define FALSE 0

#define CONFIG_NT72658  // some config for NT72658
#define REGVALUE unsigned int

#define ENOMEM 12 /* Out of memory */
#define EFAULT 14 /* Bad address */

#ifdef CONFIG_NT72658
#define REG_JPG_BASE_ADDR (0xFD0B0000)
#define REG_IMVQ_BASE_ADDR (0xFD0B0800)
#else
#define REG_JPG_BASE_ADDR (0xFD0B2000)
#define REG_IMVQ_BASE_ADDR (0xFD0B0000)
#define REG_IMVQ_EN __REG(REG_IMVQ_BASE_ADDR)
#define REG_CLK_EN __REG(0xFD0B0080)
#endif

#define REG_JPG_CTRL_SHIFT (0x0L)
#define REG_JPG_CONFIG_SHIFT (0x4L)
#define REG_JPG_RESTART_INTERVAL_SHIFT (0xCL)
#define REG_JPG_LUT_DATA_CFG_SHIFT (0x10L)
#define REG_JPG_LUT_DATA_SET_SHIFT (0x14L)
#define REG_JPG_INTERRUPT_SHIFT (0x18L)
#define REG_JPG_INTERRUPT_STATUS_SHIFT (0x1CL)
#define REG_JPG_SCALE_CTRL_SHIFT (0x20L)
#define REG_JPG_SLICE_CTRL_SHIFT (0x24L)
#define REG_JPG_IMAGE_DATA_SIZE_SHIFT (0x28L)
#define REG_JPG_MCU_COUNT_SHIFT (0x2CL)
#define REG_JPG_BS_ADR_SHIFT (0x40L)
#define REG_JPG_BS_SIZE_SHIFT (0x44L)
#define REG_JPG_BS_TOTAL_LENGTH_SHIFT (0x4CL)
#define REG_JPG_FB_YADDR_SHIFT (0x54L)
#define REG_JPG_FB_UVADDR_SHIFT (0x58L)
#define REG_JPG_FB_YOFFSET_SHIFT (0x60L)
#define REG_JPG_FB_UVOFFSET_SHIFT (0x64L)
#define REG_JPG_CROP_CTRL_SHIFT (0x84L)

uintptr_t LOGO_BASE_REG_Phys2Virt(u32 u32RegPhysAddr);
uintptr_t LOGO_BASE_OSD_Phys2Virt(u32 u32RegPhysAddr);

#define __REG_ADDR(a) ((volatile uintptr_t*)LOGO_BASE_REG_Phys2Virt(a))
#define __REG(a) (*__REG_ADDR(a))


/*
 * 668B-AGE-OSD-JPGDECODE Define
 */
#define OSD_REG_BASE 0xFC0D0000
#define REG_ADDR(VIRT_BASE, OFFSET) (VIRT_BASE + OFFSET)
#define PLANE_BANK(PLANE_ID, OFFSET) (((PLANE_ID + 1) << 8) + OFFSET)
#define REG_READ(ADDR) (__REG(ADDR))
#define REG_WRITE(ADDR, VAL) (__REG(ADDR) = (VAL))
#define REG_OR(ADDR, VAL) REG_WRITE(ADDR, REG_READ(ADDR) | (VAL))
#define REG_AND(ADDR, VAL) REG_WRITE(ADDR, REG_READ(ADDR) & (VAL))
//#define ALIGN(X, Y) (((X) + ((Y)-1)) & (~((Y)-1)))  //marked to fixed "warning: "ALIGN" redefined" which defined in linux/kernel.h

#define REG_AGE_BASE_ADDR 0xFC050000L
#define AGE_ADDR_MASK (0xffffffffL)
#define AGE_FINISH (0x00001000L)

#ifdef CONFIG_NT72658
/* STBC registers */
#define REG_STBC_BASE 0xFC040000
#define STBC_KEPASS_CODE1 (0x00072682)
#define STBC_KEPASS_CODE2 (0x00028627)
#define STBC_KEYPASS_ENABLE (0x00000001)
#define STBC_CMD_GET_STATE (0x37000000)
#define STBC_ACK_VAL_MASK (0xffff0000)
#define STBC_CMD_ACK_MASK (0xff000000)
#define STBC_IRQ_READY (0x00000100)
#define STBC_IRQ_READY_EN (0x00000001)
#define STBC_CMD_REG (REG_STBC_BASE + 0x0000)
#define STBC_ACK_REG REG_READ((REG_STBC_BASE + 0x0004))
#define STBC_KEY_REG (REG_STBC_BASE + 0x0204)
#define STBC_KEY_CHECK_REG (REG_STBC_BASE + 0x0208)

// PIN(BACKLIGHT_ONOFF)
#define PIN_GPG_14 46

// CMD
#define STBC_IPC_CMD_GPIO_SET (0x40000000) /*stbc, CTM_SET_GPIO  */
#define STBC_IPC_CMD_GPIO_SET_STATE_ACK (0xF1400000)
#define STBC_IPC_CMD_GPIO_GET (0x41000000)
#define STBC_IPC_CMD_SYS_GET_POWER_ON_EVENT (0x21000000)
#define STBC_IPC_CMD_SYS_REPLY_POWER_ON_EVENT (0x31)
#define STBC_IPC_CMD_SYS_BL_OFF (0x1A)
// times of checking bit
#define WAIT (10000)
#endif

#endif
