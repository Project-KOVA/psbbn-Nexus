"""Test the USB preview worker and receiver envelope using sparse host files."""

import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from test_library_worker import ROOT, headers, EXFAT, SIZE, iso
from fixture_v04 import boot_checksums, checksum, seed_volume
from jacket_fixture import directory_set

sys.path.insert(0, str(ROOT / 'tests/ps1'))
from test_worker import entry

GAME = 'SLUS_207.18'
TITLE = 'SONIC HEROES.iso'
GAME_BYTES = 4698767360
CD_GAME = 'SCES_123.45'
CD_TITLE = 'A different game.iso'
DVD_FOLDER, CD_FOLDER = 'dVd', 'cD'
USB_OFFSET = 1024 * 1024
CD_URI = 'pfs:/PP.NEXUS.L8000000000000000'
URI = 'pfs:/PP.NEXUS.L8000000000000001'


def make_usb(path):
    seed = seed_volume()
    old_heap = struct.unpack_from('<I', seed, 88)[0] * 512
    cluster_bytes = 65536
    clusters = 72000
    fat = (clusters * 4 + 8 + 511) // 512
    heap = 24 + fat
    volume_bytes = heap * 512 + clusters * cluster_bytes
    boot = seed[:24 * 512]
    for at in (0, 12 * 512):
        struct.pack_into('<QQIIII', boot, at + 64, USB_OFFSET // 512,
                         volume_bytes // 512, 24, fat, heap, clusters)
        boot[at + 109] = 7
    boot_checksums(boot)

    def at(cluster):
        return USB_OFFSET + heap * 512 + (cluster - 2) * cluster_bytes

    mbr = bytearray(512)
    mbr[450] = 7
    struct.pack_into('<II', mbr, 454, USB_OFFSET // 512, volume_bytes // 512)
    mbr[510:] = b'\x55\xaa'
    fat_header = struct.pack('<IIIII', 0xfffffff8, 0xffffffff,
                             0xffffffff, 0xffffffff, 0xffffffff)
    root = seed[old_heap:old_heap + 64]
    assert root[0] == 0x81 and root[32] == 0x82
    assert struct.unpack_from('<I', root, 20)[0] == 3
    assert struct.unpack_from('<I', root, 52)[0] == 4
    struct.pack_into('<Q', root, 24, clusters // 8)
    used = 6 + (GAME_BYTES + cluster_bytes - 1) // cluster_bytes
    bitmap = bytes([255]) * (used // 8) + bytes([(1 << (used % 8)) - 1])
    bitmap = bitmap.ljust(clusters // 8, b'\0')
    upcase = seed[old_heap + 8192:old_heap + 8192 + struct.unpack_from('<Q', root, 56)[0]]
    assert checksum(upcase) == struct.unpack_from('<I', root, 36)[0]
    payloads = {
        0: mbr, USB_OFFSET: boot, USB_OFFSET + 24 * 512: fat_header,
        at(2): root + directory_set(DVD_FOLDER, 5, cluster_bytes, True) + directory_set(CD_FOLDER, 6, cluster_bytes, True),
        at(3): bitmap, at(4): upcase, at(5): entry(TITLE, 8, GAME_BYTES),
        at(6): entry(CD_TITLE, 7, cluster_bytes), at(7): iso(CD_GAME), at(8): iso(GAME),
    }
    with path.open('xb') as disk:
        disk.truncate(USB_OFFSET + volume_bytes)
        for offset, payload in payloads.items():
            disk.seek(offset)
            disk.write(payload)
    return boot, at(5), at(8)


def main(output):
    cli, worker, decoder = (output / name for name in ('sqlite-cli', 'worker', 'decode-usb'))
    with tempfile.TemporaryDirectory(prefix='nexus-usb-') as folder:
        folder = Path(folder)
        hdd, usb, state, database = (folder / name for name in ('hdd.img', 'usb.img', 'state', 'game.db'))
        state.mkdir()
        (state / 'capabilities').write_text('NXLP1\n')
        internal = seed_volume()
        heap = struct.unpack_from('<I', internal, 88)[0] * 512
        internal[heap + 64:heap + 4096] = bytes(4096 - 64)
        internal[heap + 64:heap + 160] = directory_set('CD', 100, 4096, True)
        for cluster in range(100, 117):
            bit = cluster - 2
            internal[heap + 4096 + bit // 8] |= 1 << (bit % 8)
        directory = heap + 98 * 4096
        internal[directory:directory + 4096] = bytes(4096)
        internal[directory:directory + 96] = directory_set('Internal.iso', 101, 65536)
        internal[directory + 4096:directory + 4096 + 65536] = iso('SCUS_973.99')
        with hdd.open('xb') as disk:
            disk.truncate(SIZE)
            for offset, payload in {**headers(), EXFAT: internal}.items():
                disk.seek(offset)
                disk.write(payload)
        def sql(statement):
            env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')
            return subprocess.check_output([cli, database, statement], text=True, env=env).strip()

        schema = ('type,key_flag,inst_size,title,title_id,title_sub_id,release_date,developer_id,publisher_id,'
                  'note,content_web,install_date,table_version,version,uri,resource_path,image_topviewflag,'
                  'image_type,image_count,image_viewsec,copyright_viewflag,copyright_imgcount,genre,parental_lock,'
                  'effective_date,expire_date,area,violence_flag,content_type,content_subtype,content_attr')
        sql('create table sce_game(' + schema + ');')
        sql("insert into sce_game(title,uri,note) values('Legacy','pfs:/LEGACY','');")

        def run(*args, okay=True):
            env = dict(os.environ, NEXUS_LIBRARY_USB_FIXTURE=str(usb))
            result = subprocess.run([worker, hdd, state, database, *args], env=env,
                                    capture_output=True, text=True)
            assert result.returncode == (0 if okay else 1), (args, result.stdout, result.stderr)
            assert 'Sanitizer' not in result.stderr, result.stderr

        def usb_title(uri=URI):
            return sql("select title from sce_game where uri='" + uri + "'")

        def refresh_counts(ps2, usb_counts):
            env = dict(os.environ, NEXUS_LIBRARY_USB_FIXTURE=str(usb))
            report = subprocess.check_output([worker, hdd, state, database, 'refresh-ui'], env=env)
            events = list(struct.iter_unpack('<4I', report))
            assert (2, *ps2, 0) in events and (3, *usb_counts, 0) in events, events

        def check_token(path, game):
            token = receipt.read_bytes().rstrip(b'\0').decode()
            assert 'NXL2|NX1000|' in token and token.endswith('|usb:' + path)
            subprocess.run([decoder, token, 'usb0:/' + path, game], check=True)

        # Clean up an offline display row from an earlier build, even when
        # the USB catalog itself no longer exists.
        sql("insert into sce_game(title,uri,note) values('Old (USB) [Unavailable]',"
            f"'{URI}','Nexus USB preview');")
        refresh_counts((1, 0), (1, 0))
        assert not usb_title() and not usb_title(CD_URI)
        boot, directory_offset, iso_offset = make_usb(usb)
        refresh_counts((0, 0), (0, 0))
        assert usb_title() == 'SONIC HEROES (USB) [Neutrino only]'
        assert usb_title(CD_URI) == 'A different game (USB) [Neutrino only]'
        hdd_rows = sql("select uri from sce_game where note='Nexus library v2' order by uri")
        assert hdd_rows == 'pfs:/PP.NEXUS.L0000000000000001'
        receipt = state / 'launch'
        run('launch', URI, 'NX2000')
        check_token(f'{DVD_FOLDER}/{TITLE}', GAME)
        run('launch', CD_URI, 'NX1000')
        check_token(f'{CD_FOLDER}/{CD_TITLE}', CD_GAME)

        renamed = 'Sonic Heroes (USA).ISO'
        with usb.open('r+b') as disk:
            disk.seek(directory_offset)
            disk.write(entry(renamed, 8, GAME_BYTES).ljust(65536, b'\0'))
        run('refresh')
        assert usb_title() == 'Sonic Heroes (USA) (USB) [Neutrino only]'
        run('launch', URI, 'NX1000')
        check_token(f'{DVD_FOLDER}/{renamed}', GAME)

        detached = usb.with_suffix('.detached')
        saved = state / 'games-usb.nxc'
        before = saved.read_bytes()
        favorite_query = f"select uri from sce_game where uri in ('{URI}', '{hdd_rows}') order by uri"
        favorites_online = sql(favorite_query)
        assert favorites_online.splitlines() == [hdd_rows, URI]
        usb.rename(detached)
        run('launch', URI, 'NX1000', okay=False)
        assert not receipt.exists()
        for hidden in (2, 0):
            refresh_counts((0, 0), (hidden, 0))
            assert sql("select count(*) from sce_game where note='Nexus USB preview'") == '0'
            assert sql(favorite_query) == hdd_rows
            assert saved.read_bytes() == before and not (state / 'retired.db').exists()
        usb = detached.rename(usb)
        for uri in (URI, CD_URI):
            run('launch', uri, 'NX1000')
        assert not usb_title() and not usb_title(CD_URI)
        refresh_counts((0, 0), (0, 2))
        assert usb_title() == 'Sonic Heroes (USA) (USB) [Neutrino only]'
        assert usb_title(CD_URI) == 'A different game (USB) [Neutrino only]'
        assert sql(favorite_query) == favorites_online

        different = bytearray(boot)
        before = saved.read_bytes()
        for at in (0, 12 * 512):
            different[at + 100] ^= 1
        boot_checksums(different)
        with usb.open('r+b') as disk:
            disk.seek(USB_OFFSET)
            disk.write(different)
        run('launch', URI, 'NX1000', okay=False)
        run('refresh')
        assert not usb_title() and not usb_title(CD_URI)
        assert not receipt.exists()
        assert saved.read_bytes() == before and not (state / 'retired.db').exists()
        with usb.open('r+b') as disk:
            disk.seek(USB_OFFSET)
            disk.write(boot)
            disk.seek(directory_offset)
            disk.write(bytes(96))
        run('refresh')
        assert not usb_title() and usb_title(CD_URI) == 'A different game (USB) [Neutrino only]'
        with usb.open('r+b') as disk:
            disk.seek(directory_offset)
            disk.write(entry(renamed, 8, GAME_BYTES))
        run('refresh')
        assert usb_title() == 'Sonic Heroes (USA) (USB) [Neutrino only]'
        run('launch', URI, 'NX1000')
        check_token(f'{DVD_FOLDER}/{renamed}', GAME)
        with usb.open('r+b') as disk:
            disk.seek(iso_offset)
            disk.write(iso('SLUS_000.00'))
        run('launch', URI, 'NX1000', okay=False)
        assert not receipt.exists()
        run('launch', CD_URI, 'NX1000')
        check_token(f'{CD_FOLDER}/{CD_TITLE}', CD_GAME)
        assert sql("select uri from sce_game where note='Nexus library v2' order by uri") == hdd_rows
        assert sql("select title from sce_game where uri='pfs:/LEGACY'") == 'Legacy'
        with hdd.open('r+b') as disk:
            disk.seek(EXFAT + directory)
            disk.write(bytes(96))
        refresh_counts((0, 1), (0, 0))
    (output / 'usb-host-results.json').write_text(json.dumps(dict(
        discovers_cd_and_dvd=True, independent_title_dispatch=True,
        connected_launch_token=True, native_decoder_accepts=True, renamed_iso_keeps_row=True,
        unplug_clears_receipt=True,
        disconnected_rows_hidden=True, disconnected_favorites_hidden=True,
        reconnect_same_row=True, reconnect_restores_favorites=True, wrong_volume_rejected=True,
        connected_removal_and_return_preserve_id=True, detached_catalog_unchanged=True,
        changed_iso_rejected=True, internal_rows_preserved=True, physical_disk_accessed=False), indent=2) + '\n')
    print('USB exFAT worker and native envelope passed connect, disconnect, reconnect and wrong-media checks.')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
