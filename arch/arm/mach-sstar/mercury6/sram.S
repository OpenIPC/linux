/*
* sram.S- Sigmastar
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
/*------------------------------------------------------------------------------
    Function Code
-------------------------------------------------------------------------------*/
#include <linux/linkage.h>
#include <asm/assembler.h>
#include <asm/asm-offsets.h>
#include <asm/hardware/cache-l2x0.h>

#ifdef CONFIG_SUSPEND_CRC

#define STR_INFO_SIZE       0x1c
#define SRAM_CRC_OFFSET     0x18
#define SRAM_CRC_START      0x8000    @ 0x20008000
#define SRAM_CRC_SIZE       CONFIG_SUSPEND_CRC_SIZE

.extern pStr_info

/*
 * dcache_line_size - get the minimum D-cache line size from the CTR register
 * on ARMv7.
 */
    .macro  dcache_line_size, reg, tmp
#ifdef CONFIG_CPU_V7M
    movw    \tmp, #:lower16:BASEADDR_V7M_SCB + V7M_SCB_CTR
    movt    \tmp, #:upper16:BASEADDR_V7M_SCB + V7M_SCB_CTR
    ldr     \tmp, [\tmp]
#else
    mrc p15, 0, \tmp, c0, c0, 1     @ read ctr
#endif
    lsr \tmp, \tmp, #16
    and \tmp, \tmp, #0xf        @ cache line size encoding
    mov \reg, #4            @ bytes per word
    mov \reg, \reg, lsl \tmp        @ actual cache line size
    .endm

#endif

#define ARCH_us(x) (6*x)
    .align 3
.globl sram_suspend_imi
.globl v7_cpu_resume

/* A macro about using arch timer to delay
    inputs :
    t : us to delay
    l : For different branch naming
*/
.macro arch_usdelay t, l
    ldr   r8, =ARCH_us(\t)      /*delay tms*/
    mrrc  p15, 1, r9, r10, c14
    add   r9, r9, r8            /*Target tick*/
delay_retry\l:
    isb sy
    mrrc  p15, 1, r11, r12, c14
    cmp   r11, r9
    blt   delay_retry\l         /* jump to delay_retry in case r0 is bigger (N==1) */
.endm

ENTRY(sram_suspend_imi)

#ifdef CONFIG_SUSPEND_CRC
    ldr   r1, =0xFD000000
    ldr   r3, =0x100200
    add   r2, r1, r3, lsl #1

    ldr   r0, =0x001C
    str   r0, [r2, #0x01 << 2]

    ldr   r0, =0x0340
    str   r0, [r2, #0x02 << 2]

    ldr   r0, =0x0010
    str   r0, [r2, #0x03 << 2]

    // set src address
    ldr   r5, =SRAM_CRC_START

    uxth  r0, r5
    str   r0, [r2, #0x04 << 2]

    lsrs  r0, r5, #16
    str   r0, [r2, #0x05 << 2]

    // set dst address
    ldr   r0, =0x0000
    str   r0, [r2, #0x06 << 2]
    ldr   r0, =0x0000
    str   r0, [r2, #0x07 << 2]

    // set calc size
    ldr   r5, =SRAM_CRC_SIZE

    uxth  r0, r5
    str   r0, [r2, #0x08 << 2]

    lsrs  r0, r5, #16
    str   r0, [r2, #0x09 << 2]

    // set cmd
    ldr   r0, =0x1DB7
    str   r0, [r2, #0x0A << 2]

    ldr   r0, =0x04C1
    str   r0, [r2, #0x0B << 2]

    ldr   r0, =0xFFFF
    str   r0, [r2, #0x0C << 2]

    ldr   r0, =0xFFFF
    str   r0, [r2, #0x0D << 2]

    // trigger bdma
    ldr   r0, =0x0001
    str   r0, [r2]

wait:
    ldr   r0, [r2, #0x01 << 2]
    and   r0, r0, #0x0008
    cmp   r0, #0x0008
    bne   wait

    // get crc result
    ldr   r3, =pStr_info
    ldr   r3, [r3]
    ldr   r0, [r2, #0x0D << 2]
    lsls  r1, r0, #16
    ldr   r0, [r2, #0x0C << 2]
    orr   r1, r1, r0
    str   r1, [r3, #SRAM_CRC_OFFSET]

    // flush cache
    ldr   r0, =pStr_info
    ldr   r0, [r0]
    ldr   r1, =STR_INFO_SIZE

    dcache_line_size r2, r3
    add r1, r0, r1
    sub r3, r2, #1
    bic r0, r0, r3
#ifdef CONFIG_ARM_ERRATA_764369
    ALT_SMP(W(dsb))
    ALT_UP(W(nop))
#endif
next:
    mcr p15, 0, r0, c7, c14, 1      @ clean & invalidate D line / unified line
    add r0, r0, r2
    cmp r0, r1
    blo next
    dsb st

    //flush miu pipe
    ldr   r1, =0xFD000000
    ldr   r3, =0x102200
    add   r2, r1, r3, lsl #1

    ldr   r0, =0x10
    str   r0, [r2, #0x05 << 2]

    ldr   r0, =0x11
    str   r0, [r2, #0x05 << 2]
done:
    ldr   r0, [r2, #0x10 << 2]
    and   r0, r0, #0x1000
    cmp   r0, #0x1000
    bne   done
#endif

    // 04. LPDDR2 enter self-refresh
    //wriu -w   0x1012e0,0x0000
    //wriu -w   0x101246,0xFFFE
    //wriu -w   0x101266,0xFFFF
    //wriu -w   0x101286,0xFFFF
    //wriu -w   0x1012A6,0xFFFF
    //wriu -w   0x1011E6,0x00FE
    //wait 20

    ldr   r1, =0xFD000000
    ldr   r3, =0x101200
    ldr   r4, =0x101100
    ldr   r5, =0x101000
    add   r2, r1, r3, lsl #1
    ldr   r0, =0x0000
    str   r0, [r2, #0xE0 << 1]
    ldr   r0, =0xFFFE
    str   r0, [r2, #0x46 << 1]
    ldr   r0, =0xFFFF
    str   r0, [r2, #0x66 << 1]
    str   r0, [r2, #0x86 << 1]
    str   r0, [r2, #0xA6 << 1]
    add   r2, r1, r4, lsl #1
    ldr   r0, =0x00FE
    str   r0, [r2, #0xE6 << 1]
    //delay
    arch_usdelay 1000,__LINE__

    //Pre-charge all then one refresh
    //wriu -w   0x101218  0x0400
    add   r2, r1, r3, lsl #1
    ldr   r0, =0x0400
    str   r0, [r2, #0x18 << 1]
    //wriu -b   0x101200  0x30 0x20
    ldrb  r0, [r2, #0x00]
    and   r0, r0, #0xCF
    orr   r0, r0, #0x20
    strb  r0, [r2, #0x00]
    //wriu -b   0x101201  0x1e 0x04
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xE1
    orr   r0, r0, #0x04
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x00
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xFE
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x01
    ldrb  r0, [r2, #0x01]
    orr   r0, r0, #0x01
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x00
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xFE
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x1e 0x02
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xE1
    orr   r0, r0, #0x02
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x00
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xFE
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x01
    ldrb  r0, [r2, #0x01]
    orr   r0, r0, #0x01
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x00
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xFE
    strb  r0, [r2, #0x01]
    //delay, DO NOT REMOVE THIS DELAY!!!!
    arch_usdelay 1000,__LINE__

    //wriu -w   0x101200  0x202e
    ldr   r0, =0x202e
    str   r0, [r2, #0x00 << 1]
    //wait 10
    //delay
    arch_usdelay 1000,__LINE__

    // 05. AN power down
    //wriu -b 0x101203 0xF0 0xF0
    ldrb  r0, [r2, #0x05]
    orr   r0, r0, #0xF0
    strb  r0, [r2, #0x05]
    //wriu -b 0x101000 0x08 0x08
    //wriu -b 0x101000 0x10 0x10
    add   r2, r1, r5, lsl #1
    ldrb  r0, [r2, #0x00 << 1]
    orr   r0, r0, #0x08
    strb  r0, [r2, #0x00 << 1]
    ldrb  r0, [r2, #0x00 << 1]
    orr   r0, r0, #0x10
    strb  r0, [r2, #0x00 << 1]
    //wriu -b 0x101001 0x60 0x60
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0x9F
    orr   r0, r0, #0x60
    strb  r0, [r2, #0x01]
    //wriu -b 0x101019 0x20 0x20
    //wriu -b 0x101019 0x60 0x60
    ldrb  r0, [r2, #0x31]
    and   r0, r0, #0xDF
    orr   r0, r0, #0x20
    strb  r0, [r2, #0x31]
    ldrb  r0, [r2, #0x31]
    and   r0, r0, #0x9F
    orr   r0, r0, #0x60
    strb  r0, [r2, #0x31]
    //wriu -b 0x101054 0x70 0x70
    ldrb  r0, [r2, #0xA8]
    orr   r0, r0, #0x70
    strb  r0, [r2, #0xA8]
    //wriu -b 0x101008 0x3F 0x00
    ldrb  r0, [r2, #0x10]
    and   r0, r0, #0xC0
    strb  r0, [r2, #0x10]

     // 06. power down
    //wriu -w   0x00003408 0x01
    //wriu -w   0x00003400 0x20
    // Turn-on ISO flow
    //wriu -w   0x00003406 0x01
    //wait 1
    //wriu -w   0x00003406 0x03
    //wait 1
    //wriu -w   0x00003406 0x07
    //wait 1
    //wriu -w   0x00003406 0x05
    //wait 1
    //wriu -w   0x00003406 0x01
    //wait 1
    //wriu -w   0x00003406 0x00
    //wait 1
    //wriu -w   0x00003400 0x00
    //wriu -w   0x0000341E 0x00
    // Turn-on ISO flow
    //wriu -w   0x00003406 0x01
    //wait 1
    //wriu -w   0x00003406 0x03
    //wait 1
    //wriu -w   0x00003406 0x07
    //wait 1
    //wriu -w   0x00003406 0x05
    //wait 1
    //wriu -w   0x00003406 0x01
    //wait 1
    //wriu -w   0x00003406 0x00
    //wait 1
    //---------------------------------

    ldr   r1, =0xFD000000
    ldr   r3, =0x152400
    add   r2, r1, r3, lsl #1

    // timer1 DEF:x0000 (x480/32K=36 ms)
    //ldr   r0, =0x0480
    //str   r0, [r2, #0x52 << 1]

    //[MUST] t2+t3+t4 > 55ms from scope measurment
    // timer2 DEF:x0080 (x0080/32K=4 ms)
    ldr   r0, =0x0000
    str   r0, [r2, #0x54 << 1]

    // timer3 DEF:x0010 (x8000/32K=1024 ms)
    ldr   r0, =0x0C80 // 100ms (64ms auto wakeup)
    str   r0, [r2, #0x56 << 1]

    // timer4 DEF:x0080 (x0080/32K=4 ms)
    //ldr   r0, =0xFFFF
    //str   r0, [r2, #0x58 << 1]

    // enter u3 mode
    ldr   r0, =0x0437
    str   r0, [r2, #0x50 << 1]

    //----------------------------------
start:
    ldr   r1, =0xFD000000
    ldr   r3, =0x003400
    add   r2, r1, r3, lsl #1

    // sel fro
    //ldr   r0, =0x0001
    //str   r0, [r2, #0x50 << 1]

    // power down
    ldr   r0, =0x0000
    str   r0, [r2, #0x00 << 1]

    ldr   r0, [r2, #0x1E << 1]
    bic   r0, #0x0001
    str   r0, [r2, #0x1E << 1]

    //ldr   r0, =0x0011
    //str   r0, [r2, #0x40 << 1]

rtc_iso:
    ldr   r0, =0x0001
    str   r0, [r2, #0x60 << 1]

1:
    ldr   r0, [r2, #0x62 << 1]
    and   r0, r0, 0x0001
    teq   r0, #0x0001
    bne   1b

    ldr   r0, =0x0001
    str   r0, [r2, #0x64 << 1]

2:
    ldr   r0, [r2, #0x62 << 1]
    and   r0, r0, 0x0001
    teq   r0, #0x0001
    beq   2b

    nop
    nop
    nop
    nop


ENDPROC(sram_suspend_imi)
    .ltorg

    .align
    .type sram_use_size, %object
sram_use_size:
    .long .
    .long sram_suspend_imi
    .long . - sram_suspend_imi

