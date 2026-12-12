#ifndef __MTD_SPLIT_LAYOUT_H__
#define __MTD_SPLIT_LAYOUT_H__

#include <linux/types.h>

struct mtd_info;

/*
 * Register master and its partitions from the split NOR layout (see
 * drivers/mtd/split_layout.c): 0 when it did, 1 when the flash does not hold
 * that layout and the caller registers master as before, a negative errno
 * when the registration itself failed, with nothing of it left registered.
 */
#ifdef CONFIG_MTD_SPLIT_LAYOUT
int mtd_split_layout_register(struct mtd_info *master);
/* where mtdparts= puts master's partition name, else -ENOENT (mtdpart.c) */
int mtd_split_cmdline_offset(struct mtd_info *master, const char *name,
			     u64 *offset);
#else
static inline int mtd_split_layout_register(struct mtd_info *master)
{
	return 1;
}
#endif

#endif
