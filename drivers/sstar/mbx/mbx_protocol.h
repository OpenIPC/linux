/*
 * mbx_protocol.h- Sigmastar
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

#ifndef _MBX_PROTOCOL_H_
#define _MBX_PROTOCOL_H_

#define MBX_REG_BYTE_WISE 4
#define SHIFT_8           (8)

#define MBX_REG_PM_STATE_ADDR  (MBX_REG_BYTE_WISE * 0x18)
#define MBX_REG_PM_STATE_MASK  0xFFFF
#define MBX_REG_PM_STATE_SHIFT 0

#define MBX_REG_NONPM_STATE_ADDR  (MBX_REG_BYTE_WISE * 0x19)
#define MBX_REG_NONPM_STATE_MASK  0xFFFF
#define MBX_REG_NONPM_STATE_SHIFT 0

// PM domain
#define MBX_REG_PM_CTRL_ADDR (MBX_REG_BYTE_WISE * 0x20)
// todo refine:bit(6~7)=memtype  --> delete
// todo refine: bit(8)=disable bit(9)=busy bit(10)=error  --> bit(1~2) enum
#define MBX_REG_PM_FIRE_MASK  0x1
#define MBX_REG_pm_FIRE_SHIFT 0

#define MBX_REG_PM_MSG_INFO_ADDR       (MBX_REG_BYTE_WISE * 0x21)
#define MBX_REG_PM_MSG_PARAM_CNT_MASK  0xFF00
#define MBX_REG_PM_MSG_PARAM_CNT_SHIFT 8
#define MBX_REG_PM_MSG_CLASS_MASK      0x00FF
#define MBX_REG_PM_MSG_CLASS_SHIFT     0

#define MBX_REG_PM_MSG_P0_ADDR  (MBX_REG_BYTE_WISE * 0x22)
#define MBX_REG_PM_MSG_P0_MASK  0xFFFF
#define MBX_REG_PM_MSG_P0_SHIFT 0

#define MBX_REG_PM_MSG_P1_ADDR  (MBX_REG_BYTE_WISE * 0x23)
#define MBX_REG_PM_MSG_P1_MASK  0xFFFF
#define MBX_REG_PM_MSG_P1_SHIFT 0

#define MBX_REG_PM_MSG_P2_ADDR  (MBX_REG_BYTE_WISE * 0x24)
#define MBX_REG_PM_MSG_P2_MASK  0xFFFF
#define MBX_REG_PM_MSG_P2_SHIFT 0

#define MBX_REG_PM_MSG_P3_ADDR  (MBX_REG_BYTE_WISE * 0x25)
#define MBX_REG_PM_MSG_P3_MASK  0xFFFF
#define MBX_REG_PM_MSG_P3_SHIFT 0

#define MBX_REG_PM_MSG_P4_ADDR  (MBX_REG_BYTE_WISE * 0x26)
#define MBX_REG_PM_MSG_P4_MASK  0xFFFF
#define MBX_REG_PM_MSG_P4_SHIFT 0

#define MBX_REG_PM_MSG_P5_ADDR  (MBX_REG_BYTE_WISE * 0x27)
#define MBX_REG_PM_MSG_P5_MASK  0xFFFF
#define MBX_REG_PM_MSG_P5_SHIFT 0

// NonPM domain
#define MBX_REG_NONPM_CTRL_ADDR (MBX_REG_BYTE_WISE * 0x28)
// todo refine:bit(6~7)=memtype  --> delete
// todo refine: bit(8)=disable bit(9)=busy bit(10)=error  --> bit(1~2) enum
#define MBX_REG_NONPM_FIRE_MASK  0x1
#define MBX_REG_NONPM_FIRE_SHIFT 0

#define MBX_REG_NONPM_MSG_INFO_ADDR       (MBX_REG_BYTE_WISE * 0x29)
#define MBX_REG_NONPM_MSG_PARAM_CNT_MASK  0xFF00
#define MBX_REG_NONPM_MSG_PARAM_CNT_SHIFT 8
#define MBX_REG_NONPM_MSG_CLASS_MASK      0x00FF
#define MBX_REG_NONPM_MSG_CLASS_SHIFT     0

#define MBX_REG_NONPM_MSG_P0_ADDR  (MBX_REG_BYTE_WISE * 0x2a)
#define MBX_REG_NONPM_MSG_P0_MASK  0xFFFF
#define MBX_REG_NONPM_MSG_P0_SHIFT 0

#define MBX_REG_NONPM_MSG_P1_ADDR  (MBX_REG_BYTE_WISE * 0x2b)
#define MBX_REG_NONPM_MSG_P1_MASK  0xFFFF
#define MBX_REG_NONPM_MSG_P1_SHIFT 0

#define MBX_REG_NONPM_MSG_P2_ADDR  (MBX_REG_BYTE_WISE * 0x2c)
#define MBX_REG_NONPM_MSG_P2_MASK  0xFFFF
#define MBX_REG_NONPM_MSG_P2_SHIFT 0

#define MBX_REG_NONPM_MSG_P3_ADDR  (MBX_REG_BYTE_WISE * 0x2d)
#define MBX_REG_NONPM_MSG_P3_MASK  0xFFFF
#define MBX_REG_NONPM_MSG_P3_SHIFT 0

#define MBX_REG_NONPM_MSG_P4_ADDR  (MBX_REG_BYTE_WISE * 0x2e)
#define MBX_REG_NONPM_MSG_P4_MASK  0xFFFF
#define MBX_REG_NONPM_MSG_P4_SHIFT 0

#define MBX_REG_NONPM_MSG_P5_ADDR  (MBX_REG_BYTE_WISE * 0x2f)
#define MBX_REG_NONPM_MSG_P5_MASK  0xFFFF
#define MBX_REG_NONPM_MSG_P5_SHIFT 0

#define MBX_OS_CLASS_BASE 200

typedef enum
{
    E_MBX_CLASS_ALARM = MBX_OS_CLASS_BASE,
    E_MBX_CLASS_ALARM_ACK,
    E_MBX_CLASS_MAX
} mbx_os_class_e;

#endif
