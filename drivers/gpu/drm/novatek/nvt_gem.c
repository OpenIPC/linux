/**
	NVT DRM module
	@file nvt_gem.c

	Copyright Novatek Microelectronics Corp. 2025. All rights reserved.

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#include <linux/dma-buf.h>
#include <linux/shmem_fs.h>
#include <linux/vmalloc.h>
#include <drm/drm_prime.h>

#include "nvt_drv.h"

static struct nvt_gem_object *__nvt_gem_create(struct drm_device *dev,
							u64 size)
{
	struct nvt_gem_object *obj;
	int ret;

	obj = kzalloc(sizeof(*obj), GFP_KERNEL);
	if (!obj)
		return ERR_PTR(-ENOMEM);

	size = roundup(size, PAGE_SIZE);
	ret = drm_gem_object_init(dev, &obj->gem, size);
	if (ret) {
		kfree(obj);
		return ERR_PTR(ret);
	}

	mutex_init(&obj->pages_lock);

	return obj;
}

void nvt_gem_free_object(struct drm_gem_object *obj)
{
	struct nvt_gem_object *gem = container_of(obj, struct nvt_gem_object, gem);

	if (gem->sgt) {
		drm_prime_gem_destroy(obj, gem->sgt);
		gem->sgt = NULL;
	} else {
		if (gem->vaddr) {
			dma_free_attrs(obj->dev->dev, gem->size,
				gem->vaddr, gem->dma_addr, DMA_ATTR_WRITE_COMBINE);
		}
	}

	drm_gem_object_release(obj);
	kfree(gem);
}

vm_fault_t nvt_gem_fault(struct vm_fault *vmf)
{
	struct vm_area_struct *vma = vmf->vma;
	struct nvt_gem_object *obj = vma->vm_private_data;
	unsigned long vaddr = vmf->address;
	pgoff_t page_offset;
	loff_t num_pages;
	vm_fault_t ret = VM_FAULT_SIGBUS;

	if (!obj) {
		DRM_ERROR("%s: vm_private_data is NULL!\n", __FUNCTION__);
		return -VM_FAULT_SIGBUS;
	}

	page_offset = (vaddr - vma->vm_start) >> PAGE_SHIFT;
	num_pages = DIV_ROUND_UP(obj->gem.size, PAGE_SIZE);

	if (page_offset > num_pages)
		return VM_FAULT_SIGBUS;

	mutex_lock(&obj->pages_lock);
	if (obj->pages) {
		get_page(obj->pages[page_offset]);
		vmf->page = obj->pages[page_offset];
		ret = 0;
	}
	mutex_unlock(&obj->pages_lock);
	if (ret) {
		struct page *page;
		struct address_space *mapping;

		mapping = file_inode(obj->gem.filp)->i_mapping;
		page = shmem_read_mapping_page(mapping, page_offset);

		if (!IS_ERR(page)) {
			vmf->page = page;
			ret = 0;
		} else {
			switch (PTR_ERR(page)) {
			case -ENOSPC:
			case -ENOMEM:
				ret = VM_FAULT_OOM;
				break;
			case -EBUSY:
				ret = VM_FAULT_RETRY;
				break;
			case -EFAULT:
			case -EINVAL:
				ret = VM_FAULT_SIGBUS;
				break;
			default:
				WARN_ON(PTR_ERR(page));
				ret = VM_FAULT_SIGBUS;
				break;
			}
		}
	}

	return ret;
}

static struct drm_gem_object *nvt_gem_create(struct drm_device *dev,
							struct drm_file *file,
							u32 *handle,
							u64 size)
{
	struct nvt_gem_object *obj;
	int ret;

	if (!file || !dev || !handle)
		return ERR_PTR(-EINVAL);

	obj = __nvt_gem_create(dev, size);
	if (IS_ERR(obj))
		return ERR_CAST(obj);

	obj->size = size;
	obj->vaddr = dma_alloc_attrs(dev->dev, size,
					&obj->dma_addr, GFP_KERNEL, DMA_ATTR_WRITE_COMBINE);

	if (!obj->vaddr) {
		pr_err("obj->vaddr is NULL \n");
		return ERR_PTR(-ENOMEM);
	}

	DRM_DEBUG_DRIVER("Func: %s, Allocate dumb buffer: PA(0x%llx)size(%llu)\n", __FUNCTION__, obj->dma_addr, size);

	ret = drm_gem_handle_create(file, &obj->gem, handle);
	if (ret)
		return ERR_PTR(ret);

	return &obj->gem;
}

int nvt_dumb_create(struct drm_file *file, struct drm_device *dev,
					struct drm_mode_create_dumb *args)
{
	struct drm_gem_object *gem_obj;
	u64 pitch, size;

	if (!args || !dev || !file)
		return -EINVAL;

	pitch = (u64)args->width * DIV_ROUND_UP(args->bpp, 8);
	size = pitch * (u64)args->height;

	if (!size)
		return -EINVAL;

	gem_obj = nvt_gem_create(dev, file, &args->handle, size);
	if (IS_ERR(gem_obj))
		return PTR_ERR(gem_obj);

	args->size = gem_obj->size;
	args->pitch = pitch;

	drm_gem_object_put(gem_obj);

	DRM_DEBUG_DRIVER("Created object of size %lld\n", size);

	return 0;
}

static struct page **_get_pages(struct nvt_gem_object *nvt_obj)
{
	struct drm_gem_object *gem_obj = &nvt_obj->gem;

	if (!nvt_obj->pages) {
		struct page **pages = drm_gem_get_pages(gem_obj);

		if (IS_ERR(pages))
			return pages;

		if (cmpxchg(&nvt_obj->pages, NULL, pages))
			drm_gem_put_pages(gem_obj, pages, false, true);
	}

	return nvt_obj->pages;
}

void nvt_gem_vunmap(struct drm_gem_object *obj)
{
	struct nvt_gem_object *nvt_obj = drm_gem_to_nvt_gem(obj);

	mutex_lock(&nvt_obj->pages_lock);
	if (nvt_obj->vmap_count < 1) {
		WARN_ON(nvt_obj->vaddr);
		WARN_ON(nvt_obj->pages);
		mutex_unlock(&nvt_obj->pages_lock);
		return;
	}

	nvt_obj->vmap_count--;

	if (nvt_obj->vmap_count == 0) {
		vunmap(nvt_obj->vaddr);
		nvt_obj->vaddr = NULL;
//		drm_gem_put_pages(obj, nvt_obj->pages, false, true);
		nvt_obj->pages = NULL;
	}

	mutex_unlock(&nvt_obj->pages_lock);
}

int nvt_gem_vmap(struct drm_gem_object *obj)
{
	struct nvt_gem_object *nvt_obj = drm_gem_to_nvt_gem(obj);
	int ret = 0;

	mutex_lock(&nvt_obj->pages_lock);

	if (!nvt_obj->vaddr) {
		unsigned int n_pages = obj->size >> PAGE_SHIFT;
		struct page **pages = _get_pages(nvt_obj);

		if (IS_ERR(pages)) {
			ret = PTR_ERR(pages);
			goto out;
		}

		nvt_obj->vaddr = vmap(pages, n_pages, VM_MAP, PAGE_KERNEL);

		if (!nvt_obj->vaddr)
			goto err_vmap;
	}

	nvt_obj->vmap_count++;
	goto out;

err_vmap:
	ret = -ENOMEM;
	drm_gem_put_pages(obj, nvt_obj->pages, false, true);
	nvt_obj->pages = NULL;
out:
	mutex_unlock(&nvt_obj->pages_lock);
	return ret;
}

struct drm_gem_object *
nvt_prime_import_sg_table(struct drm_device *dev,
				struct dma_buf_attachment *attach,
				struct sg_table *sg)
{
	struct nvt_gem_object *obj;
	int npages;

	obj = __nvt_gem_create(dev, attach->dmabuf->size);
	if (IS_ERR(obj))
		return ERR_CAST(obj);

	npages = PAGE_ALIGN(attach->dmabuf->size) / PAGE_SIZE;
	DRM_DEBUG_PRIME("Importing %d pages\n", npages);

	obj->pages = kvmalloc_array(npages, sizeof(struct page *), GFP_KERNEL);
	if (!obj->pages) {
		nvt_gem_free_object(&obj->gem);
		return ERR_PTR(-ENOMEM);
	}

	drm_prime_sg_to_page_addr_arrays(sg, obj->pages, NULL, npages);

	if (sg && sg->sgl) {
		obj->dma_addr = sg_dma_address(sg->sgl);
		obj->sgt = sg;
		DRM_DEBUG_DRIVER("Func: %s, PA(0x%llx) \n", __FUNCTION__, obj->dma_addr);
	}
	else {
		obj->dma_addr = 0;
		DRM_ERROR("Func: %s, Buffer is not physically contiguous or sg_table is invalid!\n", __FUNCTION__);
	}

	return &obj->gem;
}
