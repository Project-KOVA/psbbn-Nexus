"""Real SQLite 2/ISO/exFAT/catalog integration on sparse ordinary host files."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT=Path(__file__).resolve().parents[2]
OUT=Path(os.environ.get('NEXUS_LIBRARY_TEST_OUT',str(ROOT/'build/library-launch-v01/host')))
sys.path.insert(0,str(ROOT/'tools/discovery'))
from fixture_v04 import boot_checksums, headers, seed_volume, EXFAT, SIZE, checksum
from jacket_fixture import directory_set

def record(name,sector,size,flags=0):
    data=bytearray(33+len(name)+(len(name)%2==0));data[0]=len(data)
    data[2:10]=struct.pack('<I',sector)+struct.pack('>I',sector)
    data[10:18]=struct.pack('<I',size)+struct.pack('>I',size)
    data[25]=flags;data[28:32]=b'\1\0\0\1';data[32]=len(name);data[33:33+len(name)]=name
    return data

def iso(game_id):
    data=bytearray(65536);data[16*2048:16*2048+7]=b'\1CD001\1'
    data[16*2048+80:16*2048+88]=struct.pack('<I',32)+struct.pack('>I',32)
    data[16*2048+128:16*2048+132]=b'\0\10\10\0'
    row=record(b'\0',20,2048,2);data[16*2048+156:16*2048+156+len(row)]=row
    data[17*2048:17*2048+7]=b'\xffCD001\1'
    cnf=f'BOOT2 = cdrom0:\\{game_id};1\r\n'.encode();row=record(b'SYSTEM.CNF;1',21,len(cnf))
    data[20*2048:20*2048+len(row)]=row;data[21*2048:21*2048+len(cnf)]=cnf
    return data

def fill_saved_catalog(data, target):
    count, row_bytes = struct.unpack_from('<II', data, 32)
    next_id, = struct.unpack_from('<Q', data, 24)
    rows_end = 64 + count * row_bytes
    header = bytearray(data[:64])
    rows = bytearray(data[64:rows_end])
    strings = bytearray(data[rows_end:])
    # Long missing entries exercise the on-disk byte limit as well as row count.
    for row_id in range(next_id, next_id + target - count):
        prefix = (f'DVD/{row_id:04}/' + ('a' * 200 + '/') * 4).encode()
        offsets = []
        for value in (prefix.ljust(1019, b'a') + b'.iso', b'T' * 255, b'I' * 15, b'B' * 255):
            offsets.append(len(strings))
            strings.extend(value + b'\0')
        rows.extend(struct.pack('<QQQ7I12x', row_id, 0, 0, *offsets, 2, 0, 2))
    struct.pack_into('<Q', header, 24, next_id + target - count)
    struct.pack_into('<III', header, 32, target, row_bytes, len(strings))
    struct.pack_into('<I', header, 48, 0)
    catalog = header + rows + strings
    struct.pack_into('<I', catalog, 48, zlib.crc32(catalog))
    return catalog


def main():
    with tempfile.TemporaryDirectory(prefix='nexus-library-check-') as folder:
        check_library(Path(folder))


def check_library(folder):
    (folder/'state').mkdir()
    (folder/'state/capabilities').write_text('NXLP1\n')
    image=folder/'disk.img';volume=seed_volume();heap=struct.unpack_from('<I',volume,88)[0]*512
    cluster_bytes=512*(1<<volume[109]);root_cluster=struct.unpack_from('<I',volume,96)[0]
    def at(cluster):return heap+(cluster-2)*cluster_bytes
    root=at(root_cluster)
    bitmap_cluster=next(struct.unpack_from('<I',volume,i+20)[0] for i in range(root,root+96,32) if volume[i]==0x81)
    bitmap=at(bitmap_cluster)
    def allocate(first,count):
        for cluster in range(first,first+count):volume[bitmap+(cluster-2)//8]|=1<<((cluster-2)%8)
    volume[root+64:root+cluster_bytes]=bytes(cluster_bytes-64)
    volume[root+64:root+160]=directory_set('dVd',100,cluster_bytes,True)
    volume[root+160:root+256]=directory_set('cD',101,cluster_bytes,True)
    allocate(100,2)
    files=[('SLUS_207.18','First.iso',110),('SCUS_973.99','Second.iso',130)]
    for index,(game_id,name,cluster) in enumerate(files):
        payload=iso(game_id);allocate(cluster,len(payload)//cluster_bytes)
        volume[at(cluster):at(cluster)+len(payload)]=payload
        directory=at(100+index);volume[directory:directory+cluster_bytes]=bytes(cluster_bytes)
        volume[directory:directory+96]=directory_set(name,cluster,len(payload))
    (OUT/'fixture-volume.bin').write_bytes(volume)
    with image.open('xb') as disk:
        if str(image).startswith('/mnt/c/'):
            windows=subprocess.check_output(['wslpath','-w',str(image)],text=True).strip()
            subprocess.run(['fsutil.exe','sparse','setflag',windows],check=True,capture_output=True)
        disk.truncate(SIZE)
        for offset,data in headers().items():disk.seek(offset);disk.write(data)
        disk.seek(EXFAT);disk.write(volume)
    schema='type,key_flag,inst_size,title,title_id,title_sub_id,release_date,developer_id,publisher_id,note,content_web,install_date,table_version,version,uri,resource_path,image_topviewflag,image_type,image_count,image_viewsec,copyright_viewflag,copyright_imgcount,genre,parental_lock,effective_date,expire_date,area,violence_flag,content_type,content_subtype,content_attr'.split(',')
    db=folder/'game.db'
    # Build the exact retained SQLite 2 CLI once, separate from the actual worker.
    cli=OUT/'sqlite-cli'
    objects = sorted((OUT/'sqlite').glob('*.o'))
    if not cli.exists() or any(obj.stat().st_mtime_ns > cli.stat().st_mtime_ns for obj in objects):
        sql=ROOT/'build/library-launch-v01/worker/sqlite2'
        shell=(sql/'shell.c').read_text().replace('getline','sqlite_shell_getline')
        (OUT/'sqlite-shell.c').write_text(shell)
        subprocess.run(['gcc','-std=gnu89','-w','-I'+str(sql),str(OUT/'sqlite-shell.c'),*map(str, objects),'-fsanitize=address,undefined','-no-pie','-o',str(cli)],check=True)
    def sql(query, database=db):
        # The unmodified historical CLI retains its rc-file name until exit.
        # Keep address/UB checks; exclude that CLI-only shutdown leak report.
        return subprocess.check_output([str(cli),str(database),query],text=True,
                                       env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')).strip()
    sql('create table sce_game('+','.join(schema)+');')
    sql("insert into sce_game(title,uri,note) values('Legacy','pfs:/LEGACY','');")
    def run(*args,okay=True):
        p=subprocess.run([str(OUT/'worker'),str(image),str(folder/'state'),str(db),*args],capture_output=True,text=True)
        assert (p.returncode==0)==okay,(p.returncode,p.stdout,p.stderr)
        assert 'Sanitizer' not in p.stderr,p.stderr
        return p
    run('refresh')
    assert sql("select count(*) from sce_game where note='Nexus library v2'")=='2'
    assert sql("select count(*) from sce_game where title='Legacy'")=='1'
    uri=sql("select uri from sce_game where title_id='SLUS_207.18'")
    run('launch',uri,'NX4101');token=(folder/'state/launch').read_bytes();assert b'NX4101|SLUS_207.18|' in token
    assert token.endswith(b'|dVd/First.iso\0')
    if os.environ.get('NEXUS_LIBRARY_IGR_TEST'):
        for setting in ['NX1040','NX2040','NX3040','NX4040']:
            run('launch',uri,setting)
            assert ('NXL2|'+setting+'|').encode() in (folder/'state/launch').read_bytes()
    if os.environ.get('NEXUS_LIBRARY_POLICY_TEST'):
        policy=folder/'state/capabilities'
        policy.write_text('NXLP2\nN|SLUS_207.18\nO|SCUS_973.99\n')
        run('refresh')
        assert '[OPL only]' in sql("select title from sce_game where title_id='SLUS_207.18'")
        assert '[Neutrino only]' in sql("select title from sce_game where title_id='SCUS_973.99'")
        for settings in ['NX1000','NX3000']:run('launch',uri,settings,okay=False);assert not (folder/'state/launch').exists()
        for settings in ['NX2000','NX4000']:run('launch',uri,settings)
        if os.environ.get('NEXUS_LIBRARY_IGR_TEST'):
            run('launch',uri,'NX1040',okay=False);run('launch',uri,'NX2040')
        second_uri=sql("select uri from sce_game where title_id='SCUS_973.99'")
        run('launch',second_uri,'NX2000',okay=False);run('launch',second_uri,'NX1000')
        policy.write_text('NXLP2\nB|SLUS_207.18\n');run('refresh')
        assert '[Unavailable]' in sql("select title from sce_game where title_id='SLUS_207.18'")
        run('launch',uri,'NX2000',okay=False)
        policy.write_text('NXLP2\nN|SLUS_207.18\n');run('refresh');run('launch',uri,'NX2000')
        for invalid in ['NXLP2\nZ|SLUS_207.18\n','NXLP2\nN|SLUS_207.18\nO|SLUS_207.18\n','NXLP2\nN|SLUS_207.18']:
            policy.write_text(invalid);run('launch',uri,'NX2000',okay=False);assert not (folder/'state/launch').exists()
        policy.write_text('NXLP1\n');run('refresh')
    # A removed file must fail X before Refresh; a failed attempt clears its receipt.
    state=folder/'state'
    saved=state/'games.nxc'
    archive=state/'retired.db'
    (folder/'favorites').mkdir()
    (folder/'game-settings').mkdir()
    favorite=folder/'favorites/members'
    settings=folder/'game-settings'/uri.removeprefix('pfs:/')
    favorite.write_text('NXF1\n'+uri+'\n')
    settings.write_bytes(b'fixture settings')
    # A PC-created directory outside CD/DVD may contain entries the legacy
    # reader cannot traverse. It must not keep a deleted ISO in Collection.
    allocate(102,1)
    with image.open('r+b') as disk:
        disk.seek(EXFAT+bitmap);disk.write(volume[bitmap:bitmap+cluster_bytes])
        disk.seek(EXFAT+root+256);disk.write(directory_set('$RECYCLE.BIN',102,cluster_bytes,True))
        disk.seek(EXFAT+at(102));disk.write(b'\x84'+bytes(31))
        disk.seek(EXFAT+at(100));disk.write(bytes(96))
    run('launch',uri,'NX1000',okay=False);assert not (folder/'state/launch').exists()
    run('refresh')
    assert not sql("select uri from sce_game where title_id='SLUS_207.18'")
    assert not sql("select uri from sce_game where uri='%s'" % uri)
    assert sql("select uri from retired where path='dVd/First.iso'", archive)==uri
    second=sql("select uri from sce_game where title_id='SCUS_973.99'")
    run('launch',second,'NX1000')
    assert (state/'launch').read_bytes().endswith(b'|cD/Second.iso\0')
    with image.open('r+b') as disk:
        disk.seek(EXFAT+at(101));disk.write(bytes(96))
    assert json.loads(run('refresh').stdout)['rows']==0
    assert sql("select count(*) from sce_game where note='Nexus library v2'")=='0'
    assert json.loads(run('refresh').stdout)['rows']==0
    with image.open('r+b') as disk:
        disk.seek(EXFAT+at(101));disk.write(volume[at(101):at(101)+96])
    run('refresh')
    assert sql("select uri from sce_game where title_id='SCUS_973.99'")==second
    (folder/'state/incomplete').write_text('injected interruption\n')
    run('launch',second,'NX1000',okay=False)
    (folder/'state/incomplete').unlink()
    run('launch',second,'NX2600',okay=False)
    # Restore the first and change its SYSTEM.CNF without changing the file size.
    with image.open('r+b') as disk:
        disk.seek(EXFAT+at(100));disk.write(directory_set('First.iso',110,65536))
        disk.seek(EXFAT+at(110)+21*2048);disk.write(b'BOOT2 = cdrom0:\\SLUS_000.00;1\r\n')
    run('launch',uri,'NX1000',okay=False)
    # SQL transaction failure cannot delete legacy or previously registered rows.
    sql("create trigger reject_library before insert on sce_game begin select raise(ABORT,'injected'); end;")
    before=sql('select count(*) from sce_game');prior=(folder/'state/games.nxc').read_bytes()
    run('refresh',okay=False);assert sql('select count(*) from sce_game')==before
    assert (folder/'state/games.nxc').read_bytes()==prior

    sql('drop trigger reject_library;')
    run('refresh')
    replacement = sql("select uri from sce_game where title_id='SLUS_000.00'")
    assert replacement and replacement != uri
    with image.open('r+b') as disk:
        disk.seek(EXFAT + at(100))
        disk.write(bytes(96))
    sql("create trigger reject_library before insert on sce_game begin select raise(ABORT,'injected'); end;")
    before = saved.read_bytes()
    (state/'incomplete').write_text('interrupted refresh\n')
    run('refresh', okay=False)
    assert saved.read_bytes() == before
    assert sql("select uri from sce_game where title_id='SLUS_000.00'") == replacement
    assert (state/'incomplete').exists()
    sql('drop trigger reject_library;')
    run('refresh')
    assert not (state/'incomplete').exists()
    assert not sql("select uri from sce_game where title_id='SLUS_000.00'")
    with image.open('r+b') as disk:
        disk.seek(EXFAT + at(100))
        disk.write(directory_set('First.iso', 110, 65536))
        disk.seek(EXFAT + at(110) + 21 * 2048)
        disk.write(b'BOOT2 = cdrom0:\\SLUS_207.18;1\r\n')
    run('refresh')
    assert sql("select uri from sce_game where title_id='SLUS_207.18'") == uri
    assert favorite.read_text() == 'NXF1\n' + uri + '\n' and settings.read_bytes() == b'fixture settings'
    run('launch', uri, 'NX1000')

    # Migrate a legacy catalog full of missing records, including long paths.
    saved.write_bytes(fill_saved_catalog(saved.read_bytes(), 777))
    assert saved.stat().st_size > 512 * 1024
    allocate(150, 32)
    with image.open('r+b') as disk:
        disk.seek(EXFAT + bitmap)
        disk.write(volume[bitmap:bitmap + cluster_bytes])
        disk.seek(EXFAT + at(150))
        disk.write(iso('SLUS_111.11'))
        disk.seek(EXFAT + at(166))
        disk.write(iso('SLUS_222.22'))
        disk.seek(EXFAT + at(100) + 96)
        disk.write(directory_set('Third.iso', 150, 65536))
    assert json.loads(run('refresh').stdout)['rows'] == 3
    assert int(sql('select count(*) from retired', archive)) >= 775
    last = sql("select uri from sce_game where title_id='SLUS_111.11'")
    run('launch', last, 'NX1000')
    assert b'|SLUS_111.11|' in (folder/'state/launch').read_bytes()
    # Fill all active slots, including unrecognized files which are still present.
    clusters, fat_sectors, heap_sectors = 2048, 17, 48
    sectors = heap_sectors + clusters * (cluster_bytes // 512)
    new_heap = heap_sectors * 512
    bitmap += new_heap - heap
    root += new_heap - heap
    volume = (volume[:heap].ljust(new_heap, b'\0') + volume[heap:]).ljust(sectors * 512, b'\0')
    heap = new_heap
    for offset in (0, 12 * 512):
        struct.pack_into('<QIIII', volume, offset + 72, sectors, 24, fat_sectors, heap_sectors, clusters)
    struct.pack_into('<Q', volume, root + 24, clusters // 8)
    boot_checksums(volume)
    directory, directory_clusters, entry_count = 300, 20, 774
    allocate(directory, directory_clusters)
    allocate(400, entry_count)
    first = directory_set('First.iso', 110, 65536)
    third = directory_set('Third.iso', 150, 65536)
    fourth = directory_set('Fourth.iso', 166, 65536)
    entries = [directory_set(f'Game{i:04}.iso', 400 + i, 512) for i in range(entry_count)]
    volume[root + 64:root + 160] = directory_set('dVd', directory, directory_clusters * cluster_bytes, True)
    volume[at(150):at(150) + 65536] = iso('SLUS_111.11')
    volume[at(166):at(166) + 65536] = iso('SLUS_222.22')
    def write_dvd(*rows):
        with image.open('r+b') as disk:
            disk.seek(EXFAT + at(directory))
            disk.write(b''.join(rows).ljust(directory_clusters * cluster_bytes, b'\0'))
    with image.open('r+b') as disk:
        disk.seek(EXFAT)
        disk.write(volume)
    write_dvd(first, third, *entries)
    assert json.loads(run('refresh').stdout)['rows'] == 777
    full = saved.read_bytes()
    db_before = db.read_bytes()
    write_dvd(fourth, first, third, *entries)
    failed = run('refresh', okay=False)
    assert 'after 777 records' in failed.stderr
    assert saved.read_bytes() == full and db.read_bytes() == db_before
    archived = archive.read_bytes()
    invalid = bytearray(first)
    invalid[2] ^= 1
    write_dvd(fourth, invalid, third, *entries[1:])
    run('refresh', okay=False)
    assert saved.read_bytes() == full and db.read_bytes() == db_before and archive.read_bytes() == archived
    write_dvd(fourth, first, third, *entries[1:])
    assert json.loads(run('refresh').stdout)['rows'] == 777
    assert not sql("select uri from sce_game where title='Game0000 [Unavailable]'")
    new_uri = sql("select uri from sce_game where title_id='SLUS_222.22'")
    run('launch', new_uri, 'NX1000')
    assert b'|SLUS_222.22|' in (state/'launch').read_bytes()

    (OUT/'worker-results.json').write_text(json.dumps(dict(explicit_add_remove_passed=True,
        changed_file_rejected=True,sqlite2_transaction_rollback_passed=True,iso_exfat_catalog_integration=True,
        catalog_limit=777,legacy_missing_records_migrated=True,overflow_preserved_catalog_and_database=True,
        replacement_at_capacity_passed=True,returning_id_favorites_settings_preserved=True,
        per_core_policy_passed=bool(os.environ.get('NEXUS_LIBRARY_POLICY_TEST')),
        igr_disable_tokens_passed=bool(os.environ.get('NEXUS_LIBRARY_IGR_TEST')),
        physical_disk_accessed=False),indent=2)+'\n')
    print('Real SQLite 2 + exFAT: refresh, CD/DVD launch, deletion and return, changed-ID rejection, SQL rollback'+(' and per-core labels/denials/strict policy' if os.environ.get('NEXUS_LIBRARY_POLICY_TEST') else '')+' pass.')
    print('Legacy missing rows migrated. A deletion and addition at 777 succeeded, while a 778th active file preserved both saved files.')

if __name__=='__main__':main()
