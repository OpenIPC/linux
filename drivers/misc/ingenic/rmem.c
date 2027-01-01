// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/rmem: the memory of the rmem= boot argument for the media libraries.
 *
 * Copyright (C) 2012 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/cacheflush.h>
#include <linux/fs.h>
#include <linux/highmem.h>
#include <linux/ingenic-camera.h>
#include <linux/init.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/uaccess.h>

#include <asm/addrspace.h>
#include <asm/io.h>

struct rmem_flush_cache_info {
	__u32 addr;
	__u32 len;
	__u32 dir;
};

struct rmem_info {
	__u32 vaddr;
	__u32 paddr;
};

#define RMEM_CMD_FLUSH_CACHE	_IOWR('r', 0, struct rmem_flush_cache_info)
#define RMEM_CMD_RMEM_INFO	_IOWR('r', 1, struct rmem_info)

/* where the last program mapped it */
static struct rmem_info rmem_last;

static void cache_sync(void *addr, size_t len, enum dma_data_direction dir)
{
	if (dir == DMA_FROM_DEVICE)
		dma_cache_inv((unsigned long)addr, len);
	else
		dma_cache_wback_inv((unsigned long)addr, len);
}

void ingenic_phys_cache_sync(phys_addr_t addr, size_t len,
			     enum dma_data_direction dir)
{
	if (!len)
		return;

	if (addr + len <= CSEGX_SIZE) {
		cache_sync((void *)CKSEG0ADDR(addr), len, dir);
		return;
	}

	while (len) {
		size_t n = min_t(size_t, len, PAGE_SIZE - offset_in_page(addr));
		void *p = kmap_local_pfn(PHYS_PFN(addr));

		cache_sync(p + offset_in_page(addr), n, dir);
		kunmap_local(p);
		addr += n;
		len -= n;
	}
}
EXPORT_SYMBOL_GPL(ingenic_phys_cache_sync);

/* Ordinary memory of the program: never only invalidated. */
static int sync_page(unsigned long addr, size_t len)
{
	struct page *page;
	int ret = get_user_pages_fast(addr, 1, 0, &page);

	if (ret != 1)
		return ret < 0 ? ret : -EFAULT;
	ingenic_phys_cache_sync(page_to_phys(page) + offset_in_page(addr), len,
				DMA_BIDIRECTIONAL);
	put_page(page);
	return 0;
}

int ingenic_user_cache_sync(unsigned long addr, size_t len,
			    enum dma_data_direction dir)
{
	struct mm_struct *mm = current->mm;

	if (dir != DMA_TO_DEVICE && dir != DMA_FROM_DEVICE &&
	    dir != DMA_BIDIRECTIONAL)
		return -EINVAL;
	if (!access_ok((void __user *)addr, len))
		return -EFAULT;

	while (len) {
		struct vm_area_struct *vma;
		size_t n = 0;

		mmap_read_lock(mm);
		vma = vma_lookup(mm, addr);
		/* a mapping of this device, /dev/mem or an engine: one piece */
		if (vma && (vma->vm_flags & VM_PFNMAP) &&
		    (vma->vm_flags & VM_SHARED)) {
			phys_addr_t pa = PFN_PHYS(vma->vm_pgoff) +
					 (addr - vma->vm_start);

			n = min_t(size_t, len, vma->vm_end - addr);
			if (ingenic_mem_contains(&ingenic_rmem, pa, n) ||
			    ingenic_mem_contains(&ingenic_nmem, pa, n) ||
			    pa + n <= __pa(high_memory))
				ingenic_phys_cache_sync(pa, n, dir);
			else
				vma = NULL;
		}
		mmap_read_unlock(mm);
		if (!vma)
			return -EFAULT;

		if (!n) {
			int ret;

			n = min_t(size_t, len, PAGE_SIZE - offset_in_page(addr));
			ret = sync_page(addr, n);
			if (ret)
				return ret;
		}
		addr += n;
		len -= n;
	}
	return 0;
}
EXPORT_SYMBOL_GPL(ingenic_user_cache_sync);

static long rmem_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct rmem_flush_cache_info info;

	switch (cmd) {
	case RMEM_CMD_FLUSH_CACHE:
		if (copy_from_user(&info, (void __user *)arg, sizeof(info)))
			return -EFAULT;
		/* the 4.4 kernel of the T41 takes a physical address here */
		if (ingenic_mem_contains(&ingenic_rmem, info.addr, info.len) &&
		    info.dir <= DMA_FROM_DEVICE) {
			ingenic_phys_cache_sync(info.addr, info.len, info.dir);
			return 0;
		}
		return ingenic_user_cache_sync(info.addr, info.len, info.dir);
	case RMEM_CMD_RMEM_INFO:
		if (copy_to_user((void __user *)arg, &rmem_last, sizeof(rmem_last)))
			return -EFAULT;
		return 0;
	default:
		return -EINVAL;
	}
}

static int rmem_mmap(struct file *file, struct vm_area_struct *vma)
{
	phys_addr_t base = PFN_PHYS(vma->vm_pgoff);
	size_t len = vma->vm_end - vma->vm_start;
	int ret;

	if (!(vma->vm_flags & VM_SHARED) ||
	    !ingenic_mem_contains(&ingenic_rmem, base, len))
		return -EINVAL;

	pgprot_val(vma->vm_page_prot) &= ~_CACHE_MASK;
	pgprot_val(vma->vm_page_prot) |= _CACHE_CACHABLE_NONCOHERENT;

	ret = io_remap_pfn_range(vma, vma->vm_start, vma->vm_pgoff, len,
				 vma->vm_page_prot);
	if (ret)
		return ret;

	rmem_last.vaddr = vma->vm_start;
	rmem_last.paddr = base;
	return 0;
}

static const struct file_operations rmem_fops = {
	.owner		= THIS_MODULE,
	.unlocked_ioctl	= rmem_ioctl,
	.mmap		= rmem_mmap,
};

static struct miscdevice rmem_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "rmem",
	.fops	= &rmem_fops,
};

static int __init rmem_init(void)
{
	return misc_register(&rmem_dev);
}
device_initcall(rmem_init);
