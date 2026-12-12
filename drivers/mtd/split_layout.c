// SPDX-License-Identifier: GPL-2.0
/*
 * The split NOR layout, for kernels without device tree partitions.
 *
 * OpenIPC's firmware.bin is a legacy uImage, then the root squashfs at the
 * next 64 KiB boundary, written in one piece behind the bootloader and its
 * 64K environment. On the device tree kernels mtdsplit divides the
 * "firmware" partition from these two headers. Without device tree
 * partitions this looks for them where the command line's mtdparts= puts the
 * "kernel" partition (or "firmware", without one), then at 0x50000, where
 * OpenIPC U-Boot (256K, env at 0x40000) leaves firmware.bin, then at each
 * other 64 KiB boundary from 0x40000 on (boot and env take at least 256K),
 * and takes the first that holds them. It registers the partitions mtdsplit
 * would have made: boot (everything before the environment), env (the "env"
 * mtdparts= names, if it lies before firmware.bin, else the 64K before it),
 * firmware (to the end of the chip) and, inside it, kernel, rootfs and
 * rootfs_data. The bootloader's mtdparts= is otherwise ignored, as on those
 * kernels; so is a root= naming an MTD device (init/do_mounts.c). Any other
 * flash contents, the fixed kernel and rootfs slots among them, keep the
 * driver's partitions; so does a fixed-slot image written over an older
 * firmware.bin, whose stale squashfs still follows the kernel.
 */

#include <linux/kernel.h>
#include <linux/crc32.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/version.h>
#include <linux/root_dev.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/partitions.h>
#include <linux/mtd/split_layout.h>

#include "mtdcore.h"

#define SPLIT_ENV_SIZE		0x10000ULL
#define SPLIT_BLOCK		0x10000ULL
#define SPLIT_FW_MIN		0x40000ULL
#define SPLIT_FW_DEFAULT	0x50000ULL
/* where the fixed-slot layout keeps its rootfs: after a 2 MiB kernel slot */
#define SPLIT_FIXED_ROOTFS	0x200000ULL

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

#if LINUX_VERSION_CODE >= KERNEL_VERSION(3, 4, 0)
	err = mtd_read(mtd, from, len, &retlen, buf);
#else
	err = mtd->read(mtd, from, len, &retlen, buf);
#endif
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

static u16 le16_at(const u8 *p)
{
	return p[0] | (p[1] << 8);
}

static u32 le32_at(const u8 *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

/* a compressor id this kernel's built-in squashfs can read */
static bool split_compressor(unsigned int id)
{
#ifndef CONFIG_SQUASHFS
	return false;
#endif
	switch (id) {
	case 1:
#if defined(CONFIG_SQUASHFS_ZLIB) || \
    LINUX_VERSION_CODE < KERNEL_VERSION(3, 4, 0)
		return true;
#else
		return false;
#endif
	case 2:
#ifdef CONFIG_SQUASHFS_LZMA
		return true;
#else
		return false;
#endif
	case 3:
#ifdef CONFIG_SQUASHFS_LZO
		return true;
#else
		return false;
#endif
	case 4:
#ifdef CONFIG_SQUASHFS_XZ
		return true;
#else
		return false;
#endif
	case 5:
#ifdef CONFIG_SQUASHFS_LZ4
		return true;
#else
		return false;
#endif
	case 6:
#ifdef CONFIG_SQUASHFS_ZSTD
		return true;
#else
		return false;
#endif
	}
	return false;
}

/*
 * The squashfs superblock at off, as squashfs_fill_super() will judge it
 * (version 4.0, a block size of 4K-1M that matches its log, a compressor it
 * is built with, unless any compressor will do) and inside the chip: its
 * bytes_used, 0 when it is none, -errno when reading failed.
 */
static s64 split_squashfs_at(struct mtd_info *mtd, u64 off, bool any)
{
	u8 sb[SQUASHFS_SB_READ];
	u64 used;
	int err;

	if (off + SPLIT_BLOCK > mtd->size)
		return 0;
	err = split_read(mtd, off, sizeof(sb), sb);
	if (err)
		return err;
	if (le32_at(sb) != SQUASHFS_MAGIC_LE ||
	    le16_at(sb + 28) != 4 || le16_at(sb + 30) != 0 ||
	    le16_at(sb + 22) < 12 || le16_at(sb + 22) > 20 ||
	    le32_at(sb + 12) != 1U << le16_at(sb + 22) ||
	    (!any && !split_compressor(le16_at(sb + 20))))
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
	u64 fixed = start + SPLIT_FIXED_ROOTFS;
	s64 used, slot;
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

	used = split_squashfs_at(mtd, *rootfs, false);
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
	if (*rootfs < fixed && *rootfs + used > fixed) {
		slot = split_squashfs_at(mtd, fixed, true);
		if (slot < 0)
			return slot;
		if (slot)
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

/* del_mtd_device() keeps add_mtd_device()'s mark: clear it for a second add */
static void split_unmark(struct mtd_info *master)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 16, 0)
	master->dev.type = NULL;
#else
	master->backing_dev_info = NULL;
#endif
}

/* The root is the "rootfs" just registered, as MTD_ROOTFS_ROOT_DEV does it. */
static void split_set_root(int index)
{
	ROOT_DEV = MKDEV(MTD_BLOCK_MAJOR, index);
	root_dev_from_flash = true;
	/* split_find() only accepts a rootfs that opens with squashfs */
	root_dev_flash_fstype = "squashfs";
	printk(KERN_NOTICE "split NOR layout: root on mtdblock%d\n", index);
}

int mtd_split_layout_register_alias(struct mtd_info *master, const char *alias)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(3, 4, 0)
	/* no parsers: mtd_device_parse_register() then takes parts as given */
	static const char *no_parsers[] = { NULL };
#endif
	struct mtd_partition *parts;
	const char *how = "mtdparts";
	u64 start, cmdline = 0, env = 0, env_size = 0, rootfs, data;
	u32 env_mask = 0;
	int n = 0, i = 0, err = -ENOENT, first = -ENOENT, root;

	if (!mtd_split_cmdline(master, alias, &cmdline, &env, &env_size,
			       &env_mask))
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
		printk(KERN_WARNING "%s: reading the flash failed (%d), "
		       "taking the command line's partitions\n", master->name, err);
		return 1;
	}
	printk(KERN_NOTICE "split NOR layout: firmware at 0x%llx (%s)\n", start,
	       how);
	/* the command line's env, when it is whole blocks wholly before the start */
	if (!env_size || env + env_size < env || env + env_size > start ||
	    ((env | env_size) & (master->erasesize - 1))) {
		env = start - SPLIT_ENV_SIZE;
		env_size = SPLIT_ENV_SIZE;
		env_mask = 0;
	}

	parts = kzalloc(6 * sizeof(*parts), GFP_KERNEL);
	if (!parts)
		return -ENOMEM;
	if (env) {
		parts[n].name = "boot";
		parts[n].offset = 0;
		parts[n++].size = env;
	}
	parts[n].name = "env";
	parts[n].offset = env;
	parts[n].mask_flags = env_mask;
	parts[n++].size = env_size;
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

	printk(KERN_NOTICE "%s: split NOR layout, kernel 0x%llx-0x%llx, "
	       "rootfs 0x%llx-0x%llx, rootfs_data from 0x%llx\n", master->name,
	       start, rootfs, rootfs, data, data);
#if LINUX_VERSION_CODE >= KERNEL_VERSION(3, 4, 0)
	err = mtd_device_parse_register(master, no_parsers, NULL, parts, n);
#else
	err = mtd_device_register(master, parts, n);
#endif
	if (err && mtd_split_del_parts(master))
		err = -EBUSY;
	/*
	 * add_mtd_partitions() goes on past a partition whose device could not
	 * be added, and still reports success: take the table as registered
	 * only when every partition of it is there, on this flash.
	 */
	while (!err && i < n) {
		if (mtd_split_part(master, parts[i].name) < 0)
			err = -ENODEV;
		i++;
	}
	kfree(parts);
	if (err == -ENODEV && mtd_split_del_parts(master))
		err = -EBUSY;
	/*
	 * A table that could not be copied registers master itself in place of
	 * its partitions (mtd_device_parse_register()), and the caller's
	 * fallback would add it a second time: it goes too.
	 */
	if (err == -ENODEV && device_is_registered(&master->dev)) {
		if (del_mtd_device(master))
			err = -EBUSY;
		else
			split_unmark(master);
	}
	/* none of the table left, or -EBUSY: some of it still on master */
	if (err)
		return err;
	/* gone since the check above only if something deleted it: no root then */
	root = mtd_split_part(master, "rootfs");
	if (root >= 0)
		split_set_root(root);
	return 0;
}
EXPORT_SYMBOL_GPL(mtd_split_layout_register_alias);
