// SPDX-License-Identifier: GPL-2.0
/*
 * The split NOR layout, for kernels without device tree partitions.
 *
 * OpenIPC's firmware.bin is a legacy uImage, then the root squashfs at the next
 * 64 KiB boundary, written in one piece behind the bootloader and its 64K
 * environment. On the device tree kernels mtdsplit divides the "firmware"
 * partition from these two headers. This kernel takes its NOR partitions from
 * the command line, not the device tree, so this looks for them where the
 * command line's mtdparts= puts the "kernel" partition (or "firmware", without
 * one), then at 0x50000, where OpenIPC U-Boot (256K, env at 0x40000) leaves
 * firmware.bin, then at each other 64 KiB boundary from 0x40000 on (boot and
 * env take at least 256K), and takes the first that holds them. It registers
 * the partitions mtdsplit would have made: boot (everything before the
 * environment), env (the 64K before firmware.bin), firmware (to the end of the
 * chip) and, inside it, kernel, rootfs and rootfs_data. The bootloader's
 * mtdparts= is otherwise ignored, as on those kernels; so is a root= naming an
 * MTD device (init/do_mounts.c). Any other flash contents, the fixed kernel and
 * rootfs slots among them, keep the driver's partitions.
 *
 * The same code as the 4.9 kernels' (infinity6, goke-gk710x, hi3516cv100,
 * hi3520dv200), on the 5.10 partition model: add_mtd_partitions() removes
 * what it added when one partition fails, so the table is either all there
 * or not at all, and the partitions hang off master->partitions.
 */

#include <linux/kernel.h>
#include <linux/crc32.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/root_dev.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/partitions.h>
#include <linux/mtd/split_layout.h>

#define SPLIT_ENV_SIZE		0x10000ULL
#define SPLIT_BLOCK		0x10000ULL
#define SPLIT_FW_MIN		0x40000ULL
#define SPLIT_FW_DEFAULT	0x50000ULL

/* where the fixed-slot layout keeps its rootfs: after a 2 MiB kernel slot */
#define FIXED_ROOTFS_START	(SPLIT_FW_DEFAULT + 0x200000ULL)

#define UIMAGE_HDR_SIZE		64
#define UIMAGE_MAGIC		0x27051956
#define SQUASHFS_MAGIC_LE	0x73717368	/* "hsqs" */
#define SQUASHFS_SB_READ	48		/* through bytes_used */
#define SQUASHFS_SB_SIZE	96		/* struct squashfs_super_block */

static u64 split_round(u64 x)
{
	return (x + SPLIT_BLOCK - 1) & ~(SPLIT_BLOCK - 1);
}

/* len bytes at from, all of them or an error. A corrected bitflip is a read. */
static int split_read(struct mtd_info *mtd, loff_t from, size_t len, u_char *buf)
{
	size_t retlen = 0;
	int err;

	err = mtd_read(mtd, from, len, &retlen, buf);
	if (err == -EUCLEAN)
		err = 0;
	if (!err && retlen != len)
		err = -EIO;
	return err;
}

static u32 be32_at(const u8 *p)
{
	return ((u32)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static u32 le32_at(const u8 *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

static u16 le16_at(const u8 *p)
{
	return p[0] | (p[1] << 8);
}

/*
 * The squashfs superblock at off, as squashfs_fill_super() will judge it
 * (version 4.0, a block size of 4K-1M that matches its log, a compressor it
 * knows) and inside the chip: its bytes_used, 0 when it is none, -errno when
 * reading failed. A bare magic is not enough: the root is mounted from
 * whatever this accepts, and a root= naming the bootloader's partition gives
 * way to it.
 */
static s64 split_squashfs_at(struct mtd_info *mtd, u64 off)
{
	u8 sb[SQUASHFS_SB_READ];
	u32 block_size;
	u16 block_log;
	u64 used;
	int err;

	if (off + SPLIT_BLOCK > mtd->size)
		return 0;
	err = split_read(mtd, off, sizeof(sb), sb);
	if (err)
		return err;
	if (le32_at(sb) != SQUASHFS_MAGIC_LE ||
	    le16_at(sb + 28) != 4 || le16_at(sb + 30) != 0 ||
	    !le16_at(sb + 20) || le16_at(sb + 20) > 6)
		return 0;
	block_size = le32_at(sb + 12);
	block_log = le16_at(sb + 22);
	if (block_log < 12 || block_log > 20 || block_size != 1U << block_log)
		return 0;
	/* bytes_used: 64 bits, so a corrupt high word cannot wrap past the chip */
	used = le32_at(sb + 40) | ((u64)le32_at(sb + 44) << 32);
	if (used < SQUASHFS_SB_SIZE || used > mtd->size - off)
		return 0;
	return used;
}

/*
 * Where the kernel image ends and the rootfs starts, and where the rootfs
 * ends, when a firmware area at start holds this layout: a uImage whose header
 * checksum holds, then a squashfs split_squashfs_at() accepts. -ENOENT when it
 * does not.
 */
static int split_find(struct mtd_info *mtd, u64 start, u64 *rootfs, u64 *data)
{
	u8 buf[UIMAGE_HDR_SIZE];
	s64 used, fixed;
	u32 hcrc;
	int err;

	if (mtd->type != MTD_NORFLASH || !mtd->erasesize ||
	    SPLIT_BLOCK % mtd->erasesize ||
	    mtd->size < start + 2 * SPLIT_BLOCK)
		return -ENOENT;

	err = split_read(mtd, start, UIMAGE_HDR_SIZE, buf);
	if (err)
		return err;
	if (be32_at(buf) != UIMAGE_MAGIC || !be32_at(buf + 12))
		return -ENOENT;
	hcrc = be32_at(buf + 4);
	memset(buf + 4, 0, 4);
	if (~crc32(~0, buf, UIMAGE_HDR_SIZE) != hcrc)
		return -ENOENT;
	*rootfs = split_round(start + UIMAGE_HDR_SIZE + be32_at(buf + 12));
	if (*rootfs + SPLIT_BLOCK > mtd->size)
		return -ENOENT;

	used = split_squashfs_at(mtd, *rootfs);
	if (used < 0)
		return used;
	if (!used)
		return -ENOENT;

	/*
	 * A squashfs right after the kernel that runs on over the fixed rootfs
	 * slot, where another superblock starts: a fixed-slot image over an
	 * older split one, whose stale squashfs the slot's own has overwritten.
	 * The fixed slots are what the bootloader boots then.
	 */
	if (*rootfs < FIXED_ROOTFS_START &&
	    *rootfs + used > FIXED_ROOTFS_START) {
		fixed = split_squashfs_at(mtd, FIXED_ROOTFS_START);
		if (fixed < 0)
			return fixed;
		if (fixed)
			return -ENOENT;
	}
	*data = split_round(*rootfs + used);
	if (*data > mtd->size)
		return -ENOENT;
	return 0;
}

/* a start past the smallest boot and env, on a 64 KiB boundary */
static int split_at(struct mtd_info *mtd, u64 start, u64 *rootfs, u64 *data)
{
	if (start < SPLIT_FW_MIN || (start & (SPLIT_BLOCK - 1)))
		return -ENOENT;
	return split_find(mtd, start, rootfs, data);
}

/*
 * master's partition named name, if add_mtd_device() took it: the root comes
 * from this flash's own "rootfs", not whichever MTD device a global name
 * lookup finds first.
 */
static struct mtd_info *split_part(struct mtd_info *master, const char *name)
{
	struct mtd_info *child, *found = NULL;

	mutex_lock(&master->master.partitions_lock);
	list_for_each_entry(child, &master->partitions, part.node)
		if (!strcmp(child->name, name) &&
		    device_is_registered(&child->dev)) {
			found = child;
			break;
		}
	mutex_unlock(&master->master.partitions_lock);
	return found;
}

int mtd_split_layout_register(struct mtd_info *master)
{
	/* no parsers: mtd_device_parse_register() then takes parts as given */
	static const char *const no_parsers[] = { NULL };
	struct mtd_partition *parts;
	struct mtd_info *root;
	const char *how = "mtdparts";
	u64 start, cmdline = 0, rootfs, data;
	int n = 0, err = -ENOENT, first = -ENOENT;

	if (!mtd_split_cmdline_offset(master, "kernel", &cmdline) ||
	    !mtd_split_cmdline_offset(master, "firmware", &cmdline))
		err = first = split_at(master, cmdline, &rootfs, &data);
	start = cmdline;
	if (err && cmdline != SPLIT_FW_DEFAULT) {
		how = "default";
		start = SPLIT_FW_DEFAULT;
		err = split_at(master, start, &rootfs, &data);
		if (first == -ENOENT)
			first = err;
	}
	if (err) {
		how = "scan";
		for (start = SPLIT_FW_MIN; start < master->size;
		     start += SPLIT_BLOCK) {
			if (start == cmdline || start == SPLIT_FW_DEFAULT)
				continue;
			err = split_find(master, start, &rootfs, &data);
			if (!err)
				break;
			if (first == -ENOENT)
				first = err;
		}
	}
	if (err)
		err = first;
	if (err == -ENOENT)
		return 1;
	if (err) {
		pr_warn("%s: reading the flash failed (%d), "
			"taking the command line's partitions\n", master->name, err);
		return 1;
	}
	pr_notice("split NOR layout: firmware at 0x%llx (%s)\n", start, how);

	parts = kcalloc(6, sizeof(*parts), GFP_KERNEL);
	if (!parts)
		return -ENOMEM;
	parts[n].name = "boot";
	parts[n].offset = 0;
	parts[n++].size = start - SPLIT_ENV_SIZE;
	parts[n].name = "env";
	parts[n].offset = start - SPLIT_ENV_SIZE;
	parts[n++].size = SPLIT_ENV_SIZE;
	parts[n].name = "firmware";
	parts[n].offset = start;
	parts[n++].size = master->size - start;
	parts[n].name = "kernel";
	parts[n].offset = start;
	parts[n++].size = rootfs - start;
	parts[n].name = "rootfs";
	parts[n].offset = rootfs;
	parts[n++].size = data - rootfs;
	/* a squashfs that fills the chip leaves no overlay, as mtdsplit does */
	if (data < master->size) {
		parts[n].name = "rootfs_data";
		parts[n].offset = data;
		parts[n++].size = master->size - data;
	}

	pr_notice("%s: split NOR layout, kernel 0x%llx-0x%llx, "
		  "rootfs 0x%llx-0x%llx, rootfs_data from 0x%llx\n", master->name,
		  start, rootfs, rootfs, data, data);
	err = mtd_device_parse_register(master, no_parsers, NULL, parts, n);
	kfree(parts);
	if (err)
		return err;

	root = split_part(master, "rootfs");
	if (!root) {
		/* add_mtd_partitions() reported success; this is not expected */
		pr_warn("%s: split NOR layout registered without its rootfs\n",
			master->name);
		return 0;
	}
	/* The root is the "rootfs" just registered, as MTD_ROOTFS_ROOT_DEV does it. */
	ROOT_DEV = MKDEV(MTD_BLOCK_MAJOR, root->index);
	root_dev_from_flash = true;
	pr_notice("split NOR layout: root on mtdblock%d\n", root->index);
	return 0;
}
EXPORT_SYMBOL_GPL(mtd_split_layout_register);
