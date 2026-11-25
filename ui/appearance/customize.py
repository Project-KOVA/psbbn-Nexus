# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
import struct
from xml.etree import ElementTree

APPEARANCE_URI = 'file:/opt0/bn/nexus/appearance'
GROUPS = (('Crystals', 'crystals'), ('Menu Accents', 'accents'))
CLASSIC_PRESETS = {'classic': 'Classic Blue', 'violet': 'Midnight Violet', 'amber': 'Amber'}
PRESETS = {**CLASSIC_PRESETS, 'green': 'Green', 'red': 'Red'}
COLORS = {'violet': (0.63, 0.11, 1.0), 'amber': (1.0, 0.56, 0.08),
          'green': (0.15, 1.0, 0.38), 'red': (1.0, 0.12, 0.18)}

def recolor(data, palette, *, tint_neutrals=False):
    if data[:8] != b'TIM2\x04\x00\x01\x00':
        raise ValueError('Unexpected TIM2 header')
    total, colors_bytes, image_bytes, header, colors, _, levels, _, pixel, width, height = struct.unpack_from(
        '<IIIHHBBBBHH', data, 16)
    if levels != 1 or 16 + total != len(data) or 16 + header + image_bytes + colors_bytes != len(data):
        raise ValueError('Unexpected image allocation')
    if pixel != 3 or colors or colors_bytes or image_bytes != width * height * 4:
        raise ValueError('Expected an RGBA8888 texture')
    start = 16 + header
    end = start + image_bytes
    tinted = bytearray(data)
    for offset in range(start, end, 4):
        red, green, blue = data[offset:offset + 3]
        peak = max(red, green, blue)
        spread = peak if tint_neutrals else peak - min(red, green, blue)
        tinted[offset:offset + 3] = bytes(peak - round(spread * (1 - channel)) for channel in palette)
    if tinted[start + 3:end:4] != data[start + 3:end:4]:
        raise ValueError('Recolor changed alpha')
    return tinted


def menu_groups():
    groups = ['  <MENUGROUP id="NEXUS-CUSTOMIZE" menutype="label" order="left" bgm="continue" retgroup="GROUP-UTILITY" retitem="NEXUS-APPEARANCE">',
              '    <TITLE id="TITLE-NEXUS-CUSTOMIZE" label="Customize" />']
    for label, group in GROUPS:
        key = group.upper()
        groups.append(f'    <ITEM id="NEXUS-{key}" label="{label}" link="subgroup" subgroup="NEXUS-{key}-PICKER" />')
    groups.append('  </MENUGROUP>')
    for title, group in GROUPS:
        key = group.upper()
        groups.extend([
            f'  <MENUGROUP id="NEXUS-{key}-PICKER" menutype="label" order="left" bgm="continue" retgroup="NEXUS-CUSTOMIZE" retitem="NEXUS-{key}">',
            f'    <TITLE id="TITLE-NEXUS-{key}" label="{title}" />',
        ])
        for preset, label in PRESETS.items():
            address = f'file:/opt0/bn/script/nexus-{group}-{preset}.xml'
            groups.append(f'    <ITEM id="NEXUS-{key}-{preset.upper()}" label="{label}" link="href" href="{address}" />')
        groups.append('  </MENUGROUP>')
    return '\n'.join(groups) + '\n'


def update_menu(old):
    xml = old.decode('utf-8')
    for index in range(1, 5):
        original = f'src="texture/crystal{index}.tm2"'
        assert xml.count(original) == 1
        xml = xml.replace(original, f'src="{APPEARANCE_URI}/state/crystals/crystal{index}.tm2"')
    anchor = '      <ITEM id="UTILITY-BROWSER"'
    assert xml.count(anchor) == 1
    prefix = '      <ITEM id="NEXUS-APPEARANCE" label="Customize" link="subgroup" subgroup="NEXUS-CUSTOMIZE" />\n'
    xml = xml.replace(anchor, prefix + anchor)
    assert xml.count('</RESOURCE>') == 1
    xml = xml.replace('</RESOURCE>', menu_groups() + '</RESOURCE>')
    ElementTree.fromstring(xml)
    return xml.encode('utf-8')
