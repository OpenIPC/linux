/*
 * Novatek NT72668 suspend/resume code.
 *
 */

#include <linux/linkage.h>
#include "mach/motherboard.h"

	.macro	senduart,rd,rx
	str	\rd, [\rx, #NT72668_UARTx_RBR]
	.endm

	.macro	busyuart,rd,rx
1002:	ldr	\rd, [\rx, #NT72668_UARTx_LSR]
	and	\rd, \rd, #(NT72668_UART_LSR_TXEMPTY | \
			NT72668_UART_LSR_THREMPTY)
	teq	\rd, #(NT72668_UART_LSR_TXEMPTY | NT72668_UART_LSR_THREMPTY)
	bne	1002b
	.endm

#define BUSYLOOP_DELAY_TIME						1
#define SYSCOUNT_DELAY_TIME						2
#define MAU_DELAY_LOOP							SYSCOUNT_DELAY_TIME

#define BITMASK(bit_s,bit_e)						((1 << ((bit_s) + 1)) - (1 << (bit_e)))

	/*
	 * macro: maskset addr,mask,value
	 *
	 * use r1 - r3
	 *
	 * Pseudo C-code:
	 *
	 * void maskset(u32 addr, u32 mask, u32 value)
	 * {
	 *	(u32 *)addr = (((*(u32 *)addr) & (~mask)) | (value & mask));
	 * }
	 */
	.macro	maskset,addr,mask,value
	movw	r1, #(((\addr) >>  0) & 0xffff)
	movt	r1, #(((\addr) >> 16) & 0xffff)
	ldr	r2, [r1]
	movw	r3, #(((~(\mask)) >>  0) & 0xffff)
	movt	r3, #(((~(\mask)) >> 16) & 0xffff)
	and     r2, r2, r3
	movw	r3, #((((\value) & (\mask)) >>  0) & 0xffff)
	movt	r3, #((((\value) & (\mask)) >> 16) & 0xffff)
	orr	r2, r2, r3
	str	r2, [r1]
	.endm

	/*
	 * macro : bitmask_set addr,bit_s,bit_e,value
	 *                         (bit_s >= bit_e)
	 *
	 * use r1 - r3
	 *
	 * Pseudo C-code:
	 *
	 * void bitmask_set(u32 addr, u8 bit_s, u8 bit_e, u32 val)
	 * {
	 * 	u32 mask;
	 *	ASSERT(bit_s < bit_e, "bitmask_set: bit_s should >= bit_e");
	 * 	mask = (1 << (bit_s + 1)) - (1 << bit_e);
	 * 	maskset(addr, mask, (val << bit_e));
	 * }
	 */
	.macro	bitmask_set,addr,bit_s,bit_e,value
	.if \bit_s < \bit_e
	.error "bitmask_set: \"bit_s\" should be large or equal to \"bit_e\""
	.endif
	@ maskset \addr, #(BITMASK(\bit_s, \bit_e)), #(\value << \bit_e)
	movw	r1, #(((\addr) >>  0) & 0xffff)
	movt	r1, #(((\addr) >> 16) & 0xffff)
	ldr	r2, [r1]
	.if (\bit_s - \bit_e < 7) || \
	    ((\bit_s - \bit_e == 7) && (\bit_s & 1 == 1))
	/*
	 * arm data-processing instrutions with const only support
	 * 8-bit imm with even-rotations
	 *
	 * the "and" instruction with inverse mask will be compiled as "bic"
	 */
	and     r2, r2, #(~BITMASK(\bit_s, \bit_e))
	orr	r2, r2, #((\value) & BITMASK(\bit_s, \bit_e))
	.else
	movw	r3, #(((~BITMASK(\bit_s, \bit_e)) >>  0) & 0xffff)
	movt	r3, #(((~BITMASK(\bit_s, \bit_e)) >> 16) & 0xffff)
	and     r2, r2, r3
	movw	r3, #((((\value) & BITMASK(\bit_s, \bit_e)) >>  0) & 0xffff)
	movt	r3, #((((\value) & BITMASK(\bit_s, \bit_e)) >> 16) & 0xffff)
	orr	r2, r2, r3
	.endif
	str	r2, [r1]
	.endm

	/*
	 * macro: mww addr,value
	 *
	 * use r1, r2
	 *
	 * Pseudo C-code:
	 *
	 * void mww(u32 addr, u32 value)
	 * {
	 *	(u32 *)addr = value;
	 * }
	 */
	.macro	mww,addr,value
	movw	r1, #(((\addr) >>  0) & 0xffff)
	movt	r1, #(((\addr) >> 16) & 0xffff)
	movw	r2, #(((\value) >>  0) & 0xffff)
	movt	r2, #(((\value) >> 16) & 0xffff)
	str		r2, [r1]
	.endm

	/*
	 * macro: mdw addr
	 *
	 * use r0, r1
	 *
	 * Pseudo C-code:
	 *
	 * u32 mdw(u32 addr)
	 * {
	 *	return value = *(u32 *)addr;
	 * }
	 */
	 .macro mdw,addr
	 movw	r1, #(((\addr) >>  0) & 0xffff)
	 movt	r1, #(((\addr) >> 16) & 0xffff)
	 ldr 	r0, [r1]
	 .endm

	/*
	 * macro : mau_bitmask_set offset,bit_s,bit_e,value
	 *                               (bit_s >= bit_e)
	 *
	 * use r1 - r5
	 *
	 * Pseudo C-code:
	 *
	 * void mau_bitmask_set(u32 offset, u8 bit_s, u8 bit_e, u32 value)
	 * {
	 * 	u32 i;
	 * 	u32 addr;
	 * 	u32 mask;
	 *	ASSERT(bit_s < bit_e, "bitmask_set: bit_s should >= bit_e");
	 * 	mask = (1 << (bit_s + 1)) - (1 << bit_e);
	 *	for (i = 0; i < MAU_NUM; i++) {
	 * 		// maskset((MAU_BASE[i] + offset), mask, (value << bit_e));
	 *		addr = (MAU_BASE[i] + offset);
	 *		(u32 *)addr = (((*(u32 *)addr) & (~mask)) |
	 *				((value << bit_e) & mask));
	 * 	}
	 * }
	 */
	.macro	mau_bitmask_set,offset,bit_s,bit_e,value
	.if \bit_s < \bit_e
	.error "mau_bitmask_set: \"bit_s\" should be large or equal to \"bit_e\""
	.endif
	adr     r4, mau_base_tbl_addr
	adr     r5, mau_base_tbl_addr_end
1:	ldr     r1, [r4], #0x4		@ r1 is mau_base_addr
	movw	r3, #(((\offset) >>  0) & 0xffff)
	movt	r3, #(((\offset) >> 16) & 0xffff)
	add	r1, r1, r3		@ r1 =  mau_base_addr + offset
	ldr	r2, [r1]		@ r2 =  ori_value
	.if (\bit_s - \bit_e < 7) || \
	    ((\bit_s - \bit_e == 7) && (\bit_s & 1 == 1))
	/*
	 * arm data-processing instrutions with const only support
	 * 8-bit imm with even-rotations
	 *
	 * the "and" instruction with inverse mask will be compiled as "bic"
	 */
	and     r2, r2, #(~BITMASK(\bit_s, \bit_e))
	orr	r2, r2, #((\value << \bit_e) & BITMASK(\bit_s, \bit_e))
	.else
	movw	r3, #(((~BITMASK(\bit_s, \bit_e)) >>  0) & 0xffff)
	movt	r3, #(((~BITMASK(\bit_s, \bit_e)) >> 16) & 0xffff)
	and     r2, r2, r3
	movw	r3, #((((\value << \bit_e) & BITMASK(\bit_s, \bit_e)) >>  0) & 0xffff)
	movt	r3, #((((\value << \bit_e) & BITMASK(\bit_s, \bit_e)) >> 16) & 0xffff)
	orr	r2, r2, r3
	.endif
	str	r2, [r1]
	cmp     r4, r5
	bne     1b
	.endm

	/*
	 * macro: mau_mww offset,value
	 *
	 * use r1 - r4
	 *
	 * Pseudo C-code:
	 *
	 * void mau_mww(u32 offset, u32 value)
	 * {
	 * 	u32 i;
	 *	for (i = 0; i < MAU_NUM; i++)
	 *		(u32 *)(MAU_BASE[i] + offset) = value;
	 * }
	 */
	.macro	mau_mww,offset,value
	adr     r3, mau_base_tbl_addr
	adr     r4, mau_base_tbl_addr_end
1:	ldr     r1, [r3], #0x4		@ r1 is mau_base_addr
	movw	r2, #(((\offset) >>  0) & 0xffff)
	movt	r2, #(((\offset) >> 16) & 0xffff)
	add	r1, r1, r2		@ r1 =  mau_base_addr + offset
	movw	r2, #(((\value) >>  0) & 0xffff)
	movt	r2, #(((\value) >> 16) & 0xffff)
	str	r2, [r1]
	cmp     r3, r4
	bne     1b
	.endm

#if (MAU_DELAY_LOOP == BUSYLOOP_DELAY_TIME)
	/*
	 * macro: delay_loop loop
	 *
	 * use r1, r2
	 *
	 * void delay_loop(loop)
	 * {
	 *  while(--loop) ;
	 * }
	 */
	.macro	delay_loop,loop
	movw	r1,#\loop
	mov		r2,#0
1:
	sub		r1, r1, #1
	cmp		r1, r2
	bne		1b
	.endm
#elif (MAU_DELAY_LOOP == SYSCOUNT_DELAY_TIME)
	/*
	 * macro: delay_loop loop
	 *
	 * use r0, r1, r2, r3
	 *
	 * it takes 1/12M = 0.0833 us each timer count
	 *
	 * static void _nt72668_delay_loop(unsigned long long loop)
	 * {
	 *   unsigned long long cval, timeout;
	 *
	 *   asm volatile("mrrc p15, 0, %Q0, %R0, c14" : "=r" (cval));
	 *   timeout = cval + loop;
	 *   do {
	 *	  asm volatile("mrrc p15, 0, %Q0, %R0, c14" : "=r" (cval));
	 *	  if (cval >= timeout) break;
	 *   } while (1);
	 * }
	 */
	.macro	delay_loop,loop
	mrrc    15, 0, r0, r1, cr14
	mov		r2, #\loop
	mov		r3, #0
	adds    r0, r0, r2
	adc     r1, r1, r3
1:
	mrrc    15, 0, r2, r3, cr14
	cmp     r1, r3
	cmpeq   r0, r2
	bhi		1b
	.endm
#else
	#error "please implement for this delay loop."
#endif

/*
 *
 * void nt72668_wait_for_die(void)
 *
 * This function performs the CPU power down sequence.
 */
.globl nt72668_wait_for_die
ENTRY(nt72668_wait_for_die)
	.balign 32, 0xe1a00000

	/*
	 * mapping SRAM to CPU side
	 */
	movw    r1,#NT72668_IMVQ_REMAP_BASE_LOW
	movt    r1,#NT72668_IMVQ_REMAP_BASE_HIGH
	ldr     r2,[r1]
	bic     r2,r2,#(1 << 0)
	bic     r2,r2,#(1 << 1)
	str     r2,[r1]
	/*
	 * copy execution code to SRAM
	 */
	adr     r1,power_off_start
	movw    r0,#NT72668_IMVQ_SRAM_BASE_LOW
	movt    r0,#NT72668_IMVQ_SRAM_BASE_HIGH
	mov     r4,r0
	adr     r2,power_off_end
copy_1:
	ldr     r3,[r1],#0x4
	str     r3,[r0],#0x4
	cmp     r1,r2
	bne     copy_1
	mov     pc,r4
/*
 * set DRAM enter self-refresh mode and request micom to power off
 */
power_off_start:

	/* check MAU0 channel queue empty or not */
	movw	r1,#NT72668_MAU0_CHQ_STATUS_LOW
	movt	r1,#NT72668_MAU0_CHQ_STATUS_HIGH
	movw    r3,#0xffff
mau0_chq_not_empty:
	ldrh    r2,[r1]
	cmp     r2,r3
	bne     mau0_chq_not_empty

	/* check MAU0 busy status */
	movw	r1,#NT72668_MAU0_STATUS_LOW
	movt	r1,#NT72668_MAU0_STATUS_HIGH
mau0_busy:
	ldr     r2,[r1]
	and     r2,r2,#0x1
	mov     r3,#0x1
	cmp     r2,r3
	bne     mau0_busy

#ifndef CONFIG_ARCH_HAVE_NO_MAU1
	/* check MAU1 channel queue empty or not */
	movw	r1,#NT72668_MAU1_CHQ_STATUS_LOW
	movt	r1,#NT72668_MAU1_CHQ_STATUS_HIGH
	movw    r3,#0xffff
mau1_chq_not_empty:
	ldrh    r2,[r1]
	cmp     r2,r3
	bne     mau1_chq_not_empty

	/* check MAU1 busy status */
	movw	r1,#NT72668_MAU1_STATUS_LOW
	movt	r1,#NT72668_MAU1_STATUS_HIGH
mau1_busy:
	ldr     r2,[r1]
	and     r2,r2,#0x1
	mov     r3,#0x1
	cmp     r2,r3
	bne     mau1_busy
#endif
#if defined(CONFIG_ARCH_NVT72673)
	/* setup MAU controller */
	mww		NT72668_AXI_CLK_EN_RESET, 0x01fffe00
#endif


	/***************************************************************/
	/* set DDR enter self-refresh mode                             */
	/***************************************************************/
	/* MAU command start */

	/* DDR3 ODT to low */
	mau_bitmask_set		0x014c,  8,  8, 0
	/* DDR4 ODT to low */
	mau_bitmask_set		0x0384, 15, 12, 0

	/* auto ZQCS disable */
	mau_bitmask_set		0x0324, 15, 15, 0

	/* issuing refresh stop */
	mau_bitmask_set		0x0140, 30, 30, 1

	/* DRAM refreshing period set to '1' */
	mau_bitmask_set		0x0008, 24, 12, 130

	/* normal refresh */
	mau_bitmask_set		0x0140, 30, 30, 0

	/* delay loop */
	delay_loop			0xb4

	/* issuing refresh stop */
	mau_bitmask_set		0x0140, 30, 30, 1

	/* delay loop */
	delay_loop			0x40

	/* self refresh entry */
	mau_bitmask_set		0x0000,  3,  0, 8

	/***************************************************************/
	/* set DDR enter self-refresh mode                             */
	/***************************************************************/
	/* MAU command end */


	/* check MAU0 busy status again */
	movw	r1,#NT72668_MAU0_STATUS_LOW
	movt	r1,#NT72668_MAU0_STATUS_HIGH
mau0x_busy:
	ldr     r2,[r1]
	and     r2,r2,#0x1
	mov     r3,#0x1
	cmp     r2,r3
	bne     mau0x_busy

	@ output successful message for mau0 check done
	mww		NT72668_UART1_BASE, 0x40

#ifndef CONFIG_ARCH_HAVE_NO_MAU1
	/* check MAU1 busy status again */
	movw	r1,#NT72668_MAU1_STATUS_LOW
	movt	r1,#NT72668_MAU1_STATUS_HIGH
mau1x_busy:
	ldr     r2,[r1]
	and     r2,r2,#0x1
	mov     r3,#0x1
	cmp     r2,r3
	bne     mau1x_busy

	@ output successful message for mau1 check done
	mww		NT72668_UART1_BASE, 0x40

#endif

	mww		NT72668_UART1_BASE, 0xd @ 'CR'
	mww		NT72668_UART1_BASE, 0xa @ 'LF'

	/**
	 * STBC keypass
	 */
	mww		NT72668_IPC_KEY,    NT72668_IPC_KEY_PASS_0
	mww		NT72668_IPC_KEY,    NT72668_IPC_KEY_PASS_1
	mww		NT72668_IPC_KEY_EN, NT72668_IPC_KEY_PASS_2

#if defined(CONFIG_ARCH_NVT72673)
	/**
	 * Send IPC command of SUSPEND_M/SUSPEND_S
	 *  Check response of STBC
	 */
	mww		NT72668_IPC_TX, NT72668_IPC_SUSPEND_EN_3V3_HIGH_REQ

	movw	r3, #NT72668_REG_STBC_BASE_LOW
	movt	r3, #NT72668_REG_STBC_BASE_HIGH
	movw	r1, #((NT72668_IPC_SUSPEND_EN_3V3_HIGH_RES >> 0) & 0xffff)
	movt	r1, #((NT72668_IPC_SUSPEND_EN_3V3_HIGH_RES >> 16) & 0xffff)
wait_sus_res:
	ldr		r2, [r3, #0x4]
	cmp		r1, r2
	bne		wait_sus_res
#endif

#if defined(CONFIG_NVT_SUSPEND_IPC_AUTO_POWERON)
	/**
	 * Send IPC command of auto power on
	 *  Check response of STBC
	 */
	mww		NT72668_IPC_TX, NT72668_IPC_AUTO_POWERON_REQ

	movw	r3, #NT72668_REG_STBC_BASE_LOW
	movt	r3, #NT72668_REG_STBC_BASE_HIGH
	movw	r1, #((NT72668_IPC_AUTO_POWERON_RES >> 0) & 0xffff)
	movt	r1, #((NT72668_IPC_AUTO_POWERON_RES >> 16) & 0xffff)
wait_auto_res:
	ldr		r2, [r3, #0x4]
	cmp		r1, r2
	bne		wait_auto_res
#endif

	/**
	 * Send IPC command of PowerDown
	 */
	mww		NT72668_IPC_TX, NT72668_IPC_SLEEP_REQ

	isb
	dsb
loop:
	wfi
	b loop

mau_base_tbl_addr:
	.word 0xfd010000	@ MAU 0 base addr
	.word 0xfd0e0000	@ MAU 1 base addr
mau_base_tbl_addr_end:

power_off_end:

ENDPROC(nt72668_wait_for_die)

ENTRY(nt72668_cpu_resume)
	@ Novatek resume entry point

	b	cpu_resume	@ jump to generic resume
ENDPROC(nt72668_cpu_resume)

