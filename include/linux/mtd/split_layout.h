#ifndef __MTD_SPLIT_LAYOUT_H__
#define __MTD_SPLIT_LAYOUT_H__

#include <linux/types.h>

struct mtd_info;

/*
 * Register master's partitions from the split NOR layout (see
 * drivers/mtd/split_layout.c): 0 when it did, 1 when the flash does not hold
 * that layout and the caller registers its partitions as before, a negative
 * errno when the registration itself failed, with nothing of it left
 * registered -- or -EBUSY when some of it could not be removed, and master
 * must then stay allocated. alias, when not NULL, is a second mtd-id the
 * driver accepts for master in mtdparts=.
 */
#ifdef CONFIG_MTD_SPLIT_LAYOUT
int mtd_split_layout_register_alias(struct mtd_info *master, const char *alias);
/*
 * The MTD index of master's partition named name, if it was added as an MTD
 * device, else -ENODEV (mtdpart.c)
 */
int mtd_split_part(struct mtd_info *master, const char *name);
/* remove master's partitions, whether or not they were added (mtdpart.c) */
int mtd_split_del_parts(struct mtd_info *master);
/*
 * From one parse of mtdparts= for master (or alias): where its "kernel"
 * partition starts, else its "firmware", else -ENOENT; and its "env" with its
 * mask_flags, *env_size 0 when it names none (mtdpart.c)
 */
int mtd_split_cmdline(struct mtd_info *master, const char *alias, u64 *start,
		      u64 *env, u64 *env_size, u32 *env_mask);
#else
static inline int mtd_split_layout_register_alias(struct mtd_info *master,
						  const char *alias)
{
	return 1;
}
#endif

static inline int mtd_split_layout_register(struct mtd_info *master)
{
	return mtd_split_layout_register_alias(master, NULL);
}

#endif
