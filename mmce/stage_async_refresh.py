"""Install the nonblocking refresh callback on a pinned MMCE dashboard."""
import argparse
import gzip
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import stage_card_filesystems as fs
from package_card import BLOCK
from package_compact_card import IMAGE, MIB, copy_range
from stage_refresh_menu import NEW, URI, result_page

REGIONS = {
    'v08': (fs.DASH_AT, fs.SPAN, '63ef31dc0a9263d72b09747e1b114136ad13dc63ef29fe9adafb1c3cc4179e6b'),
    'v08-4g': (3076*MIB, 252*MIB, 'edfa0081dfdecb0066ac3a1d85bc851b7deaa094aefa1fc62e0db3e5c97a37d4'),
}
CHECK_URI = URI.replace(b'card0.xml', b'card7.xml')


def install_callback(baseline, menu):
    assert fs.sha(baseline) == '2ed12406555a3de67b20454d2fff5545cd5093baa646c82929e5ba67d80a972a'
    assert 0 < len(menu) <= 0x3e0 and URI+b'\0' in menu
    binary = bytearray(baseline)
    rx, rw = 52+4*32, 52+7*32
    assert struct.unpack_from('<8I',binary,rx) == (1,0x683000,0xa00000,0xa00000,0x1cef3,0x1cef3,5,0x1000)
    assert struct.unpack_from('<8I',binary,rw) == (1,0x6c4000,0xb40000,0xb40000,0x3ec,0x801c4,6,0x1000)
    assert struct.unpack_from('<I',binary,0x57b298)[0] == 0xa1cc20
    start = 0x683000+0x1cc20
    assert not any(binary[start+723:start+0x3e0])
    binary[start:start+0x3e0] = menu.ljust(0x3e0,b'\0')
    struct.pack_into('<II',binary,rx+16,0x1cc20+len(menu),0x1cc20+len(menu))
    # The linker places two zero-initialized state words at 0xbc01d0.
    struct.pack_into('<I',binary,rw+20,0x801d8)
    return binary


def stage(base, version, work, temp):
    import hashlib
    from xml.etree import ElementTree as ET
    fs.TMP = temp
    start, span, expected = REGIONS[version]
    original, dashboard = temp/'original.ext2', temp/'dashboard.ext2'
    with ZipFile(base) as archive, archive.open(IMAGE) as source, original.open('x+b') as dest:
        copy_range(source,dest,start,0,span)
        dest.truncate(span)
        dest.seek(0)
        assert hashlib.file_digest(dest,'sha256').hexdigest() == expected
        with dashboard.open('x+b') as modified:
            copy_range(dest,modified,0,0,span)
            modified.truncate(span)
    fs.replace(dashboard,'/bn/bn',install_callback(fs.dump(dashboard,'/bn/bn'),(work/'menu.bin').read_bytes()),0o100755)
    top = fs.dump(dashboard,'/bn/script/top.xml')
    assert fs.sha(top) == 'b6219d8ec1f333f5acb27cc305114efd96ad78eee3eb190582dad6a59741f93a'
    status = result_page(top,b'Refreshing MMCE library')
    action = b'label="Open Game Collection" link="href" linkargs="mode=correction" href="file:/opt0/bn/script/game/game.xml"'
    assert status.count(action) == 1
    status = status.replace(action, b'label="Check Status" link="href" '+NEW.replace(URI,CHECK_URI))
    ET.fromstring(status)
    fs.replace(dashboard,'/bn/script/card6.xml',status,0o100644,False)
    fallback = result_page(top,b'Could not check MMCE refresh')
    fs.replace(dashboard,'/bn/script/card7.xml',fallback,0o100644,False)
    wrapper = fs.dump(dashboard,'/bn/nexus/library/refresh-all')
    assert fs.sha(wrapper) == 'f8532e2eadc249433158b80401919c4410ed861faf8f082e75750c8fe876bfcf'
    fs.replace(dashboard,'/bn/nexus/library/refresh-all',wrapper.replace(b'v06 started',b'v08 started'),0o100755)
    result = subprocess.run(['e2fsck','-fn',str(dashboard)],capture_output=True)
    (work/f'{version}-fsck.log').write_bytes(result.stdout+result.stderr)
    result.check_returncode()
    with original.open('rb') as a, dashboard.open('rb') as b, gzip.open(work/f'{version}-blocks.gz','wb') as out:
        for pos in range(start,start+span,BLOCK):
            after = b.read(BLOCK)
            if after != a.read(BLOCK):
                out.write(struct.pack('<Q',pos)+after)
    print(f'{version} dashboard, progress menu and callback verified.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base',type=Path)
    parser.add_argument('work',type=Path)
    parser.add_argument('version',choices=REGIONS)
    args = parser.parse_args()
    with TemporaryDirectory(prefix='nexus-refresh-') as temp:
        stage(args.base,args.version,args.work,Path(temp))
