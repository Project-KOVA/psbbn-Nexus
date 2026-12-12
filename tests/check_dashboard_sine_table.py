"""Run in Linux/WSL against the pinned read-only open-bn source and built ELF."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory

SOURCE_REV = '28088e111dfec94821314e0735d36f2d1bf4432b'
BASE_SHA = 'cdd6fac9588466c65b1f472d0d5d3ae0318be6b8da34a52ff591d8fcfeec7641'


def segments(elf):
    offset = struct.unpack_from('<I', elf, 28)[0]
    count = struct.unpack_from('<H', elf, 44)[0]
    return [struct.unpack_from('<8I', elf, offset + i * 32) for i in range(count)]


def check(baseline, candidate, source):
    old, elf = baseline.read_bytes(), candidate.read_bytes()
    assert hashlib.sha256(old).hexdigest() == BASE_SHA
    assert subprocess.check_output(['git', '-C', source, 'rev-parse', 'HEAD'], text=True).strip() == SOURCE_REV
    # Compile the exact committed source even if the neighboring checkout has edits.
    with TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for name in ('gmtrig.cpp', 'gmtrig.h'):
            (folder / name).write_bytes(subprocess.check_output(
                ['git', '-C', source, 'show', f'{SOURCE_REV}:src/gfx/{name}']))
        subprocess.run(['g++', '-O2', '-shared', '-fPIC', 'gmtrig.cpp', '-o', 'reference.so'], cwd=folder, check=True)
        reference = ctypes.CDLL(str(folder / 'reference.so'))
        reference._Z14gmInitSinTablev()
        sin, cos = reference._Z13gmGetTableSini, reference._Z13gmGetTableCosi
        for function in (sin, cos):
            function.restype = ctypes.c_float
            function.argtypes = [ctypes.c_int]
        old_segments, new_segments = segments(old), segments(elf)
        rx = new_segments[6]
        # Permit only the ELF metadata, the two base loads, the initializer
        # return and the RX extension to change in any mapped program byte.
        expected = bytearray(old)
        expected[:52+32*len(new_segments)] = elf[:52+32*len(new_segments)]
        for start, stop in ((0x387bf0, 0x387ca0), (0x387ca0, 0x387d58)):
            at = old.index(struct.pack('<II', 0x8f818130, 0x2421f360), start, stop)
            hi, lo = struct.unpack_from('<II', elf, at)
            assert hi >> 16 == 0x3c01 and lo >> 16 == 0x3421
            address = ((hi & 65535) << 16) | (lo & 65535)
            assert address == rx[2] + old_segments[6][4]
            expected[at:at+8] = elf[at:at+8]
        expected[0x387d58:0x387d60] = struct.pack('<II', 0x03e00008, 0)
        for prev, new in zip(old_segments, new_segments, strict=True):
            assert prev[0] == new[0] and prev[2:4] == new[2:4] and prev[6:] == new[6:]
            if prev[0] == 1:
                assert new[4:6] == (tuple(n + 65540 for n in prev[4:6]) if new == rx else prev[4:6])
                assert expected[prev[1]:prev[1]+prev[4]] == elf[new[1]:new[1]+prev[4]]
                assert new[1] % new[7] == new[2] % new[7]
        start = rx[1] + address - rx[2]
        table = elf[start:start+65540]
        assert b''.join(struct.pack('<f', sin(i)) for i in range(16385)) == table
        # Compare float bits, including negative zero, across quadrants and signs.
        def folded(angle):
            index = abs(angle) % 65536
            negative = angle < 0
            if index >= 32768:
                index -= 32768
                negative = not negative
            index = min(index, 32768-index)
            bits = struct.unpack_from('<I', table, index * 4)[0]
            return struct.pack('<I', bits ^ (int(negative) << 31))

        for i in range(-65536, 65536):
            assert struct.pack('<f', sin(i)) == folded(i)
            assert struct.pack('<f', cos(i)) == folded(i + 16384)
    return dict(referenceSource=SOURCE_REV, tableEntries=16385, anglePairs=131072,
                tableSha256=hashlib.sha256(table).hexdigest(), dashboardSha256=hashlib.sha256(elf).hexdigest(),
                mappedSegmentsChecked=True, hostReference=True, consoleTested=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('baseline', 'candidate', 'source'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    print(json.dumps(check(args.baseline, args.candidate, args.source), indent=2))
