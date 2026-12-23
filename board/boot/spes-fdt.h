// SPDX-License-Identifier: GPL-2.0-only
/* Translate only a stock SM5602 bootloader handoff. Keep the original
 * bootloader DTB and overlay partitions intact. Shared with the installer. */
#ifndef SPES_FDT_H
#define SPES_FDT_H
#ifdef __KERNEL__
#include <linux/libfdt.h>
#define SPES_INIT __init
#else
#include <libfdt.h>
#include <stdio.h>
#include <string.h>
#define SPES_INIT
#endif

#define SPES_FDT_MAX (128 * 1024)

static int SPES_INIT spes_id(const void *src, const char *name,
			     unsigned int first, unsigned int second)
{
	int len;
	const fdt32_t *id = fdt_getprop(src, 0, name, &len);

	return id && len == 8 && fdt32_to_cpu(id[0]) == first &&
		fdt32_to_cpu(id[1]) == second;
}

static int SPES_INIT spes_board(const void *src)
{
	return !fdt_check_header(src) &&
		spes_id(src, "qcom,board-id", 0x40022, 0) &&
		spes_id(src, "qcom,msm-id", 518, 0x10000) &&
		(!fdt_node_check_compatible(src, 0, "qcom,khaje") ||
		 !fdt_node_check_compatible(src, 0, "xiaomi,spes")) &&
		fdt_node_offset_by_compatible(src, -1, "sm,sm5602") >= 0;
}

/* For a fixed downstream region, retain the mainline driver when an
 * identical reservation already exists. Import additional carveouts as
 * reservations only, never as downstream devices or phandles. */
static int SPES_INIT spes_reserve(void *out, const fdt32_t *reg, int nomap,
				 int index)
{
	int node, len, root = fdt_path_offset(out, "/reserved-memory");
	char name[40];

	if (root < 0)
		return -1;
	fdt_for_each_subnode(node, out, root) {
		const void *r = fdt_getprop(out, node, "reg", &len);

		if (r && len == 16 && !memcmp(r, reg, 16)) {
			if (nomap && !fdt_getprop(out, node, "no-map", NULL))
				return fdt_setprop(out, node, "no-map", NULL, 0);
			return 0;
		}
	}
	snprintf(name, sizeof(name), "firmware-reservation-%d", index);
	node = fdt_add_subnode(out, root, name);
	if (node < 0 || fdt_setprop(out, node, "reg", reg, 16))
		return -1;
	return nomap ? fdt_setprop(out, node, "no-map", NULL, 0) : 0;
}

static int SPES_INIT spes_handoff(const void *src, const void *board,
				  void *out, int capacity)
{
	const char * const props[] = {
		"bootargs", "linux,initrd-start", "linux,initrd-end",
		"linux,usable-memory-range", "rng-seed", NULL
	};
	int from, to, len, i, child, n, index = 0;
	const void *p;
	const fdt32_t *cells;
	uint64_t addr, size, initrd = 0;

	if (!spes_board(src) || !spes_board(board) ||
	    fdt_node_check_compatible(board, 0, "xiaomi,spes") ||
	    fdt_address_cells(src, 0) != 2 || fdt_size_cells(src, 0) != 2 ||
	    fdt_open_into(board, out, capacity))
		return -1;
	from = fdt_path_offset(src, "/chosen");
	to = fdt_path_offset(out, "/chosen");
	if (from < 0 || to < 0)
		return -1;
	for (i = 0; props[i]; i++) {
		p = fdt_getprop(src, from, props[i], &len);
		if (!p && i >= 3)
			continue;
		if (!p || len <= 0 || (!i && (len == 1 || ((const char *)p)[len - 1])) ||
		    ((i == 1 || i == 2) && len != 4 && len != 8) ||
		    fdt_setprop(out, to, props[i], p, len))
			return -1;
		if (i == 1 || i == 2) {
			cells = p;
			addr = fdt32_to_cpu(cells[0]);
			if (len == 8)
				addr = (addr << 32) | fdt32_to_cpu(cells[1]);
			if (!addr || (i == 2 && addr <= initrd))
				return -1;
			initrd = addr;
		}
	}

	/* The board source has a zero-length placeholder. Only use actual
	 * firmware ranges. Unsupported layouts must not silently lose banks. */
	from = fdt_path_offset(src, "/memory");
	to = fdt_path_offset(out, "/memory");
	if (from < 0 || to < 0)
		return -1;
	cells = fdt_getprop(src, from, "reg", &len);
	if (!cells || len < 16 || len % 16 || len > 4096)
		return -1;
	for (i = 0; i < len / 4; i += 4)
		if (!cells[i + 2] && !cells[i + 3])
			return -1;
	if (fdt_setprop(out, to, "reg", cells, len))
		return -1;
	p = fdt_getprop(src, from, "linux,usable-memory", &len);
	if (p && (len <= 0 || len % 16 ||
		  fdt_setprop(out, to, "linux,usable-memory", p, len)))
		return -1;
	fdt_for_each_subnode(child, src, 0) {
		p = fdt_getprop(src, child, "device_type", &len);
		if (child != from && p && len == 7 && !memcmp(p, "memory", 7))
			return -1;
	}

	n = fdt_num_mem_rsv(src);
	if (n < 0 || n > 128)
		return -1;
	for (i = 0; i < n; i++)
		if (fdt_get_mem_rsv(src, i, &addr, &size) ||
		    fdt_add_mem_rsv(out, addr, size))
			return -1;
	from = fdt_path_offset(src, "/reserved-memory");
	if (from < 0 || fdt_address_cells(src, from) != 2 ||
	    fdt_size_cells(src, from) != 2)
		return -1;
	fdt_for_each_subnode(child, src, from) {
		int nomap = !!fdt_getprop(src, child, "no-map", NULL);

		cells = fdt_getprop(src, child, "reg", &len);
		if (!cells)
			continue; /* dynamically allocated downstream driver pools */
		if (len <= 0 || len % 16)
			return -1;
		for (i = 0; i < len / 4; i += 4)
			if (++index > 128 ||
			    spes_reserve(out, cells + i, nomap, index))
				return -1;
	}
	return fdt_pack(out);
}

#endif
