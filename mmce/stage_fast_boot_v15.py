"""Stage the v15 startup changes against the verified compact v14 ZIP."""
import gzip
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import stage_card_filesystems as fs
from build_card_scan import checked, replace_once
from package_compact_card import IMAGE, MIB, copy_range

BASE_ZIP = 'dd20b231543bfea83f108a7185a65af65b5ec154e59f6e7ef4ae6d9fc2e5991f'
BASE_RC = '33d162eff0c1535e3df0b4223d09044f2f65d3e943f546a18fcd87c2e4e76ad0'
BASE_BN = 'c5d8923beb06f643c9909ada98b20697080440291c07e790523a2a07afb4807d'
STATIC_MANIFEST = '33b5fe1ca235ed8294461537a8ed8093c30d60cdc2613b963708e2778dd80b2e'

# su still sets up the root account, groups and PAM session. Supply the
# dashboard environment explicitly to avoid interactive login-profile work.
LAUNCH = b'''/usr/bin/env -i HOME=/root SHELL=/bin/sh USER=root LOGNAME=root \\
    PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/usr/local/sbin:/usr/bin/X11:/usr/X11R6/bin \\
    MAIL=/var/spool/mail/root HOSTNAME=bn INPUTRC=/etc/inputrc HISTSIZE=1000 TERM="${TERM:-linux}" \\
    /bin/su root -s /bin/sh -c '
        umask 022
        cd /opt0/bn || exit 1
        read -r uptime idle </proc/uptime && echo "$uptime dashboard_exec" >>/var/run/nexus-boot-timing
        ./bn >/tmp/bn.log 2>&1
        if [ "$?" -eq 86 ]; then cd / && exec /usr/bin/setsid /etc/rc.d/nexus-poweroff; fi
    '
'''


def startup(volume):
    original = fs.dump(volume, '/etc/rc.d/rc.bn')
    assert fs.sha(original) == BASE_RC
    for path in ('/usr/bin/env', '/bin/su', '/usr/bin/setsid'):
        assert fs.dump(volume, path).startswith(b'\x7fELF'), path
    line = original.splitlines(keepends=True)[-1]
    assert line.startswith(b'/bin/su -l root ') and b'nexus-poweroff' in line
    script = replace_once(original, line, LAUNCH)
    subprocess.run(['sh', '-n'], input=script, check=True)
    fs.replace(volume, '/etc/rc.d/rc.bn', script, 0o100755)
    return fs.sha(script)


def static_inodes(volume, paths):
    commands = ''.join(f'stat "{p}"\n' for p in paths)
    result = subprocess.run(['debugfs', '-f', '-', volume], input=commands, text=True,
                            capture_output=True, check=True)
    rows = re.findall(r'^Inode:\s+(\d+)\s+Type:\s+\S+\s+Mode:\s+[0-7]+\s+Flags:\s+(0x[0-9a-fA-F]+)',
                      result.stdout, re.M)
    assert len(rows) == len(paths)
    return {int(inode): int(flags, 16) for inode, flags in rows}


def enable_noatime(volume, manifest):
    paths = json.loads(checked(manifest, STATIC_MANIFEST))['partitions']['__linux.4']['changed_paths']
    assert len(paths) == len(set(paths)) == 873
    before = static_inodes(volume, paths)
    assert all(flags & 0x80 == 0 for flags in before.values())
    commands = ''.join(f'set_inode_field <{ino}> flags {flags | 0x80}\n' for ino, flags in before.items())
    run = subprocess.run(['debugfs', '-w', '-f', '-', volume], input=commands, text=True,
                         capture_output=True, check=True)
    if run.stderr.splitlines()[1:]:
        raise ValueError(run.stderr)
    assert static_inodes(volume, paths) == {ino: flags | 0x80 for ino, flags in before.items()}
    return len(before)


def stage_volumes(work, archive, archive_sha, edit):
    work.mkdir(exist_ok=True, parents=True)
    with archive.open('rb') as f:
        assert hashlib.file_digest(f, 'sha256').hexdigest() == archive_sha
    receipt = {'base_zip': archive_sha}
    with TemporaryDirectory(prefix='nx15-') as tmp, ZipFile(archive) as z, z.open(IMAGE) as image:
        fs.TMP = Path(tmp)
        source, volume = fs.TMP/'source', fs.TMP/'volume'
        with gzip.open(work/'dashboard-blocks.gz', 'wb') as delta:
            for name, start, span in [('root',2052,508), ('dashboard',3076,252)]:
                with source.open('w+b') as f:
                    copy_range(image, f, start*MIB, 0, span*MIB)
                    f.truncate(span*MIB)
                shutil.copyfile(source, volume)
                receipt.update(edit(name, volume))
                check = subprocess.run(['e2fsck','-fn',volume], capture_output=True)
                (work/(name+'-fsck.log')).write_bytes(check.stdout+check.stderr)
                check.check_returncode()
                count = 0
                with source.open('rb') as a, volume.open('rb') as b:
                    for offset in range(0, span*MIB, fs.BLOCK):
                        new = b.read(fs.BLOCK)
                        if new != a.read(fs.BLOCK):
                            delta.write(struct.pack('<Q',start*MIB+offset)+new)
                            count += 1
                receipt[name+'_changed_blocks'] = count
    (work/'stage-receipt.json').write_text(json.dumps(receipt, indent=2)+'\n')


def stage(work, archive, manifest):
    def edit(name, volume):
        if name == 'root':
            return {'rc_bn': startup(volume)}
        noatime = enable_noatime(volume, manifest)
        dashboard = fs.sha(fs.dump(volume, '/bn/bn'))
        assert dashboard == BASE_BN
        return {'noatime_inodes': noatime, 'dashboard': dashboard}

    stage_volumes(work, archive, BASE_ZIP, edit)


if __name__ == '__main__':
    stage(*(Path(x).resolve() for x in sys.argv[1:]))
