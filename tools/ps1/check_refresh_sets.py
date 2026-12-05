"""Check drop-and-refresh, interrupted publication and PsxCore routing on a sparse file."""
import base64
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

import stage_save_test as s
from build_assignment_preview import AUTO_SETS, PRIOR
sys.path.insert(0,str(s.ROOT/'tests/ps1'))
from test_worker import vcd


def check():
    from stage_grouped_preview import OUT as baseline
    source = baseline/'appearance.img'
    if not source.exists():
        source = AUTO_SETS/'preview/appearance.img'
    receipt = s.stage.load(baseline/'build-receipt.json')
    wp = s.wp
    offset = 8623489024
    s.stage.OUT=s.OUT=AUTO_SETS
    s.build_host_tools(AUTO_SETS/'runtime')
    with TemporaryDirectory(dir=AUTO_SETS,prefix='refresh-check-') as folder:
        tmp = Path(folder)
        s.stage.OUT = s.OUT = tmp
        state = tmp/'state'
        state.mkdir()
        image = tmp/'fixture.img'
        with s.stage.sparse(image,source.stat().st_size) as out:
            for header in s.headers(source):
                out.seek(header['start']*512)
                out.write(header['raw'])
        with source.open('rb') as disk:
            fs=s.stage.Ext2Reader(disk,s.stage.CATALOG_OFFSET,s.stage.CATALOG_BYTES)
            db=tmp/'game.db'
            db.write_bytes(s.stage.read_file(fs,s.SQLITE))
        marker = tmp/'marker'
        seed = b'NPXV\x01\0\0\0' + bytes(range(1,17))
        marker.write_bytes(seed+hashlib.sha256(seed).digest()+bytes(8))
        firmware = s.LIBRARY/'private-fixture'
        cards=[tmp/f'blank{i}.vmc' for i in range(2)]
        s.stage.run('format',wp(s.LIBRARY/'host/format-cards'),*map(wp,cards))
        discs=[tmp/f'disc{i}.vcd' for i in range(1,5)]
        for path,serial in zip(discs,['SLUS_012.51','SLUS_012.95','SLUS_012.96','SLUS_012.97']):
            data=vcd(serial)
            # One data track starting at 00:02:00 in the native POPS TOC.
            data[30],data[32],data[38]=0x41,1,2
            path.write_bytes(data)
        (state/'capabilities').write_text('NXP1\n'+receipt['native_psxcore_sha256']+'\n',newline='\n')
        shutil.copyfile(s.LIBRARY/'assets/PS1-Template.png',state/'frame.png')
        volume=[wp(AUTO_SETS/'runtime-volume')]
        s.stage.run('seed',*volume,'seed-numbered',wp(image),str(offset),wp(discs[0]),wp(firmware/'POPS.ELF'),
                    wp(firmware/'IOPRP252.IMG'),wp(marker),wp(cards[0]),wp(discs[1]),'-',wp(cards[1]),*map(wp,discs[2:]))
        with image.open('r+b') as disk:
            disk.seek(offset)
            boot=bytearray(disk.read(24*512))
            for at in [0,12*512]:
                struct.pack_into('<Q',boot,at+64,offset//512)
            s.boot_checksums(boot)
            disk.seek(offset)
            disk.write(boot)
        wsl=['wsl.exe','-d','Ubuntu-24.04','--']
        worker=[wp(AUTO_SETS/'worker-host'),wp(image),wp(state),wp(db)]
        def run(args, expected=0, interrupt=False):
            cmd=wsl+['env','ASAN_OPTIONS=detect_leaks=0']+(['NX_VMC_TEST_STOP_AFTER=1'] if interrupt else [])+args
            p=subprocess.run(cmd,capture_output=True)
            assert p.returncode==expected,(args[-1],p.returncode,p.stdout,p.stderr)
            return p.stdout
        run(worker+['refresh'],expected=71,interrupt=True)
        assert (state/'card-create.txn').is_file()
        run(worker+['refresh'])
        assert not (state/'card-create.txn').exists()
        assert (state/'card-0000000000000001').read_bytes()==b'NXPV\x01'
        again=run(worker+['refresh'],interrupt=True)
        assert json.loads(again)['rows']==1
        uri='pfs:/PP.NEXUS.P0000000000000001'
        routes=[]
        for index in range(len(discs)):
            run(worker+['launch',uri]+([] if index==0 else [str(index+1)]))
            prefix,body,path=(state/'launch').read_bytes().rstrip(b'\0').split(b'|')
            wire=base64.b64decode(body,validate=True)
            digest=wire[49:81].hex()
            raw=run(volume+['read-set',wp(image),str(offset),digest])
            assert prefix==b'NXP3' and wire[12]==1 and path.decode()==f'Final Fantasy IX (Disc {index+1}).VCD'
            assert hashlib.sha256(raw).hexdigest()==digest and struct.unpack_from('<II',raw,8)==(len(discs),index)
            game_pair=[f'/POPS/CARDS/NX_0000000000000001/card{i}.vmc'.encode() for i in range(2)]
            binding=hashlib.sha256(struct.pack('<256s256sII16s',*game_pair,1,0,seed[8:24])).digest()
            per_game=raw[:32]+binding+raw[64:]
            assert run(volume+['read-set',wp(image),str(offset),hashlib.sha256(per_game).hexdigest()])==per_game
            descriptor=tmp/(digest+'.bin')
            descriptor.write_bytes(raw)
            if index==0:
                s.check_set_fixture(PRIOR,state,descriptor,discs)
            else:
                run([wp(tmp/'check-disc-set'),wp(state/'launch'),wp(descriptor),*map(wp,discs)])
            routes.append(digest)
        report=dict(missing_directory_at_start=True,interrupted_commit_recovered=True,
                    repeat_refresh_game_volume_writes=0,shared_pair_selected=True,card_modes_verified=2,
                    psxcore_starting_disc_routes=routes)
        (AUTO_SETS/'refresh-check.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report))

if __name__=='__main__':
    check()
