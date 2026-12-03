"""Build the 4 GiB MMCE card package from the exact v06 image."""
import argparse
import hashlib
import json
import struct
import subprocess
import zipfile
import zlib
from pathlib import Path
from tempfile import TemporaryDirectory

from build_card_scan import COMPACT_SECTORS, checked
from package_card import chunks, sha

MIB = 2**20
SECTOR = 512
SIZE = COMPACT_SECTORS * SECTOR
NAME = 'Nexus-MMCE-4GiB-v07.zip'
IMAGE = 'PSBBN/psbbn.img'
PROFILE = 'PSBBN/real-checks.bin'
# APA start and allocation in MiB, followed by the original start and length.
LAYOUT = (
    ('__mbr',        0,  128,    0,  128),
    ('__net',      128,  128,  128,  128),
    ('__system',   256,  256,  256,  256),
    ('__sysconf',  512,  512,  512,  512),
    ('__common',  1024, 1024, 1024, 1024),
    ('__linux.1', 2048,  512, 4096,  512),
    ('__linux.8', 2560,  512, 6144,  512),
    ('__linux.4', 3072,  256, 4608,  512),
    ('__linux.9', 3328,  128, 2048, 1024),
    ('__linux.5', 3456,  128, 5120,  512),
    ('__linux.7', 3584,  128, 5632,  256),
    ('__linux.6', 3712,  128, 5888,  128),
    ('__linux.2', 3840,  128, 6016,  128),
    ('__contents',3968,  128, 6656,  128),
)
EXT2 = {1, 4, 5, 6, 7, 9}


def read_at(stream, at, size):
    stream.seek(at)
    data = stream.read(size)
    if len(data) != size:
        raise ValueError(f'Short image read at {at}')
    return data


def checksum(header):
    return sum(struct.unpack('<256I', header)[1:]) & 0xffffffff


def copy_range(src, dst, old, new, size):
    """Sparse staging on a new, zero-filled ordinary file."""
    src.seek(old)
    dst.seek(new)
    while size:
        data = src.read(min(size, 4*MIB))
        if not data:
            raise ValueError('Short copy')
        if data.strip(b'\0'):
            dst.write(data)
        else:
            dst.seek(len(data), 1)
        size -= len(data)


def ext2_super(stream, at=0):
    header = read_at(stream, at+1024, 1024)
    assert header[56:58] == b'S\xef'
    blocks = struct.unpack_from('<I', header, 4)[0]
    block_size = 1024 << struct.unpack_from('<I', header, 24)[0]
    return blocks * block_size, header[92:120]


def check_ext2(path, label, fsck_logs, prepare_resize=False):
    # resize2fs requires a fresh forced check on the detached filesystem.
    result = subprocess.run(['e2fsck', '-fp' if prepare_resize else '-fn', str(path)], capture_output=True)
    fsck_logs.write(label.encode() + b'\n' + result.stdout + result.stderr)
    fsck_logs.flush()
    if not (prepare_resize and result.returncode == 1):
        result.check_returncode()


def resize_ext2(src, dst, temp, logs, number, start, length, old, prior):
    path = temp / f'linux.{number}.ext2'
    with path.open('x+b') as fs:
        copy_range(src, fs, (old+4)*MIB, 0, (prior-4)*MIB)
        allocated = (prior-4)*MIB
        if number == 9:
            # Existing Channels is one EXT2 filesystem spanning the main
            # partition and a 1 GiB subpartition after its 1 MiB reserve.
            sub = read_at(src, 3072*MIB, 1024)
            assert struct.unpack_from('<6I', sub, 64)[:4] == (3072*2048, 1024*2048, 0x10083, 0)
            copy_range(src, fs, 3073*MIB, allocated, 1023*MIB)
            allocated += 1023*MIB
        fs.truncate(allocated)
        size, identity = ext2_super(fs)
        assert size == allocated
    check_ext2(path, f'Before resize linux.{number}', logs)
    check_ext2(path, f'Prepare resize linux.{number}', logs, prepare_resize=True)
    subprocess.run(['resize2fs', '-p', str(path), f'{length-4}M'], check=True)
    check_ext2(path, f'After resize linux.{number}', logs)
    with path.open('rb') as fs:
        size, after = ext2_super(fs)
        assert path.stat().st_size == size == (length-4)*MIB and identity == after
        copy_range(fs, dst, 0, (start+4)*MIB, size)
    path.unlink()


def assemble(src, dst, temp, logs):
    dst.truncate(SIZE)
    for ix, (name, start, length, old, prior) in enumerate(LAYOUT):
        assert start % length == 0 and length & (length-1) == 0
        assert start+length == (LAYOUT[ix+1][1] if ix+1 < len(LAYOUT) else SIZE//MIB)
        header = bytearray(read_at(src, old*MIB, 1024))
        assert struct.unpack_from('<II', header) == (checksum(header), 0x415041)
        assert header[16:48].split(b'\0')[0].decode() == name
        assert struct.unpack_from('<II', header, 64) == (old*2048, prior*2048)
        if length != prior:
            copy_range(src, dst, old*MIB+1024, start*MIB+1024, 4*MIB-1024)
            resize_ext2(src, dst, temp, logs, int(name[-1]), start, length, old, prior)
        else:
            copy_range(src, dst, old*MIB+1024, start*MIB+1024, length*MIB-1024)
        if name == '__linux.9':
            assert struct.unpack_from('<I', header, 72)[0] == 0x83
            assert struct.unpack_from('<I', header, 76)[0] == 1
            assert struct.unpack_from('<II', header, 512) == (3072*2048, 1024*2048)
            struct.pack_into('<I', header, 76, 0)
            header[512:520] = bytes(8)
        next_start = LAYOUT[ix+1][1] if ix+1 < len(LAYOUT) else 0
        struct.pack_into('<II', header, 8, next_start*2048, LAYOUT[ix-1][1]*2048)
        struct.pack_into('<II', header, 64, start*2048, length*2048)
        struct.pack_into('<I', header, 0, checksum(header))
        dst.seek(start*MIB)
        dst.write(header)


def check_layout(src, dst, logs, temp):
    for ix, (name, start, length, old, prior) in enumerate(LAYOUT):
        header = read_at(dst, start*MIB, 1024)
        assert header[16:48].split(b'\0')[0].decode() == name
        next_start = LAYOUT[ix+1][1] if ix+1 < len(LAYOUT) else 0
        assert struct.unpack_from('<4I',header) == (checksum(header),0x415041,next_start*2048,LAYOUT[ix-1][1]*2048)
        assert struct.unpack_from('<IIHHI',header,64)[:2] == (start*2048,length*2048)
        assert struct.unpack_from('<I',header,76)[0] == 0
        if length == prior:
            # This covers the original PFS boot files, FAT32 music and swap.
            src.seek(old*MIB+1024)
            dst.seek(start*MIB+1024)
            for at in range(1024, length*MIB, 4*MIB):
                count = min(4*MIB, length*MIB-at)
                assert src.read(count) == dst.read(count)
        if name.startswith('__linux.') and int(name[-1]) in EXT2:
            size, _ = ext2_super(dst, (start+4)*MIB)
            assert size == (length-4)*MIB
            path = temp/'mounted-ext2'
            with path.open('x+b') as check:
                copy_range(dst, check, (start+4)*MIB, 0, size)
                check.truncate(size)
            check_ext2(path, f'Packed {name}', logs)
            path.unlink()


def build_profile(original, image, source):
    src_size, count, files = struct.unpack_from('<QII', original, 16)
    assert original[:8] == b'PSBBN05\0' and src_size == 7*2**30 and files == 2
    assert struct.unpack_from('<II', original, 8) == (len(original)-16,zlib.crc32(original[16:]))
    assert len(original) == 32+count*12+16
    ranges = set()
    for i in range(count):
        lba, sectors, crc = struct.unpack_from('<III', original, 32+i*12)
        assert zlib.crc32(read_at(source,lba*SECTOR,sectors*SECTOR)) == crc
        for _, start, length, old, prior in LAYOUT:
            relative = lba-old*2048
            if length == prior and 0 <= relative and relative+sectors <= length*2048:
                ranges.add((start*2048+relative,sectors))
                break
    for name, start, length, _, _ in LAYOUT:
        ranges.add((start*2048,2))
        if name.startswith('__linux.'):
            ranges.add(((start+4)*2048,8))
            ranges.add(((start+length)*2048-8,8))
    ranges.add((COMPACT_SECTORS-32,32))
    assert 0 < len(ranges) <= 128
    samples = []
    for start, count in sorted(ranges):
        assert 0 < count <= 64 and start+count <= COMPACT_SECTORS
        samples.append((start,count,zlib.crc32(read_at(image,start*SECTOR,count*SECTOR))))
    body = struct.pack('<QII',SIZE,len(samples),2)
    body += b''.join(struct.pack('<III',*sample) for sample in samples) + original[-16:]
    return b'PSBBN05\0'+struct.pack('<II',len(body),zlib.crc32(body))+body, samples


def verify_archive(path, members, pins, samples):
    with zipfile.ZipFile(path) as archive:
        assert set(archive.namelist()) == {IMAGE, *members}
        for name, data in members.items():
            assert archive.read(name) == data
        with archive.open(IMAGE) as img:
            assert archive.getinfo(IMAGE).file_size == SIZE
            assert hashlib.file_digest(img,'sha256').hexdigest() == pins[IMAGE]
        with archive.open(IMAGE) as img:
            for lba, count, crc in samples:
                assert zlib.crc32(read_at(img,lba*SECTOR,count*SECTOR)) == crc


def package(base, work, dist, temp):
    base_receipt = json.loads((work/'v06-package-receipt.json').read_text())
    prior = base_receipt['members']
    assert prior[IMAGE] == '04e4aca00652ef3e061557bd8b0f7671d43359aaf5adecf85811be09620c0155'
    assert (base/IMAGE).stat().st_size == 7*2**30
    launcher = json.loads((work/'receipt.json').read_text())
    assert launcher['sectors'] == COMPACT_SECTORS
    files = {'NEXUS-MMCE.ELF':checked(work/'NEXUS-MMCE.ELF',launcher['elf_sha256']),
             'READ-ME-FIRST.md':Path(__file__).with_name('COMPACT-CARD.md').read_bytes()}
    for name,pin in prior.items():
        if name.startswith('licenses/'):
            files[name] = checked(base/name,pin)
    target = dist/NAME
    pending = target.with_suffix('.pending')
    if target.exists() or pending.exists():
        raise FileExistsError(target)
    try:
        with (base/IMAGE).open('rb') as src, (temp/'compact.img').open('x+b') as dst, (work/'ext2.log').open('wb') as logs:
            assert hashlib.file_digest(src,'sha256').hexdigest() == prior[IMAGE]
            assemble(src,dst,temp,logs)
            check_layout(src,dst,logs,temp)
            files[PROFILE], samples = build_profile(checked(base/PROFILE,prior[PROFILE]),dst,src)
            dst.seek(0)
            image_hash = hashlib.sha256()
            with zipfile.ZipFile(pending,'x',zipfile.ZIP_DEFLATED,compresslevel=3) as archive:
                with archive.open(IMAGE,'w',force_zip64=True) as image:
                    for data in chunks(dst):
                        image_hash.update(data)
                        image.write(data)
                assert dst.tell() == SIZE
                pins = {IMAGE:image_hash.hexdigest(), **{key:sha(data) for key,data in files.items()}}
                files['SHA256SUMS.txt'] = ''.join(f'{pin}  {name}\n' for name,pin in pins.items()).encode()
                for name,data in files.items():
                    archive.writestr(name,data)
        verify_archive(pending,files,pins,samples)
        with pending.open('rb') as archive:
            zip_hash = hashlib.file_digest(archive,'sha256').hexdigest()
        receipt = dict(package=NAME,sha256=zip_hash,bytes=pending.stat().st_size,members=pins,
                       image_bytes=SIZE,samples=len(samples),layout=LAYOUT,hardware_tested=False)
        (work/'package-receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
        pending.rename(target)
        print(f'{NAME} {zip_hash}. Verified {len(samples)} boot samples.')
    finally:
        pending.unlink(missing_ok=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('work', type=Path)
    parser.add_argument('dist', type=Path)
    parser.add_argument('--stage', type=Path, help='filesystem supporting sparse regular files')
    args = parser.parse_args()
    with TemporaryDirectory(dir=args.stage,prefix='mmce-4g-') as directory:
        package(args.base,args.work,args.dist,Path(directory))
