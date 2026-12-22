# SPDX-License-Identifier: GPL-2.0-only
"""Read v3 headers without extracting or executing either image."""
import argparse
from pathlib import Path
from struct import unpack_from

# android_device_xiaomi_spes/BoardConfig.mk at 7faa95331c85 (see docs/testing.md).
PAGE = 4096
BOOT_LIMIT = 134217728
VENDOR_LIMIT = 100663296


def read_header(path):
    with path.open('rb') as image:
        header = image.read(PAGE)
    if len(header) != PAGE:
        raise ValueError(f'{path.name} has a truncated first page')
    return header


def check_size(path, parts, budget, exact):
    used = PAGE + sum((n + PAGE - 1) // PAGE * PAGE for n in parts)
    size = path.stat().st_size
    if size > budget:
        raise ValueError(f'{path.name} exceeds the reference partition size')
    if used > size:
        raise ValueError(f'{path.name} is shorter than its declared sections')
    if exact and used != size:
        raise ValueError(f'{path.name} has trailing data in a generated image')
    print(f'{path.name}  {size} / {budget} bytes, {size - used} trailing bytes')


def inspect_pair(boot, vendor, exact=False):
    # boot_img_hdr_v3 and vendor_boot_img_hdr_v3, little endian and packed.
    magic, kernel, ramdisk, header, version = unpack_from(
        '<8sII4xI16xI', read_header(boot))
    if (magic, header, version) != (b'ANDROID!', 1580, 3):
        raise ValueError('expected a v3 boot header')
    (magic, version, page, kernel_addr, ramdisk_addr, vendor_ramdisk,
     tags_addr, header, dtb, dtb_addr) = unpack_from(
        '<8s5I2048xI16xIIQ', read_header(vendor))
    if (magic, header, version, page) != (b'VNDRBOOT', 2112, 3, PAGE):
        raise ValueError('expected a v3 vendor_boot header with 4096-byte pages')
    if not kernel or not ramdisk or not dtb:
        raise ValueError('empty kernel, generic ramdisk or DTB')
    check_size(boot, [kernel, ramdisk], BOOT_LIMIT, exact)
    check_size(vendor, [vendor_ramdisk, dtb], VENDOR_LIMIT, exact)
    print(f'kernel={kernel} ramdisk={ramdisk} vendor_ramdisk={vendor_ramdisk} dtb={dtb}')
    for field, value, reference in [('kernel', kernel_addr, 0x8000),
                                    ('ramdisk', ramdisk_addr, 0x01000000),
                                    ('tags', tags_addr, 0x100)]:
        status = 'matches' if value == reference else 'differs from'
        print(f'{field} address {value:#010x} {status} reference {reference:#010x}')
    print(f'DTB address {dtb_addr:#010x}')
    print('PASS v3 section bounds and reference partition sizes')
    print('Load addresses, AVB and hardware boot remain unverified.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('boot', type=Path)
    parser.add_argument('vendor_boot', type=Path)
    parser.add_argument('--exact', action='store_true',
                        help='require unsigned CI images without trailing bytes')
    args = parser.parse_args()
    try:
        inspect_pair(args.boot, args.vendor_boot, args.exact)
    except (OSError, ValueError) as error:
        parser.error(str(error))
