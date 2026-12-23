# SPDX-License-Identifier: GPL-2.0-only
"""Minimal firmware-shaped FDT. Test data only, no device files."""
from struct import pack

def fdt(variant=0x40022, mainline=False):
    strings = bytearray()
    tree = bytearray()

    def cells(*values):
        return pack('>' + 'I' * len(values), *values)

    def padded(b):
        return b + bytes(-len(b) % 4)

    def prop(name, data):
        tree.extend(cells(3, len(data), len(strings)) + padded(data))
        strings.extend(name.encode() + b'\0')

    def begin(name):
        tree.extend(cells(1) + padded(name.encode() + b'\0'))

    def end():
        tree.extend(cells(2))

    def bus():
        prop('#address-cells', cells(2))
        prop('#size-cells', cells(2))

    begin('')
    bus()
    prop('compatible', b'xiaomi,spes\0qcom,sm6225\0' if mainline else b'qcom,khaje-idp\0qcom,khaje\0')
    prop('qcom,board-id', cells(variant, 0))
    prop('qcom,msm-id', cells(518, 0x10000))
    begin('gauge')
    prop('compatible', b'sm,sm5602\0')
    end()
    begin('memory')
    prop('device_type', b'memory\0')
    prop('reg', cells(0, 0x40000000, 0, 0xc0000000))
    end()
    begin('chosen')
    prop('linux,initrd-start', cells(0, 0x41000000))
    prop('linux,initrd-end', cells(0, 0x41800000))
    prop('bootargs', b'androidboot.hardware=qcom\0')
    end()
    begin('reserved-memory')
    bus()
    prop('ranges', b'')
    end()
    end()
    tree.extend(cells(9))
    n = 56 + len(tree) + len(strings)
    return cells(0xd00dfeed, n, 56, 56+len(tree), 40, 17, 16, 0, len(strings), len(tree)) + bytes(16) + tree + strings
