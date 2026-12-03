"""Build the NetLink channel menu and its fixture pages."""

from datetime import datetime
import json
import subprocess
from xml.etree import ElementTree as ET

from PIL import Image, ImageDraw, ImageFont, ImageOps

from netlink_rings import channel_ring_texture, indexed_texture

NS = {'bn': 'http://www.scei.co.jp/bn/2002/'}
CHANNEL = 'NEXUS-NETLINK'
BASE = '/bn/nexus/netlink'
TOP = '/bn/script/top.xml'
FRAME_WIDTH, FRAME_HEIGHT, FRAME_STRIDE = 640, 480, 512
VIEWS = ('menu-games', 'menu-status', 'ntsc-u', 'pal', 'server-status')


def fixture(service):
    script = '''
import worker from './src/worker.ts';
const routes = ['status', 'games', 'servers'];
const payloads = await Promise.all(routes.map((route) =>
  worker.fetch(new Request(`http://127.0.0.1/v1/${route}`)).json()));
console.log(JSON.stringify(payloads));
'''
    result = subprocess.run(['node', '--input-type=module', '-e', script],
                            cwd=service, check=True, capture_output=True, text=True)
    status, titles, activity = json.loads(result.stdout)
    assert all(data['version'] == 1 and data['mode'] == 'fixture'
               for data in (status, titles, activity))
    assert status['status'] == 'ok'
    observations = {(item['disc_id'], item['provider']): item for item in activity['servers']}
    rows = []
    for title in titles['games']:
        item = observations[(title['disc_id'], title['provider'])]
        when = datetime.fromisoformat(item['observed_at'].replace('Z', '+00:00'))
        players = 'Unknown' if item['players'] is None else str(item['players'])
        rows.append({**title, 'players': players, 'checked': when.strftime('%Y-%m-%d %H:%M UTC')})
    assert len(rows) == len(observations) == 2
    assert [row['players'] for row in rows] == ['0', 'Unknown']
    assert [row['region'] for row in rows] == ['NTSC-U', 'PAL']
    return rows


def make_menu(original):
    anchor = b'      <ITEM id="BNCH-MUSIC" icon='
    icon = (f'      <ITEM id="{CHANNEL}" icon="file:/opt0{BASE}/icon.tm2" '
            f'link="href" href="file:/opt0{BASE}/overview.xml" />\n').encode()
    assert original.count(anchor) == 1
    updated = original.replace(anchor, icon+anchor)
    assert updated.replace(icon, b'') == original
    parsed = ET.fromstring(updated)
    entry = parsed.findall(f"bn:MENUGROUP[@id='GROUP-CHANNEL']/bn:ITEM[@id='{CHANNEL}']", NS)
    assert len(entry) == 1 and entry[0].get('href') == f'file:/opt0{BASE}/overview.xml'
    return updated


def make_overview(original):
    replacements = (
        (b'src="about"', b'src="file:/opt0/bn/script/system/about"'),
        (b'href="../common/bg.xml"', b'href="file:/opt0/bn/script/common/bg.xml"'),
        (b'href="../top.xml"', f'href="file:/opt0{TOP}"'.encode()),
        (b'src="texture/about.png"', f'src="file:/opt0{BASE}/hub.png"'.encode()),
        (b'value="Version %VER (Patch v4.3.0)"', b'value=" "'),
    )
    result = original
    for old, new in replacements:
        assert result.count(old) == 1, old
        result = result.replace(old, new)
    assert result.startswith(b'<?xml version="1.0"?>')
    ET.fromstring(result)
    return result


def service_board(rows, view):
    assert view in VIEWS
    scale = 2
    size = (FRAME_WIDTH*scale, FRAME_HEIGHT*scale)
    menu = view in ('menu-games', 'menu-status')
    image = ImageOps.colorize(Image.linear_gradient('L'), '#101c54', '#05091e').resize(size).convert('RGBA')
    # The menu sits over the five live ring planes. Detail pages cover them.
    image.putalpha(72 if menu else 255)
    draw = ImageDraw.Draw(image)

    def px(values):
        return tuple(round(value*scale) for value in values)

    def text(x, y, label, size=16, fill='#f2f6ff', anchor='lm'):
        draw.text(px((x, y)), label, fill=fill,
                  font=ImageFont.load_default(size=size*scale), anchor=anchor)

    def row(box, active):
        radius = 7*scale
        if active:
            x1, y1, x2, y2 = box
            draw.rounded_rectangle(px((x1-3, y1-3, x2+3, y2+3)), radius+3*scale,
                                   fill='#143b83')
        top, bottom, edge = ('#246ad8', '#12346b', '#82dbff') if active else (
            '#142c65', '#101c49', '#27416f')
        x1, y1, x2, y2 = px(box)
        size = (x2-x1+1, y2-y1+1)
        fill = ImageOps.colorize(Image.linear_gradient('L'), top, bottom).resize(size)
        mask = Image.new('L', size)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, size[0]-1, size[1]-1), radius, fill=255)
        image.paste(fill, (x1, y1), mask)
        draw.rounded_rectangle((x1, y1, x2, y2), radius, outline=edge, width=scale)

    if menu:
        text(32, 64, 'PS2 NetLink', 41)
        for index, (key, label) in enumerate(zip(VIEWS[:2], ('Online Games', 'Server Status'), strict=True)):
            y = 186 + 55*index
            row((28, y, 263, y+40), view == key)
            text(43, y+20, label, 25)
            if view == key:
                draw.polygon(px((245, y+14, 245, y+26, 254, y+20)), fill='#f2f6ff')
        draw.line(px((32, 427, 44, 439)), fill='#d7e9ff', width=2*scale)
        draw.line(px((32, 439, 44, 427)), fill='#d7e9ff', width=2*scale)
        text(52, 433, 'Select', 16)
        back_x = 125
    else:
        text(32, 47, 'PS2 NetLink', 18, '#b3cbf5')
        text(32, 88, 'Server Status' if view == 'server-status' else 'Online Games', 33)
        text(608, 88, 'Sample data', 16, '#b3cbf5', 'rm')
        draw.line(px((32, 121, 608, 121)), fill='#395d95', width=scale)
        if view == 'server-status':
            for index, (label, value) in enumerate((
                ('Source', 'Sample fixture'),
                ('Game editions', str(len(rows))),
                ('Live activity', 'Unavailable'),
                ('Last observation', max(item['checked'] for item in rows)),
            )):
                y = 150 + 58*index
                row((32, y, 608, y+46), False)
                text(47, y+23, label, 19, '#b3cbf5')
                text(593, y+23, value, 19, anchor='rm')
        else:
            text(46, 153, 'Title / Edition', 16, '#b3cbf5')
            text(594, 153, 'Players', 16, '#b3cbf5', 'rm')
            for index, (key, item) in enumerate(zip(VIEWS[2:4], rows, strict=True)):
                y = 177 + 79*index
                row((32, y, 608, y+64), view == key)
                text(47, y+22, item['title'], 23)
                text(47, y+47, f"{item['region']}  /  {item['disc_id']}", 16, '#d4e6ff')
                text(593, y+32, item['players'], 22, anchor='rm')
            text(608, 433, 'Up / Down', 16, anchor='rm')
        back_x = 32
    draw.ellipse(px((back_x, 427, back_x+12, 439)), outline='#d7e9ff', width=2*scale)
    text(back_x+20, 433, 'Back', 16)
    return image.resize((FRAME_WIDTH, FRAME_HEIGHT), Image.Resampling.LANCZOS)


def hub_atlas(rows, assets, *, ring_extent=512):
    atlas = Image.new('RGBA', (FRAME_WIDTH, FRAME_STRIDE*len(VIEWS)))
    for index, view in enumerate(VIEWS):
        frame = service_board(rows, view)
        frame.save(assets/f'{view}.png')
        atlas.paste(frame, (0, index*FRAME_STRIDE))
    indexed = atlas.quantize(colors=256, method=Image.Quantize.FASTOCTREE)
    indexed.save(assets/'hub.png', optimize=True)
    ring = channel_ring_texture()
    if ring.size != (ring_extent, ring_extent):
        ring = ring.resize((ring_extent, ring_extent), Image.Resampling.LANCZOS)
    (assets/'ring.tm2').write_bytes(indexed_texture(ring))
