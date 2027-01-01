// SPDX-License-Identifier: GPL-2.0-only
/*
 * The grade of Ingenic T10 to T31 chips for libimp, which reads it from the
 * scratch register of the clock unit: 0x101 full, 0x110 smaller (T31L next to
 * T31N). Ingenic's kernels find it out from the fuses in the same way.
 */
#include <linux/init.h>
#include <linux/io.h>
#include <linux/of.h>

#include <crypto/md5.h>

#define EFUSE_BASE	0x13540200
#define CPM_BASE	0x10000000
#define CPM_CPPSR	0x34
#define CPM_CPSPPR	0x38		/* opens CPPSR */

static u32 __init efuse_checksum(void __iomem *efuse)
{
	struct md5_ctx ctx;
	/* 64 bytes with the chip ID, then zeros */
	__le32 msg[128] = {};
	u32 hash[4], sub = readl(efuse + 16) & 0xffff;
	int i;

	for (i = 0; i < 16; i += 4) {
		msg[i] = cpu_to_le32(readl(efuse));
		msg[i + 1] = cpu_to_le32(readl(efuse + 4));
		msg[i + 2] = cpu_to_le32(readl(efuse + 8));
		msg[i + 3] = cpu_to_le32(~sub << 16 | sub);
	}

	md5_init(&ctx);
	/* MD5 but for these */
	ctx.state.h[0] = 0xa5e95a16;
	ctx.state.h[1] = 0xb4f84b07;
	ctx.state.h[2] = 0xc3073cf8;
	ctx.state.h[3] = 0xd2162de9;
	md5_update(&ctx, (u8 *)msg, sizeof(msg));
	md5_final(&ctx, (u8 *)hash);

	return le32_to_cpu((__force __le32)(hash[0] ^ hash[1] ^ hash[2] ^ hash[3]));
}

static bool __init efuse_is_small(void __iomem *efuse, bool t23)
{
	u32 sum = readl(efuse + 60);
	u32 package = readl(efuse + 48) >> 24;
	u32 type = readl(efuse + 56) >> 16;

	if (!sum || sum == efuse_checksum(efuse))
		return false;
	if (package)
		return package != 1 && package != 7 && package != 31 &&
		       package != 127;
	if (t23 && (type == 0xdddd || type == 0xeeee))
		return true;
	return type == 0x3333;
}

static int __init ingenic_grade_init(void)
{
	void __iomem *efuse, *cpm, *key;
	bool t23 = of_machine_is_compatible("ingenic,t23");

	efuse = ioremap(EFUSE_BASE, 0x40);
	cpm = ioremap(CPM_BASE, 0x40);
	if (!efuse || !cpm)
		return -ENOMEM;

	if (t23) {
		/* Ingenic's kernel writes this. What it does is not known. */
		key = ioremap(0x12221010, 4);
		if (key)
			writel(0x8b7a4873, key);
		iounmap(key);
	}

	writel(0x5a5a, cpm + CPM_CPSPPR);
	writel(efuse_is_small(efuse, t23) ? 0x110 : 0x101, cpm + CPM_CPPSR);
	writel(0xa5a5, cpm + CPM_CPSPPR);

	iounmap(cpm);
	iounmap(efuse);

	return 0;
}
/* before the drivers, which may stop the clock of the fuses */
subsys_initcall(ingenic_grade_init);
