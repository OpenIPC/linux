#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/time.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/err.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/slab.h>
#include <linux/io.h>

#define SYS_CRG_BASE    IO_ADDRESS(0x12040000)
#define REG_PERI_CRG56  0xE0
#define DMAC_SRST_REQ   (1 << 0)
#define DMAC_CLK_EN     (1 << 1)

void hidmac_clk_en(void)
{
	unsigned int tmp;

	tmp = readl((volatile void *)(SYS_CRG_BASE + REG_PERI_CRG56));
	tmp |= DMAC_CLK_EN;
	writel(tmp, (volatile void *)(SYS_CRG_BASE + REG_PERI_CRG56));
}

void hidmac_unreset(void)
{
	unsigned int tmp;

	tmp = readl((volatile void *)(SYS_CRG_BASE + REG_PERI_CRG56));
	tmp &= ~DMAC_SRST_REQ;
	writel(tmp, (volatile void *)(SYS_CRG_BASE + REG_PERI_CRG56));
}
