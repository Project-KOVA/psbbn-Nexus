"""Prepare the Music Channel menu and worker payloads for a dashboard build."""
import re
from xml.etree import ElementTree as ET


SCRIPT = '/bn/script/'
TOP = SCRIPT + 'top.xml'
WORKER = '/bn/nexus/music-refresh'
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


def stock_refresh_page(top):
    """Both explicit refresh actions use one signed top_list scene."""
    groups = []
    for kind, title, parent, item, destination, mode in (
            ('LIBRARY', 'Refresh Library', 'GROUP-UTILITY', 'NEXUS-REFRESH-LIBRARY', 'game/game', 'correction'),
            ('MUSIC', 'Refresh Music', 'CHANNEL-MUSIC', 'NEXUS-MUSIC-REFRESH', 'music/music', 'collection')):
        groups.append(f'''  <MENUGROUP id="NEXUS-{kind}-BUSY" menutype="label" order="left" bgm="disable"
      mediadetect="false" retgroup="{parent}" retitem="{item}">
    <TITLE id="NEXUS-{kind}-TITLE" label="{title}"/>
    <ITEM id="NEXUS-{kind}-RESULT" label="Collection" link="href" linkargs="mode={mode}"
      href="{URI}{destination}.xml"/>
  </MENUGROUP>
'''.encode())
    if top.count(b'</RESOURCE>') != 1:
        raise ValueError('Unexpected Top Menu resource')
    page = top.replace(b'</RESOURCE>', b''.join(groups) + b'</RESOURCE>')
    scripts = [('progress_window', 'game/progress_window'), ('progress_bar', 'parts/progress_bar'),
               ('confirm_d', 'parts/confirm_d')]
    anchor = re.search(rb'(?m)^\s*<SCRIPT id="top_list"[^>]+/>', page)
    if not anchor:
        raise ValueError('Missing stock top_list controller')
    declarations = b''.join(f'\n  <SCRIPT id="{alias}" src="{src}" type="binary/small"/>'.encode()
                            for alias, src in scripts)
    page = page[:anchor.end()] + declarations + page[anchor.end():]
    xml = ET.fromstring(page)
    for alias, src in scripts:
        assert [s.get('src') for s in xml.findall(f".//b:SCRIPT[@id='{alias}']", NS)] == [src]
    return page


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
        '/bn/modules/player.so': (binaries / 'player-mp3.so').read_bytes(),
    })
    return updated
