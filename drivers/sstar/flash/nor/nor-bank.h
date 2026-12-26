/* SPDX-License-Identifier: GPL-2.0 */
/*
 * SPI NOR over 16 MiB behind a driver that sends 3-byte addresses.  The
 * chip's extended address register (C5h, C8h) holds address bits 31:24.
 * nor_bank_init() puts itself in front of the driver's read, write and
 * erase and hands them pieces inside one 16 MiB bank.  The register is 0
 * between operations: a boot ROM reads from there after a warm reset.
 */
#ifndef __NOR_BANK_H
#define __NOR_BANK_H

#include <linux/kernel.h>
#include <linux/mtd/mtd.h>
#include <linux/mutex.h>
#include <linux/reboot.h>
#include <linux/sizes.h>
#include <linux/version.h>

#define NOR_CMD_WREAR	0xc5
#define NOR_CMD_RDEAR	0xc8

#ifndef NOR_BANK_OP
#define NOR_BANK_OP(mtd, op)	((mtd)->_##op)
#endif

static struct {
	struct mutex lock;
	void *priv;
	int now;
	int (*set)(void *priv, u8 bank);
	int (*get)(void *priv);
	int (*read)(struct mtd_info *, loff_t, size_t, size_t *, u_char *);
	int (*write)(struct mtd_info *, loff_t, size_t, size_t *,
		     const u_char *);
	int (*erase)(struct mtd_info *, struct erase_info *);
} nor_bank;

static int nor_bank_select(int bank)
{
	int ret;

	if (nor_bank.now == bank)
		return 0;
	ret = nor_bank.set(nor_bank.priv, bank);
	if (!ret && nor_bank.get(nor_bank.priv) != bank)
		ret = -EIO;
	nor_bank.now = ret ? -1 : bank;
	return ret;
}

static int nor_bank_end(int ret)
{
	int end = nor_bank_select(0);

	return ret < 0 ? ret : end;
}

static int nor_bank_read(struct mtd_info *mtd, loff_t from, size_t len,
			 size_t *retlen, u_char *buf)
{
	int ret = 0;

	*retlen = 0;
	if (from < 0 || from > mtd->size || len > mtd->size - from)
		return -EINVAL;
	mutex_lock(&nor_bank.lock);
	while (len) {
		u32 addr = from & (SZ_16M - 1);
		size_t n = min_t(size_t, len, SZ_16M - addr), done = 0;

		ret = nor_bank_select(from >> 24);
		if (!ret)
			ret = nor_bank.read(mtd, addr, n, &done, buf);
		ret = nor_bank_end(ret);
		*retlen += done;
		if (ret < 0 || done != n)
			break;
		from += n;
		buf += n;
		len -= n;
	}
	mutex_unlock(&nor_bank.lock);
	return ret;
}

static int nor_bank_write(struct mtd_info *mtd, loff_t to, size_t len,
			  size_t *retlen, const u_char *buf)
{
	int ret = 0;

	*retlen = 0;
	if (to < 0 || to > mtd->size || len > mtd->size - to)
		return -EINVAL;
	mutex_lock(&nor_bank.lock);
	while (len) {
		u32 addr = to & (SZ_16M - 1);
		size_t n = min_t(size_t, len, SZ_16M - addr), done = 0;

		ret = nor_bank_select(to >> 24);
		if (!ret)
			ret = nor_bank.write(mtd, addr, n, &done, buf);
		ret = nor_bank_end(ret);
		*retlen += done;
		if (ret < 0 || done != n)
			break;
		to += n;
		buf += n;
		len -= n;
	}
	mutex_unlock(&nor_bank.lock);
	return ret;
}

static int nor_bank_erase(struct mtd_info *mtd, struct erase_info *instr)
{
	u64 at = instr->addr, len = instr->len;
	int ret = 0;

	if (at > mtd->size || len > mtd->size - at)
		return -EINVAL;
	mutex_lock(&nor_bank.lock);
	while (len) {
		struct erase_info part = *instr;
		int bank = at >> 24;

		part.addr = at & (SZ_16M - 1);
		part.len = min_t(u64, len, SZ_16M - part.addr);
		part.fail_addr = MTD_FAIL_ADDR_UNKNOWN;
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 17, 0)
		part.callback = NULL;
#endif
		ret = nor_bank_select(bank);
		if (!ret)
			ret = nor_bank.erase(mtd, &part);
		ret = nor_bank_end(ret);
		if (ret < 0) {
			instr->fail_addr = part.fail_addr;
			if (part.fail_addr != MTD_FAIL_ADDR_UNKNOWN)
				instr->fail_addr += (u64)bank << 24;
			break;
		}
		at += part.len;
		len -= part.len;
	}
	mutex_unlock(&nor_bank.lock);
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 17, 0)
	instr->state = ret < 0 ? MTD_ERASE_FAILED : MTD_ERASE_DONE;
	if (ret >= 0)
		mtd_erase_callback(instr);
#endif
	return ret < 0 ? ret : 0;
}

/* The size to use: past 16 MiB only if the register is really there */
static u64 nor_bank_size(u64 size, void *priv, int (*set)(void *priv, u8 bank),
			 int (*get)(void *priv))
{
	mutex_init(&nor_bank.lock);
	nor_bank.priv = priv;
	nor_bank.set = set;
	nor_bank.get = get;
	nor_bank.now = -1;
	if (size <= SZ_16M || (!nor_bank_select(1) && !nor_bank_select(0)))
		return size;
	nor_bank_select(0);
	printk(KERN_WARNING "SPI NOR: %llu MiB, but only the first 16 can be reached\n",
	       (unsigned long long)size >> 20);
	return SZ_16M;
}

/* Keeps the lock: nothing may select another bank before the reset */
static int nor_bank_reboot(struct notifier_block *nb, unsigned long event,
			   void *cmd)
{
	mutex_lock(&nor_bank.lock);
	nor_bank_select(0);
	return NOTIFY_DONE;
}

static struct notifier_block nor_bank_nb = {
	.notifier_call = nor_bank_reboot,
	.priority = INT_MIN,
};

static void nor_bank_init(struct mtd_info *mtd)
{
	if (mtd->size <= SZ_16M)
		return;
	nor_bank.read = NOR_BANK_OP(mtd, read);
	nor_bank.write = NOR_BANK_OP(mtd, write);
	nor_bank.erase = NOR_BANK_OP(mtd, erase);
	NOR_BANK_OP(mtd, read) = nor_bank_read;
	NOR_BANK_OP(mtd, write) = nor_bank_write;
	NOR_BANK_OP(mtd, erase) = nor_bank_erase;
	register_reboot_notifier(&nor_bank_nb);
}

static void nor_bank_exit(void)
{
	unregister_reboot_notifier(&nor_bank_nb);
}

#endif
