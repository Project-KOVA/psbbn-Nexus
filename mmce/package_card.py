"""Assemble and verify a ZIP64 card package without staging a full image on disk."""
import argparse
import gzip
import hashlib
import json
import struct
from pathlib import Path
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / 'build/card-test-v01'
SIZE = 7 * 1024**3
BLOCK = 65536
SPAN = 532676608
STARTS = (4299161600, 4836032512)
CARD_SHA = '0cedc28cc0a3e442789b0b246253d61c7fd6d9928c50808a9833f39d7b32b31c'
PROFILE_SHA = 'a288acd99018a87c134d738846a8fa0bdabde70687bb4d5d25634fd885782759'
DUAL_SHA = '5947a37a6e3a1b002a0f2b5bf7102a93af050ee17fd4f9aebc5fc617cfd8776d'
CARD_ELF_SHA = '41a41a354d30dfe28385912a9feadd37fddaaacc1f70b3a802b0373cf905b16b'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def chunks(file, size=4*1024**2):
    while data := file.read(size):
        yield data


def new_blocks(patch, starts=STARTS, span=SPAN, regions=None):
    if regions is None:
        regions = [(start,span) for start in starts]
    previous = -1
    while header := patch.read(8):
        offset, = struct.unpack('<Q', header)
        assert offset % BLOCK == 0 and offset > previous
        assert any(start <= offset and offset+BLOCK <= start+length for start,length in regions)
        data = patch.read(BLOCK)
        assert len(data) == BLOCK
        previous = offset
        yield offset, data


def update_profile(profile, original, blocks, size=SIZE):
    count, files = struct.unpack_from('<II', profile, 24)
    assert profile[:8] == b'PSBBN05\0' and len(profile) == 32+12*count+16 and files == 2
    assert struct.unpack_from('<Q', profile, 16)[0] == size
    samples = []
    for i in range(count):
        at = 32+i*12
        lba, sectors, crc = struct.unpack_from('<III', profile, at)
        start, end = lba*512, (lba+sectors)*512
        assert 0 < sectors <= 64 and end <= size
        original.seek(start)
        data = bytearray(original.read(end-start))
        assert zlib.crc32(data) == crc
        for pos in range(start//BLOCK*BLOCK, end, BLOCK):
            if pos in blocks:
                a, b = max(start,pos), min(end,pos+BLOCK)
                data[a-start:b-start] = blocks[pos][a-pos:b-pos]
        crc = zlib.crc32(data)
        struct.pack_into('<I', profile, at+8, crc)
        samples.append((start,end,crc))
    struct.pack_into('<I', profile, 12, zlib.crc32(profile[16:]))
    return samples


def build(card, reference, target):
    pending = target.with_suffix('.pending')
    if target.exists() or pending.exists():
        raise FileExistsError('Choose a new package name')
    profile = bytearray((card/'real-checks.bin').read_bytes())
    assert sha(profile) == PROFILE_SHA and (card/'psbbn.img').stat().st_size == SIZE
    dual = (ROOT/'build/dev9-pilot-v01/nexus-mmce-dual.elf').read_bytes()
    control = (ROOT/'build/card-checkpoint-v01/nexus-mmce-card.elf').read_bytes()
    assert sha(dual) == DUAL_SHA and sha(control) == CARD_ELF_SHA
    with gzip.open(WORK/'system-blocks.gz','rb') as stream:
        changes = dict(new_blocks(stream))
    source_hash, image_hash = hashlib.sha256(), hashlib.sha256()
    files = {'NEXUS-MMCE.ELF': dual, 'comparison/NEXUS-CARD-ONLY.ELF': control,
             'READ-ME-FIRST.md': (ROOT/'mmce/CARD-TEST.md').read_bytes(),
             'licenses/MMCE-VENDOR.md': (reference/'VENDOR.md').read_bytes()}
    for license in [*(reference/'licenses').glob('*.txt'), ROOT/'licenses/Linux-COPYING']:
        files['licenses/'+license.name] = license.read_bytes()
    img_name = 'PSBBN/psbbn.img'
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        with (card/'psbbn.img').open('rb') as src, zipfile.ZipFile(pending,'x',zipfile.ZIP_DEFLATED,compresslevel=6) as out:
            samples = update_profile(profile,src,changes)
            files['PSBBN/real-checks.bin'] = profile
            src.seek(0)
            with out.open(img_name, 'w', force_zip64=True) as image:
                pos = 0
                for raw in chunks(src):
                    source_hash.update(raw)
                    if any(pos < s+SPAN and pos+len(raw)>s for s in STARTS):
                        raw = bytearray(raw)
                        for off in range(pos,pos+len(raw),BLOCK):
                            if off in changes:
                                raw[off-pos:off-pos+BLOCK] = changes.pop(off)
                    image.write(raw)
                    image_hash.update(raw)
                    pos += len(raw)
            assert not changes and pos == SIZE and source_hash.hexdigest() == CARD_SHA
            hashes = {img_name:image_hash.hexdigest(), **{name:sha(value) for name,value in files.items()}}
            files['SHA256SUMS.txt'] = ''.join(f'{v}  {k}\n' for k,v in hashes.items()).encode()
            for name, data in files.items():
                out.writestr(name, data)
        with zipfile.ZipFile(pending) as archive:
            assert set(archive.namelist()) == {img_name,*files} and archive.getinfo(img_name).file_size == SIZE
            for name, data in files.items():
                assert archive.read(name) == data, name
            # Recheck the actual profile sectors in the independently decompressed image.
            with archive.open(img_name) as stream:
                readback = hashlib.sha256()
                seen = [0]*len(samples)
                pos = 0
                for chunk in chunks(stream):
                    readback.update(chunk)
                    for i,(start,end,crc) in enumerate(samples):
                        a,b = max(pos,start),min(pos+len(chunk),end)
                        if b>a:
                            seen[i] = zlib.crc32(chunk[a-pos:b-pos], seen[i])
                    pos += len(chunk)
                assert pos == SIZE and readback.hexdigest() == hashes[img_name]
                assert seen == [s[2] for s in samples]
        with pending.open('rb') as stream:
            digest = hashlib.file_digest(stream,'sha256').hexdigest()
        receipt = dict(package=target.name, package_sha256=digest, bytes=pending.stat().st_size,
                       members=hashes, base_sha256=CARD_SHA, samples_verified=len(samples),
                       filesystems=json.loads((WORK/'filesystems.json').read_text()), hardware_tested=False)
        (WORK/'package-receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
        pending.rename(target)
        print(target, digest, receipt['bytes'], flush=True)
    finally:
        pending.unlink(missing_ok=True)


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('card',type=Path,help='Pinned clean MMCE v10 PSBBN directory')
    p.add_argument('reference',type=Path,help='MMCE source directory with upstream notices')
    p.add_argument('target',type=Path)
    args=p.parse_args()
    build(args.card,args.reference,args.target)
