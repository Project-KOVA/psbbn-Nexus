"""Adapt regular MMCE's resource pack and instant fades to the pinned Nexus dashboard."""
import gzip
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import stage_card_filesystems as fs
from build_card_scan import checked, replace_once
from package_compact_card import copy_range, IMAGE
from stage_refresh_controls import START, SPAN

PACK_BYTES = 98688
STATS = 0xbc0200
BASE = '89f1baa12e3c6c39d5c3dbc2ef2e02d3943145009eee74ca8dbb21cf67fa2f17'


def build_hook(ref, work, sdk):
    source = checked(ref/'src/bn_resource_pack.c','f3ec52d258588187f9bbf3c9c66ad15893b1facfd188d83ba47c00619c1ca52d')
    checked(ref/'tools/bn_resource_pack.ld','7cbf911dcce6bce834969324481d0bdecdb61046bcfb70c70298770098eff4cb')
    # Nexus already has writable dashboard state. Reserve 48 bytes after it.
    (work/'bn_resource_pack.c').write_bytes(replace_once(source,b'0x009a0000',b'0x00bc0200'))
    tool = str(sdk/'ee/bin/mips64r5900el-ps2-elf-')
    flags = '-std=c99 -Os -Wall -Wextra -Werror -G0 -mabi=32 -mno-abicalls -fno-pic -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -ffreestanding'.split()
    subprocess.run([tool+'gcc',*flags,f'-DBN_PACK_SIZE={PACK_BYTES}','-c','bn_resource_pack.c','-o','pack.o'],cwd=work,check=True)
    subprocess.run([tool+'ld','-m','elf32lr5900','-T',ref/'tools/bn_resource_pack.ld','-o','pack.elf','pack.o'],cwd=work,check=True)
    subprocess.run([tool+'objcopy','-O','binary','--only-section=.text','pack.elf','pack.bin'],cwd=work,check=True)


def dashboard(ref, work, volume):
    checked(ref/'tools/prepare_bn_resource_image.py','0cfb52e406998d41d24eebdf1996e0aa7c5ef8b89f3d972129e07b5a4059c519')
    checked(ref/'tools/bn_instant_fades.py','e8759e9d77fafb580611541a800b8ef687c01a4146b18c5b325f48eb7ea3fe7d')
    sys.path.insert(0,str(ref/'tools'))
    from prepare_bn_resource_image import mapped, fnv, CODE, PACK, FADE_ADDRESS, FADE_SHA, INSTANT
    orig = fs.dump(volume,'/bn/bn')
    assert fs.sha(orig) == BASE
    donor = checked(ref/'build/bn-resource-pack-v01/bn.original','a4b6c4d773d74f325a6c4492756238706c81c8ea992a1e4eb4a30c02cc535001')
    # Check the stock loader, decoder entries, allocator slots and name table
    # used by the MMCE hook against the integrated Nexus executable.
    for address,size in [(0x4b5cf0,0x300),(0x5b2c18,128),(0x5b29e8,128),(0x4b6100,128),
                         (0x100d8f1c,4),(0x100d9794,4),(0x10000dd0,120)]:
        a,b = mapped(orig,address,size),mapped(donor,address,size)
        assert orig[a:a+size] == donor[b:b+size], hex(address)
    pack = bytearray(496)
    pack[:8] = b'BNPACK01'
    assets = {}
    for i,addr in enumerate(struct.unpack_from('<30I',orig,mapped(orig,0x10000dd0,120))):
        pos = mapped(orig,addr,1)
        name = orig[pos:orig.index(0,pos)].decode('ascii')
        if not name: continue
        assert name.startswith('/opt0/bn/')
        data = fs.dump(volume,name[5:])
        assert data.startswith(b'TIM2') and 64 <= len(data) <= 17552
        pack.extend(bytes(-len(pack)%16))
        struct.pack_into('<4I',pack,16+16*i,len(pack),len(data),fnv(data),0)
        pack.extend(data)
        assets[name] = fs.sha(data)
    assert len(assets) == 27 and len(pack) == PACK_BYTES
    struct.pack_into('<II',pack,8,len(pack),30)
    hook = (work/'pack.bin').read_bytes()
    entry, = struct.unpack_from('<I',(work/'pack.elf').read_bytes(),24)
    assert CODE <= entry < CODE+len(hook) <= PACK
    # Preserve the existing program-header table. Enlarge the first RX mapping
    # into its free virtual gap; move following file data by whole pages.
    ph,sh = struct.unpack_from('<II',orig,28)
    _,np,ss,ns = struct.unpack_from('<4H',orig,42)
    headers = [list(struct.unpack_from('<8I',orig,ph+i*32)) for i in range(np)]
    first = headers[3]
    assert first == [1,0,0x400000,0x400000,0x579000,0x579000,5,4096]
    cut = first[4]
    end = PACK-first[2]+len(pack)
    delta = ((end+4095)&~4095)-cut
    data = bytearray(orig[:cut])+bytearray(delta)+orig[cut:]
    data[CODE-first[2]:CODE-first[2]+len(hook)] = hook
    data[PACK-first[2]:end] = pack
    first[4] = first[5] = end
    rw = headers[7]
    assert rw[2] == 0xb40000 and rw[5] == 0x801d8 and rw[6] == 6
    rw[5] = STATS+48-rw[2]
    for i,h in enumerate(headers):
        if h[1] >= cut: h[1] += delta
        struct.pack_into('<8I',data,ph+i*32,*h)
    assert sh >= cut
    struct.pack_into('<I',data,32,sh+delta)
    for i in range(ns):
        at = sh+i*ss
        kind, = struct.unpack_from('<I',orig,at+4)
        offset,size = struct.unpack_from('<II',orig,at+16)
        if kind != 8: assert offset >= cut or offset+size <= cut
        if offset >= cut: struct.pack_into('<I',data,at+delta+16,offset+delta)
    loader = mapped(orig,0x4b5cf0,16)
    struct.pack_into('<4I',data,loader,0x3c190000|(entry>>16),0x37390000|(entry&65535),0x03200008,0)
    fade = mapped(orig,FADE_ADDRESS,204)
    assert fs.sha(orig[fade:fade+204]) == FADE_SHA
    data[fade:fade+16] = INSTANT
    loads = [h for h in headers if h[0] == 1]
    assert all(a[2]+a[5] <= b[2] for a,b in zip(loads,loads[1:]))
    assert data[mapped(data,PACK,len(pack)):end] == pack
    # Every prior mapped byte outside the ELF metadata and the two hooks
    # must still resolve to the same value at the same runtime address.
    for h in loads:
        old = struct.unpack_from('<8I',orig,ph+headers.index(h)*32)
        expected = bytearray(orig[old[1]:old[1]+old[4]])
        if h is first:
            for pos,n in [(32,4),(ph,32*np),(fade,16),(loader,16)]:
                expected[pos:pos+n] = data[pos:pos+n]
        assert data[h[1]:h[1]+old[4]] == expected
    (work/'assets.json').write_text(json.dumps(assets,indent=2))
    fs.replace(volume,'/bn/bn',data,0o100755)


def stage(ref, work, base):
    with TemporaryDirectory(prefix='mmce-fast-') as tmp, ZipFile(base) as archive:
        fs.TMP = Path(tmp)
        original = fs.TMP/'original.ext2'
        volume = fs.TMP/'dashboard.ext2'
        with archive.open(IMAGE) as src, original.open('x+b') as dst:
            copy_range(src,dst,START,0,SPAN)
            dst.truncate(SPAN)
            dst.seek(0)
            assert hashlib.file_digest(dst,'sha256').hexdigest() == '605a908261cbbf19e79c209e06b02cd6b74120b54dba2f031e2691762dc482d9'
            with volume.open('x+b') as modified:
                copy_range(dst,modified,0,0,SPAN)
                modified.truncate(SPAN)
        dashboard(ref,work,volume)
        check = subprocess.run(['e2fsck','-fn',str(volume)],capture_output=True)
        (work/'dashboard-fsck.log').write_bytes(check.stdout+check.stderr)
        check.check_returncode()
        with original.open('rb') as a, volume.open('rb') as b, gzip.open(work/'dashboard-blocks.gz','wb') as out:
            for pos in range(START,START+SPAN,fs.BLOCK):
                data=b.read(fs.BLOCK)
                if data!=a.read(fs.BLOCK): out.write(struct.pack('<Q',pos)+data)


if __name__ == '__main__':
    mode,ref,work,arg = sys.argv[1:]
    {'hook':build_hook,'stage':stage}[mode](Path(ref).resolve(),Path(work).resolve(),Path(arg).resolve())
