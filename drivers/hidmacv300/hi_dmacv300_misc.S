	.arch armv7-a
	.fpu softvfp
	.eabi_attribute 20, 1	@ Tag_ABI_FP_denormal
	.eabi_attribute 21, 1	@ Tag_ABI_FP_exceptions
	.eabi_attribute 23, 3	@ Tag_ABI_FP_number_model
	.eabi_attribute 24, 1	@ Tag_ABI_align8_needed
	.eabi_attribute 25, 1	@ Tag_ABI_align8_preserved
	.eabi_attribute 26, 2	@ Tag_ABI_enum_size
	.eabi_attribute 30, 2	@ Tag_ABI_optimization_goals
	.eabi_attribute 34, 1	@ Tag_CPU_unaligned_access
	.eabi_attribute 18, 4	@ Tag_ABI_PCS_wchar_t
	.file	"hi_dmacv300_misc.c"
@ GNU C (Hisilicon_v300) version 4.8.3 20131202 (prerelease) (arm-hisiv300-linux-uclibcgnueabi)
@	compiled by GNU C version 4.1.2 20080704 (Red Hat 4.1.2-44), GMP version 5.0.5, MPFR version 3.1.1-p2, MPC version 1.0.1
@ GGC heuristics: --param ggc-min-expand=100 --param ggc-min-heapsize=131072
@ options passed:  -nostdinc
@ -I /home/lgpeng/hifone/git/kernel-3.10.y/arch/arm/include
@ -I arch/arm/include/generated -I include
@ -I /home/lgpeng/hifone/git/kernel-3.10.y/arch/arm/include/uapi
@ -I arch/arm/include/generated/uapi
@ -I /home/lgpeng/hifone/git/kernel-3.10.y/include/uapi
@ -I include/generated/uapi -I arch/arm/mach-hifone/include
@ -iprefix /opt/hisi-linux/x86-arm/arm-hisiv300-linux/bin/../lib/gcc/arm-hisiv300-linux-uclibcgnueabi/4.8.3/
@ -isysroot /opt/hisi-linux/x86-arm/arm-hisiv300-linux/bin/../target
@ -D __KERNEL__ -D __LINUX_ARM_ARCH__=7 -U arm -D CC_HAVE_ASM_GOTO
@ -D KBUILD_STR(s)=#s -D KBUILD_BASENAME=KBUILD_STR(hi_dmacv300_misc)
@ -D KBUILD_MODNAME=KBUILD_STR(hi_dmacv300_misc)
@ -isystem /opt/hisi-linux/x86-arm/arm-hisiv300-linux/bin/../lib/gcc/arm-hisiv300-linux-uclibcgnueabi/4.8.3/include
@ -include /home/lgpeng/hifone/git/kernel-3.10.y/include/linux/kconfig.h
@ -MD drivers/hidmacv300/.hi_dmacv300_misc.o.d
@ drivers/hidmacv300/hi_dmacv300_misc.c -mlittle-endian -mabi=aapcs-linux
@ -mno-thumb-interwork -marm -march=armv7-a -mfloat-abi=soft
@ -mtls-dialect=gnu -auxbase-strip drivers/hidmacv300/hi_dmacv300_misc.o
@ -O2 -Wall -Wundef -Wstrict-prototypes -Wno-trigraphs
@ -Werror=implicit-function-declaration -Wno-format-security
@ -Wframe-larger-than=1024 -Wno-unused-but-set-variable
@ -Wdeclaration-after-statement -Wno-pointer-sign -fno-strict-aliasing
@ -fno-common -fno-delete-null-pointer-checks -fno-dwarf2-cfi-asm
@ -funwind-tables -fno-stack-protector -fomit-frame-pointer
@ -fno-strict-overflow -fconserve-stack -fverbose-asm
@ options enabled:  -faggressive-loop-optimizations -fauto-inc-dec
@ -fbranch-count-reg -fcaller-saves -fcombine-stack-adjustments
@ -fcompare-elim -fcprop-registers -fcrossjumping -fcse-follow-jumps
@ -fdefer-pop -fdevirtualize -fearly-inlining
@ -feliminate-unused-debug-types -fexpensive-optimizations
@ -fforward-propagate -ffunction-cse -fgcse -fgcse-lm -fgnu-runtime
@ -fguess-branch-probability -fhoist-adjacent-loads -fident -fif-conversion
@ -fif-conversion2 -findirect-inlining -finline -finline-atomics
@ -finline-functions-called-once -finline-small-functions -fipa-cp
@ -fipa-profile -fipa-pure-const -fipa-reference -fipa-sra
@ -fira-hoist-pressure -fira-share-save-slots -fira-share-spill-slots
@ -fivopts -fkeep-static-consts -fleading-underscore -fmath-errno
@ -fmerge-constants -fmerge-debug-strings -fmove-loop-invariants
@ -fomit-frame-pointer -foptimize-register-move -foptimize-sibling-calls
@ -foptimize-strlen -fpartial-inlining -fpeephole -fpeephole2
@ -fprefetch-loop-arrays -freg-struct-return -fregmove -freorder-blocks
@ -freorder-functions -frerun-cse-after-loop
@ -fsched-critical-path-heuristic -fsched-dep-count-heuristic
@ -fsched-group-heuristic -fsched-interblock -fsched-last-insn-heuristic
@ -fsched-pressure -fsched-rank-heuristic -fsched-spec
@ -fsched-spec-insn-heuristic -fsched-stalled-insns-dep -fschedule-insns
@ -fschedule-insns2 -fsection-anchors -fshow-column -fshrink-wrap
@ -fsigned-zeros -fsplit-ivs-in-unroller -fsplit-wide-types
@ -fstrict-volatile-bitfields -fsync-libcalls -fthread-jumps
@ -ftoplevel-reorder -ftrapping-math -ftree-bit-ccp -ftree-builtin-call-dce
@ -ftree-ccp -ftree-ch -ftree-coalesce-vars -ftree-copy-prop
@ -ftree-copyrename -ftree-cselim -ftree-dce -ftree-dominator-opts
@ -ftree-dse -ftree-forwprop -ftree-fre -ftree-loop-if-convert
@ -ftree-loop-im -ftree-loop-ivcanon -ftree-loop-optimize
@ -ftree-parallelize-loops= -ftree-phiprop -ftree-pre -ftree-pta
@ -ftree-reassoc -ftree-scev-cprop -ftree-sink -ftree-slp-vectorize
@ -ftree-slsr -ftree-sra -ftree-switch-conversion -ftree-tail-merge
@ -ftree-ter -ftree-vect-loop-version -ftree-vrp -funit-at-a-time
@ -funwind-tables -fverbose-asm -fzero-initialized-in-bss -marm
@ -mlittle-endian -msched-prolog -muclibc -munaligned-access
@ -mvectorize-with-neon-quad

	.text
	.align	2
	.type	hi_dmac_open, %function
hi_dmac_open:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	mov	r0, #0	@,
	bx	lr	@
	.fnend
	.size	hi_dmac_open, .-hi_dmac_open
	.align	2
	.type	hi_dmac_release, %function
hi_dmac_release:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	mov	r0, #0	@,
	bx	lr	@
	.fnend
	.size	hi_dmac_release, .-hi_dmac_release
	.section	.exit.text,"ax",%progbits
	.align	2
	.type	hi_dmac_exit, %function
hi_dmac_exit:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	movw	r0, #:lower16:.LANCHOR0	@,
	movt	r0, #:upper16:.LANCHOR0	@,
	b	misc_deregister	@
	.fnend
	.size	hi_dmac_exit, .-hi_dmac_exit
	.section	.init.text,"ax",%progbits
	.align	2
	.type	hi_dmac_init, %function
hi_dmac_init:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	movw	r0, #:lower16:.LANCHOR0	@,
	movt	r0, #:upper16:.LANCHOR0	@,
	b	misc_register	@
	.fnend
	.size	hi_dmac_init, .-hi_dmac_init
	.text
	.align	2
	.type	hi_dmac_ioctl, %function
hi_dmac_ioctl:
	.fnstart
	@ args = 0, pretend = 0, frame = 16
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, lr}	@,
	.save {r4, r5, lr}
	.pad #20
	sub	sp, sp, #20	@,,
	mov	r4, r1	@ cmd, cmd
	mov	r0, sp	@,
	bic	r3, r0, #8128	@ tmp131,,
	bic	r3, r3, #63	@ D.20857, tmp131,
	ldr	r3, [r3, #8]	@ _20->addr_limit, _20->addr_limit
#APP
@ 434 "/home/lgpeng/hifone/git/kernel-3.10.y/arch/arm/include/asm/uaccess.h" 1
	adds r1, r2, #16; sbcccs r1, r1, r3; movcc r3, #0 @ roksum, arg,, flag
@ 0 "" 2
	cmp	r3, #0	@ flag,
	bne	.L6	@,
	mov	r1, r2	@, arg
	mov	r2, #16	@,
	bl	__copy_from_user	@
	subs	r5, r0, #0	@ n,
	bne	.L16	@,
	cmp	r4, #4	@ cmd,
	bne	.L13	@,
	ldr	r0, [sp, #4]	@, para.dst
	ldr	r1, [sp]	@, para.src
	ldr	r2, [sp, #8]	@, para.size
	bl	memcpy	@
	mov	r0, r5	@ D.20853, n
.L7:
	add	sp, sp, #20	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, pc}	@
.L6:
	mov	r0, sp	@,
	mov	r1, #16	@,
	bl	__memzero	@
	mvn	r0, #21	@ D.20853,
	add	sp, sp, #20	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, pc}	@
.L13:
	mov	r2, #51	@,
	movw	r0, #:lower16:.LC0	@,
	movw	r1, #:lower16:.LANCHOR1	@,
	movt	r0, #:upper16:.LC0	@,
	movt	r1, #:upper16:.LANCHOR1	@,
	bl	printk	@
	mov	r1, r4	@, cmd
	movw	r0, #:lower16:.LC1	@,
	movt	r0, #:upper16:.LC1	@,
	bl	printk	@
	movw	r0, #:lower16:.LC2	@,
	movt	r0, #:upper16:.LC2	@,
	bl	printk	@
	mov	r0, r5	@ D.20853, n
	b	.L7	@
.L16:
	mvn	r0, #21	@ D.20853,
	b	.L7	@
	.fnend
	.size	hi_dmac_ioctl, .-hi_dmac_ioctl
	.global	len
	.global	src
	.global	dest
	.section	.rodata
	.align	2
.LANCHOR1 = . + 0
	.type	__func__.20728, %object
	.size	__func__.20728, 14
__func__.20728:
	.ascii	"hi_dmac_ioctl\000"
	.space	2
	.type	hi_dmac_fops, %object
	.size	hi_dmac_fops, 108
hi_dmac_fops:
@ owner:
	.word	0
@ unlocked_ioctl:
	.space	28
	.word	hi_dmac_ioctl
@ open:
	.space	8
	.word	hi_dmac_open
@ release:
	.space	4
	.word	hi_dmac_release
	.space	52
	.section	.exitcall.exit,"aw",%progbits
	.align	2
	.type	__exitcall_hi_dmac_exit, %object
	.size	__exitcall_hi_dmac_exit, 4
__exitcall_hi_dmac_exit:
	.word	hi_dmac_exit
	.section	.initcall6.init,"aw",%progbits
	.align	2
	.type	__initcall_hi_dmac_init6, %object
	.size	__initcall_hi_dmac_init6, 4
__initcall_hi_dmac_init6:
	.word	hi_dmac_init
	.data
	.align	2
.LANCHOR0 = . + 0
	.type	hi_dmac_misc_device, %object
	.size	hi_dmac_misc_device, 36
hi_dmac_misc_device:
@ minor:
	.word	255
@ name:
	.word	.LC3
@ fops:
	.word	hi_dmac_fops
	.space	24
	.section	.rodata.str1.4,"aMS",%progbits,1
	.align	2
.LC0:
	.ascii	"\0013hidmac:%s:%d: \000"
	.space	3
.LC1:
	.ascii	"unknow command :%x\012\000"
.LC2:
	.ascii	"\012\000"
	.space	2
.LC3:
	.ascii	"hi_dmac\000"
	.bss
	.align	2
	.type	len, %object
	.size	len, 4
len:
	.space	4
	.type	src, %object
	.size	src, 4
src:
	.space	4
	.type	dest, %object
	.size	dest, 4
dest:
	.space	4
	.ident	"GCC: (Hisilicon_v300) 4.8.3 20131202 (prerelease)"
	.section	.note.GNU-stack,"",%progbits
