"""Install in-memory refresh results on the verified 4 GiB v09 filesystem."""
import gzip
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

import stage_card_filesystems as fs
from package_compact_card import copy_range
from stage_refresh_controls import START, SPAN


def status_page(dashboard):
    path = '/bn/script/card6.xml'
    data = fs.dump(dashboard, path)
    assert fs.sha(data) == 'ed707bf3abb9da3f3eed2d48dda095474e557ed685926f6a6e385a8d54590440'
    begin = data.index(b'<MENUGROUP id="NEXUS-CARD-RESULT"')
    end = data.index(b'</MENUGROUP>', begin) + len(b'</MENUGROUP>')
    progress = data[begin:end]
    check = progress[progress.index(b'<ITEM '):progress.index(b'/>', progress.index(b'<ITEM '))+2]
    assert b'Check Status' in check and b'card7.xml' in check
    local = b'<ITEM id="NEXUS-CARD-OPEN" label="Check Status" link="subgroup" subgroup="NXSTAT6" />'
    progress = progress.replace(check, local)
    groups = [progress]
    for page in range(8):
        target = f'NXSTAT{page}'.encode()
        if page < 6:
            result = fs.dump(dashboard, f'/bn/script/card{page}.xml')
            first = result.index(b'<MENUGROUP id="NEXUS-CARD-RESULT"')
            group = result[first:result.index(b'</MENUGROUP>', first)+len(b'</MENUGROUP>')]
        else:
            group = progress.replace(b'subgroup="NXSTAT6"', b'subgroup="NXSTAT7"') if page == 6 else progress
        group = group.replace(b'id="NEXUS-CARD-RESULT"', b'id="'+target+b'"')
        group = group.replace(b'id="NEXUS-CARD-TITLE"', b'id="'+target+b'-TITLE"')
        group = group.replace(b'id="NEXUS-CARD-OPEN"', b'id="'+target+b'-ACTION"')
        groups.append(group)
    updated = data[:begin] + b'\n'.join(groups) + data[end:]
    doc = ET.fromstring(updated)
    for group in [b'NEXUS-CARD-RESULT', b'NXSTAT6', b'NXSTAT7']:
        item = doc.find(f".//{{*}}MENUGROUP[@id='{group.decode()}']/{{*}}ITEM")
        assert item.get('link') == 'subgroup' and item.get('href') is None
    return updated


def stage(image, work):
    with TemporaryDirectory(prefix='mmce-status-') as tmp, image.open('rb') as source:
        fs.TMP = Path(tmp)
        volume = fs.TMP / 'dashboard.ext2'
        with volume.open('x+b') as dst:
            copy_range(source, dst, START, 0, SPAN)
            dst.truncate(SPAN)
        assert fs.sha(volume.read_bytes()) == '19ee81eea6aa6180f055ee4b6c692d84971cc5f4cee9e59bedd3a889de05c9ae'
        binary = bytearray(fs.dump(volume, '/bn/bn'))
        assert fs.sha(binary) == '91dc36a0f86404b20a188b74f64a6f5a16db5747cd051620a8382f47dd8fe326'
        ph = 52 + 6*32
        assert struct.unpack_from('<8I',binary,ph) == (1,0x6ac000,0xb00000,0xb00000,0x17cc0,0x17cc0,5,4096)
        assert struct.unpack_from('<I',binary,0x57ab4c)[0] == 0xa1bb48
        hook = (work/'status.bin').read_bytes()
        start = 0x6ac000 + 0x17cc0
        assert 0 < len(hook) <= 0x340 and not any(binary[start:start+0x340])
        binary[start:start+len(hook)] = hook
        struct.pack_into('<II', binary, ph+16, 0x17cc0+len(hook), 0x17cc0+len(hook))
        struct.pack_into('<I', binary, 0x57ab4c, 0xb17cc0)
        fs.replace(volume, '/bn/bn', binary, 0o100755)
        fs.replace(volume, '/bn/script/card6.xml', status_page(volume), 0o100644)
        path = '/bn/nexus/library/refresh-all'
        shell = fs.dump(volume,path)
        assert fs.sha(shell) == 'be1902003d9e05836387449df8a507b4ea3590a14fac584979085ab78a1f43bb'
        assert shell.count(b'\nsync\n') == 2
        shell = shell.replace(b'v09', b'v10').replace(b'\nsync\n', b'\n')
        fs.replace(volume, path, shell, 0o100755)
        result = subprocess.run(['e2fsck','-fn',str(volume)],capture_output=True)
        (work/'dashboard-fsck.log').write_bytes(result.stdout+result.stderr)
        result.check_returncode()
        source.seek(START)
        with volume.open('rb') as staged, gzip.open(work/'dashboard-blocks.gz','wb') as changes:
            for pos in range(START, START+SPAN, fs.BLOCK):
                data = staged.read(fs.BLOCK)
                if data != source.read(fs.BLOCK):
                    changes.write(struct.pack('<Q',pos)+data)


if __name__ == '__main__':
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
