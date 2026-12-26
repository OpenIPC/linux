/*
 * sgs_urdma.S- Sgs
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
#define DEBUG_URDMA_PHYS     0x1F220E00
#define DEBUG_URDMA_VIRT     0xFD220E00
#define URDMA_TXFIFO_REG        0x5C
#define URDMA_TXFIFO_STS_REG    0x70
#define URDMA_TX0_EMPTY         0x0
#define URDMA_TX0_FULL          0x1
    .macro  addruart, rp, rv, tmp
    ldr \rp, =DEBUG_URDMA_PHYS
    ldr \rv, =DEBUG_URDMA_VIRT
    .endm
    .macro  senduart, rd, rx
    /* word access do not work */
    strb    \rd, [\rx, #URDMA_TXFIFO_REG]
    .endm
    .macro  waituart, rd, rx
    .endm
    .macro  waituarttxrdy,rd,rx
1002:   ldr \rd, [\rx, #URDMA_TXFIFO_STS_REG]
    tst \rd, #(1 << URDMA_TX0_FULL)
    bne 1002b
    .endm
    .macro  busyuart, rd, rx
1003:   ldr \rd, [\rx, #URDMA_TXFIFO_STS_REG]
    tst \rd, #(1 << URDMA_TX0_EMPTY)
    beq 1003b
    .endm

