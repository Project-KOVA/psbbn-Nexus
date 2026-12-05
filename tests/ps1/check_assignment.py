"""Exercise disc assignment against the read-only FFIX image with disposable state."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

def check(worker, fixture):
    first = 'pfs:/PP.NEXUS.P0000000000000001'
    second = first[:-1] + '2'
    with tempfile.TemporaryDirectory() as temp:
        state = Path(temp)
        for name in ('catalog.nxp', 'capabilities', 'card-0000000000000001'):
            shutil.copyfile(fixture/'state'/name, state/name)

        def run(*args, success=True):
            result = subprocess.run([worker, fixture/'appearance.img', state, fixture/'game.db', *args],
                                    env={**os.environ, 'ASAN_OPTIONS':'detect_leaks=0'}, capture_output=True)
            assert result.returncode == (0 if success else 1), (args, result.stderr)

        def choices(uri, *after):
            run('sets', uri, *after)
            reply = (state/'set-choice').read_bytes()
            assert len(reply) == 398 and reply[:40].split(b'\0')[0] == uri.encode()
            return reply

        reply = choices(first)
        digest = reply[40:104].decode('ascii')
        assert reply[105:110] == bytes([2,0,0,0,0])
        assert b'(Disc 1)' in reply[110:182] and b'(Disc 2)' in reply[182:254]
        assert choices(first,digest) == reply
        assert choices(second)[105] == 0
        run('assign',first,digest)
        assert choices(first)[108:110] == b'\1\1'
        run('assign',first,'0'*64,success=False)
        run('assign',first,'..',success=False)
        run('assign',second,digest,success=False)
        run('launch',first)
        assert (state/'launch').read_bytes().startswith(b'NXP3|')
        run('assign',first,'single')
        run('assign',first,'single')
        # Reset returns a recognized group to Automatic disc set.
        assert choices(first)[108] == 0
        run('launch',first)
        assert (state/'launch').read_bytes().startswith(b'NXP3|')
        (state/'card-0000000000000001').write_bytes(b'NXPV\0')
        assert choices(first)[105] == 0
        run('assign',first,digest,success=False)
        # This read-only fixture contains only the shared-card swap descriptor.
        run('launch',first,success=False)
        assert not (state/'launch').exists()
    print('Disc choice, ordered members, persistence, automatic reset and incompatible card rejection passed.')

if __name__ == '__main__':
    check(*(Path(arg).resolve() for arg in sys.argv[1:]))
