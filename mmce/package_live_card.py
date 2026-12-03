"""Stream the complete Nexus MMCE saved-library package from the verified v01 image."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import zipfile
import zlib
from package_card import BLOCK, SIZE, WORK as ORIGINAL, chunks, new_blocks, sha, update_profile


def build(base, target, version='v05'):
    if base.is_file():
        with zipfile.ZipFile(base) as archive:
            build_package(zipfile.Path(archive), target, version)
    else:
        build_package(base, target, version)


def build_package(base, target, version):
    async_refresh = version in ('v08','v08-4g')
    work = ORIGINAL.parent / ('live-library-v08' if async_refresh else 'live-library-' + version)
    launcher = ORIGINAL.parent / 'live-library-v05'
    previous = launcher if version == 'v06' else ORIGINAL
    size = SIZE
    block_options = {}
    delta = 'dashboard-blocks.gz'
    guide = 'REFRESH-V06.md' if version == 'v06' else 'LIVE-LIBRARY.md'
    previous_receipt = 'package-receipt.json'
    if version in ('v09-4g','v10-4g','v11-4g','v12-4g','v13-4g','v14-4g','v15-4g','music-recovery-4g'):
        from stage_refresh_controls import START, SPAN
        launcher = ORIGINAL.parent / 'compact-card-v07'
        previous = ORIGINAL.parent / 'live-library-v08'
        previous_receipt = 'v08-4g-package-receipt.json'
        size = 4*1024**3
        block_options = dict(starts=(START,), span=SPAN)
        guide = 'REFRESH-V09.md'
        if version == 'v10-4g':
            previous = ORIGINAL.parent / 'live-library-v09-4g'
            previous_receipt = 'package-receipt.json'
            guide = 'REFRESH-V10.md'
        if version == 'v11-4g':
            launcher = work
            previous = ORIGINAL.parent / 'live-library-v10-4g'
            previous_receipt = 'package-receipt.json'
            guide = 'FAST-BOOT-V11.md'
        if version == 'v12-4g':
            launcher = previous = ORIGINAL.parent / 'live-library-v11-4g'
            previous_receipt = 'package-receipt.json'
            guide = 'REFRESH-V12.md'
        if version == 'v13-4g':
            launcher = ORIGINAL.parent / 'live-library-v11-4g'
            previous = ORIGINAL.parent / 'live-library-v12-4g'
            previous_receipt = 'package-receipt.json'
            block_options = dict(regions=((2052<<20,508<<20),(START,SPAN)))
            guide = 'REFRESH-V13.md'
        if version == 'v14-4g':
            launcher = ORIGINAL.parent / 'live-library-v11-4g'
            previous = ORIGINAL.parent / 'live-library-v13-4g'
            previous_receipt = 'package-receipt.json'
            guide = 'SOUND-V14.md'
        if version == 'v15-4g':
            launcher = work
            previous = ORIGINAL.parent / 'live-library-v14-4g'
            previous_receipt = 'package-receipt.json'
            block_options = dict(regions=((2052<<20,508<<20),(START,SPAN)))
            guide = 'FAST-BOOT-V15.md'
        if version == 'music-recovery-4g':
            launcher = previous = ORIGINAL.parent / 'live-library-v15-4g'
            previous_receipt = 'package-receipt.json'
            block_options = dict(regions=((2052<<20,508<<20),(START,SPAN)))
            guide = 'MUSIC-RECOVERY.md'
    if async_refresh:
        from stage_async_refresh import REGIONS
        if version == 'v08-4g':
            launcher = previous = ORIGINAL.parent / 'compact-card-v07'
            size = 4*1024**3
        else:
            previous = ORIGINAL.parent / 'live-library-v06'
        start, span, _ = REGIONS[version]
        block_options = dict(starts=(start,),span=span)
        delta = f'{version}-blocks.gz'
        guide = 'REFRESH-V08.md'
    receipt = json.loads((previous/previous_receipt).read_text())
    members = receipt['members']
    files = {'NEXUS-MMCE.ELF':(launcher/'NEXUS-MMCE.ELF').read_bytes(),
             'READ-ME-FIRST.md':Path(__file__).with_name(guide).read_bytes()}
    assert sha(files['NEXUS-MMCE.ELF']) == json.loads((launcher/'receipt.json').read_text())['elf_sha256']
    if version == 'v11-4g':
        diagnostic = (base/'NEXUS-MMCE.ELF').read_bytes()
        assert sha(diagnostic) == members['NEXUS-MMCE.ELF']
        files['diagnostics/NEXUS-MMCE-DIAGNOSTIC.ELF'] = diagnostic
    if version in ('v12-4g','v13-4g','v14-4g','music-recovery-4g'):
        for name in ('NEXUS-MMCE.ELF','diagnostics/NEXUS-MMCE-DIAGNOSTIC.ELF'):
            data = (base/name).read_bytes()
            assert sha(data) == members[name]
            files[name] = data
    if version == 'v15-4g':
        diagnostic = 'diagnostics/NEXUS-MMCE-DIAGNOSTIC.ELF'
        files[diagnostic] = (base/diagnostic).read_bytes()
        assert sha(files[diagnostic]) == members[diagnostic]
        assert sha((base/'NEXUS-MMCE.ELF').read_bytes()) == members['NEXUS-MMCE.ELF']
    for name,pin in members.items():
        if name.startswith('licenses/'):
            files[name]=(base/name).read_bytes()
            assert sha(files[name])==pin
    profile=bytearray((base/'PSBBN/real-checks.bin').read_bytes())
    assert sha(profile)==members['PSBBN/real-checks.bin']
    with gzip.open(work/delta,'rb') as stream:
        blocks=dict(new_blocks(stream,**block_options))
    original=hashlib.sha256()
    assembled=hashlib.sha256()
    image='PSBBN/psbbn.img'
    pending=target.with_suffix('.pending')
    if target.exists() or pending.exists():
        raise FileExistsError('Choose an unused package name')
    try:
        with (base/image).open('rb') as src, zipfile.ZipFile(pending,'x',zipfile.ZIP_DEFLATED,compresslevel=3) as archive:
            samples=update_profile(profile,src,blocks,size)
            files['PSBBN/real-checks.bin']=profile
            src.seek(0)
            pos=0
            with archive.open(image,'w',force_zip64=True) as dst:
                for data in chunks(src):
                    original.update(data)
                    modified=None
                    for off in range(pos,pos+len(data),BLOCK):
                        block=blocks.pop(off,None)
                        if block is not None:
                            if modified is None:modified=bytearray(data)
                            modified[off-pos:off-pos+BLOCK]=block
                    if modified is not None:data=modified
                    assembled.update(data);dst.write(data);pos+=len(data)
            assert pos==size and not blocks and original.hexdigest()==members[image]
            pins={image:assembled.hexdigest(),**{k:sha(v) for k,v in files.items()}}
            files['SHA256SUMS.txt']=''.join(f'{pin}  {name}\n' for name,pin in pins.items()).encode()
            for name,data in files.items():archive.writestr(name,data)
        with zipfile.ZipFile(pending) as archive:
            assert set(archive.namelist())=={image,*files}
            for name,data in files.items():assert archive.read(name)==data
            seen=[0]*len(samples)
            pos=0
            readback=hashlib.sha256()
            with archive.open(image) as restored:
                for data in chunks(restored):
                    for i,(start,end,_) in enumerate(samples):
                        a,b=max(start,pos),min(end,pos+len(data))
                        if b>a:seen[i]=zlib.crc32(data[a-pos:b-pos],seen[i])
                    pos+=len(data);readback.update(data)
            assert pos==size and readback.hexdigest()==pins[image]
            assert seen==[crc for _,_,crc in samples]
        with pending.open('rb') as f: archive_sha=hashlib.file_digest(f,'sha256').hexdigest()
        result=dict(package=target.name,sha256=archive_sha,bytes=pending.stat().st_size,
                    samples=len(samples),members=pins,hardware_tested=False)
        receipt_name = f'{version}-package-receipt.json' if async_refresh else 'package-receipt.json'
        (work/receipt_name).write_text(json.dumps(result,indent=2)+'\n')
        pending.rename(target)
        print(target,archive_sha)
    finally:
        pending.unlink(missing_ok=True)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('base_folder',type=Path)
    p.add_argument('target',type=Path)
    p.add_argument('--version',choices=('v05','v06','v08','v08-4g','v09-4g','v10-4g','v11-4g','v12-4g','v13-4g','v14-4g','v15-4g','music-recovery-4g'),default='v05')
    args=p.parse_args()
    build(args.base_folder,args.target,args.version)
