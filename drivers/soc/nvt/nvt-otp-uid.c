// SPDX-License-Identifier: GPL-2.0
/*
 * Novatek NA51103 die ID, for arm64: /proc/nvt_otp_op/otp_trim as the
 * AArch32 OTP driver prints it. Reads the eFuse once, never programs it.
 */
#include <linux/bits.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#define EFUSE_MODE		0x00
#define EFUSE_ROW		0x04
#define EFUSE_DATA		0x08
#define EFUSE_CTRL		0x20
#define EFUSE_CTRL_OPEN		BIT(0)
#define EFUSE_CTRL_READ		BIT(4)
#define EFUSE_STS		0x30
#define EFUSE_STS_OPEN		BIT(0)
#define EFUSE_STS_DONE		BIT(1)

#define EFUSE_ROW_DBL_BIT	(3 << 11)
#define EFUSE_ROW_LOT1		0x0a
#define EFUSE_ROW_LOT2		0x0b

#define EFUSE_TIMEOUT_US	10000

struct nvt_otp_uid {
	struct proc_dir_entry *dir;
	u64 id;
};

static int nvt_otp_read_row(void __iomem *base, u32 row, u32 *data)
{
	u32 sts;
	int ret;

	writel(0, base + EFUSE_MODE);
	writel(row | EFUSE_ROW_DBL_BIT, base + EFUSE_ROW);
	writel(readl(base + EFUSE_STS), base + EFUSE_STS);
	writel(EFUSE_CTRL_OPEN, base + EFUSE_CTRL);
	ret = readl_poll_timeout(base + EFUSE_STS, sts, sts & EFUSE_STS_OPEN,
				 1, EFUSE_TIMEOUT_US);
	if (!ret) {
		writel(EFUSE_CTRL_OPEN | EFUSE_CTRL_READ, base + EFUSE_CTRL);
		ret = readl_poll_timeout(base + EFUSE_STS, sts,
					 sts & EFUSE_STS_DONE, 1,
					 EFUSE_TIMEOUT_US);
	}
	if (!ret)
		*data = readl(base + EFUSE_DATA);

	writel(0, base + EFUSE_CTRL);
	if (readl_poll_timeout(base + EFUSE_STS, sts, !(sts & EFUSE_STS_OPEN),
			       1, EFUSE_TIMEOUT_US) && !ret)
		ret = -ETIMEDOUT;
	writel(readl(base + EFUSE_STS), base + EFUSE_STS);
	return ret;
}

static u64 nvt_otp_pack(u32 lot1, u32 lot2)
{
	u64 id = (lot1 >> 30) | (lot2 & 0xf) << 2;
	u32 xy = ((lot2 >> 9) & 0x7f) + ((lot2 >> 16) & 0x7f) * 80;
	int i;

	for (i = 4; i >= 0; i--)
		id = id * 36 + ((lot1 >> (6 * i)) & 0x3f);
	id += ((lot2 >> 4) & 0x1f) * 2176782336ULL;

	return (id & GENMASK_ULL(35, 0)) | (u64)(xy & 0x1fff) << 36;
}

static int nvt_otp_uid_show(struct seq_file *m, void *v)
{
	struct nvt_otp_uid *uid = m->private;

	seq_printf(m, "%016llx\n", uid->id);
	return 0;
}

static int nvt_otp_uid_probe(struct platform_device *pdev)
{
	struct nvt_otp_uid *uid;
	void __iomem *base;
	u32 lot1, lot2;
	int ret;

	uid = devm_kzalloc(&pdev->dev, sizeof(*uid), GFP_KERNEL);
	if (!uid)
		return -ENOMEM;

	base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(base))
		return PTR_ERR(base);

	ret = nvt_otp_read_row(base, EFUSE_ROW_LOT1, &lot1);
	if (!ret)
		ret = nvt_otp_read_row(base, EFUSE_ROW_LOT2, &lot2);
	if (ret) {
		dev_err(&pdev->dev, "cannot read the die ID: %d\n", ret);
		return ret;
	}
	uid->id = nvt_otp_pack(lot1, lot2);

	uid->dir = proc_mkdir("nvt_otp_op", NULL);
	if (!uid->dir)
		return -ENOMEM;
	if (!proc_create_single_data("otp_trim", 0444, uid->dir,
				     nvt_otp_uid_show, uid)) {
		proc_remove(uid->dir);
		return -ENOMEM;
	}
	platform_set_drvdata(pdev, uid);
	return 0;
}

static int nvt_otp_uid_remove(struct platform_device *pdev)
{
	struct nvt_otp_uid *uid = platform_get_drvdata(pdev);

	proc_remove(uid->dir);
	return 0;
}

static const struct of_device_id nvt_otp_uid_match[] = {
	{ .compatible = "nvt,nvt_otp" },
	{ }
};
MODULE_DEVICE_TABLE(of, nvt_otp_uid_match);

static struct platform_driver nvt_otp_uid_driver = {
	.probe = nvt_otp_uid_probe,
	.remove = nvt_otp_uid_remove,
	.driver = {
		.name = "nvt-otp-uid",
		.of_match_table = nvt_otp_uid_match,
	},
};
module_platform_driver(nvt_otp_uid_driver);

MODULE_DESCRIPTION("Novatek NA51103 die ID");
MODULE_LICENSE("GPL v2");
