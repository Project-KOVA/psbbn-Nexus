"""Prepare the private FFIX descriptor for the Nexus two-disc preview."""
from hashlib import file_digest, sha256
import re
import struct

MEMBERS = (
    ('Final Fantasy IX (Disc 1)', '9fa3f5a5fdacafa3c6b8712f33ade79a85b57b9f4913f6a488539b571b175772'),
    ('Final Fantasy IX (Disc 2)', '02a2e49bb5d5455cdb904255d2365de1b324bcdde5184fa6c2ce2ede1327c7aa'),
)
CARD_SHA = '17d303c625c803736c7c270d8cba5b3042f9510f71f8ca2bf47d85170b7109b8'


def bind_disc2_key(emulator):
    """Give the FFIX preview a held port-1 macro and a live-loadable profile."""
    ini = emulator/'inis/PCSX2.ini'
    original = ini.read_bytes()
    newline = b'\r\n' if b'\r\n' in original else b'\n'
    sections = re.split(rb'(?m)(?=^\[)', original)
    index, = (i for i, part in enumerate(sections) if part.startswith(b'[Pad1]'+newline))
    trigger = b'Macro1 = Keyboard/6'
    buttons = b'Macro1Binds = L2 & R2 & Select & Right'
    lines = sections[index].splitlines()
    if trigger not in lines or buttons not in lines:
        if re.search(rb'(?m)^Macro1(?:\w*)\s*=', sections[index]) or b'Keyboard/6' in original:
            raise ValueError('The preview already uses Macro 1 or the 6 key.')
        sections[index] = sections[index].replace(newline, newline+trigger+newline+buttons+newline, 1)
    # PCSX2 accepts repeated bindings. Copy entire controller sections verbatim.
    profiles = emulator/'inputprofiles'
    profiles.mkdir(exist_ok=True)
    profile = profiles/'Nexus Disc 2.ini'
    profile.write_bytes(b''.join(part for part in sections if
        re.match(rb'^\[(?:InputSources|Pad\d*|USB\d+)\]', part)))
    updated = b''.join(sections)
    if updated != original:
        pending = ini.with_suffix('.disc2.tmp')
        pending.write_bytes(updated)
        pending.replace(ini)


def descriptor(files, marker, out, initial=0):
    """Serialize the pinned NpFileDiscSet ABI, including its card binding."""
    volume = marker.read_bytes()[8:24]
    cards = [f'/POPS/CARDS/NX_SHARED/card{i}.vmc'.encode() for i in range(2)]
    binding = sha256(struct.pack('<256s256sII16s', *cards, 1, 0, volume)).digest()
    raw = bytearray(1408)
    struct.pack_into('<IHHII16s32s', raw, 0, 0x5344504e, 1, len(raw), 2, initial, volume, binding)
    for index, ((name, expected), path) in enumerate(zip(MEMBERS, files, strict=True)):
        with path.open('rb') as stream:
            header = stream.read(2048)
            stream.seek(0)
            if file_digest(stream, 'sha256').hexdigest() != expected:
                raise ValueError(f'Unexpected disc image for {name}')
        sectors, = struct.unpack_from('<I', header, 0x408)
        tracks = (header[17] >> 4) * 10 + (header[17] & 15)
        size = path.stat().st_size
        if size != 0x100000 + 2352 * sectors:
            raise ValueError(f'Invalid geometry for {name}')
        struct.pack_into('<256sQ32s32sII', raw, 64 + index*336,
                         f'/POPS/{name}.VCD'.encode(), size, sha256(header).digest(),
                         sha256(header[:1024]).digest(), sectors, tracks)
    target = out / (sha256(raw).hexdigest() + '.bin')
    target.write_bytes(raw)
    return target
