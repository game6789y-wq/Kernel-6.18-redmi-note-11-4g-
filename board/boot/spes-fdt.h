// SPDX-License-Identifier: GPL-2.0-only
/* Match the three supported Redmi Note 11 4G trees. Keep the original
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

enum spes_variant {
	SPES_UNKNOWN = 0,
	SPES_MAX77729 = 0x20022,
	SPESN_SM5602 = 0x30022,
	SPES_SM5602 = 0x40022,
};

static int SPES_INIT spes_enabled(const void *dt, int node)
{
	int len;
	const char *s;

	if (node < 0)
		return 0;
	s = fdt_getprop(dt, node, "status", &len);
	return (!s && len == -FDT_ERR_NOTFOUND) ||
	       (s && ((len == 5 && !memcmp(s, "okay", 5)) ||
		      (len == 3 && !memcmp(s, "ok", 3))));
}

/* Return the unique, enabled node, -1 if absent, or -2 on conflict. */
static int SPES_INIT spes_chip(const void *dt, const char *name, unsigned int addr)
{
	int len, n = fdt_node_offset_by_compatible(dt, -1, name);
	const fdt32_t *reg;

	if (n == -FDT_ERR_NOTFOUND)
		return -1;
	if (!spes_enabled(dt, n) ||
	    fdt_node_offset_by_compatible(dt, n, name) != -FDT_ERR_NOTFOUND)
		return -2;
	reg = fdt_getprop(dt, n, "reg", &len);
	if (!reg || len != 4 || fdt32_to_cpu(*reg) != addr)
		return -2;
	return n;
}

static int SPES_INIT spes_on_bus(const void *dt, int bus, const char *name,
				unsigned int addr)
{
	int n = spes_chip(dt, name, addr);

	return n >= 0 && fdt_parent_offset(dt, n) == bus;
}

static int SPES_INIT spes_native(const void *dt)
{
	return !fdt_node_check_compatible(dt, 0, "xiaomi,spes") ||
	       !fdt_node_check_compatible(dt, 0, "xiaomi,spesn");
}

/* The Khaje base used by unified ROMs lists two SoCs. Applying an overlay
 * can leave the base ID <0 0> intact. Accept only this exact base layout
 * with a complete, matching set of downstream nodes. Never use DTBO order. */
static int SPES_INIT spes_khaje(const void *dt, int variant)
{
	int bus = fdt_path_offset(dt, "/soc/i2c@4a84000");
	int touch = fdt_path_offset(dt, "/soc/i2c@4a88000/touchscreen");
	int uart = fdt_path_offset(dt, "/soc/qcom,qup_uart@4a90000");
	int nfc_bus = fdt_path_offset(dt, "/soc/i2c@4a90000");
	int nfc = variant == SPESN_SM5602;
	int max = variant == SPES_MAX77729;
	int len;
	const char *status;

	if (!spes_enabled(dt, bus) || !spes_enabled(dt, nfc_bus) || uart < 0 ||
	    !spes_enabled(dt, fdt_path_offset(dt, "/soc/i2c@4a88000")) ||
	    !spes_enabled(dt, fdt_path_offset(dt, "/soc/ufshc@4804000")) ||
	    touch < 0 || spes_chip(dt, "focaltech,fts", 0x38) != touch)
		return 0;
	if (nfc) {
		status = fdt_getprop(dt, uart, "status", &len);
		if (!status || len != 9 || memcmp(status, "disabled", 9) ||
		    spes_chip(dt, "st,st21nfc", 8) !=
		    fdt_path_offset(dt, "/soc/i2c@4a90000/st_st21nfc@8"))
			return 0;
	} else if (!spes_enabled(dt, uart)) {
		return 0;
	}
	if (max) {
		return spes_on_bus(dt, bus, "maxim,max77729", 0x66) &&
		       spes_on_bus(dt, bus, "sc,sc8551-standalone", 0x65) &&
		       spes_chip(dt, "ti,bq2589x-1", 0x6a) == -1 &&
		       spes_chip(dt, "richtek,rt1711h", 0x4e) == -1;
	}
	return spes_on_bus(dt, bus, "sm,sm5602", 0x71) &&
	       spes_on_bus(dt, bus, "sc,sc8551-standalone", 0x66) &&
	       spes_on_bus(dt, bus, "ti,bq2589x-1", 0x6a) &&
	       spes_on_bus(dt, bus, "richtek,rt1711h", 0x4e);
}

static int SPES_INIT spes_board(const void *src)
{
	const fdt32_t *id;
	int len, native, sm, max, nfc, variant;

	if (!src || fdt_check_header(src))
		return SPES_UNKNOWN;
	native = spes_native(src);
	if (fdt_node_check_compatible(src, 0, native ? "qcom,sm6225" : "qcom,khaje"))
		return SPES_UNKNOWN;
	id = fdt_getprop(src, 0, "qcom,msm-id", &len);
	if (!id || (len != 8 && len != 16) ||
	    fdt32_to_cpu(id[0]) != 518 || fdt32_to_cpu(id[1]) != 0x10000)
		return SPES_UNKNOWN;
	if (len == 16 && (native || fdt32_to_cpu(id[2]) != 0x24a ||
			  fdt32_to_cpu(id[3]) != 0x10000))
		return SPES_UNKNOWN;
	sm = spes_chip(src, "sm,sm5602", 0x71);
	max = spes_chip(src, "maxim,max77729", 0x66);
	nfc = spes_chip(src, "st,st21nfc", 8);
	if (sm == -2 || max == -2 || nfc == -2 || (sm >= 0) == (max >= 0) ||
	    (max >= 0 && nfc >= 0))
		return SPES_UNKNOWN;
	variant = max >= 0 ? SPES_MAX77729 : nfc >= 0 ? SPESN_SM5602 : SPES_SM5602;
	if (!spes_id(src, "qcom,board-id", variant, 0) &&
	    (native || !spes_id(src, "qcom,board-id", 0, 0)))
		return SPES_UNKNOWN;
	if (native) {
		if ((!fdt_node_check_compatible(src, 0, "xiaomi,spesn")) !=
		    (variant == SPESN_SM5602))
			return SPES_UNKNOWN;
	} else if (!spes_khaje(src, variant)) {
		return SPES_UNKNOWN;
	}
	return variant;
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
	int variant = spes_board(src);

	if (!variant || spes_board(board) != variant || !spes_native(board) ||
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
