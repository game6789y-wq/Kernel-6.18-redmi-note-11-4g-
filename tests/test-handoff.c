// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdlib.h>
#include "spes-fdt.h"

static unsigned char original[16384] __attribute__((aligned(8)));
static unsigned char board[SPES_FDT_MAX] __attribute__((aligned(8)));
static unsigned char output[SPES_FDT_MAX] __attribute__((aligned(8)));

static void pair(void *p, const char *name, unsigned a, unsigned b)
{
	fdt32_t v[] = {cpu_to_fdt32(a), cpu_to_fdt32(b)};
	assert(!fdt_setprop(p, 0, name, v, sizeof(v)));
}

static void make_source(void)
{
	void *p = original;
	int n;
	fdt32_t memory[] = {0, cpu_to_fdt32(0x40000000), 0, cpu_to_fdt32(0xc0000000),
			    cpu_to_fdt32(1), 0, 0, cpu_to_fdt32(0x40000000)};
	fdt32_t region[] = {0, cpu_to_fdt32(0x56610000), 0, cpu_to_fdt32(0x5000)};

	assert(!fdt_create_empty_tree(p, sizeof(original)));
	pair(p, "qcom,msm-id", 518, 0x10000);
	pair(p, "qcom,board-id", 0x40022, 0);
	assert(!fdt_setprop_string(p, 0, "compatible", "qcom,khaje"));
	assert(!fdt_setprop_u32(p, 0, "#address-cells", 2));
	assert(!fdt_setprop_u32(p, 0, "#size-cells", 2));
	n = fdt_add_subnode(p, 0, "gauge");
	assert(!fdt_setprop_string(p, n, "compatible", "sm,sm5602"));
	n = fdt_add_subnode(p, 0, "memory");
	assert(!fdt_setprop_string(p, n, "device_type", "memory"));
	assert(!fdt_setprop(p, n, "reg", memory, sizeof(memory)));
	n = fdt_add_subnode(p, 0, "chosen");
	assert(!fdt_setprop_string(p, n, "bootargs", "androidboot.slot_suffix=_b"));
	assert(!fdt_setprop_u64(p, n, "linux,initrd-start", 0x41000000));
	assert(!fdt_setprop_u64(p, n, "linux,initrd-end", 0x42000000));
	n = fdt_add_subnode(p, 0, "reserved-memory");
	assert(!fdt_setprop_u32(p, n, "#address-cells", 2));
	assert(!fdt_setprop_u32(p, n, "#size-cells", 2));
	n = fdt_add_subnode(p, n, "ipa@56610000");
	assert(!fdt_setprop(p, n, "reg", region, sizeof(region)));
	assert(!fdt_setprop(p, n, "no-map", NULL, 0));
	assert(!fdt_add_mem_rsv(p, 0x5d000000, 0x400000));
}

int main(int argc, char **argv)
{
	const char *keys[] = {"bootargs", "linux,initrd-start", "linux,initrd-end"};
	int i, len, len2, n, m;
	const void *p, *q;
	uint64_t addr, size;

	make_source();
	if (argc == 2) {
		FILE *f = fopen(argv[1], "rb");
		assert(f && fread(board, 1, sizeof(board), f) > 0);
		fclose(f);
	} else {
		memcpy(board, original, sizeof(original));
		assert(!fdt_setprop_string(board, 0, "compatible", "xiaomi,spes"));
		assert(!fdt_del_node(board, fdt_path_offset(board, "/reserved-memory/ipa@56610000")));
		assert(!fdt_del_mem_rsv(board, 0));
	}
	assert(spes_board(board));
	assert(!spes_handoff(original, board, output, sizeof(output)));
	assert(!fdt_node_check_compatible(output, 0, "xiaomi,spes"));
	n = fdt_path_offset(original, "/chosen");
	m = fdt_path_offset(output, "/chosen");
	for (i = 0; i < 3; i++) {
		p = fdt_getprop(original, n, keys[i], &len);
		q = fdt_getprop(output, m, keys[i], &len2);
		assert(p && q && len == len2 && !memcmp(p, q, len));
	}
	p = fdt_getprop(original, fdt_path_offset(original, "/memory"), "reg", &len);
	q = fdt_getprop(output, fdt_path_offset(output, "/memory"), "reg", &len2);
	assert(p && q && len == 32 && len == len2 && !memcmp(p, q, len));
	assert(!fdt_get_mem_rsv(output, 0, &addr, &size));
	assert(addr == 0x5d000000 && size == 0x400000);
	m = fdt_path_offset(output, "/reserved-memory/firmware-reservation-1");
	assert(m >= 0 && fdt_getprop(output, m, "no-map", NULL));
	puts("PASS SM5602 handoff, two RAM banks, bootargs, initrd and firmware reservations");
	assert(spes_handoff(original, board, output, 512));
	assert(!fdt_delprop(original, n, "linux,initrd-start"));
	assert(spes_handoff(original, board, output, sizeof(output)));
	make_source();
	pair(original, "qcom,board-id", 0x30022, 0);
	assert(!spes_board(original));
	pair(original, "qcom,board-id", 0x20022, 0);
	assert(!spes_board(original));
	puts("PASS reject insufficient space, missing initrd, spesn and other spes board");
	return 0;
}
