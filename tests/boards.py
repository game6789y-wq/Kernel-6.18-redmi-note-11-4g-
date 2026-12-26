#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Run the shared board selector against compiled trees and simulated firmware."""
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'recovery'))
from fixture import VARIANTS, fdt

with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    src = root / 'live.dtb'
    boards = sys.argv[1:]
    if not boards:
        # Fast host smoke test. The kernel CI always supplies all three built DTBs.
        for variant in VARIANTS:
            dst = root / f'{variant:x}.dtb'
            dst.write_bytes(fdt(variant, mainline=True))
            boards.append(dst)
    targets = dict(zip(VARIANTS, boards, strict=True))

    def check(blob, expected, dest):
        src.write_bytes(blob)
        subprocess.run(['./test-handoff', src, targets[dest], hex(expected), hex(dest)],
                       check=True)

    for variant in VARIANTS:
        check(fdt(variant), variant, variant)
        for other in VARIANTS:
            check(fdt(variant, root_id=0, dual=True), variant, other)
        check(fdt(variant, root_id=0, wrong_bus=True), 0, variant)
    for invalid in (fdt(root_id=0x50022), fdt(root_id=0x30022), fdt(0x20022, root_id=0x40022),
                    fdt(soc=586), fdt(conflict=True), fdt(touch=False), fdt(nfc=True),
                    fdt(0x30022, root_id=0, nfc=False), fdt(0x20022, nfc=True)):
        check(invalid, 0, 0x40022)
    print('PASS three board variants, all cross-board refusals and ambiguous hardware')
