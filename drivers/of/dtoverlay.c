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

static bool __init dtoverlay_is_phandle(const char *name)
{
	return !strcmp(name, "phandle") || !strcmp(name, "linux,phandle");
}

static int __init dtoverlay_props(const void *fdt, int node)
{
	const char *name;
	int prop, n = 0;

	fdt_for_each_property_offset(prop, fdt, node) {
		if (fdt_getprop_by_offset(fdt, prop, &name, NULL) &&
		    !dtoverlay_is_phandle(name))
			n++;
	}
	return n;
}

static bool __init dtoverlay_same(const void *a, int na, const void *b, int nb)
{
	const char *name;
	const void *va, *vb;
	int prop, child, other, la, lb, n = 0;

	if (dtoverlay_props(a, na) != dtoverlay_props(b, nb))
		return false;
	fdt_for_each_property_offset(prop, a, na) {
		va = fdt_getprop_by_offset(a, prop, &name, &la);
		if (!va || dtoverlay_is_phandle(name))
			continue;
		vb = fdt_getprop(b, nb, name, &lb);
		if (!vb || la != lb || memcmp(va, vb, la))
			return false;
	}
	fdt_for_each_subnode(child, a, na) {
		name = fdt_get_name(a, child, &la);
		other = fdt_subnode_offset_namelen(b, nb, name, la);
		if (other < 0 || !dtoverlay_same(a, child, b, other))
			return false;
		n++;
	}
	fdt_for_each_subnode(child, b, nb)
		n--;
	return !n;
}

static bool __init dtoverlay_is_memory(const void *fdt, int node)
{
	const char *type = fdt_getprop(fdt, node, "device_type", NULL);

	return type && !strcmp(type, "memory");
}

static int __init dtoverlay_count_memory(const void *fdt)
{
	int node, n = 0;

	fdt_for_each_subnode(node, fdt, 0)
		if (dtoverlay_is_memory(fdt, node))
			n++;
	return n;
}

static bool __init dtoverlay_keeps_memory(const void *buf, const void *fdt)
{
	uint64_t aa, as, ba, bs;
	const char *name;
	int node, other, len, i, n = fdt_num_mem_rsv(fdt);

	if (n != fdt_num_mem_rsv(buf))
		return false;
	for (i = 0; i < n; i++) {
		if (fdt_get_mem_rsv(fdt, i, &aa, &as) ||
		    fdt_get_mem_rsv(buf, i, &ba, &bs) || aa != ba || as != bs)
			return false;
	}

	if (dtoverlay_count_memory(fdt) != dtoverlay_count_memory(buf))
		return false;
	fdt_for_each_subnode(node, fdt, 0) {
		if (!dtoverlay_is_memory(fdt, node))
			continue;
		name = fdt_get_name(fdt, node, &len);
		other = fdt_subnode_offset_namelen(buf, 0, name, len);
		if (other < 0 || !dtoverlay_same(fdt, node, buf, other))
			return false;
	}

	node = fdt_path_offset(fdt, "/reserved-memory");
	other = fdt_path_offset(buf, "/reserved-memory");
	if (node < 0 || other < 0)
		return node == other;
	return dtoverlay_same(fdt, node, buf, other);
}

static int __init dtoverlay_take_memory(void *buf, const void *fdt)
{
	uint64_t addr, size;
	const char *name;
	const void *val;
	int node, to, prop, len, err, i;

	while (fdt_num_mem_rsv(buf) > 0) {
		err = fdt_del_mem_rsv(buf, 0);
		if (err)
			return err;
	}
	for (i = 0; i < fdt_num_mem_rsv(fdt); i++) {
		err = fdt_get_mem_rsv(fdt, i, &addr, &size);
		if (!err)
			err = fdt_add_mem_rsv(buf, addr, size);
		if (err)
			return err;
	}

	for (;;) {
		fdt_for_each_subnode(node, buf, 0)
			if (dtoverlay_is_memory(buf, node))
				break;
		if (node < 0)
			break;
		err = fdt_del_node(buf, node);
		if (err)
			return err;
	}
	fdt_for_each_subnode(node, fdt, 0) {
		if (!dtoverlay_is_memory(fdt, node))
			continue;
		name = fdt_get_name(fdt, node, &len);
		to = fdt_add_subnode_namelen(buf, 0, name, len);
		if (to < 0)
			return to;
		fdt_for_each_property_offset(prop, fdt, node) {
			val = fdt_getprop_by_offset(fdt, prop, &name, &len);
			if (!val)
				return len;
			err = fdt_setprop(buf, to, name, val, len);
			if (err)
				return err;
		}
	}
	return 0;
}

/* What U-Boot sets in a ramoops node the tree already has (ax_keep_fdt()) */
static bool __init dtoverlay_is_ramoops_size(const char *name)
{
	return !strcmp(name, "record-size") || !strcmp(name, "console-size") ||
	       !strcmp(name, "pmsg-size");
}

/*
 * U-Boot edits /reserved-memory in the boot tree: it adds the boot counter's
 * page and a ramoops, and the node itself where the tree has none, or sizes
 * the records of the ramoops that is there. A board tree cannot know that, so
 * it takes it, and nothing else: any other difference is the board tree's own,
 * and dtoverlay_keeps_memory() refuses it.
 */
static int __init dtoverlay_take_props(void *buf, int to, const void *fdt,
				       int from, bool own)
{
	const char *name;
	const void *val;
	int prop, len, err;

	fdt_for_each_property_offset(prop, fdt, from) {
		val = fdt_getprop_by_offset(fdt, prop, &name, &len);
		if (!val)
			return len;
		if (dtoverlay_is_phandle(name) ||
		    (own && !dtoverlay_is_ramoops_size(name)))
			continue;
		err = fdt_setprop(buf, to, name, val, len);
		if (err)
			return err;
	}
	return 0;
}

static int __init dtoverlay_take_reserved(void *buf, const void *fdt)
{
	int from = fdt_path_offset(fdt, "/reserved-memory");
	int parent = fdt_path_offset(buf, "/reserved-memory");
	int node, to, len, err;
	const char *name;
	bool own;

	if (from < 0)
		return 0;
	if (parent == -FDT_ERR_NOTFOUND) {
		parent = fdt_add_subnode(buf, 0, "reserved-memory");
		if (parent < 0)
			return parent;
		err = dtoverlay_take_props(buf, parent, fdt, from, false);
		if (err)
			return err;
	}
	if (parent < 0)
		return parent;
	fdt_for_each_subnode(node, fdt, from) {
		name = fdt_get_name(fdt, node, &len);
		to = fdt_subnode_offset_namelen(buf, parent, name, len);
		own = to >= 0;
		if (!own)
			to = fdt_add_subnode_namelen(buf, parent, name, len);
		if (to < 0)
			return to;
		err = dtoverlay_take_props(buf, to, fdt, node, own);
		if (err)
			return err;
	}
	return 0;
}

static int __init dtoverlay_take_prop(void *buf, int to, const void *fdt,
				      int from, const char *name)
{
	int len, err;
	const void *val = fdt_getprop(fdt, from, name, &len);

	if (val)
		return fdt_setprop(buf, to, name, val, len);
	err = fdt_delprop(buf, to, name);
	return err == -FDT_ERR_NOTFOUND ? 0 : err;
}

/*
 * How the CPUs start depends on the firmware below U-Boot, which sets it in
 * the boot tree (AX630C, ft_board_setup()): PSCI or the spin table.
 */
static int __init dtoverlay_take_cpu_start(void *buf, const void *fdt)
{
	int from = fdt_path_offset(fdt, "/psci");
	int to = fdt_path_offset(buf, "/psci");
	int cpus, cpu, len, err = 0;
	const char *name;

	if (from >= 0) {
		if (to == -FDT_ERR_NOTFOUND)
			to = fdt_add_subnode(buf, 0, "psci");
		if (to < 0)
			return to;
		err = dtoverlay_take_props(buf, to, fdt, from, false);
	} else if (to >= 0) {
		err = fdt_del_node(buf, to);
	}
	if (err)
		return err;

	cpus = fdt_path_offset(fdt, "/cpus");
	if (cpus < 0)
		return 0;
	fdt_for_each_subnode(cpu, fdt, cpus) {
		name = fdt_getprop(fdt, cpu, "device_type", NULL);
		if (!name || strcmp(name, "cpu"))
			continue;
		name = fdt_get_name(fdt, cpu, &len);
		to = fdt_path_offset(buf, "/cpus");
		if (to >= 0)
			to = fdt_subnode_offset_namelen(buf, to, name, len);
		if (to < 0)
			continue;
		err = dtoverlay_take_prop(buf, to, fdt, cpu, "enable-method");
		if (!err)
			err = dtoverlay_take_prop(buf, to, fdt, cpu,
						  "cpu-release-addr");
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
		if (!err)
			err = dtoverlay_take_memory(buf, fdt);
		if (!err)
			err = dtoverlay_take_reserved(buf, fdt);
		if (!err)
			err = dtoverlay_take_cpu_start(buf, fdt);
		i = 1;
	}
	for (; !err && i < n; i++) {
		at = sel[i]->name;
		memcpy(ovl, sel[i]->data, sel[i]->size);
		err = fdt_overlay_apply(buf, ovl);
	}
	if (!err && !dtoverlay_keeps_memory(buf, fdt)) {
		pr_err("dtoverlay: '%s' changes /memory, /reserved-memory or the reservation map, none applied\n",
		       dtoverlay_list);
		return fdt;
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
