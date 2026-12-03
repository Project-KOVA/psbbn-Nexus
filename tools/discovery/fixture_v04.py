"""Original synthetic metadata in a sparse regular container, never devices."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess

ROOT=Path(__file__).resolve().parents[2]
MiB=1024*1024
MAIN=256*MiB;SUB=384*MiB;APA_END=512*MiB;EXFAT=(1<<32)+544*MiB
SIZE=EXFAT+64*MiB
def u32(data,at,value):struct.pack_into('<I',data,at,value)
def apa(data):u32(data,0,sum(struct.unpack('<255I',data[4:]))&0xffffffff);return data
def checksum(data,bits=32,skip=()):
    value=0
    for i,b in enumerate(data):
        if i not in skip:value=(((value>>1)|((value&1)<<(bits-1)))+b)&((1<<bits)-1)
    return value
def boot_checksums(volume):
    for at in (0,12*512):
        value=checksum(volume[at:at+11*512],skip=(106,107,112))
        volume[at+11*512:at+12*512]=struct.pack('<I',value)*128
def headers():
    def header(at,name,following=0,previous=0):
        b=bytearray(1024);b[4:8]=b'APA\0';b[16:16+len(name)]=name
        u32(b,8,following//512);u32(b,12,previous//512);u32(b,64,at//512);u32(b,68,128*MiB//512)
        return b
    root=header(0,b'__mbr',MAIN,SUB);root[224:232]=b'APAJ-A2\0';root[510:512]=b'\x55\xaa'
    for i,(kind,at,size) in enumerate([(0x17,MiB,APA_END-MiB),(0x17,APA_END,32*MiB),(7,EXFAT,64*MiB)]):
        root[450+i*16]=kind;u32(root,454+i*16,at//512);u32(root,458+i*16,size//512)
    main=header(MAIN,b'__linux.10',SUB);u32(main,76,1);u32(main,512,SUB//512);u32(main,516,128*MiB//512)
    sub=header(SUB,b'',0,MAIN);sub[74]=1;u32(sub,88,MAIN//512)
    return {0:bytes(apa(root)),MAIN:bytes(apa(main)),SUB:bytes(apa(sub))}
def seed_volume():
    data=(ROOT/'build/discovery-v02/fixtures-final/volume.img').read_bytes()
    assert hashlib.sha256(data).hexdigest()=='946d313fe52a8451e79ba040c8a81b7077548cdcfac9f4681561172e0dfd5afe'
    volume=bytearray(data[4096:])
    for at in (0,12*512):struct.pack_into('<Q',volume,at+64,EXFAT//512)
    boot_checksums(volume);return volume
def create(path):
    segments=headers();segments[EXFAT]=bytes(seed_volume())
    with path.open('xb') as f:
        if str(path).startswith('/mnt/c/'):
            win=subprocess.check_output(['wslpath','-w',str(path)],text=True).strip()
            subprocess.run(['fsutil.exe','sparse','setflag',win],check=True,capture_output=True)
        elif path.drive:
            subprocess.run(['fsutil','sparse','setflag',str(path)],check=True,capture_output=True)
        f.truncate(SIZE)
        for at,data in segments.items():f.seek(at);f.write(data)
    return segments
def save_segments(folder):
    folder.mkdir(exist_ok=True)
    segments=headers();segments[EXFAT]=bytes(seed_volume());rows=[]
    for i,(offset,data) in enumerate(segments.items()):
        name=f'segment-{i}.bin';(folder/name).write_bytes(data)
        rows.append(dict(offset=offset,bytes=len(data),file=name,sha256=hashlib.sha256(data).hexdigest()))
    manifest=dict(size=SIZE,exfat_offset=EXFAT,segments=rows,metadata_only=True)
    (folder/'segments.json').write_text(json.dumps(manifest,indent=2)+'\n');return manifest
