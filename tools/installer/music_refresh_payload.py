"""Prepare the Music Channel menu and worker payloads for a dashboard build."""
import hashlib
import json
import re
from xml.etree import ElementTree as ET


SCRIPT = '/bn/script/'
TOP = SCRIPT + 'top.xml'
WORKER = '/bn/nexus/music-refresh'
PLAYER = '/bn/modules/player.so'
URI = 'file:/opt0' + SCRIPT
NS = {'b': 'http://www.scei.co.jp/bn/2002/'}
MUSIC_MENU = "b:MENUGROUP[@id='CHANNEL-MUSIC']"
STATUS_ARGS = b'menu_id=NEXUS-MUSIC-STATUS;channel_id=BNCH-MUSIC'
COLLECTION = b'<ITEM id="BNCH-MUSIC-COLLECTION"'
REFRESH = (b'      <ITEM id="NEXUS-MUSIC-REFRESH" label="Refresh Music" link="href" '
           b'linkargs="' + STATUS_ARGS + b'" href="' + URI.encode() + b'nexus-music-refresh.xml" />\n')
BOOT_ANCHOR = b'boot_mark dashboard_launch\n'


def boot_launcher(launcher):
    if launcher.count(BOOT_ANCHOR) != 1 or b'music_catalog_ready' in launcher:
        raise ValueError('Unexpected dashboard launch anchor for Music recovery')
    recover = (b'if [ -x /opt0/bn/nexus/music-refresh ]; then\n'
               b'    if /opt0/bn/nexus/music-refresh boot >/tmp/nexus-music-recovery.log 2>&1; then\n'
               b'        boot_mark music_catalog_ready\n'
               b'    else\n'
               b'        boot_mark music_catalog_unavailable\n'
               b'    fi\n'
               b'fi\n')
    return launcher.replace(BOOT_ANCHOR, recover + BOOT_ANCHOR)


def recovery_binaries(root, worker, player, device):
    """Read freshly built payloads for this checkout and its storage profile."""
    def digest(data):
        return hashlib.sha256(data).hexdigest()

    worker_build = json.loads((worker / 'build.json').read_bytes())
    executable = (worker / 'worker').read_bytes()
    if (not worker_build['toolchain_verified'] or worker_build['usb_preview'] or
            digest(executable) != worker_build['binary_sha256'] or
            b'Music catalog restored from checkpoint\n\0' not in executable):
        raise ValueError('Unexpected Music recovery worker')
    for name, expected in worker_build['source_sha256'].items():
        source = (worker if name.startswith('sqlite2/') else root) / name
        if digest(source.read_bytes()) != expected:
            raise ValueError(f'Music worker build source differs at {name}')

    player_build = json.loads((player / 'decoder-build.json').read_bytes())
    patch = json.loads((player / 'player-patch.json').read_bytes())
    payload = (player / 'payload.elf').read_bytes()
    module = (player / 'player-mp3.so').read_bytes()
    if (not player_build['toolchain_verified'] or digest(payload) != patch['payload_sha256'] or
            digest(payload) != player_build['payload_sha256'] or digest(module) != patch['candidate_sha256']):
        raise ValueError('Unexpected Music player build')
    for name, expected in player_build['sources'].items():
        if digest((root / name).read_bytes()) != expected:
            raise ValueError(f'Music player build source differs at {name}')
    for data in (executable, payload):
        if device not in data or any(other != device and other in data for other in (b'/dev/hda\0', b'/dev/hdc\0')):
            raise ValueError('Music payload uses a different storage device')
    return {WORKER: executable, PLAYER: module}


def add_refresh(page):
    before = ET.fromstring(page)
    menu = before.find(MUSIC_MENU, NS)
    if menu is None or page.count(COLLECTION) != 1 or menu.find("b:ITEM[@id='NEXUS-MUSIC-REFRESH']", NS) is not None:
        raise ValueError('Unexpected stock Music Channel menu')
    anchor = re.search(rb'(?m)^ +<ITEM id="BNCH-MUSIC-COLLECTION"[^\r\n]*\r?\n', page)
    if not anchor:
        raise ValueError('Missing Music Collection row')
    newline = b'\r\n' if anchor.group().endswith(b'\r\n') else b'\n'
    result = page[:anchor.end()] + REFRESH.rstrip(b'\n') + newline + page[anchor.end():]
    updated = ET.fromstring(result).find(MUSIC_MENU, NS)
    if updated is None or updated.find("b:ITEM[@id='NEXUS-MUSIC-REFRESH']", NS) is None:
        raise ValueError('Refresh Music must be in the Music Channel')
    return result


def status_page(top, label, *, busy=False):
    row = (b'      <ITEM id="NEXUS-MUSIC-CHECK" label="Check Status" link="href" linkargs="' + STATUS_ARGS +
           b'" href="' + URI.encode() + b'nexus-music-check.xml" />\n') if busy else (
           b'      <ITEM id="NEXUS-MUSIC-OPEN" label="Collection" link="href" linkargs="mode=collection" '
           b'href="' + URI.encode() + b'music/music.xml" />\n')
    group = (b'  <MENUGROUP id="NEXUS-MUSIC-STATUS" menutype="label" order="left" bgm="disable" '
             b'mediadetect="false" retgroup="CHANNEL-MUSIC" retitem="NEXUS-MUSIC-REFRESH">\n'
             b'      <TITLE id="NEXUS-MUSIC-TITLE" label="' + label + b'" />\n' + row + b'  </MENUGROUP>\n')
    if top.count(b'</RESOURCE>') != 1:
        raise ValueError('Unexpected stock dashboard resource')
    result = top.replace(b'</RESOURCE>', group + b'</RESOURCE>')
    ET.fromstring(result)
    return result


def files(pages, binaries):
    updated = {name: add_refresh(data) for name, data in pages.items() if COLLECTION in data}
    top = updated[TOP]
    updated.update({
        SCRIPT + 'nexus-music-refresh.xml': status_page(top, b'Refreshing Music', busy=True),
        SCRIPT + 'nexus-music-check.xml': status_page(top, b'Refreshing Music', busy=True),
        SCRIPT + 'nexus-music-template.xml': status_page(top, b'NEXUS_MUSIC_RESULT'),
        SCRIPT + 'nexus-music-complete.xml': status_page(top, b'Music refreshed'),
        SCRIPT + 'nexus-music-error.xml': status_page(top, b'Could not refresh music'),
        WORKER: (binaries / 'target-worker/worker').read_bytes(),
        PLAYER: (binaries / 'player-mp3.so').read_bytes(),
    })
    return updated
