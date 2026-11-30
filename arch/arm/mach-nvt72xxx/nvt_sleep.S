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

#define BITMASK(bit_s,bit_e)					((1 << ((bit_s) + 1)) - (1 << (bit_e)))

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
	 * macro : mau_bitmask_get offset,bit_s,bit_e
	 *                               (bit_s >= bit_e)
	 *
	 * input r8: mau_base_addr
	 * use r1, r2, r3
	 * output r0
	 *
	 * Pseudo C-code:
	 *
	 * const u32 mau_base_addr; // r8
	 * u32 mau_bitmask_get(u32 offset, u8 bit_s, u8 bit_e)
	 * {
	 * 	u32 addr;
	 * 	u32 mask;
	 *	ASSERT(bit_s < bit_e, "bitmask_set: bit_s should >= bit_e");
	 * 	mask = (1 << (bit_s + 1)) - (1 << bit_e);
	 * 	// maskget((mau_base_addr + offset), mask, (value << bit_e));
	 *	addr = (mau_base_addr + offset);
	 *	return (((*(u32 *)addr) & mask);
	 * }
	 */
	.macro	mau_bitmask_get,offset,bit_s,bit_e
	.if \bit_s < \bit_e
	.error "mau_bitmask_get: \"bit_s\" should be large or equal to \"bit_e\""
	.endif
	movw	r3, #(((\offset) >>  0) & 0xffff)
	movt	r3, #(((\offset) >> 16) & 0xffff)
	add	r1, r8, r3		@ r1 =  mau_base_addr + offset
	ldr	r2, [r1]		@ r2 =  ori_value
	.if (\bit_s - \bit_e < 7) || \
	    ((\bit_s - \bit_e == 7) && (\bit_s & 1 == 1))
	/*
	 * arm data-processing instrutions with const only support
	 * 8-bit imm with even-rotations
	 */
	and     r0, r2, #(BITMASK(\bit_s, \bit_e))
	.else
	movw	r3, #(((BITMASK(\bit_s, \bit_e)) >>  0) & 0xffff)
	movt	r3, #(((BITMASK(\bit_s, \bit_e)) >> 16) & 0xffff)
	and     r0, r2, r3
	.endif
	.endm

	/*
	 * macro : mau_bitmask_set offset,bit_s,bit_e,value
	 *                               (bit_s >= bit_e)
	 *
	 * input r8: mau_base_addr
	 * use r1, r2, r3
	 *
	 * Pseudo C-code:
	 *
	 * u32 mau_base_addr; // r8
	 * void mau_bitmask_set(u32 offset, u8 bit_s, u8 bit_e, u32 value)
	 * {
	 * 	u32 addr;
	 * 	u32 mask;
	 *	ASSERT(bit_s < bit_e, "bitmask_set: bit_s should >= bit_e");
	 * 	mask = (1 << (bit_s + 1)) - (1 << bit_e);
	 * 	// maskset((mau_base_addr + offset), mask, (value << bit_e));
	 *	addr = (mau_base_addr + offset);
	 *	(u32 *)addr = (((*(u32 *)addr) & (~mask)) |
	 *			((value << bit_e) & mask));
	 * }
	 */
	.macro	mau_bitmask_set,offset,bit_s,bit_e,value
	.if \bit_s < \bit_e
	.error "mau_bitmask_set: \"bit_s\" should be large or equal to \"bit_e\""
	.endif
	movw	r3, #(((\offset) >>  0) & 0xffff)
	movt	r3, #(((\offset) >> 16) & 0xffff)
	add	r1, r8, r3		@ r1 =  mau_base_addr + offset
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

	/*
	 * macro: print_CRLF
	 *
	 * use r1 - r3 in echo_char()
	 *
	 */
	.macro	print_CRLF
	mov	r1, #'\r'		@ print '\r'
	bl	echo_char
	mov	r1, #'\n'		@ print '\n'
	bl	echo_char
	.endm

	/*
	 * macro: print_string reg
	 *
	 * use r1 - r3 in echo_char()
	 *
	 */
	.macro	print_string,reg
1:	ldrb	r1, [\reg], #1
	bl	echo_char		@ use r1, r2, r3
	cmp	r1, #0
	bne	1b
	.endm

	/*
	 * macro: show_diff_bits bit_s,bit_e,reg_val,reg_exp,c1,c2,reg_str
	 *
	 * use r0 - r5
	 * use r1 - r3 in print_string(), print_CRLF(), echo_char()
	 *
	 */
	.macro	show_diff_bits,bit_s,bit_e,reg_val,reg_exp,c1,c2,reg_str
	.if \bit_s < \bit_e
	.error "show_diff_bits: \"bit_s\" should be large or equal to \"bit_e\""
	.endif
	mov	r1, #(BITMASK(\bit_s, \bit_e))
	eor	r0, \reg_val, \reg_exp	@ r0: diff = (value ^ expected_value)
	and	r0, r0, r1		@ r0: (diff & bitmask)
	cmp	r0, #0			@ if ((diff & bitmask) == 0)
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	3f			@ no diff bit in bitmask, exit
	#else
	bne	3f
	#endif
	print_string \reg_str		@ use r1, r2, r3
	print_CRLF			@ use r1, r2, r3
	mov	r4, #(1 << (\bit_e))	@ r4: mask
	mov	r5, #0			@ r5: idx
1:	eor	r0, \reg_val, \reg_exp	@ r0: diff = (value ^ expected_value)
	and	r0, r0, r4		@ r0: (diff & mask)
	cmp	r0, #0			@ if ((diff & mask) != 0)
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	2f
	#else
	bne	2f
	#endif
	mov	r1, #(\c1)		@ print c1
	bl	echo_char
	mov	r1, #(\c2)		@ print c2
	bl	echo_char
	add	r1, r5, #'0'		@ print idx
	bl	echo_char
	mov	r1, #' '		@ print ' '
	bl	echo_char
2:	add	r5, r5, #1		@ r5: idx++
	cmp	r4, #(1 << (\bit_s))	@ if (mask != final_mask)
	lsl	r4, r4, #1		@ r4: mask <<= 1
	bne	1b
	print_CRLF			@ use r1, r2, r3
3:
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
	adrl    r2,power_off_end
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
	b mau_check_start

echo_hex:
	/*
	 * func : echo_hex
	 *
	 * input r1: 4-bit value
	 * use r1, r2, r3
	 *
	 * Pseudo C-code:
	 *
	 * u32 val; // r1
	 * void echo_hex()
	 * {
	 *	val = (val & 0xf);
	 *	if (val <= 9)
	 *		val += '0';
	 *	else
	 *		val += 'A' - 10;
	 *	printf("%c", val);
	 * }
	 */
	/* r1: input val */
	and	r1, r1, #0xf		@ r1: val = (val & mask);
	cmp	r1, #9			@ if (val > 9)
	bgt	echo_a_f		@	do echo_a_f;
echo_0_9:				@ else	do echo_0_9
	add	r1, #'0'
	b	echo_char
echo_a_f:
	add	r1, #('A'-10)
echo_char:
	/*
	 * func : echo_char
	 *
	 * input r1: 8-bit value
	 * use r1, r2, r3
	 *
	 * Pseudo C-code:
	 *
	 * u32 val; // r1
	 * void echo_char()
	 * {
	 *	printf("%c", val);
	 * }
	 */
	movw	r2, #(((NT72668_UART1_BASE) >>  0) & 0xffff)
	movt	r2, #(((NT72668_UART1_BASE) >> 16) & 0xffff)
uart_busy:
	add	r3, r2, #0x14		@ UART LSR = uart_base + 0x14
	ldr	r3, [r3]
	and	r3, #0x20		@ wait until THR empty
	cmp	r3, #0
	beq	uart_busy
uart_ready:
	str	r1, [r2]
	mov	pc, lr

print_u32hex:
	/*
	 * func : print_u32hex
	 *
	 * input r8: target 32-bit value to print hex
	 * usr r0 to save lr
	 * use r1, r2, r3 in echo_hex()
	 * use r4, r5
	 *
	 * Pseudo C-code:
	 *
	 * u32 val; // r8
	 * void print_u32hex()
	 * {
	 * 	u32 mask = 0xf0000000;
	 *	int i = 7 * 4;
	 *	for (mask = 0xf0000000; mask != 0; mask >>= 4) {
	 *		masked_val = ((val & mask) >> i);
	 *		echo_hex(masked_val);
	 *		i = i - 4;
	 *	}
	 * }
	 */
	/* r8: input val */
	mov	r0, lr			@ r0: save lr
	mov	r4, #0xf0000000		@ r4: mask
	mov	r5, #28			@ r5: i
loop_echo:
	and	r1, r8, r4		@ r1: (val & mask)
	mov	r1, r1, lsr r5		@ r1: masked_val = ((val & mask) >> i)
	bl	echo_hex
	sub	r5, r5, #4		@ r5: i = i - 4
	lsr	r4, r4, #4		@ r4: mask >>= 4
	cmp	r4, #0
	bne	loop_echo
	mov	pc, r0

print_addr_value_expect:
	/*
	 * func : print_addr_value_expect
	 *
	 * input r8: addr
	 * input r9: value
	 * input r10: expected_value
	 * usr r11 to save lr
	 * use r0 - r5 in print_u32hex()
	 * use r1 - r3 in echo_char()
	 *
	 * Pseudo C-code:
	 *
	 * u32 addr; // r8
	 * u32 value; // r9
	 * u32 expect; // r10
	 * void print_addr_value_expect()
	 * {
	 *	u32 diff;
	 *	u32 mask;
	 *
	 *	printf("%X=%X (%X\r\n",
	 *		addr,
	 *		value,
	 *		expected_value);
	 * }
	 */
	mov	r11, lr			@ r11: save lr
	bl	print_u32hex		@ print addr
	mov	r1, #'='		@ print '='
	bl	echo_char
	mov	r8, r9			@ print value
	bl	print_u32hex
	mov	r1, #' '		@ print ' '
	bl	echo_char
	mov	r1, #'('		@ print '('
	bl	echo_char
	mov	r8, r10			@ print expected_value
	bl	print_u32hex
	print_CRLF			@ use r1, r2, r3
	mov	pc, r11


mau_check_start:

#if defined(CONFIG_NVT_SUSPEND_CHECK_MAU_RW_DONE)

	/*****************************/
	/* check LV2/LV3 done_status */
	/*****************************/
	/* for each LV2/LV3 */
	adrl	r6, lv2_lv3_base_tbl_addr
loop_lv2_lv3_done_status:
	/* struct {
	 *	char info_string[8];
	 *	u32 base_addr;
	 *	u32 expected_val;
	 * }
	 */
	mov	r7, r6			@ r7: info_string
	add	r6, #0x8
	ldr	r8, [r6], #0x4		@ r8: lv2/lv3 base_addr
	add	r8, r8, #NT72668_LV2LV3_DONE_STATUS_OFFSET
					@ r8: lv2/lv3 base_addr + done_status offset
	ldr	r9, [r8]		@ r9: done_status value
	ldr	r10, [r6], #0x4		@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	next_lv2_lv3_done_status
	#else
	bne	next_lv2_lv3_done_status
	#endif
lv2_lv3_not_done:
	print_string r7			@ use r1, r2, r3
	print_CRLF			@ use r1, r2, r3
	bl	print_addr_value_expect	@ print lv2/lv3 done_status addr/val/expect
print_lv2_lv3_w_done_low_mem:
	/* [7:0]  : w_done_low_mem */
	adrl	r7, string_w_done_low_mem
	show_diff_bits  7,  0, r9, r10, 'i', 'd', r7
	/* [15:8] : r_low_mem */
	adrl	r7, string_r_done_low_mem
	show_diff_bits 15,  8, r9, r10, 'i', 'd', r7
	/* [23:16]: w_high_mem */
	adrl	r7, string_w_done_high_mem
	show_diff_bits 23, 16, r9, r10, 'i', 'd', r7
	/* [31:24]: r_high_mem */
	adrl	r7, string_r_done_high_mem
	show_diff_bits 31, 24, r9, r10, 'i', 'd', r7
	adrl	r7, string_separate_line
	print_string r7			@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	sub	r6, r6, #0x8		@ check same lv2/lv3 again
	#endif
next_lv2_lv3_done_status:
	adrl	r7, lv2_lv3_base_tbl_addr_end
	cmp	r6, r7
	bne	loop_lv2_lv3_done_status

	/*************************/
	/* check MAU done_status */
	/*************************/
	/* for each MAU */
	adrl	r6, mau_base_tbl_addr
loop_mau_done_status:
	ldr	r7, [r6], #0x4		@ r7: mau_base_addr
#if defined(CONFIG_MACH_NVT_DDR4_MAU_W_DONE_ERRATA)
	/* Check DDR3 or DDR4 */
	mov	r8, r7			@ r8: mau_base_addr
	mau_bitmask_get		0x0008, 27, 27
	cmp	r0, #0x0
	bne	check_mau_r_done_0	@ MAU reg 0x0008[27] != 0, DDR4 skip MAU w_done check
#endif
check_mau_w_done_0:
	add	r8, r7, #NT72668_MAU_W_DONE_0_OFFSET
					@ r8: mau base_addr + done_status offset
	ldr	r9, [r8]		@ r9: done_status value
	mov	r10, #0xffffffff	@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	check_mau_w_done_1
	#else
	bne	check_mau_w_done_1
	#endif
	bl	print_addr_value_expect	@ print mau done_status addr/val/expect
print_mau_w_done_0:
	/* [7:0]  : mau_ch0_w_done */
	adrl	r11, string_mau_ch0_w_done
	show_diff_bits  7,  0, r9, r10, 'i', 'd', r11
	/* [15:8] : mau_ch1_w_done */
	adrl	r11, string_mau_ch1_w_done
	show_diff_bits 15,  8, r9, r10, 'i', 'd', r11
	/* [23:16]: mau_ch2_w_done */
	adrl	r11, string_mau_ch2_w_done
	show_diff_bits 23, 16, r9, r10, 'i', 'd', r11
	/* [31:24]: mau_ch3_w_done */
	adrl	r11, string_mau_ch3_w_done
	show_diff_bits 31, 24, r9, r10, 'i', 'd', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_w_done_0	@ check again
	#endif
check_mau_w_done_1:
	add	r8, r7, #NT72668_MAU_W_DONE_1_OFFSET
					@ r8: mau base_addr + done_status offset
	ldr	r9, [r8]		@ r9: done_status value
	mov	r10, #0xffffffff	@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	check_mau_r_done_0
	#else
	bne	check_mau_r_done_0
	#endif
	bl	print_addr_value_expect	@ print mau done_status addr/val/expect
print_mau_w_done_1:
	/* [7:0]  : mau_ch4_w_done */
	adrl	r11, string_mau_ch4_w_done
	show_diff_bits  7,  0, r9, r10, 'i', 'd', r11
	/* [15:8] : mau_ch5_w_done */
	adrl	r11, string_mau_ch5_w_done
	show_diff_bits 15,  8, r9, r10, 'i', 'd', r11
	/* [23:16]: mau_ch6_w_done */
	adrl	r11, string_mau_ch6_w_done
	show_diff_bits 23, 16, r9, r10, 'i', 'd', r11
	/* [31:24]: mau_ch7_w_done */
	adrl	r11, string_mau_ch7_w_done
	show_diff_bits 31, 24, r9, r10, 'i', 'd', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_w_done_1	@ check again
	#endif
check_mau_r_done_0:
	add	r8, r7, #NT72668_MAU_R_DONE_0_OFFSET
					@ r8: mau base_addr + done_status offset
	ldr	r9, [r8]		@ r9: done_status value
	mov	r10, #0xffffffff	@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	check_mau_r_done_1
	#else
	bne	check_mau_r_done_1
	#endif
	bl	print_addr_value_expect	@ print mau done_status addr/val/expect
print_mau_r_done_0:
	/* [7:0]  : mau_ch0_r_done */
	adrl	r11, string_mau_ch0_r_done
	show_diff_bits  7,  0, r9, r10, 'i', 'd', r11
	/* [15:8] : mau_ch1_r_done */
	adrl	r11, string_mau_ch1_r_done
	show_diff_bits 15,  8, r9, r10, 'i', 'd', r11
	/* [23:16]: mau_ch2_r_done */
	adrl	r11, string_mau_ch2_r_done
	show_diff_bits 23, 16, r9, r10, 'i', 'd', r11
	/* [31:24]: mau_ch3_r_done */
	adrl	r11, string_mau_ch3_r_done
	show_diff_bits 31, 24, r9, r10, 'i', 'd', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_r_done_0	@ check again
	#endif
check_mau_r_done_1:
	add	r8, r7, #NT72668_MAU_R_DONE_1_OFFSET
					@ r8: mau base_addr + done_status offset
	ldr	r9, [r8]		@ r9: done_status value
	mov	r10, #0xffffffff	@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	next_mau_done_status
	#else
	bne	next_mau_done_status
	#endif
	bl	print_addr_value_expect	@ print mau done_status addr/val/expect
print_mau_r_done_1:
	/* [7:0]  : mau_ch4_r_done */
	adrl	r11, string_mau_ch4_r_done
	show_diff_bits  7,  0, r9, r10, 'i', 'd', r11
	/* [15:8] : mau_ch5_r_done */
	adrl	r11, string_mau_ch5_r_done
	show_diff_bits 15,  8, r9, r10, 'i', 'd', r11
	/* [23:16]: mau_ch6_r_done */
	adrl	r11, string_mau_ch6_r_done
	show_diff_bits 23, 16, r9, r10, 'i', 'd', r11
	/* [31:24]: mau_ch7_r_done */
	adrl	r11, string_mau_ch7_r_done
	show_diff_bits 31, 24, r9, r10, 'i', 'd', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_r_done_1	@ check again
	#endif
next_mau_done_status:
	adrl	r7, mau_base_tbl_addr_end
	cmp	r6, r7
	bne	loop_mau_done_status

#endif /* end of CONFIG_NVT_SUSPEND_CHECK_MAU_RW_DONE */

	/**********************************/
	/* check MAU channel queue_status */
	/* &     MAU idle_status          */
	/**********************************/
	/* for each MAU */
	adrl	r6, mau_base_tbl_addr
loop_mau_status:
	ldr	r7, [r6], #0x4		@ r7: mau_base_addr

check_mau_chq_status:
	add	r8, r7, #NT72668_MAU_CHQ_STATUS_OFFSET
					@ r8: mau base_addr + chq_status offset
	ldrh	r9, [r8]		@ r9: done_status value
					@ r9: rchq_empty[15:8] / wchq_empty[7:0]
	movw	r10, #0xffff		@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	check_mau_idle_status
	#else
	bne	check_mau_idle_status
	#endif
	bl	print_addr_value_expect	@ print mau chq_status addr/val/expect
print_mau_chq_status:
	/* [7:0]  : mau_wchq_empty */
	adrl	r11, string_mau_wchq_empty
	show_diff_bits  7,  0, r9, r10, 'c', 'h', r11
	/* [15:8] : mau_ch5_r_done */
	adrl	r11, string_mau_rchq_empty
	show_diff_bits 15,  8, r9, r10, 'c', 'h', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_chq_status	@ check again
	#endif
check_mau_idle_status:
	add	r8, r7, #NT72668_MAU_IDLE_OFFSET
					@ r8: mau base_addr + idle_status offset
	ldrb	r9, [r8]		@ r9: idle_status value
	and     r9, r9, #0x1		@ r9: mini_idle[0]
	mov	r10, #0x1		@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	next_mau_status
	#else
	bne	next_mau_status
	#endif
	bl	print_addr_value_expect	@ print mau chq_status addr/val/expect
	/* [0] : mini_idle */
	adrl	r11, string_mau_mini_idle
	show_diff_bits  0,  0, r9, r10, 'b', ' ', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_idle_status	@ check again
	#endif
next_mau_status:
	adrl	r7, mau_base_tbl_addr_end
	cmp	r6, r7
	bne	loop_mau_status


#if defined(CONFIG_ARCH_NVT72673) || defined(CONFIG_ARCH_NVT72671)
	/* setup MAU controller */
	mww		NT72668_AXI_CLK_EN_RESET, 0x01fffe00
#endif

	/* delay 15 ms */
	delay_loop 0x2c000

	/***************************************************************/
	/* set DDR enter self-refresh mode                             */
	/***************************************************************/
	/* for each MAU */
	adrl	r6, mau_base_tbl_addr
	adrl	r7, mau_base_tbl_addr_end
loop_mau_suspend:
	ldr	r8, [r6], #0x4		@ r8 is mau_base_addr

#if defined(CONFIG_MACH_NVT_DDR4_STR_ERRATA)
	/* Check DDR3 or DDR4 */
	mau_bitmask_get		0x0008, 27, 27
	cmp	r0, #0x0
	bne	suspend_DDR4		@ MAU reg 0x0008[27] != 0, goto DDR4 suspend
#endif


	/* MAU command start */

suspend_DDR3:
	/* DDR3 ODT to low */
	mau_bitmask_set		0x014c,  8,  8, 0
	/* DDR4 ODT to low */
	mau_bitmask_set		0x0384, 15, 12, 0
	/* self refresh entry */
	mau_bitmask_set		0x0000,  3,  0, 8
done_suspend_DDR3:
	@ output '3' for DDR3 done
	mov	r1, #'3'
	bl	echo_char
	b	next_mau_suspend

#if defined(CONFIG_MACH_NVT_DDR4_STR_ERRATA)
suspend_DDR4:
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
done_suspend_DDR4:
	@ output '4' for DDR4 done
	mov	r1, #'4'
	bl	echo_char
#endif

	/* MAU command end */

next_mau_suspend:
	cmp	r6, r7
	bne	loop_mau_suspend

	@ output "\r\n"
	print_CRLF			@ use r1, r2, r3

	/***************************************************************/
	/* set DDR enter self-refresh mode                             */
	/***************************************************************/


	/**********************************/
	/* check MAU idle_status again    */
	/**********************************/
	/* for each MAU */
	adrl	r6, mau_base_tbl_addr
loop_mau_status_2nd:
	ldr	r7, [r6], #0x4		@ r7: mau_base_addr

check_mau_idle_status_2nd:
	add	r8, r7, #NT72668_MAU_IDLE_OFFSET
					@ r8: mau base_addr + idle_status offset
	ldrb	r9, [r8]		@ r9: idle_status value
	and     r9, r9, #0x1		@ r9: mini_idle[0]
	mov	r10, #0x1		@ r10: expected_val
	cmp	r9, r10			@ done_status should be same as expected_val
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	beq	next_mau_status_2nd
	#else
	bne	next_mau_status_2nd
	#endif
	bl	print_addr_value_expect	@ print mau chq_status addr/val/expect
	/* [0] : mini_idle */
	adrl	r11, string_mau_mini_idle
	show_diff_bits  0,  0, r9, r10, ' ', 'b', r11
	adrl	r11, string_separate_line
	print_string r11		@ use r1, r2, r3
	#if !defined(CONFIG_DEBUG_NVT_MAU_IDLE_CHECK)
	b	check_mau_idle_status_2nd	@ check again
	#endif
next_mau_status_2nd:
	@ output successful message for mau check done
	mov	r1, #'@'
	bl	echo_char
	adrl	r7, mau_base_tbl_addr_end
	cmp	r6, r7
	bne	loop_mau_status_2nd

	@ output "\r\n"
	print_CRLF			@ use r1, r2, r3

	/* notify STBC to do suspend/power-off procedure */
#if defined(CONFIG_NVT_SUSPEND_MICOM_UART)
	mov	r0,#0x0
	mov	r6,#0x3
	adr     r2,UART_power_off_tbl_end
	movw    r3,#NT72668_STBCUART_BASE_LOW
	movt    r3,#NT72668_STBCUART_BASE_HIGH
retry_loop:
	adr     r1,UART_power_off_tbl_start
out_val2:
	ldr     r4,[r1],#0x4
	busyuart r5, r3
	senduart r4, r3
	cmp	r1,r2
	bne	out_val2
	add	r0,r0,#0x1
	cmp     r0,r6
	bne     retry_loop
#endif

	@ output "\r\n"
	print_CRLF			@ use r1, r2, r3

	/**
	 * STBC keypass
	 */
	mww		NT72668_IPC_KEY,    NT72668_IPC_KEY_PASS_0
	mww		NT72668_IPC_KEY,    NT72668_IPC_KEY_PASS_1
	mww		NT72668_IPC_KEY_EN, NT72668_IPC_KEY_PASS_2

#if defined(CONFIG_ARCH_NVT72673) || defined(CONFIG_ARCH_NVT72671)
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
#ifndef CONFIG_ARCH_HAVE_NO_MAU1
	.word 0xfd0e0000	@ MAU 1 base addr
#endif
mau_base_tbl_addr_end:
lv2_lv3_base_tbl_addr:
#if defined(CONFIG_ARCH_NVT72673) || defined(CONFIG_ARCH_NVT72671)
	.asciz "CH0 LV2"	@ CH 0 LV2 Base Address: 0xFD15_0000
	.word 0xFD150000
	.word 0xFFFFFFFF
	.asciz "CH0 LV3"	@ CH 0 LV3 Base Address: 0xFD1F_0000
	.word 0xFD1F0000
	.word 0x0000FFFF
	.asciz "CH1 LV2"	@ CH 1 LV2 Base Address: 0xFD1C_0000
	.word 0xFD1C0000
	.word 0x00FFFFFF
	.asciz "CH2 LV2"	@ CH 2 LV2 Base Address: 0xFD61_0000
	.word 0xFD610000
	.word 0xFFFFFFFF
	.asciz "CH2 LV3"	@ CH 2 LV3 Base Address: 0xFD78_0000
	.word 0xFD780000
	.word 0x0000FFFF
	.asciz "CH3 LV2"	@ CH 3 LV2 Base Address: 0xFD19_0000
	.word 0xFD190000
	.word 0x00FFFFFF
	#if defined(CONFIG_ARCH_NVT72671)
	.asciz "CH3 LV3"	@ CH 3 LV3 Base Address: 0xFD19_8000
	.word 0xFD198000
	.word 0x0000FFFF
	#endif
	.asciz "CH4 LV2"	@ CH 4 LV2 Base Address: 0xFD60_0000
	.word 0xFD600000
	.word 0xFFFFFFFF
	.asciz "CH4 LV3"	@ CH 4 LV3 Base Address: 0xFD12_0000
	.word 0xFD120000
	.word 0x0000FFFF
	.asciz "CH5 LV2"	@ CH 5 LV2 Base Address: 0xFD14_0000
	.word 0xFD140000
	.word 0xFFFFFFFF
	.asciz "CH5 LV3"	@ CH 5 LV3 Base Address: 0xFD73_0000
	.word 0xFD730000
	.word 0x0000FFFF
#else
	#error "lv2_lv3_base_tbl_addr not defined for current ARCH ! please check"
#endif
lv2_lv3_base_tbl_addr_end:
	nop
	.align
string_separate_line:
	.asciz "-------------------------------\r\n"
	.align
string_w_done_low_mem:
	.asciz "w_done_low_mem"
	.align
string_w_done_high_mem:
	.asciz "w_done_high_mem"
	.align
string_r_done_low_mem:
	.asciz "r_done_low_mem"
	.align
string_r_done_high_mem:
	.asciz "r_done_high_mem"
	.align
string_mau_ch0_w_done:
	.asciz "CH0 w_done"
	.align
string_mau_ch1_w_done:
	.asciz "CH1 w_done"
	.align
string_mau_ch2_w_done:
	.asciz "CH2 w_done"
	.align
string_mau_ch3_w_done:
	.asciz "CH3 w_done"
	.align
string_mau_ch4_w_done:
	.asciz "CH4 w_done"
	.align
string_mau_ch5_w_done:
	.asciz "CH5 w_done"
	.align
string_mau_ch6_w_done:
	.asciz "CH6 w_done"
	.align
string_mau_ch7_w_done:
	.asciz "CH7 w_done"
	.align
string_mau_ch0_r_done:
	.asciz "CH0 r_done"
	.align
string_mau_ch1_r_done:
	.asciz "CH1 r_done"
	.align
string_mau_ch2_r_done:
	.asciz "CH2 r_done"
	.align
string_mau_ch3_r_done:
	.asciz "CH3 r_done"
	.align
string_mau_ch4_r_done:
	.asciz "CH4 r_done"
	.align
string_mau_ch5_r_done:
	.asciz "CH5 r_done"
	.align
string_mau_ch6_r_done:
	.asciz "CH6 r_done"
	.align
string_mau_ch7_r_done:
	.asciz "CH7 r_done"
	.align
string_mau_wchq_empty:
	.asciz "wchq_empty"
	.align
string_mau_rchq_empty:
	.asciz "rchq_empty"
	.align
string_mau_mini_idle:
	.asciz "mini_idle"
	.align

power_off_end:

ENDPROC(nt72668_wait_for_die)

ENTRY(nt72668_cpu_resume)
	@ Novatek resume entry point

	b	cpu_resume	@ jump to generic resume
ENDPROC(nt72668_cpu_resume)

