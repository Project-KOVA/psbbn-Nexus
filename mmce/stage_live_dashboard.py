"""Stage only the explicit refresh route and worker on a detached v01 copy."""
import gzip
import json
from pathlib import Path
import struct
import subprocess
from stage_card_filesystems import BLOCK, DASH_AT, SPAN, dump, replace, sha, stage_span, zero_unused

base = Path('/inputs/psbbn.img')
out = Path('/out')
fs = stage_span(base, DASH_AT, 'dashboard', 'a184ba3e8956602b59351c8c970741533dec667ba76f427e43139e683e85c6de')
dashboard = dump(fs, '/bn/bn')
assert sha(dashboard) == '8abe7bf586017230e5c52c96f5c256ae5dea4971e6c221aac5a2e32eb00a5368'
old = b'/opt0/bn/nexus/library/worker refresh && /opt0/bn/nexus/library/ps1/worker refresh && /opt0/bn/nexus/refresh-jackets\0'
new = b'/opt0/bn/nexus/library/refresh-all\0'
assert dashboard.count(old) == 1
replace(fs, '/bn/bn', dashboard.replace(old, new.ljust(len(old), b'\0')), 0o100755)
worker = (out/'worker').read_bytes()
assert sha(worker) == json.loads((out/'build.json').read_text())['binary_sha256']
assert sha(dump(fs, '/bn/nexus/library/worker')) == 'fc247330f2cf92debfaeb5f0d572983d2b389aa2c89a5b8bddebcf6b81f20aed'
replace(fs, '/bn/nexus/library/worker', worker, 0o100755)
action = Path(__file__).with_name('refresh-all.sh').read_bytes().replace(b'\r\n',b'\n')
replace(fs, '/bn/nexus/library/refresh-all', action, 0o100755, False)
zero_unused(fs)
check = subprocess.run(['e2fsck','-fn',str(fs)], capture_output=True)
(out/'dashboard-fsck.log').write_bytes(check.stdout+check.stderr)
check.check_returncode()
with base.open('rb') as src, fs.open('rb') as dst, gzip.open(out/'dashboard-blocks.gz','wb') as delta:
    src.seek(DASH_AT)
    for pos in range(DASH_AT,DASH_AT+SPAN,BLOCK):
        data=dst.read(BLOCK)
        if src.read(BLOCK)!=data:
            delta.write(struct.pack('<Q',pos)+data)
print('Verified dashboard route, worker, executable wrapper and EXT2 filesystem.')
