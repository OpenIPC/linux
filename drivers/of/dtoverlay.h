/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _OF_DTOVERLAY_H
#define _OF_DTOVERLAY_H

#include <linux/types.h>

struct dtoverlay_blob {
	const char *name;
	const unsigned char *data;
	unsigned int size;
	unsigned int full;
};

extern const struct dtoverlay_blob dtoverlay_blobs[];

#ifdef CONFIG_OF_DTOVERLAY
void *of_dtoverlay_apply(void *fdt, void *(*alloc)(u64 size, u64 align));
#else
static inline void *of_dtoverlay_apply(void *fdt,
				       void *(*alloc)(u64 size, u64 align))
{
	return fdt;
}
#endif

#if defined(CONFIG_OF_DTOVERLAY) && defined(CONFIG_OF_RESERVED_MEM)
void of_dtoverlay_reserved_mem(const void *fdt);
#else
static inline void of_dtoverlay_reserved_mem(const void *fdt)
{
}
#endif

#endif
