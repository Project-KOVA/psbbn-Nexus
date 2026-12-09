"""Exercise scan, migration and rollback using ordinary files in WSL."""
import json
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT/'build'
OUT = BUILD/'sony-movie-refresh-v01'
sys.path.insert(0,str(ROOT/'tools/installer'))
from combine_preview_volume import FixtureVolume, add_directories, align_fixture_heap, checksum
from fixture_v04 import apa, boot_checksums


def main(work, receipt, psms=(), mp4_cover=None):
    os.environ['ASAN_OPTIONS']='detect_leaks=0'
    flags=['-fsanitize=address,undefined','-no-pie']
    cli = ROOT/'ui/appearance/build/nexus-integrated-v01/sqlite2/sqlite'
    sql_objects = sorted((BUILD/'mp3-v02/sqlite-host').glob('*.o'))
    sources = ['src/media/movie_refresh.c','src/media/movie_probe.c','src/discovery/exfat.c',
               'src/discovery/catalog.c','src/discovery/layout.c']
    worker = work/'refresh'
    subprocess.run(['gcc',*flags,'-Wall','-Wextra','-Werror','-O2','-DNX_MOVIE_HOST','-DNX_PATH_ONLY',
                    '-DINTPTR_TYPE=long','-Iinclude','-Ibuild/stock-refresh-v01/ps2/sqlite2',
                    *sources,*sql_objects,'-o',worker],cwd=ROOT,check=True)
    subprocess.run(['gcc','-Wall','-Wextra','-Werror','-O2','ui/appearance/test_stock_refresh.c','-o',work/'check-ui'],cwd=ROOT,check=True)
    subprocess.run([work/'check-ui'],check=True)
    # The player's o32 allocation-overflow guard is constant false on a 64-bit host.
    subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-Wno-type-limits','tools/media/check_movie_info.c',
                    '-ldl','-o',work/'check-info'],cwd=ROOT,check=True)
    subprocess.run([work/'check-info'],check=True)
    db = work/'movie.db'
    shutil.copyfile(BUILD/'media-hdd-v01/movie-staged.db',db)
    entries = work/'entries'
    cover = work/'Motion.psm'
    with (BUILD/'media-hdd-v01/nexus.psm').open('rb') as f:
        cover.write_bytes(f.read(66768))
    original = (BUILD/'mp4-direct-v01/Motion.mp4').read_bytes()
    sample = OUT/'Color Test.mp4'
    if not sample.exists():
        subprocess.run(['ffmpeg','-v','error','-nostdin','-n','-f','lavfi','-i','testsrc=size=320x240:rate=30:duration=4',
                        '-f','lavfi','-i','sine=frequency=660:sample_rate=48000:duration=4','-pix_fmt','yuv420p',
                        '-c:v','mpeg4','-tag:v','mp4v','-bf','0','-g','15','-b:v','650k','-c:a','aac',
                        '-profile:a','aac_low','-ac','2','-b:a','96k','-movflags','+faststart',sample],check=True)
    second_clip=sample.read_bytes()
    disk = work/'disk.img'
    seed = align_fixture_heap((BUILD/'mp3-v02/music.exfat').read_bytes())
    # Retain the real linked APA header chain. File payloads are unnecessary
    # outside the synthetic exFAT volume.
    with (BUILD/'movie-collection-v01/mp4-review/appearance.img').open('rb') as base, disk.open('wb') as f:
        at=0
        while True:
            base.seek(at); header=bytearray(base.read(1024))
            if not at:
                offset=struct.unpack_from('<I',header,486)[0]*512
                struct.pack_into('<I',header,490,len(seed)//512)
                apa(header)
            f.seek(at); f.write(header)
            at=struct.unpack_from('<I',header,8)[0]*512
            if not at: break
        f.truncate(offset+len(seed))

    def volume(files):
        data=add_directories(seed,{'Movies':files})
        fs=FixtureVolume(data)
        movies,= [row for _,row in fs.rows(fs.root) if row[0]==0x85 and
                  row[66:66+2*row[35]].decode('utf-16le')=='Movies']
        for at,row in fs.rows(struct.unpack_from('<I',movies,52)[0]):
            if row[66:66+2*row[35]].decode('utf-16le')=='Motion.mp4':
                # 2024-02-29 13:07:05, including the exFAT odd-second increment.
                struct.pack_into('<I',data,at+8,(44<<25)|(2<<21)|(29<<16)|(13<<11)|(7<<5)|2)
                data[at+20]=100
                struct.pack_into('<H',data,at+2,checksum(data[at:at+len(row)],16,(2,3)))
        for at in (0,12*512): struct.pack_into('<Q',data,at+64,offset//512)
        boot_checksums(data)
        with disk.open('r+b') as f:
            f.seek(offset); f.write(data)

    def query(sql):
        return subprocess.check_output([cli,db,sql],text=True).strip()

    def scan(counts,updated=0):
        raw=subprocess.check_output([worker,'refresh-ui',db,entries,disk,cover])
        events=list(struct.iter_unpack('<4I',raw))
        assert (9,*counts) in events and (10,updated,0,0) in events,events
        assert [n for kind,n,_,_ in events if kind==1]==[10,25,75,90]

    stock=query('select title,uri from sce_movie order by uri;')
    # Install the previous release's first-boot sample exactly as it did on the console.
    subprocess.run(['gcc',*flags,'-O2','-DNX_MOVIE_REGISTER_HOST','-DINTPTR_TYPE=long',
                    '-Ibuild/stock-refresh-v01/ps2/sqlite2','src/media/movie_register.c',
                    *sql_objects,'-o',work/'old-register'],cwd=ROOT,check=True)
    subprocess.run([work/'old-register',db],check=True)
    before=db.read_bytes()
    subprocess.run([worker],check=True)
    assert db.read_bytes()==before
    second="Clip's two.MP4"
    pair=[('Motion.mp4',original),('Nested',[(second,second_clip)])]
    unsupported=original.replace(b'mp4v',b'avc1')
    volume(pair+[('Other.mp4',unsupported)])
    scan((1,0,1))
    assert query("select count(*) from sce_movie where title='Motion.mp4'")== '1'
    assert query("select create_date from sce_movie where title='Motion.mp4'")=='20240229130705'
    assert query("select count(*) from NexusMovieFile")== '2'
    row=query("select slot from NexusMovieFile where path like '%Nested/%'")
    entry=entries/f'nxv-{int(row):08}.psm'
    record=entry.read_bytes()
    magic,serial,size,modified,crc,path=struct.unpack('<4sIQQI192s',record[-220:])
    assert magic==b'NXV1' and size==len(second_clip) and crc==zlib.crc32(second_clip[:4096])
    assert path.rstrip(b'\0').decode()=='Movies/Nested/'+second
    assert record[80:144].rstrip(b'\0').decode()==second and len(record)==66768+8+220
    assert struct.unpack_from('<4si',record,66768)==(b'NXI1',4)
    assert query("select count(*) from sce_movie where album_name='HDD Movies' and content_type=260 and create_date=20261203000101")=='0'
    query("update sce_movie set create_date=20261203000101 where uri in (select uri from NexusMovieFile)")
    codec=BUILD/'movie-collection-v01/codecs-host'
    decoder=work/'check-playback'
    subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror','-Iinclude','-Isrc/media','-I'+str(codec/'include'),
                    '-DNX_PATH_ONLY','tools/media/check_movie_mp4.c','src/media/movie_mp4.c',
                    'src/discovery/exfat.c','src/discovery/layout.c','src/discovery/catalog.c','-L'+str(codec/'lib'),
                    '-lavformat','-lavcodec','-lavutil','-lm','-o',decoder],cwd=ROOT,check=True)
    subprocess.run([decoder,disk,path.rstrip(b'\0').decode(),'/dev/null','/dev/null','120','192000'],check=True)
    scan((0,0,1))
    assert query("select slot from NexusMovieFile where path like '%Nested/%'")==row
    assert query("select create_date from sce_movie where title='Motion.mp4'")=='20240229130705'
    assert query("select count(*) from sce_movie where uri in (select uri from NexusMovieFile) and create_date=20261203000101")=='0'
    volume(pair); scan((0,0,0))
    catalog=query("select title,uri,create_date from sce_movie order by uri")
    saved_files={file.name:file.read_bytes() for file in entries.iterdir()}
    entry.unlink()
    hidden_cover=cover.with_suffix('.backup')
    cover.rename(hidden_cover)
    assert subprocess.run([worker,'refresh-ui',db,entries,disk,cover],stdout=subprocess.DEVNULL).returncode
    assert query("select title,uri,create_date from sce_movie order by uri")==catalog
    assert not entry.exists()
    hidden_cover.rename(cover)
    scan((0,0,0),1)
    assert query("select title,uri,create_date from sce_movie order by uri")==catalog
    assert {file.name:file.read_bytes() for file in entries.iterdir()}==saved_files
    subprocess.run([decoder,disk,path.rstrip(b'\0').decode(),'/dev/null','/dev/null','120','192000'],check=True)
    scan((0,0,0))

    template = cover.read_bytes()
    if mp4_cover:
        cover_data = mp4_cover.read_bytes()
    else:
        colored = bytearray(template)
        colored[208] ^= 1
        cover_data = colored + struct.pack('<4sQII',b'NXC1',len(second_clip),
                                          zlib.crc32(second_clip[:4096]),zlib.crc32(colored[208:]))
    assert len(cover_data)==66768+20
    assert struct.unpack('<4sQII',cover_data[66768:]) == (
        b'NXC1',len(second_clip),zlib.crc32(second_clip[:4096]),zlib.crc32(cover_data[208:66768]))
    cover_name = second+'.nxcover'

    def scan_cover(data, updated):
        volume([('Motion.mp4',original),('Nested',[(cover_name,bytes(data)),(second,second_clip)])])
        scan((0,0,0),updated)
        assert query("select title,uri,create_date from sce_movie order by uri")==catalog
        assert entry.read_bytes()[-220:]==record[-220:]

    scan_cover(cover_data,1)
    assert entry.read_bytes()[208:66768]==cover_data[208:66768]
    artwork_time=entry.stat().st_mtime_ns
    scan_cover(cover_data,0)
    assert entry.stat().st_mtime_ns==artwork_time
    replaced=bytearray(cover_data)
    replaced[208]^=2
    struct.pack_into('<I',replaced,66784,zlib.crc32(replaced[208:66768]))
    scan_cover(replaced,1)
    assert entry.read_bytes()[208:66768]==replaced[208:66768]
    replaced[66780]^=1
    scan_cover(replaced,1)
    assert entry.read_bytes()==record
    scan_cover(cover_data,1)
    corrupt=bytearray(cover_data)
    corrupt[208]^=1
    scan_cover(corrupt,1)
    assert entry.read_bytes()==record
    scan_cover(cover_data,1)
    volume(pair); scan((0,0,0),1)
    assert entry.read_bytes()==record

    changed=second_clip+struct.pack('>I4s',8,b'free')
    volume([('Nested',[(second,changed)])]); scan((0,1,0),1)
    assert not entry.exists()
    stable=query("select path,slot,signature from NexusMovieFile")
    # Abort publication after the new immutable file has been staged.
    query("CREATE TRIGGER inject_failure BEFORE INSERT ON sce_movie BEGIN SELECT RAISE(ABORT,'test'); END;")
    volume(pair)
    assert subprocess.run([worker,'refresh-ui',db,entries,disk,cover],stdout=subprocess.DEVNULL).returncode
    assert query("select path,slot,signature from NexusMovieFile")==stable
    query("DROP TRIGGER inject_failure;")
    with disk.open('r+b') as f: f.seek(offset); f.write(bytes(512))
    assert subprocess.run([worker,'refresh-ui',db,entries,disk,cover],stdout=subprocess.DEVNULL).returncode
    assert query("select path,slot,signature from NexusMovieFile")==stable
    volume([]); scan((0,1,0))
    assert query('select title,uri from sce_movie order by uri;')==stock and not list(entries.iterdir())
    if psms:
        thumb_start, header_size = 208, 66768
        clips = [(f'Clip {i}.psm', psm.read_bytes()) for i, psm in enumerate(psms, 1)]
        clip = clips[0][1]
        malformed=bytearray(clip)
        malformed[header_size]=255
        unusual_cover = bytearray(clip)
        unusual_cover[179] ^= 1
        volume([('Nested',clips),('Invalid.psm',bytes(malformed)),('Other Cover.psm',bytes(unusual_cover))])
        scan((len(clips)+1,0,1))

        def movie_slot(path):
            return query(f"select slot from NexusMovieFile where path='{path}'")

        template = cover.read_bytes()
        slot = movie_slot('Movies/Nested/Clip 1.psm')
        alias=entries/f'nxv-{int(slot):08}.psm'
        original_alias=alias.read_bytes()
        assert original_alias[thumb_start:header_size] == clip[thumb_start:header_size]
        assert original_alias[thumb_start:header_size] != template[thumb_start:header_size]
        other_slot = movie_slot('Movies/Other Cover.psm')
        fallback = (entries/f'nxv-{int(other_slot):08}.psm').read_bytes()
        assert fallback[thumb_start:header_size] == template[thumb_start:header_size]

        # Reproduce an intact RC8 catalog entry with the previous stock cover.
        catalog = query("select title,uri,create_date from sce_movie order by uri")
        alias.write_bytes(original_alias[:thumb_start] + template[thumb_start:] +
                          original_alias[header_size:header_size+8] + original_alias[-220:])
        scan((0,0,1),1)
        assert query("select title,uri,create_date from sce_movie order by uri") == catalog
        assert alias.read_bytes() == original_alias
        alias.unlink()
        scan((0,0,1),1)
        assert movie_slot('Movies/Nested/Clip 1.psm') == slot
        assert alias.read_bytes()==original_alias
        magic,_,size,_,crc,path=struct.unpack('<4sIQQI192s',alias.read_bytes()[-220:])
        assert (magic,size,crc,path.split(b'\0',1)[0])==(b'NXV1',len(clip),zlib.crc32(clip[:4096]),b'Movies/Nested/Clip 1.psm')
        # The callbacks use real exFAT and POSIX I/O. The unrelated GS types
        # only need declarations while compiling the target source on the host.
        gs=work/'linux/ps2/dev.h'
        gs.parent.mkdir(parents=True)
        gs.write_text('struct ps2_dispfb { int fbp,fbw,psm,dbx,dby; };\n'
                      'struct ps2_image { void *ptr; int fbp,fbw,psm,x,y,w,h; };\n'
                      '#define PS2IOC_LOADIMAGE 0\n#define PS2IOC_STOREIMAGE 1\n')
        bridge=work/'check-psm-stream'
        subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror','-ffunction-sections','-fdata-sections','-I'+str(work),
                        '-Iinclude','-DNX_PATH_ONLY','tools/media/check_psm_stream.c','src/discovery/exfat.c',
                        'src/discovery/layout.c','src/discovery/catalog.c','-Wl,--gc-sections','-o',bridge],cwd=ROOT,check=True)
        for (name, source), psm in zip(clips, psms, strict=True):
            path = 'Movies/Nested/'+name
            clip_slot = movie_slot(path)
            generated = (entries/f'nxv-{int(clip_slot):08}.psm').read_bytes()
            assert generated[thumb_start:header_size] == source[thumb_start:header_size]
            if clip_slot != slot:
                assert generated[thumb_start:header_size] != original_alias[thumb_start:header_size]
            subprocess.run([bridge,disk,path,psm.resolve()],check=True)
        entry_times = {file.name:file.stat().st_mtime_ns for file in entries.iterdir()}
        scan((0,0,1))
        assert {file.name:file.stat().st_mtime_ns for file in entries.iterdir()} == entry_times
        volume([]); scan((0,len(clips)+1,0))
    receipt.write_text(json.dumps(dict(migration=True, nested_mp4=True, unsupported_skipped=True,
        cached_repeat=True,missing_entry_repaired=True,replacement=True,removal=True,
        read_failure=True,interrupted_publication=True,
        stock_rows_preserved=True,stock_dialog=True,second_clip_frames=120,duration_seconds=4,
        legacy_date_updated=True,psm_catalog_checked=bool(psms),psm_stream_checked=bool(psms),
        psm_artwork_checked=len(psms),psm_artwork_migration=bool(psms),
        psm_artwork_fallback=bool(psms),psm_unchanged_artwork_reused=bool(psms),
        mp4_cover_migration=True,mp4_cover_replacement=True,mp4_cover_fallback=True,
        orbit_mp4_cover_input=mp4_cover is not None,
        physical_tested=False),indent=2)+'\n')
    print('Movie refresh catalog, selected record, rollback and stock dialog checks passed.')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--receipt',type=Path,default=OUT/'scan-check.json')
    parser.add_argument('--psm',type=Path,action='append',default=[])
    parser.add_argument('--mp4-cover',type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        main(Path(tmp), args.receipt, args.psm, args.mp4_cover)
