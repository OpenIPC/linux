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

#define ARCH_us(x) (6*x)
    .align 3
.globl sram_suspend_imi
.globl v7_cpu_resume

#define RESUME_C  0xFD200804

/* A macro about using arch timer to delay
    inputs :
    t : us to delay
    l : For different branch naming
*/
.macro arch_usdelay t, l
    ldr   r8, =ARCH_us(\t)      /* delay tms */
    mrrc  p15, 0, r9, r10, cr14
    adds  r9, r9, r8            /* Target tick */
    adc   r10, r10, #0x00       /* Add with carry instruction */
delay_retry\l:
    isb sy
    mrrc  p15, 0, r11, r12, cr14
    cmp   r12, r10              /* compare MSB part*/
    blt   delay_retry\l         /* jump to delay_retry in case r10 is bigger (N==1) */
    cmp   r11, r9               /* compare LSB part*/
    blt   delay_retry\l         /* jump to delay_retry in case r9 is bigger (N==1) */
.endm

////WREG
.macro  WREG    reg_addr32, vall
        ldr     r7, =\reg_addr32
        ldr     r6, =\vall
        str     r6, [r7]
        b 1011f
        .ltorg
1011:
.endm

////RREG_B
.macro  RREG_B  ret, reg
    ldr   r7, =\reg
    ldrb  \ret, [r7]
.endm

////RREG_W
.macro  RREG_W  ret, reg
    ldr   r7, =\reg
    ldr   \ret, [r7]
.endm

////WREG_E
.macro  WREG_E  reg_addr32, val
        ldr     r7, =\reg_addr32
        ldr     r6, =\val
        strb    r6, [r7]
.endm



////WREG_B
.macro  WREG_B  reg, mask, val
    ldr   r7, =\reg
    ldr   r8, =\mask
    ldr   r9, =\val
    ldrb  r6, [r7]
    bic   r6, r8
    orr   r6, r9
    strb  r6, [r7]
.endm

////WREG_W
.macro  WREG_W  reg, val
    ldr   r6, =\reg
    ldr   r7, =\val
    str   r7, [r6]
.endm

////MBOX
.macro  MBOX  val
    WREG_W  0xfd200800, \val
.endm

////MMUSET
.macro	MMUSET
1016:
        str     r3, [r2], #4
        add     r3, r3, #0x00100000
        subs    r4, r4, #1
        cmp     r4, #0
        bne     1016b
.endm


ENTRY(sram_suspend_imi)

#if 0
// DDR enter self-refresh
// Pre-charge all then one refresh
// Enter self-refresh
// AN power down
// ETH power down
// IDAC_PLL power down
// LPLL power down
// SATA power down
// check Wakeup Source
// UPLL_0 power down
// USB2.0 P1 power down
// MIPIRX
// AUDIO power down
// set ckg_mcu to xtali
// switch L3 bridge clock to xtal
// switch MIU clock to xtal(12MHz)[bit4=0]
// miupll power down
// armpll power down
// MPLL power down
#endif


#if 1
    //**********cpu to xtal
    //switch L3 bridge clock to xtal
    WREG_B  0xfd204404, 0x04, 0x04  //wriu -b   0x101203 0xF0 0xF0

    //switch MIU clock to xtal(12MHz)[bit4=0]
    // WREG_E    0xFD20705C, 0x08
    //power down=1 //switch MIU clock to xtal[bit4=0]
    WREG_B  0xfd20705C, 0x00, 0x00

    WREG_W  0xfd200800, 0x332A

    // miupll power down
    //wriu    0x00103103 0x01
    //WREG_B  0xFD206205, 0x01, 0x01

    // set debug flag
     WREG_W  0xfd200800, 0x332B

    //armpll power down
    //switch ARM clock from xtal(12MHz) to ARM PLL
    WREG_W  0xfd2041F0, 0x0
    //**********cpu to xtal end
 #endif
    WREG_W  0xfd200800, 0x2222

    RREG_W  r0, 0xFD006050
    ldr   r1, =0xfd200860
    str   r0, [r1]
    RREG_W  r0, 0xFD006054
    ldr   r1, =0xfd200864
    str   r0, [r1]

    bl      human_detection //test


#if 0
wait_event:
    MBOX    0x5007

    wfi
    nop
    nop
    nop
    beq     human_detection

#endif


//---[human detection]
human_detection:
    WREG_W  0xFD200800, 0x3333
    ldr      r1, =RESUME_C
    ldrh     r0, [r1,#0x08]
    ldrh     r2, [r1,#0x0C]
    add      r2, r2,r0,lsl #16
    mov      sp, r2
    WREG_W  0xFD200800, 0x3341

    ldr      r1, =RESUME_C
    ldrh     r0, [r1,#0x00]
    ldrh     r4, [r1,#0x04]
    add      r4, r4,r0,lsl #16
    WREG_W  0xFD200800, 0x3342
    ldr      r5, =0xF9005000
    blx r5
    WREG_W  0xFD200800, 0x3343

//--- [LOW POWER MODE RESUME] ---
low_pwr_resume:
    MBOX    0xA111
    nop
    nop
    nop
    nop
    MBOX    0xA008

    bx r4  //jump to sram_resume_imi


ENDPROC(sram_suspend_imi)
.ltorg
