"""Generate the PS1 support folder for a direct Linux install of Nexus RC8."""

import argparse
from hashlib import sha256
from pathlib import Path
from shutil import copyfile
from uuid import uuid4


def blank_card():
    card = bytearray(128 * 1024)
    for frame in (0, 63):
        offset = frame * 128
        card[offset:offset + 2] = b'MC'
        card[offset + 127] = 0x0e
    for frame in range(1, 16):
        offset = frame * 128
        card[offset] = card[offset + 127] = 0xa0
        card[offset + 8:offset + 10] = b'\xff' * 2
    for frame in range(16, 36):
        offset = frame * 128
        card[offset:offset + 4] = b'\xff' * 4
        card[offset + 8:offset + 10] = b'\xff' * 2
    if sha256(card).hexdigest() != 'ac0dbcb89e54bcddf7c698fb6fe52cb0ca71977dba2d28e521d6ed556c7a11b5':
        raise ValueError('The generated PS1 card must match the known PSXCore blank format.')
    return card


def package(destination):
    source = Path(__file__).resolve().parent
    card = blank_card()
    cards = destination / 'POPS/CARDS/NX_SHARED'
    cards.mkdir(parents=True, exist_ok=False)
    for name in ('card0.vmc', 'card1.vmc'):
        (cards / name).write_bytes(card)
    header = b'NPXV\x01\x00\x00\x00' + uuid4().bytes
    (destination / 'POPS/PSXCORE.VOLUME').write_bytes(header + sha256(header).digest() + bytes(8))
    copyfile(source / 'README.txt', destination / 'README.txt')
    licenses = destination / 'licenses'
    licenses.mkdir()
    for name in ('PSXCore-LICENSE.txt', 'PSXCore-THIRD-PARTY.md'):
        copyfile(source / name, licenses / name)
    copyfile(source.parents[2] / 'THIRD-PARTY-NOTICES.md', licenses / 'THIRD-PARTY-NOTICES.md')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    package(parser.parse_args().destination)
