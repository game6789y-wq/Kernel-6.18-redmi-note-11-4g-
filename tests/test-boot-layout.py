# SPDX-License-Identifier: GPL-2.0-only
"""Synthetic v3 headers only. These fixtures contain no real phone data."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from struct import pack_into
from tempfile import TemporaryDirectory
import unittest

from boot_layout import inspect_pair


class BootLayoutTest(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.boot = Path(tmp.name) / 'boot.img'
        self.vendor = Path(tmp.name) / 'vendor_boot.img'
        boot = bytearray(4 * 4096)
        boot[:8] = b'ANDROID!'
        pack_into('<II', boot, 8, 4097, 1)
        pack_into('<I', boot, 20, 1580)
        pack_into('<I', boot, 40, 3)
        self.boot.write_bytes(boot)
        vendor = bytearray(3 * 4096)
        vendor[:8] = b'VNDRBOOT'
        pack_into('<IIIII', vendor, 8, 3, 4096, 0x8000, 0x2000000, 31)
        pack_into('<I', vendor, 2076, 0x100)
        pack_into('<IIQ', vendor, 2096, 2112, 100, 0x1f00000)
        self.vendor.write_bytes(vendor)

    def report(self, exact=True):
        with redirect_stdout(StringIO()) as out:
            inspect_pair(self.boot, self.vendor, exact)
        return out.getvalue()

    def test_addresses_and_page_rounding(self):
        report = self.report()
        self.assertIn('ramdisk address 0x02000000 differs', report)
        self.assertIn('tags address 0x00000100 matches', report)
        self.assertIn('DTB address 0x01f00000', report)

    def test_empty_vendor_ramdisk(self):
        data = bytearray(self.vendor.read_bytes()[:8192])
        pack_into('<I', data, 24, 0)
        self.vendor.write_bytes(data)
        self.assertIn('vendor_ramdisk=0', self.report())

    def test_truncated_section(self):
        self.boot.write_bytes(self.boot.read_bytes()[:-1])
        with self.assertRaisesRegex(ValueError, 'shorter'):
            self.report()

    def test_wrong_header_version(self):
        data = bytearray(self.vendor.read_bytes())
        pack_into('<I', data, 8, 4)
        self.vendor.write_bytes(data)
        with self.assertRaisesRegex(ValueError, 'v3 vendor_boot'):
            self.report()

    def test_partition_limit(self):
        with self.vendor.open('r+b') as image:
            image.truncate(100663297)
        with self.assertRaisesRegex(ValueError, 'exceeds'):
            self.report(exact=False)

    def test_trailing_bytes_allowed_only_for_inspection(self):
        with self.boot.open('ab') as image:
            image.write(b'footer')
        self.assertIn('6 trailing bytes', self.report(exact=False))
        with self.assertRaisesRegex(ValueError, 'trailing data'):
            self.report()


if __name__ == '__main__':
    unittest.main()
