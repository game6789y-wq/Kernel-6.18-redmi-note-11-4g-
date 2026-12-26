#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the same v3 parser, preflight, writes, readback and rollback on files."""
import gzip
import hashlib
import os
from pathlib import Path
import shutil
from struct import pack_into, unpack_from, pack
import subprocess
import sys
import tempfile
import zipfile
from fixture import VARIANTS, fdt
from package import BINARY, MODES

M = 1024 * 1024
board = fdt(root_id=0, dual=True)
here = Path.cwd()
zipdir = Path(sys.argv[1]).resolve()
image = (here / 'Image.gz').read_bytes()
prefix_bin = 'sim-'
archives = {m: next(zipdir.glob('*OrangeFox-' + name + '.zip')) for m, name in MODES.items()}
ram = gzip.compress(b'070701' + b'unchanged ramdisk bytes' * 32768, mtime=0)

def page(n):
    return (n + 4095) & ~4095

def put(file, data, pos=0):
    with open(file, 'r+b') as f:
        f.seek(pos)
        f.write(data)

def digest(file):
    with open(file, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').digest()

def prepare(current, variant=0x40022):
    global slot, other, dest, active, original, back, board
    board = fdt(variant, root_id=0, dual=True)
    slot = current
    other = 'b' if slot == 'a' else 'a'
    dest = Path('blocks/boot_' + other)
    active = Path('blocks/boot_' + slot)
    back = Path('data/spes-alpha4-boot_' + other)
    for name in ('blocks', 'data', 'info'):
        Path(name).mkdir()
    state = {'getprop-ro.product.device': 'spes', 'getprop-ro.boot.slot_suffix': '_' + slot,
             'getprop-ro.boot.verifiedbootstate': 'orange', 'getprop-ro.boot.flash.locked': '0',
             'bootctl-get-current-slot': str(int(slot == 'b')),
             'bootctl-get-active-boot-slot': str(int(slot == 'b')), 'bootctl-get-number-slots': '2',
             'bootctl-is-slot-marked-successful' + str(int(slot == 'b')): '1',
             'bootctl-get-snapshot-merge-status': 'none', 'capacity': '88'}
    if variant == 0x30022:
        state['getprop-ro.product.device'] = 'spesn'
    for k, v in state.items():
        Path('info', k).write_text(v+'\n')
    Path('live.dtb').write_bytes(board)
    for side in 'ab':
        kernel = gzip.compress(os.urandom(M + 31211), mtime=0)
        hdr = bytearray(4096)
        pack_into('<8sIIII16xI', hdr, 0, b'ANDROID!', len(kernel), len(ram), 43, 1580, 3)
        hdr[44:56] = b'console=tty0'
        with open('blocks/boot_' + side, 'wb') as f:
            f.write(hdr)
            f.write(kernel)
            f.seek(4096 + page(len(kernel)))
            f.write(ram)
            f.truncate(128*M)
        with open('blocks/vendor_boot_' + side, 'wb') as f:
            f.write(pack('<8s5I2048xI16xIIQ', b'VNDRBOOT', 3, 4096, 0x8000, 0x1000000,
                         len(ram), 0x100, 2112, len(board), 0x1f00000))
            f.seek(4096)
            f.write(ram)
            f.seek(4096+page(len(ram)))
            f.write(board)
            f.truncate(96*M)
        with open('blocks/dtbo_' + side, 'wb') as f:
            f.write(pack('>8I', 0xd7b7ab1e, 64+len(board), 32, 32, 1, 32, 4096, 0))
            f.write(pack('>II24x', len(board), 64))
            f.write(board)
            f.truncate(24*M)
    original = {p:digest(p) for p in Path('blocks').iterdir()}

def run(mode, expect, failure=False, archive=None):
    exe = str(here / (prefix_bin+mode))
    p = subprocess.run([exe, '3', '1', str(archive or archives[mode])],
                       capture_output=True, text=True, timeout=120)
    if p.returncode != int(failure) or expect not in p.stdout:
        raise RuntimeError((mode, expect, p.returncode, p.stdout, p.stderr))
    print('PASS', mode, expect)
    return p.stdout

def rejected(path, offset, data, message):
    with open(path, 'rb') as f:
        f.seek(offset)
        old = f.read(len(data))
    put(path, data, offset)
    before = digest(dest)
    run('INSTALL', message, True)
    assert not back.exists() and before == digest(dest)
    put(path, old, offset)

def unchanged():
    assert original == {p:digest(p) for p in Path('blocks').iterdir()}

def check_staged():
    with open(dest, 'rb') as f:
        header = f.read(4096)
        assert unpack_from('<II', header, 8) == (len(image), len(ram))
        assert f.read(len(image)) == image
        f.seek(4096+page(len(image)))
        assert f.read(len(ram)) == ram
    with open(back / 'boot.img', 'rb') as f:
        orig = f.read(4096)
    assert orig[:8]+orig[12:] == header[:8]+header[12:]
    assert digest(back / 'boot.img') == original[dest]
    for p, h in original.items():
        if p != dest:
            assert h == digest(p)
    if shutil.which('unpack_bootimg'):
        subprocess.run(['unpack_bootimg', '--boot_img', str(dest), '--out', 'unpack'],
                       stdout=subprocess.DEVNULL, check=True)
        assert Path('unpack/kernel').read_bytes() == image
        assert Path('unpack/ramdisk').read_bytes() == ram
    print('PASS kernel, unchanged ramdisk/header, verified backup and all non-target partitions')

def exercise(current, variant):
    print(f'Exercise {variant:#x}, slot {current}')
    prepare(current, variant)
    assert f'({variant:#x})' in run('CHECK', 'CHECK PASSED')
    live = Path('live.dtb')
    product = Path('info/getprop-ro.product.device')
    if variant == 0x30022:
        product.write_text('spes\n')
        run('CHECK', 'spesn SM5602 NFC')
        product.write_text('spesn\n')
    assert not list(Path('data').iterdir())
    unchanged()
    if current == 'a' and variant == 0x40022:
        for wrong in [fdt(0x50022), fdt(conflict=True), fdt(root_id=0x20022),
                      fdt(0x30022, nfc=False), fdt(0x20022, nfc=True)]:
            live.write_bytes(wrong)
            run('INSTALL', 'conflicting Redmi', True)
            assert not back.exists()
        live.write_bytes(board)
        product.write_text('spesn\n')
        run('INSTALL', 'conflicts with non-NFC', True)
        product.write_text('spes\n')
        rejected('info/getprop-ro.product.device', 0, b'bad!', 'Only Redmi')
        rejected('info/getprop-ro.boot.flash.locked', 0, b'1', 'unlocked')
        rejected('info/getprop-ro.boot.slot_suffix', 0, b'_c', 'suffix missing')
        rejected('info/bootctl-get-current-slot', 0, b'1', 'ambiguous')
        rejected('info/bootctl-get-active-boot-slot', 0, b'1', 'Next-boot')
        rejected('info/bootctl-get-snapshot-merge-status', 0, b'busy', 'OTA')
        rejected('info/capacity', 0, b'14', '50%')
        rejected(dest, 40, b'\x04', 'v3 gzip')
        rejected(dest, 8, b'\xff'*4, 'v3 gzip')
        rejected(dest, 128*M-64, b'AVBf', 'AVB footer')
        rejected(dest, 128*M-8, b'X', 'extra data')
        rejected('blocks/vendor_boot_a', 8, b'\x04', 'vendor_boot header')
        rejected('blocks/vendor_boot_b', 120, b'X', 'images differ')
        rejected('blocks/dtbo_b', 150, b'X', 'images differ')
        shutil.copyfile(archives['INSTALL'], 'bad.zip')
        put('bad.zip', b'\0'*256, 38)
        run('INSTALL', 'payload SHA-256', True, 'bad.zip')
        unchanged()
        run('RESTORE', 'Backup directory missing', True)
        for marker in ('short-write', 'bad-readback'):
            Path(marker).touch()
            run('INSTALL', 'Previous contents restored and verified', True)
            unchanged()
            Path(marker).unlink()
            shutil.rmtree(back)
    run('INSTALL', 'Staged only')
    check_staged()
    run('INSTALL', 'Existing or inaccessible backup', True)
    if variant != 0x30022:
        foreign = 0x40022 if variant == 0x20022 else 0x20022
        live.write_bytes(fdt(foreign))
        run('RESTORE', 'different board', True)
        live.write_bytes(board)
    put(back/'state.bin', b'\0'*32)
    run('RESTORE', 'images have changed', True)
    put(back/'state.bin', original[active])
    put(dest, b'X', 110*M)
    run('RESTORE', 'no longer matches', True)
    put(dest, b'\0', 110*M)
    run('RESTORE', 'Restored the original inactive boot')
    unchanged()
    print('PASS byte-exact restore, running slot', current)

def make_vm_disk():
    disk = here / 'recovery-disk.img'
    folder = here / 'ram'
    folder.mkdir(exist_ok=True)
    (folder / 'sys/firmware').mkdir(parents=True, exist_ok=True)
    for index, variant in enumerate(VARIANTS):
        (folder / f'board-{index}').write_bytes(fdt(variant, root_id=0, dual=True))
    (folder / 'sys/class/power_supply/battery').mkdir(parents=True, exist_ok=True)
    (folder / 'sys/class/power_supply/battery/capacity').write_text('88\n')
    for mode, path in archives.items():
        shutil.copyfile(path, folder / (mode + '.zip'))
        with zipfile.ZipFile(path) as z:
            exe = folder / mode
            exe.write_bytes(z.read(BINARY))
            exe.chmod(0o755)
    with tempfile.TemporaryDirectory() as tmp:
        try:
            os.chdir(tmp)
            prepare('a')
            parts = [(name + '_' + side, size) for name, size in
                     [('boot', 128), ('vendor_boot', 96), ('dtbo', 24)] for side in 'ab']
            parts.append(('data', 256))
            with open('blocks/data', 'wb') as f:
                f.truncate(256*M)
            subprocess.run(['mkfs.ext4', '-q', '-F', 'blocks/data'], check=True)
            start = 1
            plan = 'label: gpt\n'
            with open(disk, 'wb') as out:
                for name, n in parts:
                    plan += f'start={start*2048},size={n*2048},type=linux,name={name}\n'
                    out.seek(start*M)
                    with open('blocks/' + name, 'rb') as src:
                        shutil.copyfileobj(src, out)
                    start += n
                out.truncate((start + 1)*M)
            subprocess.run(['sfdisk', '--wipe', 'never', '--wipe-partitions', 'never', str(disk)],
                           input=plan, text=True, check=True)
        finally:
            os.chdir(here)

if '--vm' in sys.argv:
    make_vm_disk()
    sys.exit(0)

for variant in VARIANTS:
    for current in ('a', 'b'):
        with tempfile.TemporaryDirectory() as d:
            try:
                os.chdir(d)
                exercise(current, variant)
            finally:
                os.chdir(here)
