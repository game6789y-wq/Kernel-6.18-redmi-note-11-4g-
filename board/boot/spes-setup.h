// SPDX-License-Identifier: GPL-2.0-only
#include "spes-fdt.h"

extern const unsigned char __dtb_spes_board_begin[];
/* Keep it for the lifetime of the unflattened nodes and their properties. */
static unsigned char spes_dt[SPES_FDT_MAX] __aligned(8) __ro_after_init;

static bool __init spes_scan(void *firmware, phys_addr_t phys)
{
	int chosen;

	if (!firmware || !spes_board(firmware) ||
	    !fdt_node_check_compatible(firmware, 0, "xiaomi,spes"))
		return early_init_dt_scan(firmware, phys);

	if (spes_handoff(firmware, __dtb_spes_board_begin,
			 spes_dt, sizeof(spes_dt))) {
		pr_crit("spes: unsupported SM5602 firmware memory or initrd layout\n");
		return false;
	}
	/* The kernel will consume the copied seed. Don't leave a second one. */
	chosen = fdt_path_offset(firmware, "/chosen");
	fdt_nop_property(firmware, chosen, "rng-seed");
	pr_info("spes: using built-in SM5602 device tree with firmware memory and initrd\n");
	return early_init_dt_scan(spes_dt, __pa_symbol(spes_dt));
}
