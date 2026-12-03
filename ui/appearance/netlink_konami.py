"""Build the private NetLink scene using the original Konami controllers."""

import argparse
from hashlib import sha256
import json
from math import atan2, cos, exp, hypot, pi
from pathlib import Path
import struct
from xml.etree import ElementTree as ET

from PIL import Image, ImageDraw, ImageFont

from netlink_pages import fixture, make_menu


CHANNEL_PATH = '/NEXUS/netlink'


PINS = {
    'konami.bnx': '1df3ee672c99ebb41e9e85b7acbc3410db0eb7a37e76373c7498618de89211d0',
    'menu.bnx': 'f8481f9d2e8d757a519c38a4ca470e624c76428ce10e0c5ab715cbd314095da9',
    'thumb.bnx': 'f4e6a8fc65dc1866776d112c54ba71fb40736da7581cf3ee4795e83dcaea525f',
    'dispbg.bnx': '9ee107b984bcd16d013360777f24d8b1a529fceb177ee58cdd060c9cd9de4878',
    'bottombg.bnx': 'd28847f9af3bbb80e8f0aa8b89664552dfe4ab69a222191c3e8da78ab18e9f0e',
    'front.bnx': '52c88be5e451dff2d40f16ddfc694d0f2a2c03f15b405c7e8002c1132ced8bfe',
    'konamibg.xml': 'bb6dfb99c9f4fd189294bccafbd7bec8dfe193155b5d875af7fa3a54744518bf',
    'image/bg/konami_obi.tm2': 'e9f1c1a319de2b807d1397dd43dedc635d88df2b56c4338eb7f3c0731caf5280',
    'image/menu/info.tm2': '54ca9c719085a5e1436fa37f8de13eb420ba1abe4fc0afea5a9ebd6edb802637',
    'image/menu/waku.tm2': '73930c5388d112b907e1c6a6b91d996cbc4e5555a093f4e56ed5c0b280645221',
    'image/menu/yajirusi.png': '9f822af41c7d8fb0b36c96ac7acc9697e22fc38dcefe96a34b0c90ba2557b7ff',
    'image/menu/focus2.tm2': 'c70822f2d40622e99b83706eb27c0970c1a16c3d70ffb2d88982b582cf3821e3',
    'image/front/c_konami.tm2': '66bc7e1f5b15f60397d991977af8dc3829f3fafe73ce77fd4033b57dba89ac3b',
    'image/front/text_box.tm2': '5ec1ff1b17581a59ea57c58ec53827eeae40175e38c055938389e53e117a5b5f',
    'sound/psbb.bde': 'ea16daff951b4391f11d12eeb8009011f20b2ea15356d3002fb982d4ee1386ca',
    'sound/psbb.hde': 'd1b16b15ee1be93e6b6ddb40aa18fddcbe428a14d7c5226007ac824caf593d9c',
    'sound/gra.sqe': '65d488038a6a256f3c741501d5cbbd1400d11f474369b1fa654f30a46bd08e5d',
    'sound/se.bde': '4492b656553770168f75f697a8f57a2138df0edf757e8d3ce59f6fb3ca231db9',
    'sound/se.hde': 'f15d1ddfa8492eb38f00942c9109459a9310369ba6e5f2f9ab9eaff5cdbd98dc',
}


def indexed_tim2(template, art):
    total, palette, pixels, header, colors, _, levels, clut, fmt, width, height = (
        struct.unpack_from('<IIIHHBBBBHH', template, 16))
    if (template[:8] != b'TIM2\x04\0\x01\0' or art.size != (width, height)
            or (header, colors, levels, clut, fmt) != (48, 256, 1, 3, 5)
            or palette != 1024 or pixels != width * height or total + 16 != len(template)):
        raise ValueError('Unexpected Konami TIM2 layout')
    quantized = art.quantize(colors=256, method=Image.Quantize.FASTOCTREE)
    entries = quantized.getpalette('RGBA')
    table = bytearray(1024)
    for index in range(0, len(entries), 4):
        slot = index // 4
        slot = (slot & ~24) | ((slot & 8) << 1) | ((slot & 16) >> 1)
        r, g, b, a = entries[index:index + 4]
        table[slot * 4:slot * 4 + 4] = bytes((r, g, b, (a + 1) // 2))
    return template[:16 + header] + quantized.tobytes() + table


def rings():
    # The stock script places and rotates copies of this one 640x640 ring.
    art = Image.new('RGBA', (640, 640))
    pixels = bytearray()
    for y in range(640):
        for x in range(640):
            dx, dy = x - 319.5, y - 319.5
            radius = hypot(dx, dy)
            angle = atan2(dy, dx)
            glow = (1 + cos(3 * angle + pi / 2)) / 2
            band = exp(-((radius - 284) / 22) ** 2)
            edge = max(0., 1 - min(abs(radius - 267), abs(radius - 300)) / 3)
            tick = .22 if 274 < radius < 294 and cos(36 * angle) > .92 else 0.
            alpha = min(1., band * (.25 + .45 * glow) + edge * .45 + tick)
            pixels.extend((22 + int(27 * glow), 58 + int(73 * glow),
                           131 + int(102 * glow), int(255 * alpha)))
    art.frombytes(bytes(pixels))
    return art


def label(size, text, font_size, left=12):
    art = Image.new('RGBA', size)
    draw = ImageDraw.Draw(art)
    font = ImageFont.load_default(size=font_size)
    draw.text((left, size[1] // 2 + 1), text, font=font, anchor='lm',
              fill='#e1f0ff', stroke_width=1, stroke_fill='#325698')
    return art


def cover(region, disc_id, color):
    art = Image.new('RGB', (192, 116), '#101a33')
    draw = ImageDraw.Draw(art)
    draw.rounded_rectangle((2, 2, 189, 113), radius=8, outline=color, width=2)
    draw.arc((113, 8, 176, 71), 15, 310, fill=color, width=2)
    draw.arc((121, 16, 168, 63), 90, 390, fill=color, width=1)
    for xy, value, size in (((13, 13), 'NETLINK', 15), ((13, 40), region, 25),
                            ((13, 82), disc_id, 15)):
        draw.text(xy, value, font=ImageFont.load_default(size=size), fill='#e1f0ff')
    return art


def information_card(title, lines):
    art = Image.new('RGB', (244, 148), '#101a33')
    draw = ImageDraw.Draw(art)
    draw.rounded_rectangle((1, 1, 242, 146), radius=8, outline='#518de0', width=2)
    draw.text((12, 9), title, font=ImageFont.load_default(size=19), fill='#9dd5ff')
    draw.multiline_text((12, 40), '\n'.join(lines), font=ImageFont.load_default(size=15),
                        fill='#e1f0ff', spacing=5)
    return art


def players_label(row):
    return 'Player count unknown' if row['players'] == 'Unknown' else f'{row["players"]} players'


def make_page(rows):
    page = ET.Element('RESOURCE', {'version': '1.0', 'xmlns': 'http://www.scei.co.jp/bn/'})

    def node(tag, **attrs):
        ET.SubElement(page, tag, attrs)

    def text(id_, group, head, notes=(), **attrs):
        lines = {f'note{n}': notes[n - 1] if n <= len(notes) else ''
                 for n in range(1, 16)} if group in ('message', 'topics') else {
            f'note{n}': value for n, value in enumerate(notes, 1)}
        node('TEXT', id=id_, group=group, head=head, **lines, **attrs)

    def picture(id_, src, **attrs):
        node('IMG', id=id_, src=src, **attrs)

    text('welcome', 'message', 'PS2 NetLink', ('PS2 NetLink', '', 'GAMES   SERVERS   GUIDE',
                                              '', 'Select a section to browse.',
                                              'This preview uses sample data.'))
    text('info', 'mainmenu', 'GAMES', ('Supported game editions', 'X  Browse games'), opt='pic')
    text('movi', 'mainmenu', 'SERVERS', ('Server information', 'X  View sample observations'), opt='info')
    text('game', 'mainmenu', 'GUIDE', ('Set up a connection on PS2', 'X  Read setup guide'), opt='info')
    for row in rows:
        id_ = row['region'].lower()
        text(id_, 'submenu00', f'{row["title"]}  {row["region"]}')
        text(f'featured-{id_}', 'topics', '', (row['title'], '', f'Region: {row["region"]}',
             f'Disc ID: {row["disc_id"]}', '', 'X  View artwork', 'Sample game data'))
        picture(id_, f'image/cards/{id_}.png', group='submenu00_pic')
        text(f'server-{id_}', 'submenu01', f'Sample server  {row["region"]}')
        picture(f'server-{id_}', f'image/cards/server-{id_}.png', group='submenu01')

    text('setup', 'submenu02', 'Connect and configure')
    picture('setup', 'image/cards/setup.png', group='submenu02')

    for id_, src in (('main', 'konami'), ('menu', 'menu'), ('thumb', 'thumb'),
                     ('konamibg', 'dispbg'), ('front', 'front')):
        node('SCRIPT', id=id_, src=src, type='binary/small')
    for item in ('info', 'movie', 'game', 'music', 'chara'):
        picture(f'top_menu_{item}', f'image/menu/{item}.tm2')
    for id_, src in (('top_menu_focus', 'image/menu/focus2.tm2'),
                     ('sub_menu_focus', 'image/menu/waku.tm2'),
                     ('pagearrow', 'image/menu/yajirusi.png'),
                     ('bg_00', 'image/bg/konami_obi.tm2'),
                     ('logo', 'image/front/netlink.png'),
                     ('text_frame', 'image/front/text_box.tm2'),
                     ('c_konami', 'image/front/netlink.tm2'),
                     ('package', 'image/front/blank.png')):
        picture(id_, src)
    for id_, href in (('error', 'file:/channels/NEXUS/unavailable.xml'),
                      ('bg', 'konamibg.xml'), ('home', 'overview.xml')):
        node('LINK', id=id_, href=href)
    node('BGM', id='koch_bgm', bd='sound/psbb.bde', hd='sound/psbb.hde', sq='sound/gra.sqe')
    node('SE', id='koch_se', bd='sound/se.bde', hd='sound/se.hde')
    ET.indent(page, space='  ')
    return ET.tostring(page, encoding='utf-8', xml_declaration=True) + b'\n'


def build(archive, service, output):
    inputs = {name: (archive / name).read_bytes() for name in PINS}
    for name, data in inputs.items():
        if sha256(data).hexdigest() != PINS[name]:
            raise ValueError(f'Unrecognized private Konami input: {name}')
    rows = fixture(service)
    files = dict(inputs)
    del files['image/front/c_konami.tm2']
    files['overview.xml'] = make_page(rows)
    files['image/bg/konami_obi.tm2'] = indexed_tim2(inputs['image/bg/konami_obi.tm2'], rings())
    for id_, title in (('info', 'GAMES'), ('movie', 'SERVERS'), ('game', 'GUIDE'),
                       ('music', ''), ('chara', '')):
        files[f'image/menu/{id_}.tm2'] = indexed_tim2(inputs['image/menu/info.tm2'],
                                                    label((280, 56), title, 37))
    files['image/front/netlink.tm2'] = indexed_tim2(inputs['image/front/c_konami.tm2'],
                                                  label((120, 20), 'PS2 NETLINK', 14, 5))
    output.mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        path = output / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    icon = Image.new('RGBA', (52, 48))
    draw = ImageDraw.Draw(icon)
    draw.ellipse((12, 9, 40, 37), outline='#81c9ff', width=2)
    draw.arc((5, 13, 47, 33), 0, 360, fill='#c3e9ff', width=2)
    draw.ellipse((24, 21, 29, 26), fill='#ffffff')
    icon.save(output / 'image/front/netlink.png')
    Image.new('RGBA', (192, 116)).save(output / 'image/front/blank.png')
    cards = output / 'image/cards'
    cards.mkdir(exist_ok=True)
    for row, color in zip(rows, ('#8ac8f5', '#bab4fa'), strict=True):
        id_ = row['region'].lower()
        cover(row['region'], row['disc_id'], color).save(cards / f'{id_}.png')
        information_card(f'Sample server  {row["region"]}', ('Sample data', 'Availability: sample only',
                         players_label(row), 'Last checked', row['checked'])).save(cards / f'server-{id_}.png')
    information_card('Get online on PS2', ('1. Connect the Sony Network', '    Adapter to your router.',
                     '2. Pick the supported game region.', '3. In-game, set up the connection',
                     '    for the selected server.')).save(cards / 'setup.png')
    return rows


def stage_menu(original):
    result = make_menu(original)
    anchor = b'link="href" href="file:/opt0/bn/nexus/netlink/overview.xml"'
    if result.count(anchor) != 1:
        raise ValueError('Missing unique NetLink channel route')
    return result.replace(anchor, (f'link="href" linkargs="resume=0" '
                                  f'href="http://127.0.0.1{CHANNEL_PATH}/overview.xml"').encode())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    service = Path(__file__).resolve().parents[2] / 'services/ps2-netlink'
    print(json.dumps(build(args.archive, service, args.output), indent=2))
