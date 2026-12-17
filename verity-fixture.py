# SPDX-License-Identifier: GPL-2.0-only
"""Append test data and a headerless dm-verity v1 tree to the CI ext4 disk."""
from hashlib import sha256
import sys

BLOCK = 4096
EXT4 = 64 * 1024 * 1024


def build(disk):
    if disk.seek(0, 2) != EXT4:
        raise ValueError("expected a fresh 64 MiB ext4 fixture")
    # Keep the deliberately bad block outside the filesystem.
    disk.write(bytes(BLOCK))
    count = disk.tell() // BLOCK
    disk.seek(0)
    digests = b''.join(sha256(disk.read(BLOCK)).digest() for _ in range(count))
    levels = []
    while len(digests) > 32:
        level = digests + bytes(-len(digests) % BLOCK)
        levels.append(level)
        digests = b''.join(sha256(level[i:i + BLOCK]).digest()
                           for i in range(0, len(level), BLOCK))
    for level in reversed(levels):
        disk.write(level)
    size = disk.tell()
    disk.seek(EXT4)
    disk.write(b'X')
    print(f'#define SYSTEM_BYTES {size}UL')
    print(f'#define BAD_OFFSET {EXT4}UL')
    print(f'#define VERITY_SECTORS {count * (BLOCK // 512)}UL')
    print(f'#define VERITY_ARGS " {BLOCK} {BLOCK} {count} {count} sha256 {digests.hex()} -"')


if __name__ == '__main__':
    with open(sys.argv[1], 'r+b') as image:
        build(image)
