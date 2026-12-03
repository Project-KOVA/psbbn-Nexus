"""Stage the 4 GiB v09 refresh controls on a detached v08 dashboard."""
import gzip
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

import stage_card_filesystems as fs
from package_compact_card import MIB, copy_range
from stage_refresh_menu import NEW

START = 3076 * MIB
SPAN = 252 * MIB
BASE_DASH = 'd3351fc3e40fc4f5d7cfbf9b4c7c72e581387f8258a1c61b4a0fad3d2663f196'
ENTRY = b'<ITEM id="NEXUS-REFRESH-LIBRARY" label="Refresh Library" '
OLD_ENTRY = ENTRY + b'link="href" ' + NEW
READY_ENTRY = ENTRY + b'link="subgroup" subgroup="NEXUS-MMCE-READY"'
READY_GROUP = (b'<MENUGROUP id="NEXUS-MMCE-READY" menutype="label" order="left" bgm="continue" '
               b'mediadetect="false" retgroup="GROUP-UTILITY" retitem="NEXUS-REFRESH-LIBRARY">\n'
               b'<TITLE id="NEXUS-MMCE-READY-TITLE" label="Refresh Library" />\n'
               b'<ITEM id="NEXUS-MMCE-CONTROLS" label="Open Scan Controls" link="href" '
               + NEW.replace(b'card0.xml', b'card8.xml') + b' />\n</MENUGROUP>\n')


def ready_group(data):
    assert data.count(OLD_ENTRY) == 1 and data.count(b'</RESOURCE>') == 1
    result = data.replace(OLD_ENTRY, READY_ENTRY).replace(b'</RESOURCE>', READY_GROUP + b'</RESOURCE>')
    ET.fromstring(result)
    return result


def stage(image, work):
    work.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory(prefix='mmce-controls-') as tmp, image.open('rb') as source:
        fs.TMP = Path(tmp)
        dashboard = fs.TMP / 'dashboard.ext2'
        with dashboard.open('x+b') as dst:
            copy_range(source, dst, START, 0, SPAN)
            dst.truncate(SPAN)
        assert fs.sha(dashboard.read_bytes()) == BASE_DASH
        listing = subprocess.check_output(['debugfs', '-R', 'ls -p /bn/script', str(dashboard)], text=True)
        changed = []
        for line in listing.splitlines():
            fields = line.split('/')
            if len(fields) < 7 or not fields[2].startswith('10') or not fields[5].endswith('.xml'):
                continue
            path = '/bn/script/' + fields[5]
            page = fs.dump(dashboard, path)
            if OLD_ENTRY in page:
                fs.replace(dashboard, path, ready_group(page), 0o100644)
                changed.append(path)
        assert len(changed) == 27 and '/bn/script/top.xml' in changed
        page = fs.dump(dashboard, '/bn/script/card6.xml')
        check = b'label="Check Status" link="href" ' + NEW.replace(b'card0.xml', b'card7.xml')
        assert page.count(check) == 1 and page.count(b'Refreshing MMCE library') == 1
        controls = page.replace(check, b'label="Start Scan" link="href" ' + NEW)
        controls = controls.replace(b'Refreshing MMCE library', b'MMCE scan controls')
        ET.fromstring(controls)
        fs.replace(dashboard, '/bn/script/card8.xml', controls, 0o100644, False)
        script = '/bn/nexus/library/refresh-all'
        wrapper = fs.dump(dashboard, script)
        assert fs.sha(wrapper) == '1f911b771c2c4a763d7d28bcb19f72ed9414705a273a7a95fb644805aebc10b4'
        wrapper = wrapper.replace(b'exec >', b'echo "Nexus MMCE v09 refresh shell entered" >&2\nexec >', 1)
        wrapper = wrapper.replace(b'echo "Nexus MMCE refresh v08 started"', b'echo "Nexus MMCE v09 starting card worker"\nsync')
        wrapper = wrapper.replace(b'status=$?', b'status=$?\necho "Card worker returned $status"\nsync')
        fs.replace(dashboard, script, wrapper, 0o100755)
        check = subprocess.run(['e2fsck', '-fn', str(dashboard)], capture_output=True)
        (work/'dashboard-fsck.log').write_bytes(check.stdout + check.stderr)
        check.check_returncode()
        source.seek(START)
        with dashboard.open('rb') as staged, gzip.open(work/'dashboard-blocks.gz', 'wb') as changes:
            for pos in range(START, START + SPAN, fs.BLOCK):
                data = staged.read(fs.BLOCK)
                if data != source.read(fs.BLOCK):
                    changes.write(struct.pack('<Q', pos) + data)
    print(f'Verified {len(changed)} in-page routes, scan controls, worker checkpoints and dashboard filesystem.')


if __name__ == '__main__':
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
