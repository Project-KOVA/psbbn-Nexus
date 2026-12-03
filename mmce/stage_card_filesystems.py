"""Stage the two MMCE EXT2 filesystems in container memory and export changed blocks."""
import gzip
import hashlib
import json
from pathlib import Path
import struct
import subprocess

OUT = Path('/out')
TMP = Path('/stage')
ROOT_AT, DASH_AT, SPAN = 4299161600, 4836032512, 532676608
BASE = Path('/inputs/card')
BLOCK = 65536


def sha(data):
    return hashlib.sha256(data).hexdigest()


def stage_span(source, start, name, pin):
    target = TMP / name
    digest = hashlib.sha256()
    with source.open('rb') as src, target.open('xb') as dst:
        src.seek(start)
        for _ in range(SPAN // BLOCK):
            data = src.read(BLOCK)
            assert len(data) == BLOCK
            digest.update(data)
            if data.strip(b'\0'):
                dst.write(data)
            else:
                dst.seek(BLOCK, 1)
        dst.truncate(SPAN)
    assert digest.hexdigest() == pin, name
    return target


def dump(fs, path):
    output = TMP / 'readback'
    if output.exists():
        output.unlink()
    subprocess.run(['debugfs', '-R', 'dump ' + path + ' ' + str(output), str(fs)],
                   check=True, capture_output=True)
    return output.read_bytes()


def replace(fs, path, data, mode, exists=True):
    payload = TMP / 'payload'
    payload.write_bytes(data)
    commands = (['rm ' + path] if exists else []) + [
        f'write {payload} {path}', f'set_inode_field {path} mode 0{mode:o}']
    result = subprocess.run(['debugfs', '-w', '-f', '-', str(fs)], input='\n'.join(commands)+'\n',
                            text=True, capture_output=True, check=True)
    if result.stderr.splitlines()[1:]:
        raise RuntimeError(path + ': ' + result.stderr)
    assert dump(fs, path) == data, path


def zero_unused(fs):
    # Erase free blocks left by the photo/preview history before handing off the filesystem.
    with fs.open('r+b') as f:
        f.seek(1024)
        sb = f.read(1024)
        count = struct.unpack_from('<I', sb, 4)[0]
        first, log = struct.unpack_from('<II', sb, 20)
        bsize = 1024 << log
        group_size = struct.unpack_from('<I', sb, 32)[0]
        assert (first, bsize, count*bsize) == (0, 4096, SPAN)
        for group, start in enumerate(range(0, count, group_size)):
            f.seek(bsize + group*32)
            bitmap = struct.unpack('<I', f.read(4))[0]
            f.seek(bitmap*bsize)
            bits = f.read(bsize)
            for i in range(0, min(group_size, count-start), 8):
                n = min(8, count-start-i)
                if bits[i//8] == 255:
                    continue
                pos = (start+i)*bsize
                f.seek(pos)
                data = bytearray(f.read(n*bsize))
                if not any(data):
                    continue
                for j in range(n):
                    if not bits[i//8] & (1<<j):
                        data[j*bsize:(j+1)*bsize] = bytes(bsize)
                f.seek(pos)
                f.write(data)


def main():
    root = stage_span(BASE, ROOT_AT, 'root', 'd4214fa706973f5e442e1d1ffa171d8bb2903516b9c17251782a08b9ab3cffbf')
    source = stage_span(Path('/inputs/hdd'), ROOT_AT, 'hdd-root',
                        'c08a394749bcadb6528de82eb10c4a8dc195bb9f2c6fc4bdb2682d25f94fb98d')
    rc = dump(source, '/etc/rc.d/rc.bn')
    assert sha(rc) == 'c4d9a4ed7315c04fcceb3bb0fa8408538e85cf78413eb38c96827fb6153dd729'
    # The supplied card has an EXT2 catalog. If its mount fails, leave it recoverable.
    first = rc.index(b'if ! /bin/grep')
    last = rc.index(b'\nfi\n', first) + 4
    rc = rc[:first] + b'/bin/grep -q "^/dev/hda7 /opt1 ext2 " /proc/mounts || exit 1\n' + rc[last:]
    replace(root, '/etc/rc.d/rc.bn', rc, 0o100755)
    shutdown = dump(source, '/etc/rc.d/nexus-poweroff')
    flush = b"/sbin/nexus-hdd-flush || fail 'internal HDD cache flush'\n"
    assert shutdown.count(flush) == 1
    replace(root, '/etc/rc.d/nexus-poweroff', shutdown.replace(flush, b''), 0o100755, False)
    replace(root, '/etc/ps2net.conf', dump(source, '/etc/ps2net.conf'), 0o100644, False)
    replace(root, '/etc/httpd/conf/httpd.conf', dump(source, '/etc/httpd/conf/httpd.conf'), 0o100644)
    sysinit = dump(root, '/etc/rc.d/rc.sysinit')
    net = b'/opt0/bn/netconf/ps2netcfg -c default mc &'
    assert sysinit.count(net) == 1
    replace(root, '/etc/rc.d/rc.sysinit', sysinit.replace(net, b'# Offline MMCE profile'), 0o100755)
    source.unlink()
    dashboard = stage_span(Path('/inputs/dashboard'), DASH_AT, 'dashboard',
                           '93a1a039ce6c83967a139898b1e760ed4dfa12a54725976539a03315c440a6b3')
    assert sha(dump(dashboard, '/bn/bn')) == '8abe7bf586017230e5c52c96f5c256ae5dea4971e6c221aac5a2e32eb00a5368'
    workers = [
        ('/bn/nexus/library/worker', 'library/worker', 'build.json', 'binary_sha256'),
        ('/bn/nexus/library/ps1/worker', 'ps1/worker', 'build.json', 'binary_sha256'),
        ('/bn/nexus/refresh-jackets', 'jackets/refresh-jackets', 'guest-build.json', 'binary_sha256'),
        ('/bn/nexus/apps/worker', 'apps/worker', 'build.json', 'binary_sha256'),
        ('/bn/nexus/music-refresh', 'music/worker', 'build.json', 'binary_sha256'),
        ('/bn/modules/player.so', 'player/player-mp3.so', 'player-patch.json', 'candidate_sha256'),
        ('/bn/nexus/vmc/nexus-vmc-worker', 'reader/nexus-vmc-worker', 'worker-build.json', 'binary_sha256'),
        ('/bn/nexus/vmc/nexus-vmc-create', 'creator/nexus-vmc-create', 'target-build.json', 'console_worker_sha256')]
    receipt = {}
    for target, local, manifest, field in workers:
        f = OUT / local
        data = f.read_bytes()
        assert sha(data) == json.loads(f.with_name(manifest).read_text())[field]
        bound = data
        if local == 'player/player-mp3.so':
            # Sony's original player also uses the system disk. Its one stock
            # literal stays in place; only the Nexus exFAT extension uses IDE.
            assert data.count(b'/dev/hda\0') == 1 and data.index(b'/dev/hda\0') == 1026528
            bound = f.with_name('payload.elf').read_bytes()
            assert sha(bound) == json.loads(f.with_name(manifest).read_text())['payload_sha256']
        assert b'/dev/hdc\0' in bound and b'/dev/hda\0' not in bound, target
        replace(dashboard, target, data, 0o100755)
        receipt[target] = sha(data)
    zero_unused(dashboard)
    output = OUT / 'system-blocks.gz'
    with BASE.open('rb') as base, gzip.open(output, 'wb', compresslevel=3) as patch:
        for at, fs in [(ROOT_AT, root), (DASH_AT, dashboard)]:
            result = subprocess.run(['e2fsck', '-fn', str(fs)], capture_output=True)
            (OUT / (fs.name + '-fsck.log')).write_bytes(result.stdout + result.stderr)
            if result.returncode:
                raise RuntimeError(fs.name + ' failed EXT2 check')
            base.seek(at)
            with fs.open('rb') as disk:
                for pos in range(at, at+SPAN, BLOCK):
                    data = disk.read(BLOCK)
                    if data != base.read(BLOCK):
                        patch.write(struct.pack('<Q', pos) + data)
    (OUT/'filesystems.json').write_text(json.dumps(dict(workers=receipt, ext2_checks=['root','dashboard']),indent=2))
    print('Verified two EXT2 filesystems and all eight target binaries.', flush=True)


if __name__ == '__main__':
    main()
