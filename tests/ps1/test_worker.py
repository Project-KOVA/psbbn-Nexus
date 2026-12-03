"""Real SQLite 2 and read-only PS1 worker on a synthetic sparse HDD file.

Only the retained private firmware is real. VCDs contain filesystem metadata,
not game executables. No native core, emulator or physical disk is executed.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'build/ps1-library-v01'
HOST=OUT/'host'
sys.path.insert(0,str(ROOT/'tools/discovery'))
from fixture_v04 import headers,seed_volume,EXFAT,SIZE,checksum,boot_checksums
from jacket_fixture import sample_jacket


def entry(name,cluster,length,directory=False):
    plain=name.encode('utf-16le');count=(len(plain)//2+14)//15
    data=bytearray((2+count)*32);data[:2]=bytes((0x85,1+count))
    struct.pack_into('<H',data,4,16 if directory else 32)
    data[32:36]=bytes((0xc0,3,0,len(plain)//2))
    struct.pack_into('<H',data,36,checksum(name.upper().encode('utf-16le'),16))
    struct.pack_into('<Q',data,40,length);struct.pack_into('<IQ',data,52,cluster,length)
    for i in range(count):
        data[64+i*32]=0xc1;chunk=plain[i*30:i*30+30];data[66+i*32:66+i*32+len(chunk)]=chunk
    struct.pack_into('<H',data,2,checksum(data,16,(2,3)));return data


def record(name,sector,length,flags=0):
    data=bytearray(33+len(name)+(len(name)%2==0));data[0]=len(data)
    data[2:10]=struct.pack('<I',sector)+struct.pack('>I',sector)
    data[10:18]=struct.pack('<I',length)+struct.pack('>I',length)
    data[25]=flags;data[28:32]=b'\1\0\0\1';data[32]=len(name);data[33:33+len(name)]=name
    return data


def vcd(serial):
    data=bytearray(0x100000+75*2352)
    for at,value in {0:0x41,2:0xa0,7:1,8:0x20,12:0xa1,22:0xa2,17:1,28:3}.items():data[at]=value
    data[0x400:0x404]=b'kHn\x20';struct.pack_into('<II',data,0x408,75,75);data[0x500]=int(serial[-2:])
    def sector(lba,payload):
        at=0x100000+lba*2352;data[at:at+12]=b'\0'+b'\xff'*10+b'\0';data[at+15]=1
        data[at+16:at+16+len(payload)]=payload
    pvd=bytearray(2048);pvd[:7]=b'\1CD001\1';root=record(b'\0',20,2048,2);pvd[156:156+len(root)]=root
    sector(16,pvd);cnf=f'BOOT = cdrom:\\{serial};1\r\n'.encode();sector(20,record(b'SYSTEM.CNF;1',21,len(cnf)));sector(21,cnf)
    return data


def main():
    folder=Path(tempfile.mkdtemp(prefix='nexus-ps1-'));state=folder/'state';state.mkdir()
    db=folder/'game.db';image=folder/'disk.img';seed=seed_volume()
    # The retained seed holds only 256 clusters. Expand this ordinary-file
    # fixture, preserving cluster identities, before adding private firmware.
    old_heap=struct.unpack_from('<I',seed,88)[0]*512
    clusters=4096;heap_sector=64;volume=bytearray((heap_sector+clusters*8)*512)
    volume[:24*512]=seed[:24*512]
    volume[24*512:27*512]=seed[24*512:27*512]
    volume[heap_sector*512:heap_sector*512+len(seed)-old_heap]=seed[old_heap:]
    for boot in [0,12*512]:
        struct.pack_into('<Q',volume,boot+72,len(volume)//512)
        struct.pack_into('<I',volume,boot+84,33)
        struct.pack_into('<II',volume,boot+88,heap_sector,clusters)
    boot_checksums(volume)
    cluster_bytes=512*(1<<volume[109]);heap=struct.unpack_from('<I',volume,88)[0]*512
    root_cluster=struct.unpack_from('<I',volume,96)[0]
    def pos(cluster):return heap+(cluster-2)*cluster_bytes
    root=pos(root_cluster);bitmap_cluster=next(struct.unpack_from('<I',volume,i+20)[0] for i in range(root,root+96,32) if volume[i]==0x81)
    bitmap=pos(bitmap_cluster);next_cluster=100
    bitmap_entry=next(i for i in range(root,root+96,32) if volume[i]==0x81)
    struct.pack_into('<Q',volume,bitmap_entry+24,clusters//8)
    def allocate(payload):
        nonlocal next_cluster
        count=(len(payload)+cluster_bytes-1)//cluster_bytes;first=next_cluster;next_cluster+=count
        assert pos(next_cluster)<=len(volume)
        for cluster in range(first,first+count):volume[bitmap+(cluster-2)//8]|=1<<((cluster-2)%8)
        volume[pos(first):pos(first)+len(payload)]=payload;return first
    cli=HOST/'sqlite-cli';sql_source=OUT/'worker/sqlite2'
    shell=(sql_source/'shell.c').read_text().replace('getline','sqlite_shell_getline');(HOST/'sqlite-shell.c').write_text(shell)
    subprocess.run(['gcc','-std=gnu89','-w','-I'+str(sql_source),str(HOST/'sqlite-shell.c'),
        *map(str,sorted((HOST/'sqlite').glob('*.o'))),'-fsanitize=address,undefined','-no-pie','-o',str(cli)],check=True)
    def sql(query):return subprocess.check_output([str(cli),str(db),query],text=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')).strip()
    schema='type,key_flag,inst_size,title,title_id,title_sub_id,release_date,developer_id,publisher_id,note,content_web,install_date,table_version,version,uri,resource_path,image_topviewflag,image_type,image_count,image_viewsec,copyright_viewflag,copyright_imgcount,genre,parental_lock,effective_date,expire_date,area,violence_flag,content_type,content_subtype,content_attr'.split(',')
    sql('create table sce_game('+','.join(schema)+');')
    sql("insert into sce_game(title,uri,note) values('PS2 retained','pfs:/PP.NEXUS.L0000000000000001','Nexus library v2');")
    cards=folder/'cards';cards.mkdir()
    command=[str(HOST/'format-cards'),str(cards/'card0.vmc'),str(cards/'card1.vmc')]
    subprocess.run(command,check=True,capture_output=True)
    card=(cards/'card0.vmc').read_bytes();assert len(card)==131072 and card[:2]==b'MC'
    card_sha=hashlib.sha256(card).hexdigest();assert subprocess.run(command,capture_output=True).returncode
    assert hashlib.sha256((cards/'card0.vmc').read_bytes()).hexdigest()==card_sha
    directories={name:allocate(bytes(cluster_bytes)) for name in ['POPS','POPS/CARDS','POPS/CARDS/NX_0000000000000001','POPS/CARDS/NX_0000000000000002','POPS/CARDS/NX_SHARED','ART','ART/PSBBN']}
    rows={name:[] for name in directories};files={}
    marker=bytearray(64);marker[:8]=b'NPXV\1\0\0\0';marker[8:24]=b'\x55'*16;marker[24:56]=hashlib.sha256(marker[:24]).digest()
    payloads=[('POPS/One.VCD',vcd('SCUS_000.01')),('POPS/Two.VCD',vcd('SCUS_000.02')),
        ('POPS/'+'Long'*18+'.VCD',vcd('SCUS_000.03')),('POPS/Bad.VCD',bytes(2048)),
        ('POPS/Shared.VCD',vcd('SCUS_000.05')),
        ('POPS/PSXCORE.VOLUME',marker),('POPS/POPS.ELF',(OUT/'private-fixture/POPS.ELF').read_bytes()),
        ('POPS/IOPRP252.IMG',(OUT/'private-fixture/IOPRP252.IMG').read_bytes()),
        ('ART/PSBBN/SCUS_000.01.png',sample_jacket()),('ART/SCUS_000.01_COV.png',sample_jacket((220,50,20))),
        ('ART/SCUS_000.02_COV.png',b'\x89PNG\r\n\x1a\n'+bytes(64))]
    for key in [1,2]:
        for slot in [0,1]:payloads.append((f'POPS/CARDS/NX_{key:016x}/card{slot}.vmc',card))
    for slot in [0,1]:payloads.append((f'POPS/CARDS/NX_SHARED/card{slot}.vmc',card))
    for path,payload in payloads:
        first=allocate(payload);parent,name=path.rsplit('/',1);data=entry(name,first,len(payload));rows[parent].append((path,data));files[path]=dict(at=pos(first),data=bytes(payload))
    for path,first in directories.items():
        if '/' not in path:continue
        parent,name=path.rsplit('/',1);rows[parent].append((path,entry(name,first,cluster_bytes,True)))
    entry_locations={}
    for path,items in rows.items():
        at=pos(directories[path])
        for name,data in items:volume[at:at+len(data)]=data;entry_locations[name]=(at,len(data));at+=len(data)
        assert at-pos(directories[path])<cluster_bytes
    volume[root+64:root+cluster_bytes]=bytes(cluster_bytes-64)
    volume[root+64:root+160]=entry('POPS',directories['POPS'],cluster_bytes,True)
    volume[root+160:root+256]=entry('ART',directories['ART'],cluster_bytes,True)
    with image.open('xb') as stream:
        stream.truncate(SIZE)
        for at,data in headers().items():stream.seek(at);stream.write(data)
        stream.seek(EXFAT);stream.write(volume)
    shutil.copyfile(OUT/'assets/PS1-Template.png',state/'frame.png')
    core_sha=re.search(r'NX_PS1_EXPECTED_CORE "([a-f0-9]{64})"',(OUT/'generated/nexus_ps1_runtime.h').read_text())[1]
    def run(*args,okay=True):
        p=subprocess.run([str(HOST/'worker'),str(image),str(state),str(db),*args],capture_output=True,text=True)
        assert (p.returncode==0)==okay,(args,p.returncode,p.stdout,p.stderr)
        assert 'Sanitizer' not in p.stderr,p.stderr
        return p
    def refresh_counts(added,removed):
        data=subprocess.check_output([HOST/'worker',image,state,db,'refresh-ui'])
        events=list(struct.iter_unpack('<4I',data))
        assert (4,added,removed,0) in events,events
    refresh_counts(5,0)
    approved=(state/'frame.png').read_bytes()
    composed=(state/'art/0000000000000001/jkt_001.png').read_bytes()
    assert composed[:8]==approved[:8] and composed!=approved
    for key in (2,3,4):
        assert (state/f'art/{key:016x}/jkt_001.png').read_bytes()==approved
    (HOST/'framed-cover.png').write_bytes(composed)
    assert sql("select count(*) from sce_game where note='Nexus PS1 library v1'")=='5'
    assert sql("select title from sce_game where note='Nexus library v2'")=='PS2 retained'
    assert sql("select count(*) from sce_game where note='Nexus PS1 library v1' and title like '%[Unavailable]'")=='5'
    uri=sql("select uri from sce_game where title_id='SCUS_000.01'");assert uri=='pfs:/PP.NEXUS.P0000000000000001'
    run('launch',uri,okay=False);assert not (state/'launch').exists()
    (state/'capabilities').write_text('NXP1\n'+core_sha+'\n');run('refresh')
    assert sql("select count(*) from sce_game where note='Nexus PS1 library v1' and title not like '%[Unavailable]'")=='3'
    run('launch',uri);token=(state/'launch').read_bytes();assert token.startswith(b'NXP1|') and token.endswith(b'POPS/One.VCD\0')
    shared_uri=sql("select uri from sce_game where title_id='SCUS_000.05'")
    shared_choice=state/('card-'+shared_uri[-16:])
    assert shared_choice.read_bytes()==b'NXPV\x01'
    run('launch',shared_uri)
    assert (state/'launch').read_bytes().startswith(b'NXP2|')
    shared_choice.write_bytes(b'NXPV\x00')
    run('refresh')
    assert shared_choice.read_bytes()==b'NXPV\x00'
    run('launch',shared_uri,okay=False)
    subprocess.run([str(HOST/'resolve'),str(image),str(state/'catalog.nxp'),'1'],check=True)
    long_uri=sql("select uri from sce_game where title_id='SCUS_000.03'");run('launch',long_uri,okay=False)
    def write_volume(at,data):
        with image.open('r+b') as stream:stream.seek(EXFAT+at);stream.write(data)
    # A malformed preferred jacket falls back to COV. If both disappear,
    # even a populated cache entry must revert to the approved empty case.
    jacket=state/'art/0000000000000001/jkt_001.png'
    preferred=files['ART/PSBBN/SCUS_000.01.png']['at']
    fallback=files['ART/SCUS_000.01_COV.png']['at']
    write_volume(preferred,b'!');run('refresh')
    assert jacket.read_bytes() not in (approved,composed)
    write_volume(fallback,b'!');run('refresh')
    assert jacket.read_bytes()==approved
    write_volume(preferred,volume[preferred:preferred+1]);write_volume(fallback,volume[fallback:fallback+1])
    run('refresh');assert jacket.read_bytes()==composed
    run('shared-card')
    preference=state/'card-0000000000000001'
    preference.write_bytes(b'NXPV\1')
    run('launch',uri);assert (state/'launch').read_bytes().startswith(b'NXP2|')
    other=sql("select uri from sce_game where title_id='SCUS_000.02'")
    run('launch',other);assert (state/'launch').read_bytes().startswith(b'NXP1|')
    at=files['POPS/CARDS/NX_SHARED/card1.vmc']['at']
    write_volume(at,b'\xff')
    run('shared-card',okay=False)
    assert (state/'launch').read_bytes().startswith(b'NXP1|')
    run('launch',uri,okay=False);assert not (state/'launch').exists()
    write_volume(at,volume[at:at+1])
    preference.write_bytes(b'NXPV\2')
    run('launch',uri,okay=False)
    preference.unlink()
    # Header replacement before refresh must stop X and erase its old receipt.
    at=files['POPS/One.VCD']['at']+0x500;write_volume(at,b'\xff');run('launch',uri,okay=False);assert not (state/'launch').exists();write_volume(at,volume[at:at+1])
    # Missing card and invalid firmware are independently checked on selected X.
    for path in ['POPS/CARDS/NX_0000000000000001/card0.vmc','POPS/POPS.ELF']:
        at=files[path]['at'];write_volume(at,b'\xff');run('launch',uri,okay=False);write_volume(at,volume[at:at+1])
    # A catalog created by the old worker can already contain a missing VCD.
    # Recompute its checksum exactly as the on-disk encoder does.
    old=bytearray((state/'catalog.nxp').read_bytes())
    struct.pack_into('<I',old,104+16,2)
    old[72:104]=bytes(32)
    old[72:104]=hashlib.sha256(old).digest()
    (state/'catalog.nxp').write_bytes(old)
    at,count=entry_locations['POPS/One.VCD'];deleted=bytearray(volume[at:at+count])
    for i in range(0,count,32):deleted[i]&=0x7f
    write_volume(at,deleted);run('launch',uri,okay=False);refresh_counts(0,1)
    assert not sql("select uri from sce_game where uri='%s'" % uri)
    assert struct.unpack_from('<I',(state/'catalog.nxp').read_bytes(),12)[0]==4
    assert sql("select count(*) from sce_game where title='PS2 retained'")=='1'
    assert json.loads(run('refresh').stdout)['rows']==4
    write_volume(at,volume[at:at+count]);refresh_counts(1,0);run('launch',uri)
    assert sql("select uri from sce_game where title_id='SCUS_000.01'")==uri
    # Rename two real fixture VCDs into one set, then remove a member.
    # Disable native launch here so this check only exercises catalog grouping.
    capabilities=state/'capabilities'
    original_caps=capabilities.read_bytes()
    capabilities.unlink()
    pops=pos(directories['POPS'])
    def write_set(members,added,removed):
        page=bytearray()
        for path,data in rows['POPS']:
            if path in ('POPS/One.VCD','POPS/Two.VCD'):
                disc=1 if path=='POPS/One.VCD' else 2
                if disc not in members:continue
                cluster,length=struct.unpack_from('<IQ',data,52)
                data=entry(f'Story (Disc {disc}).VCD',cluster,length)
            page.extend(data)
        write_volume(pops,page.ljust(cluster_bytes,b'\0'))
        refresh_counts(added,removed)
    write_set({1,2},1,2)
    assert sql("select count(*) from sce_game where title='Story [Unavailable]'")=='1'
    assert not sql("select uri from sce_game where uri='%s'" % uri)
    write_set({1},0,0)
    assert sql("select count(*) from sce_game where title='Story (Disc 1) [Unavailable]'")=='1'
    assert not sql("select uri from sce_game where title_id='SCUS_000.02'")
    write_set(set(),0,1)
    assert not sql("select uri from sce_game where title like 'Story%'")
    write_volume(pops,volume[pops:pops+cluster_bytes])
    capabilities.write_bytes(original_caps)
    run('refresh');run('launch',uri)
    # SQL failure restores the previous snapshot and leaves X blocked until
    # successful explicit refresh repairs the paired publication state.
    before=(state/'catalog.nxp').read_bytes()
    sql("create trigger deny_ps1 before insert on sce_game begin select raise(ABORT,'blocked'); end;")
    run('refresh',okay=False);assert (state/'catalog.nxp').read_bytes()==before and (state/'incomplete').exists()
    run('launch',uri,okay=False);sql('drop trigger deny_ps1');run('refresh');assert not (state/'incomplete').exists();run('launch',uri)
    corrupt=bytearray((state/'catalog.nxp').read_bytes());corrupt[16]^=1;(state/'catalog.nxp').write_bytes(corrupt)
    run('launch',uri,okay=False);run('refresh',okay=False)
    with image.open('rb') as stream:
        for at,data in headers().items():stream.seek(at);assert stream.read(len(data))==data
        stream.seek(EXFAT);assert stream.read(len(volume))==volume
    result=dict(rows=5,ready=3,ps2_rows_preserved=True,selected_launch_token=True,source_unchanged=True,
        standalone_defaults_to_shared=True,existing_per_game_saves_preserved=True,explicit_per_game_preserved=True,
        stale_header_card_firmware_rejected=True,missing_row_removed=True,returning_id_retained=True,
        rename_and_multidisc_removal=True,sql_snapshot_rollback=True,
        incomplete_publication_blocked=True,catalog_corruption_rejected=True,new_cards_no_overwrite=True,
        blank_card_sha256=card_sha,positive_cover_cached=True,malformed_cover_fallback=True,target_or_emulator_run=False)
    (HOST/'integration.json').write_text(json.dumps(result,indent=2)+'\n')
    shutil.rmtree(folder)
    print('PS1 worker: saved catalog/SQLite 2, explicit refresh, selected launch, source/dependency failures and rollback pass.')


if __name__=='__main__':main()
