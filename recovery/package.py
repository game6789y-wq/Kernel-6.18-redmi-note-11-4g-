#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build unambiguous recovery packages. The payload starts at byte 38."""
import hashlib
import sys
import zipfile
from pathlib import Path

MODES = {'CHECK': 'Check', 'INSTALL': 'Install-Inactive', 'RESTORE': 'Restore-Inactive'}
BINARY = 'META-INF/com/google/android/update-binary'
EDIFY = 'META-INF/com/google/android/updater-script'


def checksum(path):
    return hashlib.sha256(Path(path).read_bytes()).digest()


def package(mode, output):
    name = 'spes-spesn-6.18-alpha.4-OrangeFox-' + MODES[mode] + '.zip'
    out = Path(output, name)
    out.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(out, 'w') as z:
        def add(path, data, attrs=0o100644, method=zipfile.ZIP_DEFLATED):
            item = zipfile.ZipInfo(path)
            item.external_attr = attrs << 16
            item.compress_type = method
            z.writestr(item, data)
        add('Image.gz', Path('Image.gz').read_bytes(), method=zipfile.ZIP_STORED)
        add(BINARY, Path('arm-' + mode).read_bytes(), 0o100755)
        add(EDIFY, b'# Native API 3 installer. No Edify commands.\n')
        add('MODE.txt', (MODES[mode] + '\n').encode())
        add('README.md', Path('OrangeFox.md').read_bytes())
        for file in ('GPL-2', 'LGPL-2.1', 'Apache-2.0'):
            add('licenses/' + file, Path('/usr/share/common-licenses', file).read_bytes())
        add('licenses/OpenSSL', Path('/usr/share/doc/libssl-dev/copyright').read_bytes())
        add('SHA256SUMS', b''.join(f'{hashlib.sha256(z.read(p)).hexdigest()}  {p}\n'.encode()
                                   for p in z.namelist()))
    with zipfile.ZipFile(out) as z:
        assert not z.testzip()
        assert z.infolist()[0].header_offset == 0 and z.infolist()[0].compress_type == 0
        assert z.read('Image.gz') == Path('Image.gz').read_bytes()
        assert z.read(BINARY) == Path('arm-' + mode).read_bytes()
        assert z.getinfo(BINARY).external_attr >> 16 == 0o100755
        assert not any(p.endswith('.img') for p in z.namelist())
    print('PASS ZIP integrity and recovery entry point', name)


if __name__ == '__main__':
    if sys.argv[1] == 'header':
        with open('payload.h', 'w') as f:
            f.write(f'#define IMAGE_SIZE {Path("Image.gz").stat().st_size}u\n')
            for path, define in [('Image.gz', 'IMAGE_SHA'),
                                 ('sm6225-xiaomi-spes-max77729.dtb', 'MAX_SHA'),
                                 ('sm6225-xiaomi-spes-sm5602.dtb', 'SM_SHA'),
                                 ('sm6225-xiaomi-spesn.dtb', 'NFC_SHA')]:
                values = ','.join(map(str, checksum(path)))
                f.write('#define ' + define + ' {{' + values + '}}\n')
    else:
        for mode in MODES:
            package(mode, sys.argv[1])
