# SPDX-License-Identifier: GPL-2.0-only
"""Pack an ext4 fixture and its dm-verity v1 tree into two synthetic extents."""
from hashlib import sha256
import sys

BLOCK = 4096
SECTOR = 512
MIB = 1024 * 1024
EXT4 = 64 * MIB
SPLIT = EXT4 // 2
FIRST = MIB
SECOND = FIRST + SPLIT + MIB


def build(disk, output):
    if disk.seek(0, 2) != EXT4:
        raise ValueError("expected a fresh 64 MiB ext4 fixture")
    disk.seek(0)
    output.seek(FIRST)
    digests = bytearray()
    for offset in range(0, EXT4, BLOCK):
        if offset == SPLIT:
            # A contiguous read at the split must see the wrong data.
            output.write(b'\xa5' * (SECOND - output.tell()))
        data = disk.read(BLOCK)
        if len(data) != BLOCK:
            raise ValueError("short read from ext4 fixture")
        output.write(data)
        digests.extend(sha256(data).digest())

    # Hash a zero block beyond ext4, but store a different first byte.
    digests.extend(sha256(bytes(BLOCK)).digest())
    output.write(b'X' + bytes(BLOCK - 1))
    count = EXT4 // BLOCK + 1
    levels = []
    while len(digests) > 32:
        level = digests + bytes(-len(digests) % BLOCK)
        levels.append(level)
        digests = b''.join(sha256(level[i:i + BLOCK]).digest()
                           for i in range(0, len(level), BLOCK))
    for level in reversed(levels):
        output.write(level)
    size = output.tell()
    print(f'#define SUPER_BYTES {size}UL')
    print(f'#define FIRST_START "{FIRST // SECTOR}"')
    print(f'#define SECOND_START "{SECOND // SECTOR}"')
    print(f'#define FIRST_LENGTH {SPLIT // SECTOR}UL')
    print(f'#define SECOND_LENGTH {(size - SECOND) // SECTOR}UL')
    print(f'#define SPLIT_OFFSET {SPLIT}UL')
    print(f'#define BAD_OFFSET {EXT4}UL')
    print(f'#define VERITY_SECTORS {count * (BLOCK // SECTOR)}UL')
    print(f'#define VERITY_ARGS " {BLOCK} {BLOCK} {count} {count} sha256 {digests.hex()} -"')


if __name__ == '__main__':
    with open(sys.argv[1], 'rb') as image, open(sys.argv[2], 'xb') as output:
        build(image, output)
