"""Synthetic PSBBN jacket fixture on the already checked exFAT fixture layout."""
import struct
import zlib

from fixture_v04 import boot_checksums, checksum, seed_volume

JACKET = 'SLUS_207.18.png'


def sample_jacket(color=(30, 119, 235)):
    def chunk(kind, payload):
        return struct.pack('>I', len(payload)) + kind + payload + struct.pack('>I', zlib.crc32(kind + payload))

    side = 256
    blue = bytes(color)
    shade = bytes(value // 4 for value in color)
    white = bytes((224, 240, 255))
    rows = []
    for y in range(side):
        row = blue * side
        if y < 16 or y >= side - 16:
            row = white * side
        elif 92 <= y < 164:
            row = shade * 48 + white * 160 + shade * 48
        rows.append(b'\0' + row)
    header = struct.pack('>IIBBBBB', side, side, 8, 2, 0, 0, 0)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
            chunk(b'IDAT', zlib.compress(b''.join(rows))) + chunk(b'IEND', b''))


def directory_set(name, cluster, length, directory=False):
    assert len(name) <= 15
    plain = name.encode('utf-16le')
    entry = bytearray(96)
    entry[0:2] = b'\x85\x02'
    struct.pack_into('<H', entry, 4, 16 if directory else 32)
    entry[32:36] = bytes((0xc0, 3, 0, len(name)))
    struct.pack_into('<H', entry, 36, checksum(name.upper().encode('utf-16le'), 16))
    struct.pack_into('<Q', entry, 40, length)
    struct.pack_into('<IQ', entry, 52, cluster, length)
    entry[64] = 0xc1
    entry[66:66+len(plain)] = plain
    struct.pack_into('<H', entry, 2, checksum(entry, 16, (2, 3)))
    return entry


def jacket_volume(offset, jacket, filename=JACKET, second=None):
    volume = seed_volume()
    heap = struct.unpack_from('<I', volume, 88)[0] * 512
    assert volume[109] == 3

    def pos(cluster):
        return heap + (cluster - 2) * 4096

    for at in (0, 12*512):
        struct.pack_into('<Q', volume, at+64, offset//512)
    boot_checksums(volume)
    if jacket is None:
        return volume
    root_end = heap+160
    assert not any(volume[root_end:root_end+96])
    volume[root_end:root_end+96] = directory_set('art', 200, 4096, True)
    volume[pos(200):pos(200)+96] = directory_set('psbbn', 201, 4096, True)
    for index, (name, data) in enumerate([(filename, jacket), *([second] if second else [])]):
        assert 0 < len(data) < 4096
        at = pos(201) + 96*index
        cluster = 202+index
        volume[at:at+96] = directory_set(name, cluster, len(data))
        volume[pos(cluster):pos(cluster)+len(data)] = data
    for cluster in range(200, 204 if second else 203):
        bit = cluster-2
        at = pos(3)+bit//8
        assert not volume[at] & (1 << (bit%8))
        volume[at] |= 1 << (bit%8)
    return volume
