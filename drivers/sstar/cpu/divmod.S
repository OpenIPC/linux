#include <linux/linkage.h>
#include <asm/assembler.h>

	.macro	divmod_stub name, helper
ENTRY(\name)
	push	{r4, lr}
	sub	sp, sp, #16
	add	r4, sp, #8
	str	r4, [sp]
	bl	\helper
	ldrd	r2, r3, [sp, #8]
	add	sp, sp, #16
	pop	{r4, pc}
ENDPROC(\name)
	.endm

	divmod_stub __aeabi_uldivmod, sstar_uldivmod
	divmod_stub __aeabi_ldivmod, sstar_ldivmod
