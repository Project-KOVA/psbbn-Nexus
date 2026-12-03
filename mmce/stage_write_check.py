"""Stage the MMCE v12 refresh test on the detached v11 dashboard."""
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

import stage_card_filesystems as fs
from stage_refresh_controls import START, SPAN

HERE = Path(__file__).resolve().parent
LABELS = {
    'A': 'Library directory write failed',
    'B': 'Game Collection directory write failed',
    'C': 'Game scanner could not run',
    'D': 'Game Collection database open failed',
    'E': 'Game Collection save failed',
    'F': 'Library lock, policy or device open failed',
    'G': 'Saved catalog processing failed',
    'H': 'Scanner returned an unknown result',
}


def hooks(original, work):
    assert fs.sha(original) == '2bcde0e4fefcd814e2b057c5801983b921f9a12470e94402c8b42396dc8a6d96'
    data = bytearray(original)
    for name, section, ph_index, relative, limit, prior in [
        ('menu','refresh_async',4,0x1cc20,0x3e0,'live-library-v08'),
        ('status','refresh_status',6,0x17cc0,0x340,'live-library-v10-4g'),
    ]:
        prefix = 'mipsel-linux-gnu-'
        obj, elf, binfile = [work/(name+'.'+suffix) for suffix in ('o','elf','bin')]
        flags = ('-Os -march=mips2 -mabi=32 -G0 -msoft-float -mno-abicalls -fno-pic '
                 '-fno-pie -fno-builtin -fno-stack-protector -ffunction-sections '
                 '-fdata-sections -ffreestanding -DNX_MMCE_WRITE_RESULTS').split()
        subprocess.run([prefix+'gcc', *flags, '-c', HERE/(section+'.c'), '-o', obj],check=True)
        subprocess.run([prefix+'ld','-T', HERE/(section+'.ld'), '-o', elf, obj],check=True)
        subprocess.run([prefix+'objcopy','-O','binary','-j','.'+name,elf,binfile],check=True)
        stub = binfile.read_bytes()
        old = (work.parent/prior/binfile.name).read_bytes()
        header = 52 + 32*ph_index
        kind,offset,va,_,filesz,memsz,flags,_ = struct.unpack_from('<8I',data,header)
        begin = offset+relative
        assert kind == 1 and flags == 5 and filesz == memsz == relative+len(old)
        assert data[begin:begin+limit] == old.ljust(limit,b'\0')
        assert struct.unpack_from('<I',elf.read_bytes(),24)[0] == va+relative
        assert len(stub) <= limit
        data[begin:begin+limit] = stub.ljust(limit,b'\0')
        struct.pack_into('<II',data,header+16,relative+len(stub),relative+len(stub))
    return data


def screens(volume):
    base = fs.dump(volume,'/bn/script/card0.xml')
    progress = fs.dump(volume,'/bn/script/card6.xml')
    start = base.index(b'<MENUGROUP id="NEXUS-CARD-RESULT"')
    end = base.index(b'</MENUGROUP>',start)+len(b'</MENUGROUP>')
    block = base[start:end]
    old_action = b'label="Open Game Collection" link="href" linkargs="mode=correction" href="file:/opt0/bn/script/game/game.xml"'
    assert old_action in block and b'MMCE refresh did not start' in block
    for key,label in LABELS.items():
        group = block.replace(b'MMCE refresh did not start',label.encode())
        group = group.replace(old_action,b'label="Back to System Configuration" link="subgroup" subgroup="GROUP-UTILITY"')
        page = base[:start]+group+base[end:]
        ET.fromstring(page)
        fs.replace(volume,'/bn/script/card'+key+'.xml',page,0o100644,False)
        local = group.replace(b'NEXUS-CARD-RESULT',b'NXSTAT'+key.encode())
        local = local.replace(b'NEXUS-CARD-TITLE',b'NXSTAT'+key.encode()+b'-TITLE')
        local = local.replace(b'NEXUS-CARD-OPEN',b'NXSTAT'+key.encode()+b'-ACTION')
        progress = progress.replace(b'</RESOURCE>',local+b'\n</RESOURCE>')
    doc = ET.fromstring(progress)
    for key in LABELS:
        group = doc.find(".//{*}MENUGROUP[@id='NXSTAT"+key+"']")
        assert group.find('{*}TITLE').get('label') == LABELS[key]
        assert group.find('{*}ITEM').get('subgroup') == 'GROUP-UTILITY'
    fs.replace(volume,'/bn/script/card6.xml',progress,0o100644)


def stage(original,work):
    assert original.stat().st_size == SPAN
    with original.open('rb') as src:
        assert hashlib.file_digest(src,'sha256').hexdigest() == '3520e26a4186a51b0e76f95eb9b7ec40c7df9e6ea8b517b944ffb131c4b33d29'
    with TemporaryDirectory(prefix='nx-write-check-') as tmp:
        fs.TMP = Path(tmp)
        volume = fs.TMP/'stage.ext2'
        shutil.copyfile(original,volume)
        library = '/bn/nexus/library/'
        assert fs.sha(fs.dump(volume,library+'worker')) == '531124a33a9a7f9c87c380c30f2545d538b65e05ada97643c91eee2d15a5979e'
        assert fs.sha(fs.dump(volume,library+'refresh-all')) == '99bee8c2ad97f37cdc03029169f6aa95fafda857fb956453b4278da764100807'
        fs.replace(volume,'/bn/bn',hooks(fs.dump(volume,'/bn/bn'),work),0o100755)
        screens(volume)
        shell = b'#!/bin/sh\nexec /usr/bin/perl /opt0/bn/nexus/library/refresh-write-check.pl\n'
        fs.replace(volume,library+'refresh-all',shell,0o100755)
        script = (HERE/'refresh-write-check.pl').read_bytes().replace(b'\r\n',b'\n')
        fs.replace(volume,library+'refresh-write-check.pl',script,0o100644,False)
        fs.replace(volume,library+'refresh-last.log',b'No v12 refresh recorded.\n'.ljust(8192,b' '),0o100600,False)
        check = subprocess.run(['e2fsck','-fn',str(volume)],capture_output=True)
        (work/'dashboard-fsck.log').write_bytes(check.stdout+check.stderr)
        check.check_returncode()
        with original.open('rb') as src, volume.open('rb') as staged, gzip.open(work/'dashboard-blocks.gz','wb') as delta:
            for pos in range(START,START+SPAN,fs.BLOCK):
                block = staged.read(fs.BLOCK)
                if block != src.read(fs.BLOCK): delta.write(struct.pack('<Q',pos)+block)
        receipt = {name:fs.sha(fs.dump(volume,path)) for name,path in [
            ('dashboard','/bn/bn'),('worker',library+'worker'),('refresh',library+'refresh-write-check.pl')]}
        (work/'stage-receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')


if __name__ == '__main__':
    stage(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
