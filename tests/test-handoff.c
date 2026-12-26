// SPDX-License-Identifier: GPL-2.0-only
/* Test the actual selection and handoff code with all three compiled DTBs. */
#include <assert.h>
#include <stdlib.h>
#include "spes-fdt.h"

#define BUFFER(name) static unsigned char name[SPES_FDT_MAX] __attribute__((aligned(8)))
BUFFER(original);
BUFFER(board);
BUFFER(output);

static void read_file(unsigned char *buf, const char *path)
{
	FILE *f = fopen(path, "rb");
	size_t n;
	assert(f);
	n = fread(buf, 1, SPES_FDT_MAX, f);
	assert(n >= 40 && !ferror(f) && fgetc(f) == EOF);
	assert(n == fdt_totalsize(buf) && !fdt_check_header(buf));
	fclose(f);
}

static void same(const char *node, const char *key, int size)
{
	int n, m;
	const void *p = fdt_getprop(original, fdt_path_offset(original, node), key, &n);
	const void *q = fdt_getprop(output, fdt_path_offset(output, node), key, &m);

	assert(p && q && n == m && n > 0 && (!size || n == size) && !memcmp(p, q, n));
}

int main(int argc, char **argv)
{
	int m, variant, target, result;
	uint64_t addr, size;

	assert(argc == 5);
	read_file(original, argv[1]);
	read_file(board, argv[2]);
	variant = strtol(argv[3], NULL, 0);
	target = strtol(argv[4], NULL, 0);
	assert(target && spes_board(board) == target && spes_native(board));
	assert(spes_board(original) == variant);
	result = spes_handoff(original, board, output, sizeof(output));
	if (!variant || variant != target) {
		assert(result);
		printf("PASS refused board %#x -> %#x\n", variant, target);
		return 0;
	}
	assert(!result && spes_board(output) == target);
	same("/chosen", "bootargs", 0);
	same("/chosen", "linux,initrd-start", 8);
	same("/chosen", "linux,initrd-end", 8);
	same("/memory", "reg", 32);
	assert(!fdt_get_mem_rsv(output, 0, &addr, &size));
	assert(addr == 0x5d000000 && size == 0x400000);
	m = fdt_path_offset(output, "/reserved-memory/firmware-reservation-1");
	assert(m >= 0 && fdt_getprop(output, m, "no-map", NULL));
	assert(spes_handoff(original, board, output, 512));
	m = fdt_path_offset(original, "/chosen");
	assert(!fdt_delprop(original, m, "linux,initrd-start"));
	assert(spes_handoff(original, board, output, sizeof(output)));
	printf("PASS board %#x handoff, two RAM banks, bootargs, initrd and firmware reservations\n",
	       target);
	return 0;
}
