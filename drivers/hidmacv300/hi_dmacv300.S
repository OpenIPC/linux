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
	.file	"hi_dmacv300.c"
@ GNU C (Hisilicon_v300) version 4.8.3 20131202 (prerelease) (arm-hisiv300-linux-uclibcgnueabi)
@	compiled by GNU C version 4.1.2 20080704 (Red Hat 4.1.2-44), GMP version 5.0.5, MPFR version 3.1.1-p2, MPC version 1.0.1
@ GGC heuristics: --param ggc-min-expand=100 --param ggc-min-heapsize=131072
@ options passed:  -nostdinc
@ -I /home/lgpeng/hi3536/git/kernel-repo/arch/arm/include
@ -I arch/arm/include/generated -I include
@ -I /home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/uapi
@ -I arch/arm/include/generated/uapi
@ -I /home/lgpeng/hi3536/git/kernel-repo/include/uapi
@ -I include/generated/uapi -I arch/arm/mach-hi3536/include
@ -iprefix /opt/hisi-linux/x86-arm/arm-hisiv300-linux/bin/../lib/gcc/arm-hisiv300-linux-uclibcgnueabi/4.8.3/
@ -isysroot /opt/hisi-linux/x86-arm/arm-hisiv300-linux/bin/../target
@ -D __KERNEL__ -D __LINUX_ARM_ARCH__=7 -U arm -D CC_HAVE_ASM_GOTO
@ -D KBUILD_STR(s)=#s -D KBUILD_BASENAME=KBUILD_STR(hi_dmacv300)
@ -D KBUILD_MODNAME=KBUILD_STR(hi_dmacv300)
@ -isystem /opt/hisi-linux/x86-arm/arm-hisiv300-linux/bin/../lib/gcc/arm-hisiv300-linux-uclibcgnueabi/4.8.3/include
@ -include /home/lgpeng/hi3536/git/kernel-repo/include/linux/kconfig.h
@ -MD drivers/hidmacv300/.hi_dmacv300.o.d drivers/hidmacv300/hi_dmacv300.c
@ -mlittle-endian -mabi=aapcs-linux -mno-thumb-interwork -marm
@ -march=armv7-a -mfloat-abi=soft -mtls-dialect=gnu
@ -auxbase-strip drivers/hidmacv300/hi_dmacv300.o -O2 -Wall -Wundef
@ -Wstrict-prototypes -Wno-trigraphs -Werror=implicit-function-declaration
@ -Wno-format-security -Wframe-larger-than=1024
@ -Wno-unused-but-set-variable -Wdeclaration-after-statement
@ -Wno-pointer-sign -fno-strict-aliasing -fno-common
@ -fno-delete-null-pointer-checks -fno-dwarf2-cfi-asm
@ -fno-aggressive-loop-optimizations -funwind-tables -fno-stack-protector
@ -fomit-frame-pointer -fno-strict-overflow -fconserve-stack -fverbose-asm
@ options enabled:  -fauto-inc-dec -fbranch-count-reg -fcaller-saves
@ -fcombine-stack-adjustments -fcompare-elim -fcprop-registers
@ -fcrossjumping -fcse-follow-jumps -fdefer-pop -fdevirtualize
@ -fearly-inlining -feliminate-unused-debug-types -fexpensive-optimizations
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
	.global	hi_dmac_channel_free
	.type	hi_dmac_channel_free, %function
hi_dmac_channel_free:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	r3, #:lower16:.LANCHOR0	@ tmp112,
	movt	r3, #:upper16:.LANCHOR0	@ tmp112,
	add	ip, r3, r0, asl #2	@, tmp117, tmp112, channel,
	mov	r1, r0	@ channel, channel
	mov	r2, #0	@ tmp119,
	str	lr, [sp, #-4]!	@,
	.save {lr}
	mov	r0, r2	@, tmp119
	mov	lr, #121	@ tmp113,
	str	r2, [ip, #32]	@ tmp119, hi_function
	str	lr, [r3, r1, asl #2]	@ tmp113, hi_g_channel_status
	ldr	pc, [sp], #4	@
	.fnend
	.size	hi_dmac_channel_free, .-hi_dmac_channel_free
	.align	2
	.global	hi_dmac_start_m2m
	.type	hi_dmac_start_m2m, %function
hi_dmac_start_m2m:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	ip, #:lower16:.LANCHOR0	@ tmp131,
	movt	ip, #:upper16:.LANCHOR0	@ tmp131,
	stmfd	sp!, {r4, r5, r6, r7, r8, lr}	@,
	.save {r4, r5, r6, r7, r8, lr}
	mov	lr, r0, asl #6	@ D.25461, channel,
	ldr	r5, [ip, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	add	lr, lr, #2064	@ tmp130, D.25461,
	add	r4, lr, #12	@ D.25461, tmp130,
	mov	r0, #0	@ tmp133,
	add	r6, lr, #4	@ D.25461, tmp130,
	add	r7, lr, #8	@ D.25461, tmp130,
	str	r0, [r5, r4]	@ tmp133, *_6
	movw	r5, #16512	@ tmp147,
	ldr	r8, [ip, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	movt	r5, 49972	@ tmp147,
	str	r3, [r8, lr]	@ uwnumtransfers, *_10
	ldr	r3, [ip, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	str	r1, [r3, r6]	@ psource, *_15
	ldr	r3, [ip, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	str	r2, [r3, r7]	@ pdest, *_20
	ldr	r3, [ip, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	str	r5, [r3, r4]	@ tmp147, *_24
	ldmfd	sp!, {r4, r5, r6, r7, r8, pc}	@
	.fnend
	.size	hi_dmac_start_m2m, .-hi_dmac_start_m2m
	.align	2
	.global	hi_dmac_register_isr
	.type	hi_dmac_register_isr, %function
hi_dmac_register_isr:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	cmp	r0, #7	@ channel,
	mov	r2, r0	@ channel, channel
	stmfd	sp!, {r4, lr}	@,
	.save {r4, lr}
	bhi	.L11	@,
	movw	r3, #:lower16:.LANCHOR0	@ tmp121,
	movt	r3, #:upper16:.LANCHOR0	@ tmp121,
	ldr	r0, [r3, r0, asl #2]	@ tmp122, hi_g_channel_status
	cmp	r0, #121	@ tmp122,
	bne	.L12	@,
	ldr	ip, [r3, #64]	@ hi_reg_dmac_base_va.8, hi_reg_dmac_base_va
	add	r4, r3, r2, asl #2	@, tmp129, tmp121, channel,
	mov	lr, #1	@ tmp125,
	mov	r0, #0	@ D.25465,
	mov	lr, lr, asl r2	@ D.25466, tmp125,
	str	r1, [r4, #32]	@ pisr, hi_function
	str	lr, [ip, #1536]	@ D.25466, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.8_8 + 1536B]
	mov	r1, #120	@ tmp132,
	str	lr, [ip, #1552]	@ D.25466, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.8_8 + 1552B]
	str	r1, [r3, r2, asl #2]	@ tmp132, hi_g_channel_status
	str	lr, [ip, #1560]	@ D.25466, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.8_8 + 1560B]
	ldmfd	sp!, {r4, pc}	@
.L11:
	mov	r1, r0	@, channel
	movw	r0, #:lower16:.LC0	@,
	movt	r0, #:upper16:.LC0	@,
	bl	printk	@
	mvn	r0, #0	@ D.25465,
	ldmfd	sp!, {r4, pc}	@
.L12:
	mov	r1, r2	@, channel
	movw	r0, #:lower16:.LC1	@,
	movt	r0, #:upper16:.LC1	@,
	bl	printk	@
	mvn	r0, #0	@ D.25465,
	ldmfd	sp!, {r4, pc}	@
	.fnend
	.size	hi_dmac_register_isr, .-hi_dmac_register_isr
	.section	.exit.text,"ax",%progbits
	.align	2
	.type	hi_dmac_module_exit, %function
hi_dmac_module_exit:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r3, r4, r5, lr}	@,
	.save {r3, r4, r5, lr}
	movw	r4, #:lower16:.LANCHOR0	@ tmp111,
	movt	r4, #:upper16:.LANCHOR0	@ tmp111,
	mov	r1, #0	@,
	mov	r0, #43	@,
	movw	r5, #:lower16:.LANCHOR1	@ tmp112,
	movt	r5, #:upper16:.LANCHOR1	@ tmp112,
	bl	free_irq	@
	ldr	r0, [r4, #64]	@, hi_reg_dmac_base_va
	bl	__arm_iounmap	@
	mov	r0, r5	@, tmp112
	bl	platform_device_unregister	@
	add	r0, r5, #376	@, tmp112,
	bl	platform_driver_unregister	@
	mov	r3, #0	@ tmp116,
	str	r3, [r4, #68]	@ tmp116, vdma_flag
	ldmfd	sp!, {r3, r4, r5, pc}	@
	.fnend
	.size	hi_dmac_module_exit, .-hi_dmac_module_exit
	.text
	.align	2
	.type	hi_iommu_remove, %function
hi_iommu_remove:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r3, r4, r5, lr}	@,
	.save {r3, r4, r5, lr}
	add	r5, r0, #16	@ D.25476, pdev,
	mov	r0, r5	@, D.25476
	bl	dev_get_drvdata	@
	movw	r3, #:lower16:.LANCHOR1	@ tmp118,
	movt	r3, #:upper16:.LANCHOR1	@ tmp118,
	ldr	r3, [r3, #460]	@ iommu_trace_level, iommu_trace_level
	cmp	r3, #2	@ iommu_trace_level,
	mov	r4, r0	@ D.25475,
	ble	.L22	@,
.L16:
	mov	r0, r5	@, D.25476
	mov	r1, #0	@,
	bl	dev_set_drvdata	@
	cmp	r4, #0	@ D.25475,
	beq	.L17	@,
	ldr	r0, [r4, #4]	@, MEM[(struct hi_iommu_controller *)_19].irq
	mov	r1, r4	@, D.25475
	bl	free_irq	@
	ldr	r0, [r4]	@, MEM[(struct hi_iommu_controller *)_19].base
	bl	__arm_iounmap	@
	mov	r0, r4	@, D.25475
	bl	kfree	@
.L17:
	movw	r3, #:lower16:.LANCHOR0	@ tmp127,
	movt	r3, #:upper16:.LANCHOR0	@ tmp127,
	mov	r2, #0	@ tmp128,
	mov	r0, r2	@, tmp128
	str	r2, [r3, #72]	@ tmp128, g_host
	ldmfd	sp!, {r3, r4, r5, pc}	@
.L22:
	movw	r2, #1026	@,
	movw	r0, #:lower16:.LC2	@,
	movw	r1, #:lower16:.LANCHOR2	@,
	movt	r0, #:upper16:.LC2	@,
	movt	r1, #:upper16:.LANCHOR2	@,
	bl	printk	@
	movw	r0, #:lower16:.LC3	@,
	movt	r0, #:upper16:.LC3	@,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	b	.L16	@
	.fnend
	.size	hi_iommu_remove, .-hi_iommu_remove
	.align	2
	.type	hi_iommu_irq, %function
hi_iommu_irq:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, r7, r8, lr}	@,
	.save {r4, r5, r6, r7, r8, lr}
	movw	r0, #:lower16:.LC5	@,
	mov	r6, r1	@ dev_id, dev_id
	movt	r0, #:upper16:.LC5	@,
	ldr	r1, .L32	@,
	mov	r8, #88	@ tmp160,
	bl	printk	@
	ldr	r7, .L32+4	@ ivtmp.194,
	movt	r8, 1	@ tmp160,
	movw	r4, #32856	@ ivtmp.190,
.L26:
	ldr	r3, [r6]	@ MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base
	add	r3, r3, r4	@ D.25494, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, ivtmp.190
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r5, [r3]	@ fsr, MEM[(volatile u32 *)_12]
@ 0 "" 2
@ 817 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	movw	r3, #510	@ D.25495,
	and	r3, r3, r5	@ D.25495, D.25495, fsr
	cmp	r3, #0	@ D.25495,
	bne	.L31	@,
.L24:
#APP
@ 832 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ldr	r3, [r6]	@ MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base
	add	r3, r3, r4	@ D.25494, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, ivtmp.190
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r5, [r3]	@ fsr, MEM[(volatile u32 *)_40]
@ 0 "" 2
	add	r4, r4, #4096	@ ivtmp.190, ivtmp.190,
	add	r7, r7, #12	@ ivtmp.194, ivtmp.194,
	cmp	r4, r8	@ ivtmp.190, tmp160
	bne	.L26	@,
	mov	r0, #1	@,
	ldmfd	sp!, {r4, r5, r6, r7, r8, pc}	@
.L31:
	ldr	r2, [r6]	@ MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base
	add	r3, r4, #8	@ D.25496, ivtmp.190,
	add	r3, r2, r3	@ D.25494, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, D.25496
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r2, [r3]	@ far, MEM[(volatile u32 *)_18]
@ 0 "" 2
@ 819 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ldr	r2, [r6]	@ MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base
	add	r3, r4, #16	@ D.25496, ivtmp.190,
	add	r3, r2, r3	@ D.25494, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, D.25496
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r2, [r3]	@ wnr, MEM[(volatile u32 *)_23]
@ 0 "" 2
@ 820 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ldr	r3, [r6]	@ MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base
	add	r3, r3, r4	@ D.25494, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, ivtmp.190
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r5, [r3]	@ fsr, MEM[(volatile u32 *)_27]
@ 0 "" 2
@ 823 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
@ 824 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ldr	r3, [r6]	@ MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base
	add	r3, r3, r4	@ D.25494, MEM[(struct hi_iommu_controller *)dev_id_5(D)].base, ivtmp.190
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r5, [r3]	@ fsr, MEM[(volatile u32 *)_32]
@ 0 "" 2
	movw	r0, #:lower16:.LC6	@,
	movt	r0, #:upper16:.LC6	@,
	bl	printk	@
	mov	r0, r7	@, ivtmp.194
	mov	r1, #3	@,
	mov	r2, #1	@,
	mov	r3, #0	@,
	bl	__wake_up	@
	mov	r0, #94	@,
	bl	disable_irq_nosync	@
	b	.L24	@
.L33:
	.align	2
.L32:
	.word	.LANCHOR2+16
	.word	.LANCHOR0+76
	.fnend
	.size	hi_iommu_irq, .-hi_iommu_irq
	.align	2
	.global	hi_dmac_channelstart
	.type	hi_dmac_channelstart, %function
hi_dmac_channelstart:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	cmp	r0, #7	@ u32channel,
	stmfd	sp!, {r3, lr}	@,
	.save {r3, lr}
	bhi	.L38	@,
	movw	r2, #:lower16:.LANCHOR0	@ tmp120,
	movt	r2, #:upper16:.LANCHOR0	@ tmp120,
	mov	r3, r0, asl #6	@ D.25511, u32channel,
	mov	ip, #114	@ tmp121,
	ldr	r1, [r2, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	add	r3, r3, #2064	@ D.25511, D.25511,
	add	r3, r3, #12	@ D.25511, D.25511,
	str	ip, [r2, r0, asl #2]	@ tmp121, hi_g_channel_status
	mov	r0, #0	@ D.25510,
	ldr	r2, [r1, r3]	@ D.25511, *_10
	orr	r2, r2, #1	@ D.25511, D.25511,
	str	r2, [r1, r3]	@ D.25511, *_10
	ldmfd	sp!, {r3, pc}	@
.L38:
	mov	r1, #8	@,
	movw	r0, #:lower16:.LC7	@,
	movt	r0, #:upper16:.LC7	@,
	bl	printk	@
	mvn	r0, #21	@ D.25510,
	ldmfd	sp!, {r3, pc}	@
	.fnend
	.size	hi_dmac_channelstart, .-hi_dmac_channelstart
	.align	2
	.global	hi_iommu_checkpagefault
	.type	hi_iommu_checkpagefault, %function
hi_iommu_checkpagefault:
	.fnstart
	@ args = 0, pretend = 0, frame = 32
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	r3, #:lower16:.LANCHOR0	@ tmp142,
	movt	r3, #:upper16:.LANCHOR0	@ tmp142,
	stmfd	sp!, {r4, lr}	@,
	.save {r4, lr}
	mov	r2, r0, asl #12	@ D.25517, index,
	ldr	r1, [r3, #72]	@ g_host, g_host
	add	r2, r2, #32768	@ D.25517, D.25517,
	add	r2, r2, #88	@ D.25517, D.25517,
	.pad #32
	sub	sp, sp, #32	@,,
	ldr	r1, [r1]	@ g_host.0_3->base, g_host.0_3->base
	add	r1, r1, r2	@ D.25516, g_host.0_3->base, D.25517
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr ip, [r1]	@ __v, MEM[(volatile u32 *)_9]
@ 0 "" 2
@ 123 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	movw	r1, #510	@ D.25518,
	mov	r0, r0, asl #2	@ tmp143, index,
	and	r1, r1, ip	@ D.25518, D.25518, __v
	add	r4, sp, #32	@,,
	add	lr, r4, r0	@ tmp131,, tmp143
	cmp	r1, #0	@ D.25518,
	str	ip, [lr, #-32]	@ __v, fsr
	beq	.L39	@,
#APP
@ 125 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ldr	r1, [r3, #72]	@ g_host, g_host
	add	r3, sp, #32	@,,
	add	r0, r3, r0	@ tmp137,, tmp143
	ldr	r1, [r1]	@ g_host.0_16->base, g_host.0_16->base
	ldr	r3, [r0, #-32]	@ D.25518, fsr
	add	r2, r1, r2	@ D.25516, g_host.0_16->base, D.25517
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r2]	@ D.25518, MEM[(volatile u32 *)_18]
@ 0 "" 2
.L39:
	add	sp, sp, #32	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, pc}	@
	.fnend
	.size	hi_iommu_checkpagefault, .-hi_iommu_checkpagefault
	.align	2
	.type	dmac_isr, %function
dmac_isr:
	.fnstart
	@ args = 0, pretend = 0, frame = 24
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, lr}	@,
	.save {r4, r5, r6, r7, r8, r9, r10, fp, lr}
	.pad #28
	sub	sp, sp, #28	@,,
	movw	r2, #:lower16:.LANCHOR0	@,
	movt	r2, #:upper16:.LANCHOR0	@,
	str	r2, [sp, #8]	@, %sfp
	add	r2, sp, #24	@,,
	ldr	r1, [sp, #8]	@, %sfp
	mov	r3, #0	@ tmp143,
	str	r2, [sp, #12]	@, %sfp
	mov	ip, r3	@ i.17, tmp143
	mov	r8, #1	@ tmp212,
	ldr	r2, [r1, #64]	@ hi_reg_dmac_base_va.16, hi_reg_dmac_base_va
	mov	r9, r1	@ tmp213,
	ldr	r7, [r2]	@ channel_status, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_5]
	ldr	r2, [sp, #12]	@, %sfp
	str	r3, [r2, #-4]!	@ tmp143, i
	str	r2, [sp, #12]	@, %sfp
.L51:
	mov	lr, r8, asl ip	@ D.25523, tmp212,
	movw	r4, #:lower16:.LANCHOR0	@ tmp146,
	tst	lr, r7	@ D.25523, channel_status
	add	r2, r9, ip, asl #2	@, tmp203, tmp213, i.17,
	mov	r10, #1	@ tmp144,
	movt	r4, #:upper16:.LANCHOR0	@ tmp146,
	beq	.L46	@,
	ldr	r3, [sp, #8]	@, %sfp
	mov	r1, r2	@, tmp203
	ldr	r0, [sp, #12]	@, %sfp
	ldr	r5, [r3, #64]	@ hi_reg_dmac_base_va.16, hi_reg_dmac_base_va
	ldr	r3, [r5, #4]	@ channel_tc_status, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_13 + 4B]
	ldr	r6, [r5, #12]	@ channel_config_err, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_13 + 12B]
	ldr	fp, [r5, #16]	@ channel_data_err, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_13 + 16B]
	mov	r3, r3, lsr ip	@ D.25523, channel_tc_status,
	ands	r3, r3, r10	@ D.25523, D.25523,
	mov	r6, r6, lsr ip	@ D.25523, channel_config_err,
	mov	fp, fp, lsr ip	@ D.25523, channel_data_err,
	bne	.L59	@,
	ands	r6, r6, #1	@ D.25523, D.25523,
	bne	.L60	@,
	tst	fp, #1	@ D.25523,
	bne	.L61	@,
	ldr	r3, [r2, #32]	@ D.25525, hi_function
	cmp	r3, #0	@ D.25525,
	beq	.L46	@,
	blx	r3	@ D.25525
.L46:
	ldr	ip, [sp, #20]	@ i, i
	add	ip, ip, #1	@ i.19, i,
	str	ip, [sp, #20]	@ i.19, i
	cmp	ip, #7	@ i.19,
	bls	.L51	@,
.L48:
	mov	r0, #1	@,
	add	sp, sp, #28	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, pc}	@
.L59:
	add	r0, ip, ip, asl #1	@, tmp161, i.17, i.17,
	add	r3, r4, #76	@ tmp158, tmp146,
	add	r6, r4, ip, asl #2	@, tmp154, tmp146, i.17,
	str	lr, [r5, #1536]	@ D.25523, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_54 + 1536B]
	add	r0, r3, r0, asl #2	@,, tmp158, tmp161,
	mov	r2, r10	@, tmp144
	mov	r1, #3	@,
	mov	r3, #0	@,
	mov	lr, #116	@ tmp150,
	str	r10, [r6, #172]	@ tmp144, wake_channel_flag
	str	lr, [r4, ip, asl #2]	@ tmp150, hi_g_channel_status
	bl	__wake_up	@
	mov	r0, #1	@,
	add	sp, sp, #28	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, pc}	@
.L60:
	add	r0, ip, ip, asl #1	@, tmp178, i.17, i.17,
	add	r1, r4, #76	@ tmp175, tmp146,
	add	r7, r4, ip, asl #2	@, tmp171, tmp146, i.17,
	mov	r6, #3	@ tmp173,
	str	lr, [r5, #1552]	@ D.25523, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_51 + 1552B]
	add	r0, r1, r0, asl #2	@,, tmp175, tmp178,
	mov	r2, r10	@, tmp144
	mov	r1, r6	@, tmp173
	mvn	lr, #116	@ tmp167,
	str	r6, [r7, #172]	@ tmp173, wake_channel_flag
	str	lr, [r4, ip, asl #2]	@ tmp167, hi_g_channel_status
	bl	__wake_up	@
	mov	r0, #1	@,
	add	sp, sp, #28	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, pc}	@
.L61:
	mov	r0, ip	@, i.17
	mvn	r2, #117	@ tmp184,
	str	r2, [r4, ip, asl #2]	@ tmp184, hi_g_channel_status
	str	r6, [sp, #4]	@ tmp3,
	bl	hi_iommu_checkpagefault	@
	ldr	r2, [sp, #20]	@ i.17, i
	mov	ip, #3	@ tmp192,
	ldr	lr, [r4, #64]	@ hi_reg_dmac_base_va.16, hi_reg_dmac_base_va
	add	r1, r4, #76	@ tmp194, tmp146,
	ldr	r3, [sp, #4]	@,
	mov	r5, r10, asl r2	@ D.25523, tmp144,
	add	r0, r2, r2, asl #1	@, tmp197, i.17, i.17,
	add	r4, r4, r2, asl #2	@, tmp190, tmp146, i.17,
	str	r5, [lr, #1560]	@ D.25523, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.16_35 + 1560B]
	mov	r2, r10	@, tmp144
	add	r0, r1, r0, asl #2	@,, tmp194, tmp197,
	mov	r1, ip	@, tmp192
	str	ip, [r4, #172]	@ tmp192, wake_channel_flag
	bl	__wake_up	@
	mov	r0, #1	@,
	add	sp, sp, #28	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, pc}	@
	.fnend
	.size	dmac_isr, .-dmac_isr
	.align	2
	.global	hi_iommu_checkpagefault_poll
	.type	hi_iommu_checkpagefault_poll, %function
hi_iommu_checkpagefault_poll:
	.fnstart
	@ args = 0, pretend = 0, frame = 32
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	r3, #:lower16:.LANCHOR0	@ tmp142,
	movt	r3, #:upper16:.LANCHOR0	@ tmp142,
	stmfd	sp!, {r4, lr}	@,
	.save {r4, lr}
	mov	r2, r0, asl #12	@ D.25531, index,
	ldr	r1, [r3, #72]	@ g_host, g_host
	add	r2, r2, #32768	@ D.25531, D.25531,
	add	r2, r2, #88	@ D.25531, D.25531,
	.pad #32
	sub	sp, sp, #32	@,,
	ldr	r1, [r1]	@ g_host.2_3->base, g_host.2_3->base
	add	r1, r1, r2	@ D.25530, g_host.2_3->base, D.25531
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr ip, [r1]	@ __v, MEM[(volatile u32 *)_9]
@ 0 "" 2
@ 135 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	movw	r1, #510	@ D.25532,
	mov	r0, r0, asl #2	@ tmp143, index,
	and	r1, r1, ip	@ D.25532, D.25532, __v
	add	r4, sp, #32	@,,
	add	lr, r4, r0	@ tmp131,, tmp143
	cmp	r1, #0	@ D.25532,
	str	ip, [lr, #-32]	@ __v, fsr
	beq	.L62	@,
#APP
@ 137 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ldr	r1, [r3, #72]	@ g_host, g_host
	add	r3, sp, #32	@,,
	add	r0, r3, r0	@ tmp137,, tmp143
	ldr	r1, [r1]	@ g_host.2_16->base, g_host.2_16->base
	ldr	r3, [r0, #-32]	@ D.25532, fsr
	add	r2, r1, r2	@ D.25530, g_host.2_16->base, D.25531
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r2]	@ D.25532, MEM[(volatile u32 *)_18]
@ 0 "" 2
.L62:
	add	sp, sp, #32	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, pc}	@
	.fnend
	.size	hi_iommu_checkpagefault_poll, .-hi_iommu_checkpagefault_poll
	.align	2
	.global	hi_dmac_wait
	.type	hi_dmac_wait, %function
hi_dmac_wait:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, lr}	@,
	.save {r4, r5, r6, lr}
	movw	r5, #:lower16:.LANCHOR0	@ tmp152,
	movt	r5, #:upper16:.LANCHOR0	@ tmp152,
	mov	r2, #1	@ tmp135,
	mov	r6, r0	@ channel, channel
	mov	r2, r2, asl r0	@ D.25542, tmp135,
	ldr	r3, [r5, #64]	@ D.25543, hi_reg_dmac_base_va
	mov	ip, #1048576	@ D.25542,
	b	.L73	@
.L69:
	tst	r4, r2	@ channel_config_err, D.25542
	bne	.L77	@,
	tst	lr, r2	@ channel_data_err, D.25542
	bne	.L78	@,
	subs	ip, ip, #1	@ D.25542, D.25542,
	beq	.L79	@,
.L73:
	ldr	lr, [r3, #1536]	@ channel_tc_status, MEM[(volatile unsigned int *)_39 + 1536B]
	ldr	r4, [r3, #1552]	@ channel_config_err, MEM[(volatile unsigned int *)_39 + 1552B]
	tst	r2, lr	@ D.25542, channel_tc_status
	ldr	lr, [r3, #1560]	@ channel_data_err, MEM[(volatile unsigned int *)_39 + 1560B]
	beq	.L69	@,
	mov	r2, #1	@ tmp139,
	mov	r0, #116	@ tmp138,
	mov	r2, r2, asl r6	@ D.25542, tmp139,
	str	r0, [r5, r6, asl #2]	@ tmp138, hi_g_channel_status
	str	r2, [r3, #1536]	@ D.25542, MEM[(volatile unsigned int *)_39 + 1536B]
	ldmfd	sp!, {r4, r5, r6, pc}	@
.L78:
	mov	r0, r6	@, channel
	mvn	r3, #117	@ tmp148,
	str	r3, [r5, r6, asl #2]	@ tmp148, hi_g_channel_status
	bl	hi_iommu_checkpagefault_poll	@
	ldr	r3, [r5, #64]	@ hi_reg_dmac_base_va.22, hi_reg_dmac_base_va
	mov	r2, #1	@ tmp150,
	mov	r6, r2, asl r6	@ D.25542, tmp150,
	mvn	r0, #0	@ D.25541,
	str	r6, [r3, #1560]	@ D.25542, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.22_30 + 1560B]
	ldmfd	sp!, {r4, r5, r6, pc}	@
.L79:
	mvn	r0, #0	@ D.25541,
	ldmfd	sp!, {r4, r5, r6, pc}	@
.L77:
	mov	r1, r6	@, channel
	movw	r0, #:lower16:.LC8	@,
	movt	r0, #:upper16:.LC8	@,
	mvn	r3, #116	@ tmp142,
	str	r3, [r5, r6, asl #2]	@ tmp142, hi_g_channel_status
	bl	printk	@
	ldr	r3, [r5, #64]	@ hi_reg_dmac_base_va.22, hi_reg_dmac_base_va
	mov	r2, #1	@ tmp145,
	mov	r6, r2, asl r6	@ D.25542, tmp145,
	mvn	r0, #0	@ D.25541,
	str	r6, [r3, #1552]	@ D.25542, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.22_22 + 1552B]
	ldmfd	sp!, {r4, r5, r6, pc}	@
	.fnend
	.size	hi_dmac_wait, .-hi_dmac_wait
	.align	2
	.global	hi_dmac_check_over
	.type	hi_dmac_check_over, %function
hi_dmac_check_over:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	r3, #:lower16:.LANCHOR0	@ tmp121,
	movt	r3, #:upper16:.LANCHOR0	@ tmp121,
	stmfd	sp!, {r4, lr}	@,
	.save {r4, lr}
	ldr	r4, [r3, r0, asl #2]	@ D.25547, hi_g_channel_status
	cmn	r4, #117	@ D.25547,
	beq	.L98	@,
	cmn	r4, #118	@ D.25547,
	beq	.L98	@,
	cmp	r4, #114	@ D.25547,
	beq	.L82	@,
	cmp	r4, #120	@ D.25547,
	beq	.L82	@,
	cmp	r4, #121	@ D.25547,
	beq	.L82	@,
	cmn	r4, #119	@ D.25547,
	beq	.L99	@,
	cmp	r4, #116	@ D.25547,
	beq	.L82	@,
	ldmfd	sp!, {r4, pc}	@
.L99:
	mov	r1, r0	@, channel
	movw	r0, #:lower16:.LC9	@,
	movt	r0, #:upper16:.LC9	@,
	bl	printk	@
.L82:
	mov	r0, r4	@ <retval>, D.25547
	ldmfd	sp!, {r4, pc}	@
.L98:
	mov	r2, r0, asl #6	@ D.25548, channel,
	ldr	ip, [r3, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	add	r2, r2, #2064	@ D.25548, D.25548,
	mov	lr, #0	@ tmp135,
	add	r2, r2, #12	@ D.25548, D.25548,
	mov	r1, #121	@ tmp137,
	str	lr, [ip, r2]	@ tmp135,* D.25548
	str	r1, [r3, r0, asl #2]	@ tmp137, hi_g_channel_status
	mov	r0, r4	@ <retval>, D.25547
	ldmfd	sp!, {r4, pc}	@
	.fnend
	.size	hi_dmac_check_over, .-hi_dmac_check_over
	.align	2
	.global	hi_dmac_channel_allocate
	.type	hi_dmac_channel_allocate, %function
hi_dmac_channel_allocate:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, lr}	@,
	.save {r4, r5, r6, lr}
	mov	r6, r0	@ pisr, pisr
	ldr	r0, .L110	@,
	mov	r4, #0	@ i,
	bl	_raw_spin_lock_irqsave	@
	mov	r5, r0	@ flags,
.L102:
	mov	r0, r4	@, i
	add	r4, r4, #1	@ i, i,
	bl	hi_dmac_check_over	@
	cmp	r4, #8	@ i,
	bne	.L102	@,
	movw	ip, #:lower16:.LANCHOR0	@ tmp172,
	movt	ip, #:upper16:.LANCHOR0	@ tmp172,
	sub	r3, ip, #4	@ ivtmp.228, tmp172,
	mov	r4, #0	@ i,
	ldr	r2, [ip, #64]	@ hi_reg_dmac_base_va.5, hi_reg_dmac_base_va
	ldr	r1, [r2, #1680]	@ channelinfo, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.5_11 + 1680B]
	uxth	r1, r1	@ channelinfo, channelinfo
	b	.L106	@
.L103:
	add	r4, r4, #1	@ i, i,
	cmp	r4, #8	@ i,
	beq	.L109	@,
.L106:
	ldr	r2, [r3, #4]!	@ MEM[base: _36, offset: 0B], MEM[base: _36, offset: 0B]
	cmp	r2, #121	@ MEM[base: _36, offset: 0B],
	bne	.L103	@,
	mov	r2, r1, lsr r4	@ tmp, channelinfo,
	tst	r2, #1	@ tmp,
	bne	.L103	@,
	add	r2, ip, r4, asl #2	@, tmp163, tmp172, i,
	mov	r1, r5	@, flags
	ldr	r0, .L110	@,
	mov	r3, #120	@ tmp166,
	str	r6, [r2, #32]	@ pisr, hi_function
	str	r3, [ip, r4, asl #2]	@ tmp166, hi_g_channel_status
	bl	_raw_spin_unlock_irqrestore	@
	mov	r0, r4	@ D.25572, i
	ldmfd	sp!, {r4, r5, r6, pc}	@
.L109:
	mov	r1, r5	@, flags
	ldr	r0, .L110	@,
	bl	_raw_spin_unlock_irqrestore	@
	mov	r0, #101	@ D.25572,
	ldmfd	sp!, {r4, r5, r6, pc}	@
.L111:
	.align	2
.L110:
	.word	.LANCHOR0+204
	.fnend
	.size	hi_dmac_channel_allocate, .-hi_dmac_channel_allocate
	.align	2
	.global	hi_dmac_init
	.type	hi_dmac_init, %function
hi_dmac_init:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r3, lr}	@,
	.save {r3, lr}
	mov	r0, #0	@,
	mov	r1, #12288	@,
	movt	r0, 4648	@,
	mov	r2, #0	@,
	bl	__arm_ioremap	@
	movw	r3, #:lower16:.LANCHOR0	@ tmp113,
	movt	r3, #:upper16:.LANCHOR0	@ tmp113,
	cmp	r0, #0	@ hi_reg_dmac_base_va.12,
	str	r0, [r3, #64]	@ hi_reg_dmac_base_va.12, hi_reg_dmac_base_va
	beq	.L115	@,
.L113:
	mov	r0, #0	@,
	ldmfd	sp!, {r3, pc}	@
.L115:
	movw	r0, #:lower16:.LC10	@,
	mov	r1, #0	@,
	movt	r0, #:upper16:.LC10	@,
	movt	r1, 4648	@,
	bl	printk	@
	b	.L113	@
	.fnend
	.size	hi_dmac_init, .-hi_dmac_init
	.align	2
	.global	dmac_config_addr_feature
	.type	dmac_config_addr_feature, %function
dmac_config_addr_feature:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	r3, #:lower16:.LANCHOR0	@ tmp151,
	movt	r3, #:upper16:.LANCHOR0	@ tmp151,
	str	lr, [sp, #-4]!	@,
	.save {lr}
	mov	r0, r0, asl #6	@ D.25580, channel,
	ldr	lr, [r3, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	add	r0, r0, #2080	@ D.25580, D.25580,
	sub	r1, r1, #1	@ D.25580, dest,
	movw	ip, #65534	@ tmp140,
	movt	ip, 48895	@ tmp140,
	sub	r2, r2, #1	@ D.25580, src,
	cmp	r1, ip	@ D.25580, tmp140
	mov	r1, #0	@ tmp138,
	str	r1, [lr, r0]	@ tmp138, *_8
	ldr	r1, [r3, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	ldr	ip, [r1, r0]	@ D.25580,* D.25580
	bicls	ip, ip, #131072	@ D.25580, D.25580,
	orrhi	ip, ip, #131072	@ D.25580, D.25580,
	str	ip, [r1, r0]	@ D.25580,* D.25580
	movw	r1, #65534	@ tmp146,
	ldr	r3, [r3, #64]	@ hi_reg_dmac_base_va, hi_reg_dmac_base_va
	movt	r1, 48895	@ tmp146,
	cmp	r2, r1	@ D.25580, tmp146
	ldr	r2, [r3, r0]	@ D.25580,* D.25580
	bicls	r2, r2, #32	@ D.25580, D.25580,
	orrhi	r2, r2, #32	@ D.25580, D.25580,
	str	r2, [r3, r0]	@ D.25580,* D.25580
	ldr	pc, [sp], #4	@
	.fnend
	.size	dmac_config_addr_feature, .-dmac_config_addr_feature
	.align	2
	.global	hi_dmac_driver_init
	.type	hi_dmac_driver_init, %function
hi_dmac_driver_init:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, r7, r8, lr}	@,
	.save {r4, r5, r6, r7, r8, lr}
	.pad #8
	sub	sp, sp, #8	@,,
	bl	hi_dmac_init	@
	mov	r3, #0	@ tmp121,
	mov	r2, r3	@, tmp121
	str	r3, [sp, #4]	@ tmp121,
	movw	r0, #:lower16:.LC11	@ tmp120,
	movw	r1, #:lower16:dmac_isr	@,
	movt	r0, #:upper16:.LC11	@ tmp120,
	movt	r1, #:upper16:dmac_isr	@,
	str	r0, [sp]	@ tmp120,
	mov	r0, #43	@,
	bl	request_threaded_irq	@
	subs	r8, r0, #0	@ D.25600,
	bne	.L127	@,
	movw	r7, #:lower16:.LANCHOR0	@ tmp123,
	movt	r7, #:upper16:.LANCHOR0	@ tmp123,
	sub	r5, r7, #4	@ ivtmp.253, tmp123,
	add	r4, r7, #76	@ ivtmp.255, tmp123,
	ldr	r3, [r7, #64]	@ hi_reg_dmac_base_va.15, hi_reg_dmac_base_va
	add	r7, r7, #28	@ D.25603, tmp123,
	mov	r6, #121	@ tmp135,
	mov	r2, #255	@ tmp124,
	str	r2, [r3, #24]	@ tmp124, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.15_9 + 24B]
	str	r2, [r3, #32]	@ tmp124, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.15_9 + 32B]
	str	r2, [r3, #36]	@ tmp124, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.15_9 + 36B]
.L125:
	mov	r0, r4	@, ivtmp.255
	str	r6, [r5, #4]!	@ tmp135, MEM[base: _28, offset: 0B]
	movw	r1, #:lower16:.LC13	@,
	ldr	r2, .L128	@,
	movt	r1, #:upper16:.LC13	@,
	add	r4, r4, #12	@ ivtmp.255, ivtmp.255,
	bl	__init_waitqueue_head	@
	cmp	r5, r7	@ ivtmp.253, D.25603
	bne	.L125	@,
.L124:
	mov	r0, r8	@, D.25600
	add	sp, sp, #8	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, r7, r8, pc}	@
.L127:
	movw	r0, #:lower16:.LC12	@,
	mov	r1, #43	@,
	movt	r0, #:upper16:.LC12	@,
	mvn	r8, #0	@ D.25600,
	bl	printk	@
	b	.L124	@
.L129:
	.align	2
.L128:
	.word	.LANCHOR0+208
	.fnend
	.size	hi_dmac_driver_init, .-hi_dmac_driver_init
	.section	.init.text,"ax",%progbits
	.align	2
	.type	hi_dmac_module_init, %function
hi_dmac_module_init:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, lr}	@,
	.save {r4, lr}
#APP
@ 1088 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	mov	r3, #0	@ tmp116,
	mov	r2, #10	@ tmp117,
	movt	r3, 64772	@ tmp116,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r2, [r3, #224]	@ tmp117, MEM[(volatile u32 *)4244898016B]
@ 0 "" 2
	movw	r3, #:lower16:arm_delay_ops	@ tmp119,
	movt	r3, #:upper16:arm_delay_ops	@ tmp119,
	movw	r0, #55032	@,
	movt	r0, 163	@,
	ldr	r3, [r3, #4]	@ arm_delay_ops.const_udelay, arm_delay_ops.const_udelay
	blx	r3	@ arm_delay_ops.const_udelay
	movw	r0, #:lower16:.LANCHOR1	@,
	movt	r0, #:upper16:.LANCHOR1	@,
	bl	platform_device_register	@
	subs	r4, r0, #0	@ ret,
	beq	.L131	@,
	movw	r0, #:lower16:.LC14	@,
	ldr	r1, .L137	@,
	movt	r0, #:upper16:.LC14	@,
	movw	r2, #1094	@,
	bl	printk	@
	movw	r0, #:lower16:.LC15	@,
	movt	r0, #:upper16:.LC15	@,
	b	.L136	@
.L131:
	ldr	r0, .L137+4	@,
	bl	platform_driver_register	@
	subs	r4, r0, #0	@ ret,
	beq	.L133	@,
	movw	r0, #:lower16:.LANCHOR1	@,
	movt	r0, #:upper16:.LANCHOR1	@,
	bl	platform_device_unregister	@
	movw	r0, #:lower16:.LC14	@,
	ldr	r1, .L137	@,
	movt	r0, #:upper16:.LC14	@,
	movw	r2, #1101	@,
	bl	printk	@
	movw	r0, #:lower16:.LC16	@,
	movt	r0, #:upper16:.LC16	@,
.L136:
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	mov	r0, r4	@ D.25609, ret
	ldmfd	sp!, {r4, pc}	@
.L133:
	bl	hi_dmac_driver_init	@
	cmp	r0, #0	@ ret
	movweq	r3, #:lower16:.LANCHOR0	@ tmp138,
	movteq	r3, #:upper16:.LANCHOR0	@ tmp138,
	moveq	r2, #1	@ tmp139,
	mvnne	r0, #0	@ D.25609,
	streq	r2, [r3, #68]	@ tmp139, vdma_flag
	ldmfd	sp!, {r4, pc}	@
.L138:
	.align	2
.L137:
	.word	.LANCHOR2+32
	.word	.LANCHOR1+376
	.fnend
	.size	hi_dmac_module_init, .-hi_dmac_module_init
	.text
	.align	2
	.global	hi_iommu_attach
	.type	hi_iommu_attach, %function
hi_iommu_attach:
	.fnstart
	@ args = 0, pretend = 0, frame = 32
	@ frame_needed = 0, uses_anonymous_args = 0
	str	lr, [sp, #-4]!	@,
	.save {lr}
	.pad #36
	sub	sp, sp, #36	@,,
	add	lr, sp, #32	@,,
	movw	r2, #:lower16:init_mm	@ tmp188,
	mov	r3, sp	@,
	bic	r1, r3, #8128	@ tmp140,,
	bic	r1, r1, #63	@ D.25622, tmp140,
	movw	r3, #:lower16:.LANCHOR0	@ tmp137,
	movt	r3, #:upper16:.LANCHOR0	@ tmp137,
	add	ip, lr, r0, asl #2	@, tmp144,, index,
	ldr	r1, [r1, #12]	@ _41->task, _41->task
	mov	lr, #0	@ tmp146,
	ldr	r3, [r3, #72]	@ g_host, g_host
	movt	r2, #:upper16:init_mm	@ tmp188,
	str	lr, [ip, #-32]	@ tmp146, reg
	ldr	r1, [r1, #196]	@ mm, _5->mm
	ldr	r3, [r3]	@ base, g_host.25_3->base
	cmp	r1, lr	@ mm,
	moveq	r1, r2	@ mm, tmp188
#APP
@ 607 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	ip, sp, #32	@,,
	mov	r2, r0, asl #12	@ D.25619, index,
	add	lr, ip, r0, asl #2	@, tmp149,, index,
	add	ip, r2, #34304	@ D.25619, D.25619,
	add	ip, ip, #24	@ D.25619, D.25619,
	ldr	lr, [lr, #-32]	@ D.25617, reg
	add	ip, r3, ip	@ D.25620, base, D.25619
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str lr, [ip]	@ D.25617, MEM[(volatile u32 *)_14]
@ 0 "" 2
	add	lr, sp, #32	@,,
	ldr	r1, [r1, #40]	@ mm_1->pgd, mm_1->pgd
	add	ip, lr, r0, asl #2	@, tmp157,, index,
#APP
@ 175 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/memory.h" 1
	@ __pv_stub
1:	add	r1, r1, #-2130706432	@ t, mm_1->pgd,
	.pushsection .pv_table,"a"
	.long	1b
	.popsection

@ 0 "" 2
	orr	r1, r1, #72	@ D.25617, t,
	str	r1, [ip, #-32]	@ D.25617, reg
#APP
@ 612 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	lr, sp, #32	@,,
	add	r1, r2, #32768	@ D.25619, D.25619,
	add	ip, lr, r0, asl #2	@, tmp162,, index,
	add	r1, r1, #32	@ D.25619, D.25619,
	add	r1, r3, r1	@ D.25620, base, D.25619
	ldr	ip, [ip, #-32]	@ D.25617, reg
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str ip, [r1]	@ D.25617, MEM[(volatile u32 *)_24]
@ 0 "" 2
	add	ip, sp, #32	@,,
	add	r1, ip, r0, asl #2	@, tmp168,, index,
	mov	ip, #1	@ tmp170,
	str	ip, [r1, #-32]	@ tmp170, reg
#APP
@ 615 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	lr, sp, #32	@,,
	add	r1, r2, #32768	@ D.25619, D.25619,
	add	ip, lr, r0, asl #2	@, tmp173,, index,
	add	r1, r1, #4	@ D.25619, D.25619,
	add	r1, r3, r1	@ D.25620, base, D.25619
	ldr	ip, [ip, #-32]	@ D.25617, reg
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str ip, [r1]	@ D.25617, MEM[(volatile u32 *)_30]
@ 0 "" 2
	add	ip, sp, #32	@,,
	add	r1, ip, r0, asl #2	@, tmp179,, index,
	movw	ip, #4135	@ tmp181,
	str	ip, [r1, #-32]	@ tmp181, reg
#APP
@ 618 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	lr, sp, #32	@,,
	add	r2, r2, #32768	@ D.25619, D.25619,
	add	r0, lr, r0, asl #2	@, tmp184,, index,
	add	r3, r3, r2	@ D.25620, base, D.25619
	ldr	r2, [r0, #-32]	@ D.25617, reg
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r2, [r3]	@ D.25617, MEM[(volatile u32 *)_36]
@ 0 "" 2
	mov	r0, #0	@,
	add	sp, sp, #36	@,,
	@ sp needed	@
	ldr	pc, [sp], #4	@
	.fnend
	.size	hi_iommu_attach, .-hi_iommu_attach
	.align	2
	.global	hi_iommu_detach
	.type	hi_iommu_detach, %function
hi_iommu_detach:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	mov	r0, #0	@,
	bx	lr	@
	.fnend
	.size	hi_iommu_detach, .-hi_iommu_detach
	.align	2
	.global	hi_iommu_resume
	.type	hi_iommu_resume, %function
hi_iommu_resume:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	movw	r3, #:lower16:.LANCHOR0	@ tmp117,
	movt	r3, #:upper16:.LANCHOR0	@ tmp117,
	ldr	r3, [r3, #72]	@ g_host, g_host
	ldr	r3, [r3]	@ base, g_host.27_2->base
#APP
@ 632 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r0, r3, r0, asl #12	@, D.25629, base, index,
	mov	r3, #0	@ tmp122,
	add	r0, r0, #32768	@ D.25630, D.25629,
	add	r0, r0, #8	@ D.25630, D.25630,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r0]	@ tmp122, MEM[(volatile u32 *)_9]
@ 0 "" 2
	bx	lr	@
	.fnend
	.size	hi_iommu_resume, .-hi_iommu_resume
	.align	2
	.global	dmac_transfer_fix
	.type	dmac_transfer_fix, %function
dmac_transfer_fix:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	movw	r3, #:lower16:.LANCHOR0	@ tmp117,
	movt	r3, #:upper16:.LANCHOR0	@ tmp117,
	ldr	r3, [r3, #72]	@ g_host, g_host
	ldr	r3, [r3]	@ base, g_host.27_4->base
#APP
@ 632 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r0, r3, r0, asl #12	@, D.25633, base, index,
	mov	r3, #0	@ tmp122,
	add	r0, r0, #32768	@ D.25634, D.25633,
	add	r0, r0, #8	@ D.25634, D.25634,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r0]	@ tmp122, MEM[(volatile u32 *)_9]
@ 0 "" 2
	bx	lr	@
	.fnend
	.size	dmac_transfer_fix, .-dmac_transfer_fix
	.align	2
	.global	disable_intr_channel
	.type	disable_intr_channel, %function
disable_intr_channel:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, lr}	@,
	.save {r4, r5, r6, lr}
	movw	r4, #:lower16:.LANCHOR0	@ tmp123,
	movt	r4, #:upper16:.LANCHOR0	@ tmp123,
	mov	r6, r0	@ channel, channel
	add	r5, r4, #208	@ tmp124, tmp123,
	mov	r0, r5	@, tmp124
	bl	_raw_spin_lock_irqsave	@
	ldr	r3, [r4, #64]	@ hi_reg_dmac_base_va.28, hi_reg_dmac_base_va
	mov	r2, #1	@ tmp127,
	mvn	r2, r2, asl r6	@ D.25637, tmp127,
	ldr	ip, [r3, #24]	@ D.25637, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.28_4 + 24B]
	and	ip, ip, r2	@ D.25637, D.25637, D.25637
	str	ip, [r3, #24]	@ D.25637, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.28_4 + 24B]
	ldr	ip, [r3, #32]	@ D.25637, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.28_4 + 32B]
	and	ip, ip, r2	@ D.25637, D.25637, D.25637
	str	ip, [r3, #32]	@ D.25637, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.28_4 + 32B]
	ldr	ip, [r3, #36]	@ D.25637, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.28_4 + 36B]
	and	r2, r2, ip	@ D.25637, D.25637, D.25637
	str	r2, [r3, #36]	@ D.25637, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.28_4 + 36B]
	mov	r1, r0	@ flags,
	mov	r0, r5	@, tmp124
	ldmfd	sp!, {r4, r5, r6, lr}	@
	b	_raw_spin_unlock_irqrestore	@
	.fnend
	.size	disable_intr_channel, .-disable_intr_channel
	.align	2
	.global	enable_intr_channel
	.type	enable_intr_channel, %function
enable_intr_channel:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, lr}	@,
	.save {r4, r5, r6, lr}
	movw	r4, #:lower16:.LANCHOR0	@ tmp122,
	movt	r4, #:upper16:.LANCHOR0	@ tmp122,
	mov	r6, r0	@ channel, channel
	add	r5, r4, #208	@ tmp123, tmp122,
	mov	r0, r5	@, tmp123
	bl	_raw_spin_lock_irqsave	@
	ldr	r3, [r4, #64]	@ hi_reg_dmac_base_va.30, hi_reg_dmac_base_va
	mov	r2, #1	@ tmp125,
	mov	r2, r2, asl r6	@ D.25641, tmp125,
	ldr	ip, [r3, #24]	@ D.25641, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.30_4 + 24B]
	orr	ip, r2, ip	@ D.25641, D.25641, D.25641
	str	ip, [r3, #24]	@ D.25641, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.30_4 + 24B]
	ldr	ip, [r3, #32]	@ D.25641, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.30_4 + 32B]
	orr	ip, r2, ip	@ D.25641, D.25641, D.25641
	str	ip, [r3, #32]	@ D.25641, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.30_4 + 32B]
	ldr	ip, [r3, #36]	@ D.25641, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.30_4 + 36B]
	orr	r2, r2, ip	@ D.25641, D.25641, D.25641
	str	r2, [r3, #36]	@ D.25641, MEM[(volatile unsigned int *)hi_reg_dmac_base_va.30_4 + 36B]
	mov	r1, r0	@ flags,
	mov	r0, r5	@, tmp123
	ldmfd	sp!, {r4, r5, r6, lr}	@
	b	_raw_spin_unlock_irqrestore	@
	.fnend
	.size	enable_intr_channel, .-enable_intr_channel
	.align	2
	.global	hi_dmac_m2m_transfer
	.type	hi_dmac_m2m_transfer, %function
hi_dmac_m2m_transfer:
	.fnstart
	@ args = 0, pretend = 0, frame = 24
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, lr}	@,
	.save {r4, r5, r6, r7, r8, r9, r10, fp, lr}
	mov	r7, r0	@ psource, psource
	.pad #28
	sub	sp, sp, #28	@,,
	mov	r0, #0	@,
	mov	r6, r1	@ pdest, pdest
	mov	fp, r2	@ uwtransfersize, uwtransfersize
	bl	hi_dmac_channel_allocate	@
	cmp	r0, #101	@ D.25646,
	mov	r4, r0	@ D.25646,
	beq	.L164	@,
	mov	r3, sp	@,
	mov	r2, r7	@, psource
	bic	r10, r3, #8128	@ tmp218,,
	mov	r1, r6	@, pdest
	bl	dmac_config_addr_feature	@
	bic	r3, r10, #63	@ D.25650, tmp218,
	ldr	r3, [r3, #4]	@ *_59, *_59
	bics	r2, r3, #1073741824	@, *_59,
	bne	.L182	@,
.L152:
	movw	r5, #:lower16:.LANCHOR0	@ tmp217,
	mov	r8, r4, asl #2	@ tmp215, D.25646,
	movt	r5, #:upper16:.LANCHOR0	@ tmp217,
	mov	r0, r4	@, D.25646
	add	r9, r5, r8	@ tmp152, tmp217, tmp215
	bl	hi_iommu_attach	@
	mov	r1, r7	@, psource
	mov	r2, r6	@, pdest
	mov	r3, fp	@, uwtransfersize
	mov	r0, r4	@, D.25646
	mov	ip, #0	@ tmp154,
	str	ip, [r9, #172]	@ tmp154, wake_channel_flag
	bl	hi_dmac_start_m2m	@
	cmp	r0, #0	@,
	beq	.L153	@,
.L155:
	mvn	r6, #0	@ ret,
.L154:
	add	r8, r5, r8	@ tmp210, tmp217, tmp215
	mov	r0, r6	@ D.25646, ret
	mov	r2, #0	@ tmp212,
	mov	r3, #121	@ tmp206,
	str	r2, [r8, #32]	@ tmp212, hi_function
	str	r3, [r5, r4, asl #2]	@ tmp206, hi_g_channel_status
.L180:
	add	sp, sp, #28	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, r7, r8, r9, r10, fp, pc}	@
.L182:
	mov	r0, r4	@, D.25646
	bl	disable_intr_channel	@
	b	.L152	@
.L153:
	mov	r0, r4	@, D.25646
	bl	hi_dmac_channelstart	@
	subs	r6, r0, #0	@ D.25646,
	bne	.L155	@,
	bic	r10, r10, #63	@ D.25650, tmp218,
	ldr	r3, [r10, #4]	@ *_62, *_62
	bics	r2, r3, #1073741824	@, *_62,
	bne	.L183	@,
	ldr	r3, [r9, #172]	@ D.25648, wake_channel_flag
	cmp	r3, #0	@ D.25648,
	bne	.L165	@,
	ldr	r2, [r10, #12]	@ _65->task, _65->task
	add	r7, r4, r4, asl #1	@, tmp182, D.25646, D.25646,
	add	r1, r5, #76	@ tmp179, tmp217,
	str	r3, [sp, #4]	@ D.25648, __wait
	add	r7, r1, r7, asl #2	@, D.25652, tmp179, tmp182,
	movw	r3, #:lower16:autoremove_wake_function	@ tmp173,
	str	r2, [sp, #8]	@ _65->task, __wait.private
	movt	r3, #:upper16:autoremove_wake_function	@ tmp173,
	add	r2, sp, #16	@ tmp175,,
	mov	r6, #100	@ ret,
	str	r2, [sp, #16]	@ tmp175, __wait.task_list.next
	str	r3, [sp, #12]	@ tmp173, __wait.func
	str	r2, [sp, #20]	@ tmp175, __wait.task_list.prev
	b	.L161	@
.L184:
	bl	schedule_timeout	@
	subs	r6, r0, #0	@ ret,
	beq	.L160	@,
.L161:
	mov	r0, r7	@, D.25652
	add	r1, sp, #4	@,,
	mov	r2, #2	@,
	bl	prepare_to_wait	@
	ldr	r3, [r9, #172]	@ tmp190, wake_channel_flag
	mov	r0, r6	@, ret
	cmp	r3, #0	@ tmp190,
	beq	.L184	@,
	cmp	r6, #0	@ ret,
	beq	.L160	@,
	mov	r0, r7	@, D.25652
	add	r1, sp, #4	@,,
	bl	finish_wait	@
.L162:
	add	r3, r5, r8	@ tmp203, tmp217, tmp215
	ldr	r3, [r3, #172]	@ D.25648, wake_channel_flag
	b	.L158	@
.L165:
	mov	r6, #100	@ ret,
.L158:
	cmp	r3, #3	@ D.25648,
	mvneq	r6, #0	@ ret,
	b	.L154	@
.L183:
	mov	r0, r4	@, D.25646
	bl	hi_dmac_wait	@
	cmp	r0, #116	@,
	mov	r0, r4	@, D.25646
	mvnne	r6, #0	@ ret,
	bl	enable_intr_channel	@
	b	.L154	@
.L164:
	mvn	r0, #0	@ D.25646,
	b	.L180	@
.L160:
	add	r3, r5, r8	@ tmp194, tmp217, tmp215
	mov	r0, r7	@, D.25652
	add	r1, sp, #4	@,,
	ldr	r6, [r3, #172]	@ tmp197, wake_channel_flag
	adds	r6, r6, #0	@ ret, tmp197,
	movne	r6, #1	@ ret,
	bl	finish_wait	@
	cmp	r6, #0	@ ret,
	beq	.L155	@,
	b	.L162	@
	.fnend
	.size	hi_dmac_m2m_transfer, .-hi_dmac_m2m_transfer
	.align	2
	.global	hi_memcpy
	.type	hi_memcpy, %function
hi_memcpy:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r3, lr}	@,
	.save {r3, lr}
	mov	r3, r0	@ dst, dst
	mov	r0, r1	@, src
	mov	r1, r3	@, dst
	bl	hi_dmac_m2m_transfer	@
	and	r0, r0, r0, asr #31	@,
	ldmfd	sp!, {r3, pc}	@
	.fnend
	.size	hi_memcpy, .-hi_memcpy
	.align	2
	.global	hi_iommu_hardware_init
	.type	hi_iommu_hardware_init, %function
hi_iommu_hardware_init:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	stmfd	sp!, {r4, r5, r6, r7, r8, lr}	@,
	.save {r4, r5, r6, r7, r8, lr}
	ldr	r4, [r0]	@ base, host_25(D)->base
#APP
@ 844 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	mov	r3, #0	@ tmp174,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #96]	@ tmp174, MEM[(volatile u32 *)_28]
@ 0 "" 2
@ 845 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #108]	@ tmp175, MEM[(volatile u32 *)_31]
@ 0 "" 2
@ 846 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #104]	@ tmp176, MEM[(volatile u32 *)_34]
@ 0 "" 2
@ 847 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r7, r4, #112	@ D.25731, base,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #112]	@ tmp177, MEM[(volatile u32 *)_37]
@ 0 "" 2
@ 475 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #112]	@ tmp178, MEM[(volatile u32 *)_37]
@ 0 "" 2
	add	r5, r4, #116	@ D.25728, base,
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r3, [r4, #116]	@ __v, MEM[(volatile u32 *)_11]
@ 0 "" 2
@ 476 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	tst	r3, #1	@ __v,
	beq	.L189	@,
	movw	r6, #16959	@ D.25730,
	movw	r8, #:lower16:arm_delay_ops	@ tmp225,
	movt	r6, 15	@ D.25730,
	movt	r8, #:upper16:arm_delay_ops	@ tmp225,
	b	.L190	@
.L192:
	subs	r6, r6, #1	@ D.25730, D.25730,
	beq	.L224	@,
.L190:
	ldr	r3, [r8, #4]	@ arm_delay_ops.const_udelay, arm_delay_ops.const_udelay
	movw	r0, #41838	@,
	movt	r0, 1	@,
	blx	r3	@ arm_delay_ops.const_udelay
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r3, [r5]	@ __v, MEM[(volatile u32 *)_11]
@ 0 "" 2
@ 476 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	tst	r3, #1	@ __v,
	bne	.L192	@,
.L189:
#APP
@ 859 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	movw	r3, #6198	@ tmp191,
	movt	r3, 32	@ tmp191,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4]	@ tmp191, MEM[(volatile u32 *)base_26]
@ 0 "" 2
@ 864 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	mov	r3, #33554432	@ tmp192,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #4]	@ tmp192, MEM[(volatile u32 *)_43]
@ 0 "" 2
	mov	r3, #0	@ i,
.L195:
#APP
@ 869 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	orr	r1, r3, #-2147483648	@ reg.36, i,
	add	r2, r4, r3, asl #2	@, D.25732, base, i,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r1, [r2, #2048]	@ reg.36, MEM[(volatile u32 *)_51]
@ 0 "" 2
	add	r3, r3, #1	@ i, i,
	cmp	r3, #8	@ i,
	bne	.L195	@,
	mov	r3, #0	@ reg,
.L197:
#APP
@ 876 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	orr	r1, r3, #50331648	@ reg.36, reg,
	add	r2, r4, r3, asl #2	@, D.25732, base, reg,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r1, [r2, #3072]	@ reg.36, MEM[(volatile u32 *)_60]
@ 0 "" 2
	add	r3, r3, #1	@ reg, reg,
	cmp	r3, #8	@ reg,
	bne	.L197	@,
	mov	r3, #0	@ i,
	mov	r1, #126976	@ tmp232,
.L199:
#APP
@ 882 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r2, r4, r3, asl #2	@, D.25733, base, i,
	add	r2, r2, #4096	@ D.25729, D.25733,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r1, [r2]	@ tmp232, MEM[(volatile u32 *)_69]
@ 0 "" 2
	add	r3, r3, #1	@ i, i,
	cmp	r3, #8	@ i,
	bne	.L199	@,
	mov	r3, #0	@ i,
	mov	r1, r3	@ tmp231, i
.L201:
#APP
@ 887 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r2, r4, r3, asl #2	@, D.25733, base, i,
	add	r2, r2, #6144	@ D.25729, D.25733,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r1, [r2]	@ tmp231, MEM[(volatile u32 *)_77]
@ 0 "" 2
	add	r3, r3, #1	@ i, i,
	cmp	r3, #8	@ i,
	bne	.L201	@,
	add	r0, r4, #32768	@ D.25730, base,
	mov	r3, #0	@ ivtmp.315,
	add	r0, r0, #16	@ D.25730, D.25730,
	add	r2, r4, #32768	@ tmp224, base,
	mov	ip, r3	@ tmp230, ivtmp.315
.L203:
#APP
@ 892 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r1, r0, r3	@ D.25729, D.25730, ivtmp.315
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str ip, [r1]	@ tmp230, MEM[(volatile u32 *)_96]
@ 0 "" 2
	add	r3, r3, #4096	@ ivtmp.315, ivtmp.315,
	cmp	r3, #32768	@ ivtmp.315,
	bne	.L203	@,
	add	r0, r4, #32768	@ D.25730, base,
	mov	r3, #0	@ ivtmp.307,
	add	r0, r0, #48	@ D.25730, D.25730,
	mov	ip, r3	@ tmp229, ivtmp.307
.L205:
#APP
@ 897 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r1, r0, r3	@ D.25729, D.25730, ivtmp.307
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str ip, [r1]	@ tmp229, MEM[(volatile u32 *)_191]
@ 0 "" 2
	add	r3, r3, #4096	@ ivtmp.307, ivtmp.307,
	cmp	r3, #32768	@ ivtmp.307,
	bne	.L205	@,
	add	r2, r2, #52	@ ivtmp.298, tmp224,
	mov	r3, #0	@ reg,
.L207:
#APP
@ 902 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r2]	@ reg, MEM[(volatile u32 *)_103]
@ 0 "" 2
	add	r3, r3, #1	@ reg, reg,
	add	r2, r2, #4096	@ ivtmp.298, ivtmp.298,
	cmp	r3, #8	@ reg,
	bne	.L207	@,
	add	r1, r4, #32768	@ D.25730, base,
	movw	r0, #33192	@ tmp228,
	add	r1, r1, #56	@ D.25730, D.25730,
	movt	r0, 10	@ tmp228,
	mov	r3, #0	@ ivtmp.291,
.L209:
#APP
@ 936 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	add	r2, r1, r3	@ D.25729, D.25730, ivtmp.291
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r0, [r2]	@ tmp228, MEM[(volatile u32 *)_120]
@ 0 "" 2
	add	r3, r3, #4096	@ ivtmp.291, ivtmp.291,
	cmp	r3, #32768	@ ivtmp.291,
	bne	.L209	@,
	add	r0, r4, #32768	@ D.25730, base,
	mov	r3, #0	@ ivtmp.283,
	add	r0, r0, #60	@ D.25730, D.25730,
.L211:
#APP
@ 941 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	movw	r2, #16448	@ tmp215,
	add	r1, r0, r3	@ D.25729, D.25730, ivtmp.283
	bfi	r2, r2, #16, #16	@ tmp215, tmp215,,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r2, [r1]	@ tmp215, MEM[(volatile u32 *)_12]
@ 0 "" 2
	add	r3, r3, #4096	@ ivtmp.283, ivtmp.283,
	cmp	r3, #32768	@ ivtmp.283,
	bne	.L211	@,
#APP
@ 945 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	mov	r3, #0	@ tmp216,
#APP
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #100]	@ tmp216, MEM[(volatile u32 *)_122]
@ 0 "" 2
@ 946 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
@ 90 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	str r3, [r4, #112]	@ tmp217, MEM[(volatile u32 *)_37]
@ 0 "" 2
.L213:
#APP
@ 107 "/home/lgpeng/hi3536/git/kernel-repo/arch/arm/include/asm/io.h" 1
	ldr r0, [r7]	@ __v, MEM[(volatile u32 *)_37]
@ 0 "" 2
@ 948 "drivers/hidmacv300/hi_dmacv300.c" 1
	dsb
@ 0 "" 2
	ands	r0, r0, #1	@ D.25727, __v,
	bne	.L213	@,
	ldmfd	sp!, {r4, r5, r6, r7, r8, pc}	@
.L224:
	ldr	r1, .L225	@,
	mov	r2, #480	@,
	movw	r0, #:lower16:.LC14	@,
	movt	r0, #:upper16:.LC14	@,
	bl	printk	@
	movw	r0, #:lower16:.LC17	@,
	movt	r0, #:upper16:.LC17	@,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	b	.L189	@
.L226:
	.align	2
.L225:
	.word	.LANCHOR2+52
	.fnend
	.size	hi_iommu_hardware_init, .-hi_iommu_hardware_init
	.align	2
	.type	hi_iommu_probe, %function
hi_iommu_probe:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	movw	r3, #:lower16:.LANCHOR1	@ tmp125,
	movt	r3, #:upper16:.LANCHOR1	@ tmp125,
	stmfd	sp!, {r4, r5, r6, lr}	@,
	.save {r4, r5, r6, lr}
	mov	r5, r0	@ pdev, pdev
	ldr	r3, [r3, #460]	@ iommu_trace_level, iommu_trace_level
	.pad #8
	sub	sp, sp, #8	@,,
	cmp	r3, #2	@ iommu_trace_level,
	ble	.L240	@,
.L228:
	movw	r3, #:lower16:kmalloc_caches	@ tmp132,
	movt	r3, #:upper16:kmalloc_caches	@ tmp132,
	movw	r1, #32976	@,
	ldr	r0, [r3, #24]	@, kmalloc_caches
	bl	kmem_cache_alloc	@
	subs	r4, r0, #0	@ D.25743,
	beq	.L241	@,
	mov	r0, r5	@, pdev
	mov	r1, #512	@,
	mov	r2, #0	@,
	bl	platform_get_resource	@
	subs	r6, r0, #0	@ io_res,
	beq	.L242	@,
	ldr	r1, .L246	@,
	movw	r0, #:lower16:.LC20	@,
	ldr	r2, [r6]	@, io_res_19->start
	movt	r0, #:upper16:.LC20	@,
	bl	printk	@
	ldr	r0, [r6]	@, io_res_19->start
	mov	r1, #65536	@,
	mov	r2, #0	@,
	bl	__arm_ioremap	@
	cmp	r0, #0	@ D.25743,
	str	r0, [r4]	@ D.25743, MEM[(struct hi_iommu_controller *)_56].base
	beq	.L243	@,
	mov	r1, r4	@, D.25743
	add	r0, r5, #16	@, pdev,
	bl	dev_set_drvdata	@
	mov	r0, r5	@, pdev
	mov	r1, #0	@,
	bl	platform_get_irq	@
	subs	r3, r0, #0	@ irq,
	blt	.L244	@,
	mov	r2, #0	@,
	str	r3, [r4, #4]	@ irq, MEM[(struct hi_iommu_controller *)_56].irq
	movw	r1, #:lower16:.LC23	@ tmp163,
	str	r4, [sp, #4]	@ D.25743,
	movt	r1, #:upper16:.LC23	@ tmp163,
	mov	r3, r2	@,
	str	r1, [sp]	@ tmp163,
	movw	r1, #:lower16:hi_iommu_irq	@,
	movt	r1, #:upper16:hi_iommu_irq	@,
	bl	request_threaded_irq	@
	subs	r6, r0, #0	@ ret,
	bne	.L245	@,
	movw	r5, #:lower16:.LANCHOR0	@ tmp170,
	movt	r5, #:upper16:.LANCHOR0	@ tmp170,
	str	r6, [r4, #8]	@ ret, MEM[(struct hi_iommu_controller *)_56].lock.D.5955.rlock.raw_lock.D.5931.slock
	mov	r0, r4	@, D.25743
	str	r6, [r5, #204]	@ ret, my_lock.D.5955.rlock.raw_lock.D.5931.slock
	str	r6, [r5, #208]	@ ret, reg_lock.D.5955.rlock.raw_lock.D.5931.slock
	bl	hi_iommu_hardware_init	@
	mov	r0, r6	@ D.25741, ret
	str	r4, [r5, #72]	@ D.25743, g_host
.L238:
	add	sp, sp, #8	@,,
	@ sp needed	@
	ldmfd	sp!, {r4, r5, r6, pc}	@
.L240:
	ldr	r1, .L246	@,
	mov	r2, #964	@,
	movw	r0, #:lower16:.LC2	@,
	movt	r0, #:upper16:.LC2	@,
	bl	printk	@
	movw	r0, #:lower16:.LC3	@,
	movt	r0, #:upper16:.LC3	@,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	b	.L228	@
.L245:
	ldr	r1, .L246	@,
	mov	r2, #1000	@,
	movw	r0, #:lower16:.LC14	@,
	movt	r0, #:upper16:.LC14	@,
	bl	printk	@
	movw	r0, #:lower16:.LC24	@,
	movt	r0, #:upper16:.LC24	@,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
.L232:
	ldr	r0, [r4]	@ D.25743, MEM[(struct hi_iommu_controller *)_56].base
	cmp	r0, #0	@ D.25743,
	beq	.L237	@,
	bl	__arm_iounmap	@
.L237:
	mov	r0, r4	@, D.25743
	bl	kfree	@
	mov	r0, r6	@ D.25741, ret
	b	.L238	@
.L244:
	ldr	r1, .L246	@,
	mov	r2, #992	@,
	movw	r0, #:lower16:.LC14	@,
	movt	r0, #:upper16:.LC14	@,
	bl	printk	@
	movw	r0, #:lower16:.LC22	@,
	movt	r0, #:upper16:.LC22	@,
	mvn	r6, #21	@ ret,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	b	.L232	@
.L243:
	ldr	r1, .L246	@,
	movw	r2, #983	@,
	movw	r0, #:lower16:.LC14	@,
	movt	r0, #:upper16:.LC14	@,
	bl	printk	@
	movw	r0, #:lower16:.LC21	@,
	movt	r0, #:upper16:.LC21	@,
	mvn	r6, #11	@ ret,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	b	.L232	@
.L241:
	ldr	r1, .L246	@,
	mov	r2, #968	@,
	movw	r0, #:lower16:.LC14	@,
	movt	r0, #:upper16:.LC14	@,
	bl	printk	@
	movw	r0, #:lower16:.LC18	@,
	movt	r0, #:upper16:.LC18	@,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	mvn	r0, #11	@ D.25741,
	b	.L238	@
.L242:
	ldr	r1, .L246	@,
	movw	r2, #975	@,
	movw	r0, #:lower16:.LC14	@,
	movt	r0, #:upper16:.LC14	@,
	bl	printk	@
	movw	r0, #:lower16:.LC19	@,
	movt	r0, #:upper16:.LC19	@,
	mvn	r6, #18	@ ret,
	bl	printk	@
	movw	r0, #:lower16:.LC4	@,
	movt	r0, #:upper16:.LC4	@,
	bl	printk	@
	b	.L232	@
.L247:
	.align	2
.L246:
	.word	.LANCHOR2+72
	.fnend
	.size	hi_iommu_probe, .-hi_iommu_probe
	.align	2
	.global	hi_iommu_hardware_exit
	.type	hi_iommu_hardware_exit, %function
hi_iommu_hardware_exit:
	.fnstart
	@ args = 0, pretend = 0, frame = 0
	@ frame_needed = 0, uses_anonymous_args = 0
	@ link register save eliminated.
	mov	r0, #0	@,
	bx	lr	@
	.fnend
	.size	hi_iommu_hardware_exit, .-hi_iommu_hardware_exit
	.global	hi_function
	.global	hi_g_channel_status
	.global	dmac_wait_queue
	.global	g_host
	.global	wake_channel_flag
	.global	irq_flag
	.global	reg_lock
	.global	my_lock
	.global	hi_reg_dmac_base_va
	.global	vdma_flag
	.global	iommu_trace_level
	.section	.rodata
	.align	2
.LANCHOR2 = . + 0
	.type	__func__.24121, %object
	.size	__func__.24121, 16
__func__.24121:
	.ascii	"hi_iommu_remove\000"
	.type	__func__.24042, %object
	.size	__func__.24042, 13
__func__.24042:
	.ascii	"hi_iommu_irq\000"
	.space	3
	.type	__func__.24133, %object
	.size	__func__.24133, 20
__func__.24133:
	.ascii	"hi_dmac_module_init\000"
	.type	__func__.23942, %object
	.size	__func__.23942, 18
__func__.23942:
	.ascii	"arm_smmu_tlb_sync\000"
	.space	2
	.type	__func__.24112, %object
	.size	__func__.24112, 15
__func__.24112:
	.ascii	"hi_iommu_probe\000"
	.space	1
	.type	__param_str_iommu_trace_level, %object
	.size	__param_str_iommu_trace_level, 30
__param_str_iommu_trace_level:
	.ascii	"hi_dmacv300.iommu_trace_level\000"
	.section	.initcall6.init,"aw",%progbits
	.align	2
	.type	__initcall_hi_dmac_module_init6, %object
	.size	__initcall_hi_dmac_module_init6, 4
__initcall_hi_dmac_module_init6:
	.word	hi_dmac_module_init
	.section	___ksymtab+vdma_flag,"a",%progbits
	.align	2
	.type	__ksymtab_vdma_flag, %object
	.size	__ksymtab_vdma_flag, 8
__ksymtab_vdma_flag:
@ value:
	.word	vdma_flag
@ name:
	.word	__kstrtab_vdma_flag
	.section	___ksymtab+hi_dmac_register_isr,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_register_isr, %object
	.size	__ksymtab_hi_dmac_register_isr, 8
__ksymtab_hi_dmac_register_isr:
@ value:
	.word	hi_dmac_register_isr
@ name:
	.word	__kstrtab_hi_dmac_register_isr
	.section	___ksymtab+hi_dmac_channelstart,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_channelstart, %object
	.size	__ksymtab_hi_dmac_channelstart, 8
__ksymtab_hi_dmac_channelstart:
@ value:
	.word	hi_dmac_channelstart
@ name:
	.word	__kstrtab_hi_dmac_channelstart
	.section	___ksymtab+hi_dmac_start_m2m,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_start_m2m, %object
	.size	__ksymtab_hi_dmac_start_m2m, 8
__ksymtab_hi_dmac_start_m2m:
@ value:
	.word	hi_dmac_start_m2m
@ name:
	.word	__kstrtab_hi_dmac_start_m2m
	.section	__modver,"a",%progbits
	.align	2
	.type	__modver_attr, %object
	.size	__modver_attr, 4
__modver_attr:
	.word	___modver_attr
	.section	___ksymtab+hi_dmac_wait,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_wait, %object
	.size	__ksymtab_hi_dmac_wait, 8
__ksymtab_hi_dmac_wait:
@ value:
	.word	hi_dmac_wait
@ name:
	.word	__kstrtab_hi_dmac_wait
	.section	.exitcall.exit,"aw",%progbits
	.align	2
	.type	__exitcall_hi_dmac_module_exit, %object
	.size	__exitcall_hi_dmac_module_exit, 4
__exitcall_hi_dmac_module_exit:
	.word	hi_dmac_module_exit
	.section	__ksymtab_strings,"a",%progbits
	.type	__kstrtab_hi_dmac_m2m_transfer, %object
	.size	__kstrtab_hi_dmac_m2m_transfer, 21
__kstrtab_hi_dmac_m2m_transfer:
	.ascii	"hi_dmac_m2m_transfer\000"
	.type	__kstrtab_hi_dmac_wait, %object
	.size	__kstrtab_hi_dmac_wait, 13
__kstrtab_hi_dmac_wait:
	.ascii	"hi_dmac_wait\000"
	.type	__kstrtab_hi_dmac_start_m2m, %object
	.size	__kstrtab_hi_dmac_start_m2m, 18
__kstrtab_hi_dmac_start_m2m:
	.ascii	"hi_dmac_start_m2m\000"
	.type	__kstrtab_hi_dmac_channel_allocate, %object
	.size	__kstrtab_hi_dmac_channel_allocate, 25
__kstrtab_hi_dmac_channel_allocate:
	.ascii	"hi_dmac_channel_allocate\000"
	.type	__kstrtab_hi_dmac_channelstart, %object
	.size	__kstrtab_hi_dmac_channelstart, 21
__kstrtab_hi_dmac_channelstart:
	.ascii	"hi_dmac_channelstart\000"
	.type	__kstrtab_hi_dmac_channel_free, %object
	.size	__kstrtab_hi_dmac_channel_free, 21
__kstrtab_hi_dmac_channel_free:
	.ascii	"hi_dmac_channel_free\000"
	.type	__kstrtab_hi_dmac_register_isr, %object
	.size	__kstrtab_hi_dmac_register_isr, 21
__kstrtab_hi_dmac_register_isr:
	.ascii	"hi_dmac_register_isr\000"
	.type	__kstrtab_hi_memcpy, %object
	.size	__kstrtab_hi_memcpy, 10
__kstrtab_hi_memcpy:
	.ascii	"hi_memcpy\000"
	.type	__kstrtab_vdma_flag, %object
	.size	__kstrtab_vdma_flag, 10
__kstrtab_vdma_flag:
	.ascii	"vdma_flag\000"
	.data
	.align	3
.LANCHOR1 = . + 0
	.type	hi_iommu_device, %object
	.size	hi_iommu_device, 376
hi_iommu_device:
@ name:
	.word	.LC23
@ id:
	.word	1
@ dev:
	.space	8
@ dma_mask:
	.space	248
	.word	hiiommu_dmamask
@ coherent_dma_mask:
	.space	4
	.word	-1
	.word	-1
	.space	80
@ num_resources:
	.word	2
@ resource:
	.word	hi_iommu_resources
	.space	8
	.type	hi_iommu_driver, %object
	.size	hi_iommu_driver, 84
hi_iommu_driver:
@ probe:
	.word	hi_iommu_probe
@ remove:
	.word	hi_iommu_remove
@ suspend:
	.space	4
	.word	0
@ resume:
	.word	0
@ driver:
@ name:
	.word	.LC23
	.space	56
	.space	4
	.type	iommu_trace_level, %object
	.size	iommu_trace_level, 4
iommu_trace_level:
	.word	1
	.type	___modver_attr, %object
	.size	___modver_attr, 36
___modver_attr:
@ mattr:
@ attr:
@ name:
	.word	.LC25
@ mode:
	.short	292
	.space	2
@ show:
	.word	__modver_version_show
	.space	16
@ module_name:
	.word	.LC26
@ version:
	.word	.LC27
	.space	4
	.type	hiiommu_dmamask, %object
	.size	hiiommu_dmamask, 8
hiiommu_dmamask:
	.word	-1
	.word	-1
	.type	hi_iommu_resources, %object
	.size	hi_iommu_resources, 56
hi_iommu_resources:
@ start:
	.word	320798720
@ end:
	.word	320864255
@ flags:
	.space	4
	.word	512
	.space	12
@ start:
	.word	94
@ end:
	.word	94
@ flags:
	.space	4
	.word	1024
	.space	12
	.section	.rodata.str1.4,"aMS",%progbits,1
	.align	2
.LC0:
	.ascii	"channel which choosed %d is error !\012\000"
	.space	3
.LC1:
	.ascii	"dma chn %d is in used!\012\000"
.LC2:
	.ascii	"\0016%s:%d: \000"
	.space	2
.LC3:
	.ascii	"begin\000"
	.space	2
.LC4:
	.ascii	"\012\000"
	.space	2
.LC5:
	.ascii	"wake up in %s\012\000"
	.space	1
.LC6:
	.ascii	"wake up in page_fault\012\000"
	.space	1
.LC7:
	.ascii	"channel number is larger than or equal to DMAC_MAX_"
	.ascii	"CHANNELS %d\012\000"
.LC8:
	.ascii	"Config error in DMAC %d channel!\012\000"
	.space	2
.LC9:
	.ascii	"The transfer of Channel %d has timeout!\012\000"
	.space	3
.LC10:
	.ascii	"Can't remap addr:%.8x to virt.\012\000"
.LC11:
	.ascii	"Hisilicon Dmac\000"
	.space	1
.LC12:
	.ascii	"DMA Irq %d request failed\012\000"
	.space	1
.LC13:
	.ascii	"&dmac_wait_queue[i]\000"
.LC14:
	.ascii	"\0013iommu:%s:%d: \000"
.LC15:
	.ascii	"iommu device register failed!\012\000"
	.space	1
.LC16:
	.ascii	"iommu driver register failed!\012\000"
	.space	1
.LC17:
	.ascii	"TLB sync timed out -- SMMU may be deadlocked\012\000"
	.space	2
.LC18:
	.ascii	"no mem for hi iommu controller\012\000"
.LC19:
	.ascii	"no ioaddr resources config \012\000"
	.space	3
.LC20:
	.ascii	"%s iores_start:%x\012\000"
	.space	1
.LC21:
	.ascii	"no mem for iommu base!\012\000"
.LC22:
	.ascii	"no IRQ defined!\012\000"
	.space	3
.LC23:
	.ascii	"hi_iommu\000"
	.space	3
.LC24:
	.ascii	"request irq error\000"
	.space	2
.LC25:
	.ascii	"version\000"
.LC26:
	.ascii	"hi_dmacv300\000"
.LC27:
	.ascii	"HI_VERSION=HIDMACV300 @Hi3536_OSDRV 2014-07-121 9:4"
	.ascii	"5:37\000"
	.section	__param,"a",%progbits
	.align	2
	.type	__param_iommu_trace_level, %object
	.size	__param_iommu_trace_level, 16
__param_iommu_trace_level:
@ name:
	.word	__param_str_iommu_trace_level
@ ops:
	.word	param_ops_int
@ perm:
	.short	384
@ level:
	.short	-1
@ <anonymous>:
@ arg:
	.word	iommu_trace_level
	.section	___ksymtab+hi_dmac_channel_free,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_channel_free, %object
	.size	__ksymtab_hi_dmac_channel_free, 8
__ksymtab_hi_dmac_channel_free:
@ value:
	.word	hi_dmac_channel_free
@ name:
	.word	__kstrtab_hi_dmac_channel_free
	.bss
	.align	2
.LANCHOR0 = . + 0
	.type	hi_g_channel_status, %object
	.size	hi_g_channel_status, 32
hi_g_channel_status:
	.space	32
	.type	hi_function, %object
	.size	hi_function, 32
hi_function:
	.space	32
	.type	hi_reg_dmac_base_va, %object
	.size	hi_reg_dmac_base_va, 4
hi_reg_dmac_base_va:
	.space	4
	.type	vdma_flag, %object
	.size	vdma_flag, 4
vdma_flag:
	.space	4
	.type	g_host, %object
	.size	g_host, 4
g_host:
	.space	4
	.type	dmac_wait_queue, %object
	.size	dmac_wait_queue, 96
dmac_wait_queue:
	.space	96
	.type	wake_channel_flag, %object
	.size	wake_channel_flag, 32
wake_channel_flag:
	.space	32
	.type	my_lock, %object
	.size	my_lock, 4
my_lock:
	.space	4
	.type	__key.23905, %object
	.size	__key.23905, 0
__key.23905:
	.type	reg_lock, %object
	.size	reg_lock, 4
reg_lock:
	.space	4
	.type	irq_flag, %object
	.size	irq_flag, 4
irq_flag:
	.space	4
	.section	___ksymtab+hi_memcpy,"a",%progbits
	.align	2
	.type	__ksymtab_hi_memcpy, %object
	.size	__ksymtab_hi_memcpy, 8
__ksymtab_hi_memcpy:
@ value:
	.word	hi_memcpy
@ name:
	.word	__kstrtab_hi_memcpy
	.section	___ksymtab+hi_dmac_m2m_transfer,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_m2m_transfer, %object
	.size	__ksymtab_hi_dmac_m2m_transfer, 8
__ksymtab_hi_dmac_m2m_transfer:
@ value:
	.word	hi_dmac_m2m_transfer
@ name:
	.word	__kstrtab_hi_dmac_m2m_transfer
	.section	___ksymtab+hi_dmac_channel_allocate,"a",%progbits
	.align	2
	.type	__ksymtab_hi_dmac_channel_allocate, %object
	.size	__ksymtab_hi_dmac_channel_allocate, 8
__ksymtab_hi_dmac_channel_allocate:
@ value:
	.word	hi_dmac_channel_allocate
@ name:
	.word	__kstrtab_hi_dmac_channel_allocate
	.ident	"GCC: (Hisilicon_v300) 4.8.3 20131202 (prerelease)"
	.section	.note.GNU-stack,"",%progbits
