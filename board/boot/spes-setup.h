// SPDX-License-Identifier: GPL-2.0-only
#include "spes-fdt.h"

extern const unsigned char __dtb_spes_board_begin[];
extern const unsigned char __dtb_spes_max_begin[];
extern const unsigned char __dtb_spes_nfc_begin[];
/* Keep it for the lifetime of the unflattened nodes and their properties. */
static unsigned char spes_dt[SPES_FDT_MAX] __aligned(8) __ro_after_init;

static bool __init spes_scan(void *firmware, phys_addr_t phys)
{
	const void *board;
	int chosen, variant;

	/* QEMU and other unrelated machines use the normal arm64 scan. */
	if (!firmware || fdt_check_header(firmware) ||
	    (!spes_native(firmware) &&
	     fdt_node_check_compatible(firmware, 0, "qcom,khaje")))
		return early_init_dt_scan(firmware, phys);

	variant = spes_board(firmware);
	switch (variant) {
	case SPES_MAX77729: board = __dtb_spes_max_begin; break;
	case SPES_SM5602: board = __dtb_spes_board_begin; break;
	case SPESN_SM5602: board = __dtb_spes_nfc_begin; break;
	default:
		pr_crit("spes: unrecognized or conflicting board identity\n");
		return false;
	}
	if (spes_native(firmware))
		return early_init_dt_scan(firmware, phys);

	if (spes_handoff(firmware, board, spes_dt, sizeof(spes_dt))) {
		pr_crit("spes: unsupported firmware memory or initrd layout for %#x\n", variant);
		return false;
	}
	/* The kernel will consume the copied seed. Don't leave a second one. */
	chosen = fdt_path_offset(firmware, "/chosen");
	fdt_nop_property(firmware, chosen, "rng-seed");
	pr_info("spes: using built-in tree for board %#x with firmware memory and initrd\n",
		variant);
	return early_init_dt_scan(spes_dt, __pa_symbol(spes_dt));
}
