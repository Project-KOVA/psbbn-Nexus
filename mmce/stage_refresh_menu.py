"""Stage the v06 menu and worker on a detached copy of the v05 dashboard."""
import gzip
import json
import struct
import subprocess
from pathlib import Path
from xml.etree import ElementTree as ET
from stage_card_filesystems import BLOCK, DASH_AT, SPAN, dump, replace, sha, stage_span, zero_unused

OUT = Path('/out')
BASE = Path('/inputs/psbbn.img')
HERE = Path(__file__).parent
URI = b'file:/opt0/bn/script/card0.xml'
OLD = b'linkargs="mode=correction" href="file:/opt0/bn/script/game/nexus-refresh.xml"'
NEW = b'linkargs="menu_id=NEXUS-CARD-RESULT;channel_id=BNCH-UTILITY" href="' + URI + b'"'


def menu_binary(original):
    if sha(original) != '317ba1e1f64ed860ae01e3d6df04fc8f7cc19730d8421c3b666e2f87e48dd140':
        raise ValueError('Unexpected v05 dashboard')
    menu = (OUT/'menu.bin').read_bytes()
    if not 0 < len(menu) <= 0x3e0 or URI + b'\0' not in menu:
        raise ValueError('Invalid refresh callback')
    b = bytearray(original)
    ph = 52 + 4*32
    assert struct.unpack_from('<8I', b, ph) == (1,0x683000,0xa00000,0xa00000,0x1cc18,0x1cc18,5,0x1000)
    assert struct.unpack_from('<I', b, 0x57b298)[0] == 0xb07a60
    start = 0x683000 + 0x1cc20
    assert not any(b[start:start+len(menu)])
    b[start:start+len(menu)] = menu
    struct.pack_into('<II', b, ph+16, 0x1cc20+len(menu), 0x1cc20+len(menu))
    struct.pack_into('<I', b, 0x57b298, 0xa1cc20)
    return bytes(b)


def result_page(top, label):
    group = (b'<MENUGROUP id="NEXUS-CARD-RESULT" menutype="label" order="left" bgm="disable" '
             b'mediadetect="false" retgroup="GROUP-UTILITY" retitem="NEXUS-REFRESH-LIBRARY">\n'
             b'<TITLE id="NEXUS-CARD-TITLE" label="' + label + b'" />\n'
             b'<ITEM id="NEXUS-CARD-OPEN" label="Open Game Collection" link="href" '
             b'linkargs="mode=correction" href="file:/opt0/bn/script/game/game.xml" />\n'
             b'</MENUGROUP>\n')
    assert top.count(b'</RESOURCE>') == 1
    page = top.replace(b'</RESOURCE>', group+b'</RESOURCE>')
    ET.fromstring(page)
    return page


def stage():
    fs = stage_span(BASE, DASH_AT, 'dashboard', '77050f5af7fae3ac862ac670afce25a6d8214f34cbea6030f06df2b4804d7f6d')
    replace(fs, '/bn/bn', menu_binary(dump(fs,'/bn/bn')), 0o100755)
    worker = (OUT/'worker').read_bytes()
    assert sha(worker) == json.loads((OUT/'build.json').read_text())['binary_sha256']
    assert sha(dump(fs,'/bn/nexus/library/worker')) == 'f8bc83e9373d3633791d4550ffb1c950bbc17673b517254769735f67b3bc59f7'
    replace(fs, '/bn/nexus/library/worker', worker, 0o100755)
    replace(fs, '/bn/nexus/library/refresh-all', (HERE/'refresh-action.sh').read_bytes().replace(b'\r\n', b'\n'), 0o100755)
    listing = subprocess.check_output(['debugfs','-R','ls -p /bn/script',str(fs)], text=True)
    changed = []
    for line in listing.splitlines():
        fields = line.split('/')
        if len(fields) < 7 or not fields[2].startswith('10') or not fields[5].endswith('.xml'):
            continue
        name = '/bn/script/' + fields[5]
        data = dump(fs,name)
        if OLD in data:
            assert data.count(OLD) == 1
            new = data.replace(OLD,NEW)
            ET.fromstring(new)
            replace(fs,name,new,0o100644)
            changed.append(name)
    assert len(changed) == 19 and '/bn/script/top.xml' in changed
    top = dump(fs,'/bn/script/top.xml')
    labels = [b'MMCE refresh did not start', b'MMCE library updated', b'No MMCE games found',
              b'Could not read MMCE games', b'Could not update game catalog', b'Virtual card operation in progress']
    for i,label in enumerate(labels):
        replace(fs,f'/bn/script/card{i}.xml',result_page(top,label),0o100644,False)
    zero_unused(fs)
    check = subprocess.run(['e2fsck','-fn',str(fs)],capture_output=True)
    (OUT/'dashboard-fsck.log').write_bytes(check.stdout+check.stderr)
    check.check_returncode()
    with BASE.open('rb') as src, fs.open('rb') as dst, gzip.open(OUT/'dashboard-blocks.gz','wb') as delta:
        src.seek(DASH_AT)
        for pos in range(DASH_AT,DASH_AT+SPAN,BLOCK):
            data = dst.read(BLOCK)
            if data != src.read(BLOCK):
                delta.write(struct.pack('<Q',pos)+data)
    print(f'Checked {len(changed)} menu routes, {len(labels)} result pages, worker, callback and dashboard EXT2.')


if __name__ == '__main__':
    stage()
