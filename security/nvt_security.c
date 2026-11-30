#include <linux/module.h>
#include <linux/dma-mapping.h>
#include <linux/dmapool.h>

#if defined(CONFIG_DISABLE_SECBOOT_AUTH_BY_BS)
#define REG_SECBOOT_BS          (0xfc04023c)
#define S_SECURE_BOOT           (9)
#define M_SECURE_BOOT           (0x1 << S_SECURE_BOOT)
int nvt_security_secbooting(void)
{
	void __iomem *secbooting;
	unsigned int reg_val;

	pr_info("NVT_SEC: Sec booting by BS\n");
	secbooting = ioremap_nocache(REG_SECBOOT_BS, sizeof(secbooting));
	if (!secbooting) {
		pr_err("Can't ioremap secure booting!\n");
		/* Always do auth */
		return 1;
	}
	reg_val = readl(secbooting);
	iounmap(secbooting);
	return reg_val &= M_SECURE_BOOT;
}
#else
int nvt_security_secbooting(void)
{
	pr_info("NVT_SEC: Force sec booting!\n");
	return 1;
}
#endif
EXPORT_SYMBOL(nvt_security_secbooting);

