#ifndef __FASTBOOT_RESUME_H__
#define __FASTBOOT_RESUME_H__

/*
 * Offsets in struct store_regs (pm_fastboot.h) for fastboot_resume.S;
 * fastboot_resume_check() in pm_fastboot.c compares them at build time.
 */
#define SR_RESUME_PC		0x000
#define SR_UART_INDEX		0x004

#define SR_CPCCR		0x00c
#define SR_CPPCR		0x010
#define SR_CPAPCR		0x014
#define SR_CPMPCR		0x018
#define SR_CPVPCR		0x01c
#define SR_DDRCDR		0x020

#define SR_DCFG			0x024
#define SR_DDLP			0x030
#define SR_DASR_EN		0x034
#define SR_DASR_CNT		0x038
#define SR_DREFCNT		0x03c
#define SR_DTIMMING1		0x040
#define SR_DMMAP0		0x054
#define SR_DMMAP1		0x058
#define SR_DBWCFG		0x05c
#define SR_DBWSTP		0x060
#define SR_DBGEN		0x068
#define SR_DREMAP1		0x070
#define SR_CPAC			0x084
#define SR_CCHC0		0x088
#define SR_CSCHC0		0x0a8
#define SR_CMONC0		0x0b8
#define SR_CCGUC0		0x0cc
#define SR_CCGUC1		0x0d0
#define SR_BUFCFG		0x0d8

#define SR_PHY_MEM_CFG		0x0e0
#define SR_PHY_DQ_WIDTH		0x0e4
#define SR_PHY_CL		0x0e8
#define SR_PHY_AL		0x0ec
#define SR_PHY_CWL		0x0f0
#define SR_PHY_PLL_FBDIVH	0x0f4
#define SR_PHY_PLL_FBDIVL	0x0f8
#define SR_PHY_PLL_CTRL		0x0fc
#define SR_PHY_PLL_PDIV		0x100

#define SR_CCU_CFCR		0x120
#define SR_CCU_DMIR		0x124
#define SR_CCU_MSCR		0x128
#define SR_CCU_PIMR		0x12c
#define SR_CCU_MIMR		0x130
#define SR_CCU_OIMR		0x134
#define SR_CCU_GDIMR		0x13c
#define SR_CCU_LDIMR0		0x140
#define SR_CCU_LDIMR1		0x144
#define SR_CCU_RER		0x148
#define SR_CCU_MBR0		0x14c
#define SR_CCU_MBR1		0x150

#ifndef __ASSEMBLY__
extern char fastboot_resume_start[], fastboot_resume_end[];
#endif

#endif
