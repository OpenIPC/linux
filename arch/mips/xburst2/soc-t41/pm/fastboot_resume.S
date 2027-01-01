/*
 * T41 resume from suspend to RAM.
 *
 * load_func_to_rtc_ram() copies this code to the start of the RTC memory
 * (0xb0004000), which keeps its contents while the rest of the chip is off,
 * and stores the registers to restore behind it (struct store_regs at
 * 0xb0004e00).  After the wake-up the code starts at fastboot_resume_start
 * with the PLLs, the DDR controller and its PHY in their reset state and the
 * DRAM in self-refresh.  It brings them back and jumps to
 * store_regs.resume_pc, which is in DRAM.
 *
 * The code runs at an address it is not linked for, so it branches relative
 * to the PC only.  It uses no stack: rtc_ram_write_disable() protects the
 * RTC memory before the chip sleeps, so nothing may depend on writing there.
 * Main code keeps its state in s0-s7, the helpers use a0-a3, t0-t3, v0 and v1
 * and do not call each other.
 *
 * With the console on UART1 it prints a letter before each step:
 *   R started, P PLLs, D DDR PHY, C DDR controller, S leaving self-refresh,
 *   T DDR training, t training timed out, K jump to the kernel
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <asm/asm.h>
#include <asm/regdef.h>
#include "fastboot_resume.h"

#define STORE_REGS	0xb0004e00

#define CPM_BASE	0xb0000000
#define CPCCR		0x00
#define CPPCR		0x0c
#define CPAPCR		0x10
#define CPMPCR		0x14
#define CLKGR0		0x20
#define CLKGR1		0x28
#define DDRCDR		0x2c
#define CPCSR		0xd4
#define CPVPCR		0xe0
#define PLL_EN		(1 << 0)
#define PLL_ON		(1 << 3)
#define CLKGR0_UART1	(1 << 15)
#define CLKGR1_OST	(1 << 11)
#define DDRCDR_CE	(1 << 29)
#define DDRCDR_BUSY	(1 << 28)

#define RTC_BASE	0xb0003000
#define RTCCR		0x00
#define RTCCR_WRDY	(1 << 7)
#define WENR		0x3c
#define WENR_MAGIC	0xa55a
#define WKUPPINCR	0x48
#define BUFFEREN_CORE	(1 << 21)

#define PHY_BASE	0xb3011000
#define PHY_RST		0x000
#define PHY_MEM_CFG	0x004
#define PHY_TRAINING	0x008
#define PHY_CL		0x014
#define PHY_AL		0x018
#define PHY_CWL		0x01c
#define PHY_DQ_WIDTH	0x034
#define PHY_PLL_FBDIVL	0x140
#define PHY_PLL_FBDIVH	0x144
#define PHY_PLL_PDIV	0x148
#define PHY_PLL_CTRL	0x14c
#define PHY_PLL_PD	(1 << 3)
#define PHY_PLL_LOCK	0x180
#define PHY_CALIB_DONE	0x184

#define APB_BASE	0xb3012000
#define DWCFG		0x00
#define DFI_INIT_START	(1 << 3)
#define DWSTATUS	0x04
#define PREGPRO		0x6c

#define DDRC_BASE	0xb34f0000
#define DSTATUS		0x00
#define DSTATUS_SREF	(1 << 2)
#define DCFG		0x08
#define DCTRL		0x10
#define DCTRL_CKE	(1 << 1)
#define DCTRL_SREF	(1 << 5)
#define DASR_CNT	0x28
#define DASR_EN		0x30
#define DREFCNT		0x38
#define HREGPRO		0xd8

#define CCU_BASE	0xb2200000
#define CCU_MSCR	0x60
#define CCU_CFCR	0xfe0

#define OST_BASE	0xb2000000
#define OSTCCR		0x00
#define OSTER		0x04
#define OSTCR		0x08
#define OSTCNTL		0x10
#define OST_DIV4	1
#define OST_MHZ		6		/* 24 MHz crystal / 4 */

#define GPIOB_BASE	0xb0011000
#define UART1_PINS	(3 << 23)
#define UART1_BASE	0xb0031000
#define UART_THR	0x00
#define UART_IER	0x04
#define UART_FCR	0x08
#define UART_LCR	0x0c
#define UART_LSR	0x14
#define UART_ISR	0x20
#define UART_IDLE	0x60		/* TDRQ | TEMT */
#define UART_DIV	13		/* 24 MHz / 16 / 115200 */

#define CACHE_BASE	0x80000000
#define L1_SIZE		0x8000
#define L1_LINE		32
#define L2_SIZE		0x20000
#define L2_LINE		64

	/* run copy_regs on a table below, wherever this code is */
	.macro	restore table
	bal	1f
1:	addiu	a0, ra, \table - 1b
	bal	copy_regs
	.endm

	.macro	progress char
	li	a0, \char
	bal	putc
	.endm

	.macro	udelay us
	li	a0, \us
	bal	delay
	.endm

	/* wait until (reg & mask) is zero / is not zero */
	.macro	wait_clear reg, base, mask
9:	lw	v0, \reg(\base)
	and	v0, v0, \mask
	bnez	v0, 9b
	.endm

	.macro	wait_set reg, base, mask
9:	lw	v0, \reg(\base)
	and	v0, v0, \mask
	beqz	v0, 9b
	.endm

	/* switch a PLL on with its saved setting and wait until it is stable */
	.macro	pll_on reg, saved
	lw	v0, \saved(s0)
	li	v1, ~0xf
	and	v0, v0, v1
	ori	v0, v0, PLL_EN
	sw	v0, \reg(s1)
	wait_set \reg, s1, PLL_ON
	.endm

	.macro	phy_or reg, saved, extra=0
	lw	v0, \reg(s2)
	lw	v1, \saved(s0)
	or	v0, v0, v1
	.if	\extra
	ori	v0, v0, \extra
	.endif
	sw	v0, \reg(s2)
	.endm

	.text
	.set	push
	.set	mips32r2
	.set	reorder
	.set	noat
	.align	5

	.globl	fastboot_resume_start
fastboot_resume_start:
	li	s0, STORE_REGS
	li	s1, CPM_BASE
	li	s2, PHY_BASE
	li	s3, APB_BASE
	li	s4, DDRC_BASE

	bal	uart_init
	bal	timer_init
	progress 'R'

	/* ---- PLLs and the clock dividers ---- */
	progress 'P'
	lw	v0, SR_CPPCR(s0)
	sw	v0, CPPCR(s1)
	pll_on	CPAPCR, SR_CPAPCR
	pll_on	CPMPCR, SR_CPMPCR
	pll_on	CPVPCR, SR_CPVPCR

	/* dividers first: bits 19-0, then bits 22-20 let them change */
	lw	v0, CPCCR(s1)
	li	v1, 0xff8fffff
	and	v0, v0, v1
	lw	a0, SR_CPCCR(s0)
	li	v1, 0x000fffff
	and	a0, a0, v1
	or	v0, v0, a0
	sw	v0, CPCCR(s1)
	lw	v0, CPCCR(s1)
	li	v1, 0x00700000
	or	v0, v0, v1
	sw	v0, CPCCR(s1)
	wait_clear CPCSR, s1, 7

	/* then the clock sources: bits 31-24 */
	lw	v0, CPCCR(s1)
	lw	a0, SR_CPCCR(s0)
	li	v1, 0x00ffffff
	and	v0, v0, v1
	li	v1, 0xff000000
	and	a0, a0, v1
	or	v0, v0, a0
	sw	v0, CPCCR(s1)
	li	v1, 0xf8000000
1:	lw	v0, CPCSR(s1)
	and	v0, v0, v1
	bne	v0, v1, 1b

	/* DDR clock: source and divider, then enable */
	lw	v0, SR_DDRCDR(s0)
	li	v1, 0xc000000f
	and	v0, v0, v1
	sw	v0, DDRCDR(s1)
	lw	v0, DDRCDR(s1)
	li	v1, DDRCDR_CE
	or	v0, v0, v1
	sw	v0, DDRCDR(s1)
	li	v1, DDRCDR_BUSY
	wait_clear DDRCDR, s1, v1

	/* ---- DDR PHY ---- */
	progress 'D'
	li	v0, 0x90
	sw	v0, PHY_RST(s2)
	li	v0, 0x9d
	sw	v0, PHY_RST(s2)
	li	v0, 0xa0
	sw	v0, PHY_TRAINING(s2)
	restore	phy_table

	/* set its PLL up while that is powered down */
	lw	v0, PHY_PLL_CTRL(s2)
	ori	v0, v0, PHY_PLL_PD
	sw	v0, PHY_PLL_CTRL(s2)
	phy_or	PHY_PLL_FBDIVL, SR_PHY_PLL_FBDIVL
	phy_or	PHY_PLL_FBDIVH, SR_PHY_PLL_FBDIVH
	phy_or	PHY_PLL_CTRL, SR_PHY_PLL_CTRL, PHY_PLL_PD
	phy_or	PHY_PLL_PDIV, SR_PHY_PLL_PDIV
	lw	v0, PHY_PLL_CTRL(s2)
	li	v1, ~PHY_PLL_PD
	and	v0, v0, v1
	sw	v0, PHY_PLL_CTRL(s2)
	wait_set PHY_PLL_LOCK, s2, 4

	li	v0, DFI_INIT_START
	sw	v0, DWCFG(s3)
	sw	zero, DWCFG(s3)
	wait_set DWSTATUS, s3, 1

	/* ---- DDR controller, with the DRAM still in self-refresh ---- */
	progress 'C'
	lw	v0, SR_DCFG(s0)
	sw	v0, DCFG(s4)
	sw	zero, HREGPRO(s4)		/* open the protected registers */
	restore	ddrc_table1
	lw	v0, SR_DREFCNT(s0)
	li	v1, ~1
	and	v0, v0, v1
	sw	v0, DREFCNT(s4)			/* no refresh yet */
	li	v0, DCTRL_SREF
	sw	v0, DCTRL(s4)
	wait_set DSTATUS, s4, DSTATUS_SREF
	restore	ddrc_table2
	sw	zero, PREGPRO(s3)
	restore	ddrc_table3
	sw	zero, DASR_EN(s4)
	sw	zero, DASR_CNT(s4)

	/* ---- leave self-refresh ---- */
	progress 'S'
	lw	s5, DCTRL(s4)

	/* connect the DRAM control pins to the controller again */
	li	a0, BUFFEREN_CORE
	bal	wkuppincr_set

	li	v0, ~(DCTRL_SREF | DCTRL_CKE)
	and	s5, s5, v0
	sw	s5, DCTRL(s4)
	wait_clear DSTATUS, s4, DSTATUS_SREF

	/* ---- train the PHY ---- */
	progress 'T'
	lw	s6, PHY_TRAINING(s2)
	li	v0, ~3
	and	s6, s6, v0
	sw	s6, PHY_TRAINING(s2)
	udelay	1000
	lw	v0, PHY_CALIB_DONE(s2)
	ori	v0, s6, 1
	sw	v0, PHY_TRAINING(s2)
	udelay	1000
	lw	v0, PHY_CALIB_DONE(s2)

	li	s7, 1000
1:	lw	v0, PHY_CALIB_DONE(s2)
	andi	v0, v0, 3			/* both byte lanes */
	li	v1, 3
	beq	v0, v1, 2f
	addiu	s7, s7, -1
	beqz	s7, 2f
	udelay	100
	b	1b
2:	sw	s6, PHY_TRAINING(s2)
	bnez	s7, 3f
	progress 't'				/* go on, as it may still work */
3:
	/* ---- refresh, clock gating and the protections back on ---- */
	lw	v0, SR_DREFCNT(s0)
	ori	v0, v0, 1
	sw	v0, DREFCNT(s4)
	restore	ddrc_table4
	li	v0, 1
	sw	v0, HREGPRO(s4)
	sw	v0, PREGPRO(s3)

	/* ---- CPU core control ---- */
	li	t0, CCU_BASE
	sync
	lw	zero, CCU_MSCR(t0)
	lw	v0, SR_CCU_MSCR(s0)
	sw	v0, CCU_MSCR(t0)
	sync
	lw	zero, CCU_MSCR(t0)
	lw	v0, SR_CCU_CFCR(s0)
	li	v1, 0x80000000			/* must be written as 1 */
	or	v0, v0, v1
	sw	v0, CCU_CFCR(t0)
	restore	ccu_table

	/* ---- empty the caches, which hold nothing of the kernel's ---- */
	li	v0, CACHE_BASE
	li	v1, CACHE_BASE + L1_SIZE
1:	cache	0x01, 0(v0)			/* D: index write back, invalidate */
	addiu	v0, v0, L1_LINE
	bne	v0, v1, 1b
	li	v0, CACHE_BASE
1:	cache	0x00, 0(v0)			/* I: index invalidate */
	addiu	v0, v0, L1_LINE
	bne	v0, v1, 1b
	li	v0, CACHE_BASE
	li	v1, CACHE_BASE + L2_SIZE
1:	cache	0x03, 0(v0)			/* L2: index write back, invalidate */
	addiu	v0, v0, L2_LINE
	bne	v0, v1, 1b
	sync
	li	v0, 0xa0000000
	lw	zero, 0(v0)

	progress 'K'

	/* leave the timer stopped at zero, as the reset does */
	li	t0, OST_BASE
	sw	zero, OSTER(t0)
	li	v0, 1
	sw	v0, OSTCR(t0)

	lw	v0, SR_RESUME_PC(s0)
	sync
	.set	noreorder
	jr.hb	v0
	 nop
	.set	reorder

/* ---- helpers ---- */

/* a0: table of (register, offset in store_regs), ended by a zero */
copy_regs:
	lw	t0, 0(a0)
	beqz	t0, 1f
	lw	t1, 4(a0)
	addu	t1, t1, s0
	lw	t1, 0(t1)
	sw	t1, 0(t0)
	addiu	a0, a0, 8
	b	copy_regs
1:	jr	ra

/*
 * Set the bits a0 in WKUPPINCR.  A write to the RTC needs WRDY and an unlock
 * through WENR, and is repeated until it reads back.
 */
wkuppincr_set:
	li	t0, RTC_BASE
	wait_set RTCCR, t0, RTCCR_WRDY
	lw	t1, WKUPPINCR(t0)
	or	t1, t1, a0
1:	wait_set RTCCR, t0, RTCCR_WRDY
	li	v0, WENR_MAGIC
	sw	v0, WENR(t0)
2:	lw	v0, WENR(t0)
	bgez	v0, 2b				/* bit 31: unlocked */
	wait_set RTCCR, t0, RTCCR_WRDY
	sw	t1, WKUPPINCR(t0)
	wait_set RTCCR, t0, RTCCR_WRDY
	lw	v0, WKUPPINCR(t0)
	bne	v0, t1, 1b
	jr	ra

/* the global timer, for delay */
timer_init:
	lw	v0, CLKGR1(s1)
	li	v1, ~CLKGR1_OST
	and	v0, v0, v1
	sw	v0, CLKGR1(s1)
	li	t0, OST_BASE
	sw	zero, OSTER(t0)
	li	v0, OST_DIV4
	sw	v0, OSTCCR(t0)
	li	v0, 1
	sw	v0, OSTCR(t0)
	sw	v0, OSTER(t0)
	jr	ra

/*
 * a0: microseconds.  t3 bounds the loop in case the timer does not count:
 * 1024 rounds take more than 1 us at any clock of this CPU.
 */
delay:
	li	t0, OST_BASE
	sll	t3, a0, 10
	li	t1, OST_MHZ
	mul	t1, t1, a0
	lw	t2, OSTCNTL(t0)
1:	lw	v0, OSTCNTL(t0)
	subu	v0, v0, t2
	sltu	v0, v0, t1
	beqz	v0, 2f
	addiu	t3, t3, -1
	bnez	t3, 1b
2:	jr	ra

/* 115200 8N1 if the console is on UART1, whose pins have no alternative */
uart_init:
	lw	v0, SR_UART_INDEX(s0)
	li	v1, 1
	bne	v0, v1, 1f
	lw	v0, CLKGR0(s1)
	li	v1, ~CLKGR0_UART1
	and	v0, v0, v1
	sw	v0, CLKGR0(s1)

	li	t0, GPIOB_BASE			/* device function 0 */
	li	v0, UART1_PINS
	sw	v0, 0x18(t0)
	sw	v0, 0x28(t0)
	sw	v0, 0x38(t0)
	sw	v0, 0x48(t0)

	li	t0, UART1_BASE
	sw	zero, UART_IER(t0)
	sw	zero, UART_FCR(t0)
	sw	zero, UART_ISR(t0)
	li	v0, 0x83			/* divisor access, 8 bits */
	sw	v0, UART_LCR(t0)
	sw	zero, UART_IER(t0)
	li	v0, UART_DIV
	sw	v0, UART_THR(t0)
	li	v0, 0x03
	sw	v0, UART_LCR(t0)
	li	v0, 0x17			/* unit on, FIFOs on and empty */
	sw	v0, UART_FCR(t0)
1:	jr	ra

/* a0: character; gives up waiting after a while, the console is optional */
putc:
	lw	v0, SR_UART_INDEX(s0)
	li	v1, 1
	bne	v0, v1, 2f
	li	t0, UART1_BASE
	sw	a0, UART_THR(t0)
	li	t1, 100000
1:	lw	v0, UART_LSR(t0)
	andi	v0, v0, UART_IDLE
	li	v1, UART_IDLE
	beq	v0, v1, 2f
	addiu	t1, t1, -1
	bnez	t1, 1b
2:	jr	ra

/* ---- registers copied from store_regs, in this order ---- */

	.macro	entry reg, saved
	.word	\reg, \saved
	.endm

	.align	2
phy_table:
	entry	PHY_BASE + PHY_MEM_CFG,	SR_PHY_MEM_CFG
	entry	PHY_BASE + PHY_DQ_WIDTH, SR_PHY_DQ_WIDTH
	entry	PHY_BASE + PHY_CL,	SR_PHY_CL
	entry	PHY_BASE + PHY_AL,	SR_PHY_AL
	entry	PHY_BASE + PHY_CWL,	SR_PHY_CWL
	.word	0

ddrc_table1:
	entry	DDRC_BASE + 0x040,	SR_DTIMMING1 + 0
	entry	DDRC_BASE + 0x048,	SR_DTIMMING1 + 4
	entry	DDRC_BASE + 0x050,	SR_DTIMMING1 + 8
	entry	DDRC_BASE + 0x058,	SR_DTIMMING1 + 12
	entry	DDRC_BASE + 0x060,	SR_DTIMMING1 + 16
	entry	DDRC_BASE + 0x078,	SR_DMMAP0
	entry	DDRC_BASE + 0x080,	SR_DMMAP1
	.word	0

ddrc_table2:
	entry	APB_BASE + 0x008,	SR_DREMAP1 + 0
	entry	APB_BASE + 0x00c,	SR_DREMAP1 + 4
	entry	APB_BASE + 0x010,	SR_DREMAP1 + 8
	entry	APB_BASE + 0x014,	SR_DREMAP1 + 12
	entry	APB_BASE + 0x018,	SR_DREMAP1 + 16
	entry	DDRC_BASE + 0x088,	SR_DBWCFG
	entry	DDRC_BASE + 0x090,	SR_DBWSTP
	entry	DDRC_BASE + 0x0e0,	SR_DBGEN
	.word	0

ddrc_table3:
	entry	APB_BASE + 0x01c,	SR_CPAC
	entry	APB_BASE + 0x020,	SR_CCHC0 + 0
	entry	APB_BASE + 0x024,	SR_CCHC0 + 4
	entry	APB_BASE + 0x028,	SR_CCHC0 + 8
	entry	APB_BASE + 0x02c,	SR_CCHC0 + 12
	entry	APB_BASE + 0x030,	SR_CCHC0 + 16
	entry	APB_BASE + 0x034,	SR_CCHC0 + 20
	entry	APB_BASE + 0x038,	SR_CCHC0 + 24
	entry	APB_BASE + 0x03c,	SR_CCHC0 + 28
	entry	APB_BASE + 0x040,	SR_CSCHC0 + 0
	entry	APB_BASE + 0x044,	SR_CSCHC0 + 4
	entry	APB_BASE + 0x048,	SR_CSCHC0 + 8
	entry	APB_BASE + 0x04c,	SR_CSCHC0 + 12
	entry	APB_BASE + 0x050,	SR_CMONC0 + 0
	entry	APB_BASE + 0x054,	SR_CMONC0 + 4
	entry	APB_BASE + 0x058,	SR_CMONC0 + 8
	entry	APB_BASE + 0x05c,	SR_CMONC0 + 12
	entry	APB_BASE + 0x060,	SR_CMONC0 + 16
	entry	APB_BASE + 0x070,	SR_BUFCFG
	.word	0

ddrc_table4:
	entry	APB_BASE + 0x064,	SR_CCGUC0
	entry	APB_BASE + 0x068,	SR_CCGUC1
	entry	DDRC_BASE + 0x020,	SR_DDLP
	entry	DDRC_BASE + 0x030,	SR_DASR_EN
	entry	DDRC_BASE + 0x028,	SR_DASR_CNT
	.word	0

ccu_table:
	entry	CCU_BASE + 0xfc0,	SR_CCU_DMIR
	entry	CCU_BASE + 0x120,	SR_CCU_PIMR
	entry	CCU_BASE + 0x160,	SR_CCU_MIMR
	entry	CCU_BASE + 0x1a0,	SR_CCU_OIMR
	entry	CCU_BASE + 0x1e0,	SR_CCU_GDIMR
	entry	CCU_BASE + 0x300,	SR_CCU_LDIMR0
	entry	CCU_BASE + 0x320,	SR_CCU_LDIMR1
	entry	CCU_BASE + 0xf00,	SR_CCU_RER
	entry	CCU_BASE + 0x1000,	SR_CCU_MBR0
	entry	CCU_BASE + 0x1004,	SR_CCU_MBR1
	.word	0

	.align	5
	.globl	fastboot_resume_end
fastboot_resume_end:

	/* does not assemble if the code does not fit in front of store_regs */
	.pushsection .discard, "", @progbits
	.space	0xe00 - (fastboot_resume_end - fastboot_resume_start)
	.popsection
	.set	pop
