// SPDX-License-Identifier: GPL-2.0
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/string.h>

#include "dtoverlay/libfdt.h"

#include "dtoverlay.h"

#define DTOVERLAY_MAX 16

static char dtoverlay_list[256] __initdata;

static int __init dtoverlay_setup(char *s)
{
	dtoverlay_list[0] = 0;
	if (!s)
		return 0;
	if (strlen(s) >= sizeof(dtoverlay_list)) {
		pr_err("dtoverlay: the list is longer than %zu characters, none applied\n",
		       sizeof(dtoverlay_list) - 1);
		return 0;
	}
	strcpy(dtoverlay_list, s);
	return 0;
}
early_param("dtoverlay", dtoverlay_setup);

static const struct dtoverlay_blob * __init dtoverlay_find(const char *name,
							   int len)
{
	const struct dtoverlay_blob *b;

	for (b = dtoverlay_blobs; b->name; b++)
		if (strlen(b->name) == len && !strncmp(b->name, name, len))
			return b;
	return NULL;
}

static int __init dtoverlay_keep_chosen(void *buf, const void *fdt)
{
	int from = fdt_path_offset(fdt, "/chosen");
	int to, prop, len, err;
	const char *name;
	const void *val;

	if (from < 0)
		return 0;
	to = fdt_path_offset(buf, "/chosen");
	if (to == -FDT_ERR_NOTFOUND)
		to = fdt_add_subnode(buf, 0, "chosen");
	if (to < 0)
		return to;
	fdt_for_each_property_offset(prop, fdt, from) {
		val = fdt_getprop_by_offset(fdt, prop, &name, &len);
		if (!val)
			return len;
		err = fdt_setprop(buf, to, name, val, len);
		if (err)
			return err;
	}
	return 0;
}

void * __init of_dtoverlay_apply(void *fdt, void *(*alloc)(u64 size, u64 align))
{
	const struct dtoverlay_blob *sel[DTOVERLAY_MAX];
	const char *p = dtoverlay_list;
	const void *base = fdt;
	const char *at;
	unsigned int size, largest = 0;
	int n = 0, i, len, err;
	void *buf, *ovl = NULL;

	if (!fdt || !dtoverlay_list[0])
		return fdt;

	if (fdt_check_header(fdt)) {
		pr_err("dtoverlay: the boot device tree is not valid\n");
		return fdt;
	}
	size = fdt_totalsize(fdt);

	while (*p) {
		len = strcspn(p, ",");
		if (len) {
			if (n == DTOVERLAY_MAX) {
				pr_err("dtoverlay: more than %d names, none applied\n",
				       DTOVERLAY_MAX);
				return fdt;
			}
			sel[n] = dtoverlay_find(p, len);
			if (!sel[n]) {
				pr_err("dtoverlay: no overlay '%.*s' in this kernel, none applied\n",
				       len, p);
				return fdt;
			}
			if (sel[n]->full && n) {
				pr_err("dtoverlay: '%.*s' is a whole tree, only the first name may be one, none applied\n",
				       len, p);
				return fdt;
			}
			size += 2 * sel[n]->size;
			if (!sel[n]->full)
				largest = max(largest, sel[n]->size);
			n++;
		}
		p += len;
		if (*p)
			p++;
	}
	if (!n)
		return fdt;

	if (sel[0]->full) {
		base = sel[0]->data;
		if (fdt_check_header(base)) {
			pr_err("dtoverlay: '%s' is not a valid tree, none applied\n",
			       sel[0]->name);
			return fdt;
		}
	}

	size += 4096;
	buf = alloc(size, 8);
	if (largest)
		ovl = alloc(largest, 8);
	if (!buf || (largest && !ovl)) {
		pr_err("dtoverlay: out of memory, none applied\n");
		return fdt;
	}

	at = sel[0]->name;
	err = fdt_open_into(base, buf, size);
	i = 0;
	if (!err && sel[0]->full) {
		err = dtoverlay_keep_chosen(buf, fdt);
		i = 1;
	}
	for (; !err && i < n; i++) {
		at = sel[i]->name;
		memcpy(ovl, sel[i]->data, sel[i]->size);
		err = fdt_overlay_apply(buf, ovl);
	}
	if (!err)
		err = fdt_pack(buf);
	if (err) {
		pr_err("dtoverlay: '%s' failed at '%s': %s, none applied\n",
		       dtoverlay_list, at, fdt_strerror(err));
		return fdt;
	}

	pr_info("dtoverlay: applied %s\n", dtoverlay_list);
	return buf;
}
