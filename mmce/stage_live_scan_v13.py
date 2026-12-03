"""Stage only the two verified EXT2 members of the compact v12 image."""
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import stage_card_filesystems as fs
from package_compact_card import IMAGE, copy_range

HERE = Path(__file__).resolve().parent
TOOL = 'mipsel-linux-gnu-'
REGIONS = [('root',2052,508,'d19480b439c4de9f83dcf4899cb2358977b2a031190b9d8e94138378308db1eb'),
           ('dashboard',3076,252,'6d087b934c11a97b83d01d366c26a1ade1dd472ad805175fee386965dad53f05')]


def run(*args):
    subprocess.run(args,check=True)


def checked(data,pin):
    assert fs.sha(data) == pin
    return data


def startup(volume,ref):
    original = checked(fs.dump(volume,'/etc/rc.d/rc.bn'),'3800b9376401c4cb1a9f9a05042daea3b8e617eb2f7d332c0b62bb716b5f82e1')
    helper = checked((ref/'psbbn-wait').read_bytes(),'9dbe5e755b3a8efd197525ff2b98cedd3df95c39db103918b099e3e456b07846')
    script = checked((ref/'psbbn-splash').read_bytes(),'d605197ec7caa68f81f54538a537fb0ebc812413ce3fcac742f5400f8947c76d')
    fs.replace(volume,'/sbin/psbbn-wait',helper,0o100755,False)
    fs.replace(volume,'/etc/rc.d/psbbn-splash',script,0o100755)
    start = original.index(b'boot_mark usb_start')
    end = original.index(b'(\n    for log',start)
    assert original[start:end].count(b'modprobe usb-storage') == 1
    # Keep cold-cache cleanup, but avoid loading rm when the cache is empty.
    rc = original[:start] + b'''boot_mark cache_start
set -- /opt0/bn/cache/default/*
if [ -e "$1" ] || [ -L "$1" ]; then /bin/rm -fr -- "$@"; fi
boot_mark cache_done
/etc/rc.d/psbbn-splash wait || exit 1
''' + original[end:]
    rc = rc.replace(b'boot_mark dashboard_launch\n',b'boot_mark dashboard_launch\n/sbin/modprobe usb-storage &\n')
    # Signal early, after mount verification. The wait still guards GS ownership.
    signal = b'/bin/kill -ALRM `/bin/cat /var/run/bn_asap.pid`\n'
    assert rc.count(signal) == 1
    rc = rc.replace(signal,b'').replace(b'if [ -x /opt0/bn/bn_update',b'/etc/rc.d/psbbn-splash signal\nif [ -x /opt0/bn/bn_update',1)
    fs.replace(volume,'/etc/rc.d/rc.bn',rc,0o100755)
    subprocess.run(['sh','-n'],input=rc,check=True)


def timing(binary,work):
    b = bytearray(checked(binary,'0e0b21b211adb8751c38a69246a06f2f8693622b55100959946de359eab6de32'))
    rx,rw = 52+3*32,52+7*32
    start = 0x599180
    assert struct.unpack_from('<8I',b,rx) == (1,0,0x400000,0x400000,start,start,5,4096)
    assert struct.unpack_from('<III',b,rw+16) == (0x3ec,0x80230,6)
    site = 0x5168ec-0x400000
    assert b[site-20:site+20].hex() == '010004240001053c9080a5342130000088b4998f09f82003000000002000bc8f1400001021b84000'
    flags = '-Os -march=mips2 -mabi=32 -G0 -mno-abicalls -fno-pic -fno-pie -fno-stack-protector -ffreestanding -fno-builtin'.split()
    objects = []
    for name in ['top_menu_timing.S','top_menu_timing.c']:
        obj = work/(name+'.o')
        run(TOOL+'gcc',*flags,'-c',HERE/name,'-o',obj)
        objects.append(obj)
    ld = work/'menu.ld'
    ld.write_text('ENTRY(nx_menu_status)\nSECTIONS { . = 0x999180; .menu : { *(.text.entry) *(.text*) *(.rodata*) } /DISCARD/ : { *(.reginfo) *(.MIPS.abiflags) *(.eh_frame*) *(.pdr) } }')
    elf,raw = work/'timing.elf',work/'timing.bin'
    run(TOOL+'ld','-T',ld,'-o',elf,*objects)
    run(TOOL+'objcopy','-O','binary','-j','.menu',elf,raw)
    stub = raw.read_bytes()
    assert struct.unpack_from('<I',elf.read_bytes(),24)[0] == 0x999180
    assert len(stub) <= 0xe80 and not any(b[start:start+len(stub)])
    b[start:start+len(stub)] = stub
    struct.pack_into('<II',b,rx+16,start+len(stub),start+len(stub))
    struct.pack_into('<I',b,rw+20,0x80238)
    struct.pack_into('<I',b,site,0x0c000000|(0x999180>>2))
    return b


def stage(work,base,ref):
    work.mkdir(exist_ok=True,parents=True)
    with TemporaryDirectory(prefix='nx13-') as tmp, ZipFile(base) as archive, archive.open(IMAGE) as image, gzip.open(work/'dashboard-blocks.gz','wb') as delta:
        fs.TMP = Path(tmp)
        for name,start,length,pin in REGIONS:
            start,length = start<<20,length<<20
            src,vol = fs.TMP/'source',fs.TMP/'volume'
            with src.open('w+b') as f:
                copy_range(image,f,start,0,length); f.truncate(length); f.seek(0)
                assert hashlib.file_digest(f,'sha256').hexdigest() == pin
            shutil.copyfile(src,vol)
            if name == 'root':
                startup(vol,ref)
                libc = fs.TMP/'libc.so.6'
                libc.write_bytes(fs.dump(vol,'/lib/libc-2.2.2.so'))
            else:
                lib = '/bn/nexus/library/'
                checked(fs.dump(vol,lib+'worker'),'531124a33a9a7f9c87c380c30f2545d538b65e05ada97643c91eee2d15a5979e')
                so = work/'card-scan-io.so'
                ver = work/'card-io.map'
                ver.write_text('GLIBC_2.0 { global: ioctl; local: *; };')
                link = subprocess.run([TOOL+'gcc','-Os','-Wall','-Werror','-march=mips2','-mabi=32','-mfp32','-fPIC','-U_FORTIFY_SOURCE','-fno-stack-protector','-shared','-nostdlib','-Wl,--no-undefined,--hash-style=sysv,--build-id=none,-init,nx_card_worker_loaded,--version-script='+str(ver),'-I'+str(HERE.parent/'include'),HERE/'card_scan_io.c',libc,'-o',so],capture_output=True)
                (work/'adapter-link.log').write_bytes(link.stderr)
                link.check_returncode()
                symbols = subprocess.check_output([TOOL+'readelf','-W','-s',so],text=True)
                assert 'ioctl@@GLIBC_2.0' in symbols
                fs.replace(vol,lib+'card-scan-io.so',so.read_bytes(),0o100755,False)
                fs.replace(vol,lib+'card-stage.log',b'No v13 worker entry recorded.\n'.ljust(512,b'\0'),0o100600,False)
                fs.replace(vol,lib+'refresh-all',(HERE/'refresh-card-v13.sh').read_bytes().replace(b'\r\n',b'\n'),0o100755)
                fs.replace(vol,lib+'refresh-last.log',b'No v13 result recorded.\n',0o100600)
                fs.replace(vol,'/bn/bn',timing(fs.dump(vol,'/bn/bn'),work),0o100755)
                (work/'stage-receipt.json').write_text(json.dumps({'dashboard':fs.sha(fs.dump(vol,'/bn/bn')),'adapter':fs.sha(so.read_bytes())},indent=2))
            result = subprocess.run(['e2fsck','-fn',vol],capture_output=True)
            (work/(name+'-fsck.log')).write_bytes(result.stdout+result.stderr)
            result.check_returncode()
            with src.open('rb') as a,vol.open('rb') as b:
                for pos in range(start,start+length,fs.BLOCK):
                    block = b.read(fs.BLOCK)
                    if a.read(fs.BLOCK) != block: delta.write(struct.pack('<Q',pos)+block)


if __name__ == '__main__':
    stage(*(Path(x).resolve() for x in sys.argv[1:]))
