/*
* sram.S- Sgs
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
    Function Code
-------------------------------------------------------------------------------*/
#include <linux/linkage.h>
#include <asm/assembler.h>
#include <asm/asm-offsets.h>
#include <asm/hardware/cache-l2x0.h>
#include "mailbox_str.h"
#include "mmu_v7.S"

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
    ldr   r7, =\reg_addr32
    ldr   r6, =\val
    strb  r6, [r7]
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

////WREG_W_MSK
.macro  WREG_W_MSK  reg, mask, val
    ldr   r7, =\reg
    ldr   r8, =\mask
    ldr   r9, =\val
    ldr   r6, [r7]
    bic   r6, r8
    orr   r6, r9
    str   r6, [r7]
.endm

////MBOX
.macro  MBOX  val
    WREG_W  0xfd200800, \val
.endm


ENTRY(sram_suspend_imi)
    MBOX SUSPEND_SRAM_0
    mov r0, #0x1 << 30
    vmsr fpexc, r0

    ldr      r1, =RESUME_C
    ldrh     r0, [r1,#0x08]
    ldrh     r2, [r1,#0x0C]
    add      r2, r2,r0,lsl #16
    mov      sp, r2

#if 0
    // Save TTBR0
    mmu_get_mmu_table_addr r0
    ldr      r1, =RESUME_C
    strh     r0, [r1,#0x0C]
    lsr      r0, r0, #16
    strh     r0, [r1,#0x08]

    mmu_table_init
    v7_dcache_flush_all __LINE__
    switch_mmu_table_to_imi
#else
    v7_dcache_flush_all __LINE__
    ////  bit[12]=0: Disable I-Cache
    ////  bit[ 2]=0: Disable D-Cache
    mrc    	p15, 0, r0, c1, c0, 0
    bic    	r0, r0, #0x1000
    bic    	r0, r0, #0x04
    mcr   	p15, 0, r0, c1, c0, 0
#endif

    WREG_B    0xFD204404, 0x04, 0x04

    //flush miu pipe
    ldr   r1, =0xFD000000
    ldr   r3, =0x102200
    add   r2, r1, r3, lsl #1

    ldr   r0, =0x10
    str   r0, [r2, #0x05 << 2]

    ldr   r0, =0x11
    str   r0, [r2, #0x05 << 2]
flush_miu_pipe_done:
    ldr   r0, [r2, #0x10 << 2]
    and   r0, r0, #0x1000
    cmp   r0, #0x1000
    bne   flush_miu_pipe_done

    // set debug flag
    MBOX SUSPEND_SRAM_0

#if 1
    // 04_I6DC_DDR_SF_Enter.txt
    //wriu -w   0x1012e0  0x0000
    WREG_W    0xFD2025C0, 0x0000

    // mask ip
    //wriu -w   0x101246  0xfffe
    //wriu -w   0x101266  0xffff
    //wriu -w   0x101286  0xffff
    //wriu -w   0x1012a6  0xffff
    //wriu -w   0x1011e6  0x00fe
    WREG_W    0xFD20248C, 0xfffe
    WREG_W    0xFD2024CC, 0xffff
    WREG_W    0xFD20250C, 0xffff
    WREG_W    0xFD20254C, 0xffff
    WREG_W    0xFD2023CC, 0x00fe

    MBOX SUSPEND_SRAM_1

    // wait 20
    arch_usdelay 20000,__LINE__

    MBOX SUSPEND_SRAM_2

    ldr   r1, =0xFD000000
    ldr   r3, =0x101200
    ldr   r4, =0x101100
    ldr   r5, =0x101000
    add   r2, r1, r3, lsl #1
    ldr   r0, =0x0000

    // Pre-charge all then one refresh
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

    MBOX SUSPEND_SRAM_3

    //wriu -b   0x101201  0x01 0x00
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xFE
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x01

    MBOX SUSPEND_SRAM_4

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

    MBOX SUSPEND_SRAM_5

    ldrb  r0, [r2, #0x01]
    orr   r0, r0, #0x01
    strb  r0, [r2, #0x01]
    //wriu -b   0x101201  0x01 0x00
    ldrb  r0, [r2, #0x01]
    and   r0, r0, #0xFE
    strb  r0, [r2, #0x01]

    //Software need wait 1us here; but TV tool script flow no need
    arch_usdelay 1000,__LINE__

    MBOX SUSPEND_SRAM_6

    //Enter self-refresh
    //wriu -w   0x101200  0x202e
    ldr   r0, =0x202e
    str   r0, [r2, #0x00 << 1]

    // wait 1
    arch_usdelay 1000,__LINE__

    // 05_I6DC_AN_PowerDown
    //stop power
    //wriu -b 0x101203 0xF0 0xF0
    WREG_W_MSK 0xFD202404, 0xF000, 0xF000

    //wriu -b 0x101000 0x08 0x08 //set gpio_mode 1'b1
    WREG_W_MSK 0xFD202000, 0x08, 0x08

    //wriu -b 0x101000 0x10 0x10 // sel gpio mode
    WREG_W_MSK 0xFD202000, 0x10, 0x10

    //wriu -b 0x101001 0x60 0x60 // sel gpio = 1
    WREG_W_MSK 0xFD202000, 0x6000, 0x6000

    //wriu -b 0x10107d 0xff 0xff // SEL_GPIO_PAD
    WREG_W_MSK 0xFD2020F8, 0xff00, 0xff00

    //wriu -b 0x101019 0x20 0x20 //set gpio_dft_mode 1'b1
    WREG_W_MSK 0xFD202030, 0x2000, 0x2000

    //wriu -b 0x101019 0x60 0x60 // sel gpio_dft_mode
    WREG_W_MSK 0xFD202030, 0x6000, 0x6000

    MBOX SUSPEND_SRAM_7

    //wriu -b 0x101054 0x70 0x70
    ldrb  r0, [r2, #0xA8]
    orr   r0, r0, #0x70
    strb  r0, [r2, #0xA8]
    //wriu -b 0x101008 0x3F 0x00
    ldrb  r0, [r2, #0x10]
    and   r0, r0, #0xC0
    strb  r0, [r2, #0x10]

    MBOX SUSPEND_SRAM_8

    //riu_w 0x1020 0x7d bit[0] = 0   //clk mid default is 0,  xtal, do not change it
    WREG_W_MSK 0xFD2041F4, 0x0001, 0x0000
    //run in imi , do not jump back to Kernel
    //****suspend switch*****//
    //riu_w 0x1038 0x17 bit[4] = 0  // arb -> 12M
    WREG_W_MSK 0xFD20705C, 0x10, 0x00
    //riu_w 0x1038 0x01 - bit[4] = 0  // mcu -> 12M
    WREG_W_MSK 0xFD207004, 0x10, 0x00
    //riu_w 0x1022 0x1 bit[7] = 0
    WREG_W_MSK 0xFD204404, 0x80, 0x00
    //riu_w 0x1020 0x7c bit[0] = 0  //clk slow
    WREG_W_MSK 0xFD2041F0, 0x0001, 0x0000

    MBOX SUSPEND_SRAM_9

    //wriu -b 0x10108b 0x02 0x02 //[9] treeLDO PD
    WREG_W_MSK  0xFD202114, 0x0200, 0x0200
    //wriu -b 0x101033 0x40 0x40 //[15:14] Master PLL pd
    WREG_W_MSK  0xFD202064, 0x4000, 0x4000
    //wriu -b 0x101033 0x80 0x80 //[15:14] SlavePLL pd
    WREG_W_MSK  0xFD202064, 0x8000, 0x8000

    //wriu -b 0x10107e 0x1f 0x1f //[5]/[4:1]ddr_test for enb_open_det/pd_io_lsh
    WREG_W_MSK 0xFD2020FC, 0x1F, 0x1F
    //wriu -b 0x101092 0xff 0xff //dll_sum0_1 & dll_sum0_0 for pd_io_lsh_mclk & dq
    WREG_W_MSK 0xFD202124, 0xFF, 0xFF

    MBOX SUSPEND_SRAM_A
#endif

#if defined(CONFIG_SS_PM_AOV)
    ldr   r1, =0xFD000000
    ldr   r3, =0x101e00
    add   r2, r1, r3, lsl #1
    ldr   r0, [r2, #0x48 << 2]
    and   r0, r0, #0x30
    cmp   r0, #0x20
    beq qfn128
    cmp   r0, #0x10
    beq qfn88
    b .
qfn128:
    ///Customization///
    //set gpio0 to gpio mode 0x103e6a [3] =1
    WREG_W_MSK    0xFD207CD4, 0x0008 0x0008
    //set gpio0 to output low 0x103e6a [1] =0
    WREG_W_MSK    0xFD207CD4, 0x0002 0x0000
    //set gpio0 to oen 0x103e6a [2] =0
    WREG_W_MSK    0xFD207CD4, 0x0004 0x0000
    b .
qfn88:
    //set spi_cz to gpio mode 0x103e12 [3] =1
    WREG_W_MSK    0xFD207C24, 0x0008 0x0008
    //set spi_cz to output low 0x103e12 [1] =0
    WREG_W_MSK    0xFD207C24, 0x0002 0x0000
    //set spi_cz to oen 0x103e12 [2] =0
    WREG_W_MSK    0xFD207C24, 0x0004 0x0000
    b .
#endif

wait_event:
    MBOX SUSPEND_SRAM_F
    wfi
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    MBOX WAKEUP_SRAM_0

    ldr r1, =0xfd2008B4
    ldr r2, [r1, #0x0]
    add r2,r2,#1
    str r2 ,[r1]
    nop
    nop
    nop
    b     human_detection

.LTORG
human_detection:

    // latch audio-in end address
    //WREG_W  0xFD2A0BE4, 0xc020
    //WREG_W  0xFD2A0BE4, 0x4020

    MBOX WAKEUP_SRAM_3
    // ldr      r5, =0xF9008000 //run_lib and enable pll
    // blx r5
#if 1
    // 10b_I6DC_NTC_DDR3L_1Gb_16b_CL14_2133M_QFN88_EVB_F6_SS_20240711.txt
    //swch 4
    //================================================
    // Start MIU init !!!
    //================================================
    WREG_W    0xFD20243C, 0x0c00
    WREG_W    0xFD20243C, 0x0c01
    WREG_W    0xFD20248C, 0xfffe
    WREG_W    0xFD2024CC, 0xffff
    WREG_W    0xFD20250C, 0xffff
    WREG_W    0xFD20254C, 0xffff
    WREG_W    0xFD20220C, 0xffff
    WREG_W    0xFD20224C, 0xffff
    WREG_W    0xFD2023CC, 0xfffe
    WREG_W    0xFD2020F0, 0x0001
    //----------------------
    //set DDRPLL0 = 2133MHZ
    //----------------------
    WREG_W    0xFD20206C, 0x0400
    WREG_W    0xFD202068, 0x2004
    WREG_W    0xFD202114, 0x0001 //[9]ddr_tree_ldo_pd
    WREG_W    0xFD202118, 0x0800 //[11]ddrpll_test for ddrpll_reg_pd
    WREG_W    0xFD202060, 0x67d7
    WREG_W    0xFD202064, 0x001a
    // wait 1 //1ms
    arch_usdelay 1000, __LINE__
    WREG_W    0xFD202044, 0x0004
    WREG_W    0xFD202058, 0x0114
    //---------------------------
    //set DDR3_16_8X_CL14_2133
    //---------------------------
    WREG_W    0xFD202404, 0xf3a3 //[15:13]cko/adr/dq/cke_oenz; [9:8]:8x=2'b11,4x=2'b10
    WREG_W    0xFD202408, 0x000f //[4:0]rd timing; [6]1cmd_mode
    WREG_W    0xFD20240C, 0x1640 //[10:8]tCKE; [7:0]tREFI
    WREG_W    0xFD202410, 0x24ee //[13:8]tRAS; [7:4]tRP; [3:0]tRCD
    WREG_W    0xFD202414, 0x3287 //[14:8]tRC; [7:4]tRTP; [3:0]tRRD
    WREG_W    0xFD202418, 0xe80a //[15:12]tRTW; [11:8]tWTR; [7:4]tWR; [3:0]tWL
    WREG_W    0xFD20241C, 0xc0ab //[14:12]tCCD; [10:0]tRFC
    WREG_W    0xFD202420, 0x1124 //MR0
    WREG_W    0xFD202424, 0x4004 //MR1
    WREG_W    0xFD202428, 0x8028 //MR2
    WREG_W    0xFD20242C, 0xc000 //MR3
    WREG_W    0xFD202450, 0x0050 //[8:4]odtm_dly
    WREG_W    0xFD202644, 0x0003
    WREG_W    0xFD202680, 0x0e0e //tRP; tRCD
    WREG_W    0xFD202684, 0x0724 //tRRD; tRAS
    WREG_W    0xFD202688, 0x3208 //tRC; tRTP
    WREG_W    0xFD20268C, 0x100a //tWR; tWL
    WREG_W    0xFD202690, 0x0e08 //tRTW; tWTR
    WREG_W    0xFD202694, 0x0604 //tCKE; tCCD
    WREG_W    0xFD202698, 0x052a //tRTS; tFAW
    WREG_W    0xFD20269C, 0x00ab //tRFC
    WREG_W    0xFD2026A0, 0xe000 //tRFCpb
    WREG_W    0xFD2026A4, 0x0000
    WREG_W    0xFD2026A8, 0x0e00 //tRPpb
    WREG_W    0xFD202700, 0x0040
    WREG_W    0xFD20270C, 0x0000
    WREG_W    0xFD2027FC, 0x0000
    WREG_W    0xFD2022C0, 0x0000
    WREG_W    0xFD2022C4, 0x0000
    WREG_W    0xFD2022C8, 0x0000
    WREG_W    0xFD2022CC, 0x0030
    WREG_W    0xFD2022D0, 0x5000
    WREG_W    0xFD202004, 0xaaaa
    WREG_W    0xFD202008, 0x0080
    WREG_W    0xFD202014, 0x0077 //[10:8]cke0_skew; [3:0]clkph_cke0
    WREG_W    0xFD20201C, 0x008b //[5:1]dqsm_dly
    WREG_W    0xFD20205C, 0x1111 //ddrpll_region_sel
    WREG_W    0xFD202070, 0x0077 //clkph_dqs1_dqs0_dq1_dq0
    WREG_W    0xFD202074, 0x6067 //clkph_cmd/dqsm/clk
    WREG_W    0xFD202078, 0x9511 //[15]odtm_align_dqsm_en; [14:12]cmd1_skew; [11:8]dqs_skew; [6:4]dqsm1_skew; [2:0]dqsm0_skew
    WREG_W    0xFD20207C, 0x9055 //[15]new_skew_sel_en; [14:12]cko_skew; [10:8]cmd0_skew; [7:4]dq_skew; [3:0]oen_skew
    WREG_W    0xFD202090, 0x0077 //clkph_dqs3_dqs2_dq3_dq2
    WREG_W    0xFD202094, 0x6060
    WREG_W    0xFD202098, 0x0011 //odtm23_skew
    WREG_W    0xFD20209C, 0x0011 //odtm01_skew
    WREG_W    0xFD2020A0, 0x1111
    WREG_W    0xFD2020A4, 0x0000
    WREG_W    0xFD2020D8, 0x0808
    WREG_W    0xFD2020DC, 0x0808
    WREG_W    0xFD2020E8, 0x0404 //trig_level1_0
    WREG_W    0xFD2020EC, 0x0404 //trig_level3_2
    WREG_W    0xFD2020F4, 0x0008 //[3:0]ddr_eco_0 for vref_pd
    WREG_W    0xFD2020FC, 0x002e //[5]/[4:1]ddr_test for enb_open_det/pd_io_lsh
    //wriu -w   0x10107e  0x0020	//[5]/[4:1]ddr_test for enb_open_det/pd_io_lsh
    WREG_W    0xFD202124, 0x0077 //dll_sum0_1 & dll_sum0_0 for pd_io_lsh_mclk & dq
    //wriu -w   0x101092  0x0000	//dll_sum0_1 & dll_sum0_0 for pd_io_lsh_mclk & dq
    WREG_W    0xFD202128, 0x1311 //1/2 kcode offset1_0
    WREG_W    0xFD20212C, 0x0000 //1/2 kcode offset3_2
    WREG_W    0xFD202140, 0x6760 //dq_deskew_03_00
    WREG_W    0xFD202144, 0x8685 //dq_deskew_07_04
    WREG_W    0xFD202148, 0x5444 //dq_deskew_11_08
    WREG_W    0xFD20214C, 0x6675 //dq_deskew_15_12
    WREG_W    0xFD202150, 0x1111
    WREG_W    0xFD202154, 0x1111
    WREG_W    0xFD202158, 0x1111
    WREG_W    0xFD20215C, 0x1111
    //wriu -w   0x1010b0  0x3802     //[15:8]sel_zq; [7:0]sel_vref initial=0x3802
    WREG_W    0xFD20216C, 0x0000
    WREG_W    0xFD202170, 0x5555 //reg_oen_dqx_skew
    WREG_W    0xFD202174, 0x0555 //reg_oenX_skew
    WREG_W    0xFD202178, 0x0555 //reg_dqsX_skew
    WREG_W    0xFD20217C, 0x0555 //reg_dqX_skew
    WREG_W    0xFD2021A0, 0x5555 //sel_mclk1x_skew_0_dqX
    WREG_W    0xFD2021A4, 0x5555
    WREG_W    0xFD2021A8, 0x5555
    WREG_W    0xFD2021AC, 0x5555
    WREG_W    0xFD2021B0, 0x0055
    WREG_W    0xFD2021C0, 0x5555
    WREG_W    0xFD2021C4, 0x5555
    WREG_W    0xFD2021C8, 0x5555
    WREG_W    0xFD2021CC, 0x5555
    WREG_W    0xFD2021D0, 0x0055
    //=====================================================================
    // inivec setting start
    //=====================================================================
    //-----------------
    //program DLL
    //-----------------
    WREG_W    0xFD2020C4, 0x007f
    WREG_W    0xFD2020C8, 0xf000
    WREG_W    0xFD2020C0, 0x00cb
    WREG_W    0xFD2020C0, 0x00cf
    WREG_W    0xFD2020C0, 0x00cb
    WREG_W    0xFD2020C0, 0x00c3
    WREG_W    0xFD2020C0, 0x00cb
    WREG_W    0xFD2020C0, 0x00c3
    WREG_W    0xFD2020C0, 0x00cb
    WREG_W    0xFD2020C0, 0x00c2
    WREG_W    0xFD2020C0, 0x00c0
    WREG_W    0xFD2020C0, 0x33c8
    WREG_W    0xFD2020E0, 0x0000
    WREG_W    0xFD202130, 0x0000
    WREG_W    0xFD202134, 0x0000
    WREG_W    0xFD202120, 0xf0f1
    WREG_W    0xFD2020E0, 0x0800
    //---------------------------
    //program dig general setting
    //---------------------------
    WREG_W    0xFD202458, 0x8021
    WREG_W    0xFD2025F8, 0x951a
    WREG_W    0xFD2024A4, 0xffff
    WREG_W    0xFD2024E4, 0xffff
    WREG_W    0xFD202524, 0xffff
    WREG_W    0xFD202564, 0xffff
    WREG_W    0xFD202224, 0xffff
    WREG_W    0xFD202264, 0xffff
    //---------------------
    // Default BW setting
    //---------------------
    WREG_W    0xFD202480, 0x8015
    WREG_W    0xFD2024C0, 0x8015
    WREG_W    0xFD202500, 0x8015
    WREG_W    0xFD202540, 0x8015
    WREG_W    0xFD202200, 0x8015
    WREG_W    0xFD202240, 0x8015
    //---------------------------
    //program ana general setting
    //---------------------------
    WREG_W    0xFD202114, 0x0001
    WREG_W    0xFD2020E0, 0x0800
    //drv=8
    WREG_W    0xFD2020B0, 0x0000 //[11:8]drvp_cs & [3:0]drvn_cs
    WREG_W    0xFD2020B4, 0x0000 //drvp_dq_h/dqs_h/drvn_dq_h/dqs_h
    WREG_W    0xFD2020B8, 0x0000 //drvn_clk/cmd/dq/dqs
    WREG_W    0xFD2020BC, 0x0000 //drvp_clk/cmd/dq/dqs
    WREG_W    0xFD2021BC, 0x7575 //[14][13][12][10][8]drvp4_cs/clk/cmd/dq/dqs & [6][5][4][2][0]drvn4_cs/clk/cmd/dq/dqs
    WREG_W    0xFD202034, 0x8000 //analog odt off
    WREG_W    0xFD202038, 0x0020
    WREG_W    0xFD202010, 0x0000 //[5:0]rx_en
    //-----------
    // DQSM RST
    //-----------
    WREG_W    0xFD20203C, 0x0005
    WREG_W    0xFD20203C, 0x000f
    WREG_W    0xFD20203C, 0x0005
    WREG_W    0xFD20243C, 0x8c01
    //---------------------------
    //Release miu SW reset
    //---------------------------
    WREG_W    0xFD20243C, 0x8c00
    //---------------------------
    //disable GPIO
    //---------------------------
    WREG_W    0xFD202000, 0x6018
    WREG_W    0xFD202000, 0x6018 //[14:13]gpio_mode; [4]gpio_mode; [3]gpio_oenz
    WREG_W    0xFD202030, 0x6000 //[14:13]gpio_mode_dft/gpio_oenz_dft
    WREG_W    0xFD2020F8, 0xff00 //[15:8]gpio_pad
    WREG_W    0xFD2020A8, 0xc070 //[6:4]atop_pd
    // wait 1 //1us
    arch_usdelay 1000, __LINE__
    //-----------
    // DQSM RST
    //-----------
    WREG_W    0xFD20203C, 0x0005
    WREG_W    0xFD20203C, 0x000f
    WREG_W    0xFD20203C, 0x0005
    //---------------------------
    //select Mapping
    //---------------------------
    //wriu -w   0x101000  0x000b
    WREG_W    0xFD202000, 0x6018 //[3]gpio_oenz; [2:0]pkg_sel
    WREG_W    0xFD202400, 0x0000
    //---------------------
    // begin init DRAM
    //---------------------
    //-----Wait 200us, (keep DRAM RESET = 0)-----
    // wait 1 //200us
    arch_usdelay 1000, __LINE__
    WREG_W    0xFD202400, 0x0008
    WREG_W    0xFD202400, 0x000c
    //-----Wait 500us, (keep DRAM RESET = 1 , CKE = 0)-----
    // wait 1 //500us
    arch_usdelay 1000, __LINE__
    WREG_W    0xFD202400, 0x000e
    //-----Wait tXPR=400ns-----
    // wait 1 //400ns
    arch_usdelay 1000, __LINE__
    //--------Initial DRAM start here!!!
    WREG_W    0xFD202400, 0x000f
    //-----Wait init done-----
    //wait 1 //15 us
    //wriu -w 0x101200 0x000e // re-init
    //wriu -w 0x101200 0x000f //
    //-----Wait init done-----
    // wait 1 //5us
    arch_usdelay 1000, __LINE__
    //-----------
    // DQSM RST
    //-----------
    WREG_W    0xFD20203C, 0x0005
    WREG_W    0xFD20203C, 0x000f
    WREG_W    0xFD20203C, 0x0005
    //-------------------------
    // unmask bist
    //-------------------------
    WREG_W    0xFD20248C, 0x7ffe
    WREG_W    0xFD2023CC, 0xfffa
    WREG_W    0xFD2025FC, 0xa0e1
    WREG_W    0xFD2025FC, 0x80e1
    WREG_W    0xFD2025E0, 0x0000

    //-------------------------
    // unmask all
    //-------------------------
    WREG_W    0xFD20248C, 0x0000
    WREG_W    0xFD2024CC, 0x0000
    WREG_W    0xFD20250C, 0x0000
    WREG_W    0xFD20254C, 0x0000
    WREG_W    0xFD20220C, 0x0000
    WREG_W    0xFD20224C, 0x0000
    WREG_W    0xFD2023CC, 0x0000
    WREG_W    0xFD20243C, 0x8c08

    MBOX 0xA001

    // 11_I6DC_DDR3_SF_Enter.txt
    // [DDR3][enter]
    WREG_W 0xFD2025C0, 0x0000

    //<MIU0>
    WREG_W 0xFD20248C, 0xfffe
    WREG_W 0xFD2024CC, 0xffff
    WREG_W 0xFD20250C, 0xffff
    WREG_W 0xFD20254C, 0xffff
    WREG_W 0xFD2023CC, 0x00fe
    //wait  20
    arch_usdelay 20000,__LINE__

    //<MIU0>
    //---------------------------
    //Pre-charge all then one refresh
    //---------------------------
    WREG_W 0xFD202430, 0x0400
    //wriu -b   0x101200  0x30 0x20 //[05]   : reg_auto_ref_off  = 1
                                    //[04]   : reg_odt           = 0
    WREG_W_MSK 0xFD202400, 0x30, 0x20
    //wriu -b   0x101201  0x1e 0x04 //[12:9] : reg_single_cmd    = 2 (precharege)
    WREG_W_MSK 0xFD202400, 0x1E00, 0x0400
    //wriu -b   0x101201  0x01 0x00 //[8]    : reg_single_cmd_en = 0
    WREG_W_MSK 0xFD202400, 0x0100, 0x0000
    //wriu -b   0x101201  0x01 0x01 //[8]    : reg_single_cmd_en = 1
    WREG_W_MSK 0xFD202400, 0x0100, 0x0100
    //wriu -b   0x101201  0x01 0x00 //[8]    : reg_single_cmd_en = 0
    WREG_W_MSK 0xFD202400, 0x0100, 0x0000
    //wriu -b   0x101201  0x1e 0x02 //[12:9] : reg_single_cmd    = 1 (refresh)
    WREG_W_MSK 0xFD202400, 0x1E00, 0x0200
    //wriu -b   0x101201  0x01 0x00 //[8]    : reg_single_cmd_en = 0
    WREG_W_MSK 0xFD202400, 0x0100, 0x0000
    //wriu -b   0x101201  0x01 0x01 //[8]    : reg_single_cmd_en = 1
    WREG_W_MSK 0xFD202400, 0x0100, 0x0100
    //wriu -b   0x101201  0x01 0x00 //[8]    : reg_single_cmd_en = 0
    WREG_W_MSK 0xFD202400, 0x0100, 0x0000

    //Software need wait 1us here; but TV tool script flow no need
    arch_usdelay 1000,__LINE__

    //---------------------------
    //Enter self-refresh
    //---------------------------
    WREG_W 0xFD202400, 0x202e

    //wait  1
    arch_usdelay 1000,__LINE__
    // [DDR3][enter self refresh]

    MBOX 0xA002

    // 12_I6DC_AN_PowerUp.txt
    //swch 4
    ///////////////////////////////////////////////////////////////////////////
    //Stop power
    ///////////////////////////////////////////////////////////////////////////
    //Not sel gpio mode
    //wriu -b 0x101000 0x08 0x08  // GPIO OENZ = 1
    WREG_W_MSK 0xFD202000, 0x08, 0x08
    //wriu -b 0x101000 0x10 0x00  // SEL_GPIO = 0
    WREG_W_MSK 0xFD202000, 0x10, 0x00
    //wriu -b 0x101001 0x60 0x00  // SEL_GPIO = 0
    WREG_W_MSK 0xFD202000, 0x6000, 0x0000
    //wriu -b 0x10107d 0xff 0x00 // SEL_GPIO_PAD
    WREG_W_MSK 0xFD2020F8, 0xff00, 0x0000
    //wriu -b 0x101019 0x20 0x20  // GPIO_DFT_OENZ = 1
    WREG_W_MSK 0xFD202030, 0x2000, 0x2000
    //wriu -b 0x101019 0x60 0x20  // SEL_GPIO_DFT = 0
    WREG_W_MSK 0xFD202030, 0x6000, 0x2000

    //wait  1
    arch_usdelay 1000,__LINE__

    //Disable OENZ
    //wriu -b 0x101203 0xf0 0x00
    WREG_W_MSK 0xFD202404, 0xF000, 0x0000

    //ATOP_PD on
    //wriu -b 0x101054 0x70 0x00
    WREG_W_MSK 0xFD2020A8, 0x70, 0x00

    //rx enable
    //wriu -b 0x101008 0x3f 0x3f //DDR3
    WREG_W_MSK 0xFD202010, 0x3F, 0x3F

    //-----------
    // DQSM RST
    //-----------
    //<MIU0>
    WREG_W 0xFD20203C, 0x0005
    WREG_W 0xFD20203C, 0x000f
    WREG_W 0xFD20203C, 0x0005

    MBOX 0xA003

    // 13_I6DC_DDR3_SF_Exit.txt
    //---------------------------
    //Exit self-refresh
    //---------------------------
    //wriu -b   0x101201  0x20 0x00 //[13]   : reg_self_refresh  = 0
    WREG_W_MSK 0xFD202400, 0x2000, 0x0000
    //wriu -w   0x1011e6  0x00fe
    WREG_W    0xFD2023CC, 0x00FE

    //Software need wait 1us here; but TV tool script flow no need
    arch_usdelay 1000,__LINE__

    //------------------------------------------
    //Insert Refresh cmd & Trun on auto-refresh
    //------------------------------------------
    //wriu -b   0x101201  0x1e 0x02 //[12:9] : reg_single_cmd    = 1 (refresh)
    WREG_W_MSK 0xFD202400, 0x1E00, 0x0200
    //wriu -b   0x101201  0x01 0x00 //[8]    : reg_single_cmd_en = 0
    WREG_W_MSK 0xFD202400, 0x0100, 0x0000
    //wriu -b   0x101201  0x01 0x01 //[8]    : reg_single_cmd_en = 1
    WREG_W_MSK 0xFD202400, 0x0100, 0x0100
    //wriu -b   0x101201  0x01 0x00 //[8]    : reg_single_cmd_en = 0
    WREG_W_MSK 0xFD202400, 0x0100, 0x0000
    //wriu -b   0x101200  0x30 0x00 //[05]   : reg_auto_ref_off  = 0
                                  //[04]   : reg_odt           = 0
    WREG_W_MSK 0xFD202400, 0x30, 0x00

    //wait  5
    arch_usdelay 5000,__LINE__

    //---------------------------
    //Enable ODT
    //---------------------------
    //wriu -b   0x101200  0x10 0x00 //[04]   : reg_odt           = 1
    WREG_W_MSK 0xFD202400, 0x10, 0x00

    //wait  5
    arch_usdelay 5000,__LINE__

    //-------------------------
    // unmask all
    //-------------------------
    //wriu -w 0x10121e  0x8c08 //DC : [3]for mi2ip handshake enable
    WREG_W    0xFD20243C, 0x8c08

    // CLEAR above mark by jim
    //wriu -w   0x101246  0x0000
    //wriu -w   0x101266  0x0000
    //wriu -w   0x101286  0x0000
    //wriu -w   0x1012A6  0x0000
    //wriu -w   0x1011e6  0x0000
    WREG_W    0xFD20248C, 0x0000
    WREG_W    0xFD2024CC, 0x0000
    WREG_W    0xFD20250C, 0x0000
    WREG_W    0xFD20254C, 0x0000
    WREG_W    0xFD2023CC, 0x0000


    //****resume switch*****//
    //riu_w 0x1038 0x17 bit[4] = 1  // arb -> 266M
    WREG_W_MSK 0xFD20705C, 0x10, 0x10
    //riu_w 0x1038 0x01 - bit[4] = 1  // mcu -> 432M
    WREG_W_MSK 0xFD207004, 0x10, 0x10
    //riu_w 0x1022 0x1 bit[7] = 1 //L3 to ddrpll
    WREG_W_MSK 0xFD204404, 0x80, 0x80
    //riu_w 0x1020 0x7c bit[0] = 1
    WREG_W_MSK 0xFD2041F0, 0x0001, 0x0001
#endif
    MBOX WAKEUP_SRAM_4

low_pwr_resume:
    MBOX WAKEUP_SRAM_5
    nop
    nop
    nop
    nop
    v7_dcache_flush_all __LINE__

    MBOX    WAKEUP_SRAM_7

    // switch mmu table back to saved miu address
    ldr      r1, =RESUME_C
    ldrh     r0, [r1,#0x08]
    ldrh     r2, [r1,#0x0C]
    add      r2, r2,r0,lsl #16
    switch_mmu_table_to_miu r2

    MBOX    WAKEUP_SRAM_8

    ldr      r1, =RESUME_C
    ldrh     r0, [r1,#0x00]
    ldrh     r4, [r1,#0x04]
    add      r4, r4,r0,lsl #16

    MBOX    WAKEUP_SRAM_9

    bx r4  //jump to sram_resume_imi

ENDPROC(sram_suspend_imi)
.ltorg
