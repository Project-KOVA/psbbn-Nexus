"""Precompute the quarter wave for the pinned startup dashboard."""
import math
import struct

from dashboard_startup_payload import CONTROL_SHA, sha

BASE_SHA = 'cdd6fac9588466c65b1f472d0d5d3ae0318be6b8da34a52ff591d8fcfeec7641'
# Packed little-endian floats from ReNavi open-bn 84db424, gmsintab.inc
# (Git blob e39c92b5241e376cff54b11fe01fe24da62959f0). See licenses/ReNavi-open-bn-MIT.txt.
TABLE_SHA = '112c97e5e43c289d22dad002ff677b946b383abe9f4be401ef798bbcee0628f2'
GETTERS = (0x787bf0, 0x787ca0)
INIT = 0x787d58
TEXT_BASE = 0x400000
PHDR = struct.Struct('<8I')
SHDR = struct.Struct('<10I')


def build(original, control):
    if sha(original) != BASE_SHA or sha(control) != CONTROL_SHA:
        raise ValueError('Expected the verified Startup v01 dashboard and English control')
    start = GETTERS[0] - TEXT_BASE
    end = INIT - TEXT_BASE + 268
    if original[start:end] != control[start:end]:
        raise ValueError('Sine/cosine accessors or initializer differ from the control')
    scale, divisor = struct.unpack_from('<dd', original, 0x55ec50)
    if (scale, divisor) != (1.5707963267948966, 16385.0):
        raise ValueError('Unexpected initializer constants')
    table = b''.join(struct.pack('<f', math.sin(i * scale / divisor)) for i in range(16385))
    if sha(table) != TABLE_SHA:
        raise ValueError('Host sine results differ from the pinned quarter wave')

    # Insert whole pages before the following RW segment. Virtual addresses,
    # program-header count, section indices and existing alignments stay valid.
    data = bytearray(original)
    phoff, shoff = struct.unpack_from('<II', data, 28)
    phsize, phnum, shsize, shnum = struct.unpack_from('<4H', data, 42)
    assert (phsize, phnum, shsize) == (PHDR.size, 11, SHDR.size)
    rx = phoff + 6 * phsize
    rw = phoff + 7 * phsize
    _, offset, address, _, filesz, memsz, flags, align = PHDR.unpack_from(data, rx)
    cut = PHDR.unpack_from(data, rw)[1]
    assert (offset, address, filesz, memsz, flags, align, cut) == (
        0x6b0000, 0xb00000, 0x18de0, 0x18de0, 5, 4096, 0x6c9000)
    table_offset = offset + filesz
    table_va = address + filesz
    growth = (table_offset + len(table) - cut + align - 1) // align * align
    assert not any(data[table_offset:cut]) and table_va + len(table) <= PHDR.unpack_from(data, rw)[2]
    data[cut:cut] = bytes(growth)
    data[table_offset:table_offset + len(table)] = table
    struct.pack_into('<II', data, rx + 16, filesz + len(table), memsz + len(table))
    for i in range(phnum):
        entry = phoff + i * phsize
        file_offset = PHDR.unpack_from(data, entry)[1]
        if file_offset >= cut:
            struct.pack_into('<I', data, entry + 4, file_offset + growth)
    struct.pack_into('<I', data, 32, shoff + growth)
    for i in range(shnum):
        entry = shoff + growth + i * shsize
        file_offset = SHDR.unpack_from(data, entry)[4]
        if file_offset >= cut:
            struct.pack_into('<I', data, entry + 16, file_offset + growth)

    # Only the table base changes. Folding, indexing, loads and sign handling
    # in both original accessors remain byte-identical.
    old_base = struct.pack('<II', 0x8f818130, 0x2421f360)
    new_base = struct.pack('<II', 0x3c010000 | (table_va >> 16), 0x34210000 | (table_va & 0xffff))
    for fn, following in zip(GETTERS, (GETTERS[1], INIT)):
        at = data.index(old_base, fn - TEXT_BASE, following - TEXT_BASE)
        assert data.count(old_base, fn - TEXT_BASE, following - TEXT_BASE) == 1
        data[at:at + 8] = new_base
    # The original SceneInit call may still enter this symbol.
    struct.pack_into('<II', data, INIT - TEXT_BASE, 0x03e00008, 0)
    return bytes(data), dict(tableEntries=len(table)//4, tableBytes=len(table), tableSha256=sha(table),
                             tableFileOffset=table_offset, tableAddress=table_va, fileGrowth=growth,
                             baselineDashboardSha256=BASE_SHA, dashboardSha256=sha(data))
