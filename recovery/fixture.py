# SPDX-License-Identifier: GPL-2.0-only
"""Generate synthetic Khaje firmware for the three Redmi Note 11 4G boards."""
from struct import pack

VARIANTS = (0x20022, 0x40022, 0x30022)


def fdt(variant=0x40022, mainline=False, *, root_id=None, dual=False,
        nfc=None, conflict=False, soc=518, touch=True, wrong_bus=False):
    strings = bytearray()
    tree = bytearray()
    maxim = variant == 0x20022
    contactless = variant == 0x30022
    if nfc is None:
        nfc = contactless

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

    def chip(name, compat, reg):
        begin(name)
        prop('compatible', compat.encode()+b'\0')
        prop('reg', cells(reg))
        end()

    begin('')
    bus()
    if mainline:
        prop('compatible', (b'xiaomi,spesn\0' if contactless else b'') +
             b'xiaomi,spes\0qcom,sm6225\0')
    else:
        prop('compatible', b'qcom,khaje\0')
    prop('qcom,board-id', cells(variant if root_id is None else root_id, 0))
    prop('qcom,msm-id', cells(soc, 0x10000) + (cells(586, 0x10000) if dual else b''))
    begin('soc')
    begin('i2c@4a84000')
    if maxim or conflict:
        chip('max77729@66', 'maxim,max77729', 0x66)
    if not maxim:
        chip('sm5602@71', 'sm,sm5602', 0x71)
        chip('bq2589x@6a', 'ti,bq2589x-1', 0x6a)
        chip('rt1711h@4e', 'richtek,rt1711h', 0x4e)
    pump = 0x65 if maxim else 0x66
    if not wrong_bus:
        chip(f'sc8551-charger@{pump:x}', 'sc,sc8551-standalone', pump)
    end()
    begin('i2c@4a88000')
    if wrong_bus:
        chip(f'sc8551-charger@{pump:x}', 'sc,sc8551-standalone', pump)
    if touch:
        chip('touchscreen', 'focaltech,fts', 0x38)
    end()
    begin('i2c@4a90000')
    if nfc:
        chip('st_st21nfc@8', 'st,st21nfc', 8)
    end()
    begin('qcom,qup_uart@4a90000')
    prop('status', b'disabled\0' if contactless else b'ok\0')
    end()
    begin('ufshc@4804000')
    prop('status', b'ok\0')
    end()
    end()
    begin('memory')
    prop('device_type', b'memory\0')
    prop('reg', cells(0, 0x40000000, 0, 0xc0000000, 1, 0, 0, 0x40000000))
    end()
    begin('chosen')
    prop('linux,initrd-start', cells(0, 0x41000000))
    prop('linux,initrd-end', cells(0, 0x41800000))
    prop('bootargs', b'androidboot.hardware=qcom\0')
    end()
    begin('reserved-memory')
    bus()
    prop('ranges', b'')
    if not mainline:
        begin('firmware@56610000')
        prop('reg', cells(0, 0x56610000, 0, 0x5000))
        prop('no-map', b'')
        end()
    end()
    end()
    tree.extend(cells(9))
    reservations = (bytes(16) if mainline else
                    cells(0, 0x5d000000, 0, 0x400000) + bytes(16))
    start = 40+len(reservations)
    n = start + len(tree) + len(strings)
    return cells(0xd00dfeed, n, start, start+len(tree), 40, 17, 16, 0,
                 len(strings), len(tree)) + reservations + tree + strings
