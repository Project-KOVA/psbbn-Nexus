# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
"""Extend the exact r38 Top Menu with an OEM Apps subgroup; no launch backend."""
import hashlib
from xml.etree import ElementTree as ET

TOP_SHA256 = '8e6b594fdc0b9dcb0baf7098dce81fd645407d21b84dbdf3d276cbc679bab3cf'
BN_SHA256 = '247ddcd1c5f508d7617e35b566dc6d8254fcfba4e4184bddfbf5b0093239bead'
LOGO_SHA256 = '711f88f3d276b04a1e8231eb97a5a3932cf240939238ebd13b6f4983b51a8fc1'
INTERNET_TEXTURE_SHA256 = '33b7a59a590104dc60e80993f6d67615ae49f8701087ec978cb81139f385a512'
TEXTURE_PATH = '/bn/nexus/apps/apps256.tm2'
SAMPLE_APPS = (('OPL', 'Open PS2 Loader'), ('WLE', 'wLaunchELF'),
               ('SMS', 'Simple Media System'))
NS = {'bn': 'http://www.scei.co.jp/bn/2002/'}


def make_top(original):
    if hashlib.sha256(original).hexdigest() != TOP_SHA256:
        raise ValueError('Apps v01 requires the exact current r38 Top Menu')
    # The OEM icon menu initially selects its first XML item. Keep Apps first
    # so opening Channels lands on Apps without a native/script override.
    anchor = b'      <ITEM id="BNCH-GAME"'
    icon = (b'      <ITEM id="NEXUS-APPS" icon="file:/opt0' + TEXTURE_PATH.encode()
            + b'" link="subgroup" subgroup="NEXUS-CHANNEL-APPS" />\n')
    # Same signed top/list/camera scripts, label menu and left ordering as Internet.
    # No optical-disc detection for a local application menu.
    group = ('  <MENUGROUP id="NEXUS-CHANNEL-APPS" menutype="label" order="left" '
             'bgm="disable" mediadetect="false" retgroup="GROUP-CHANNEL" retitem="NEXUS-APPS">\n'
             '      <TITLE id="NEXUS-TITLE-APPS" label="Apps Channel" />\n')
    for key, name in SAMPLE_APPS:
        # Keep the main rows readable/selectable. X opens an honest stock status
        # submenu; there is no executable URI or simulated launch.
        group += (f'      <ITEM id="NEXUS-APP-{key}" label="{name}" link="subgroup" '
                  f'subgroup="NEXUS-APP-STATUS-{key}" />\n')
    group += '  </MENUGROUP>\n'
    for key, name in SAMPLE_APPS:
        group += (f'  <MENUGROUP id="NEXUS-APP-STATUS-{key}" menutype="label" order="left" '
                  f'bgm="continue" mediadetect="false" retgroup="NEXUS-CHANNEL-APPS" retitem="NEXUS-APP-{key}">\n'
                  f'      <TITLE id="NEXUS-APP-STATUS-TITLE-{key}" label="{name} (Not installed)" />\n'
                  f'      <ITEM id="NEXUS-APP-STATUS-BACK-{key}" label="Back" link="subgroup" subgroup="NEXUS-CHANNEL-APPS" />\n'
                  '  </MENUGROUP>\n')
    group = group.encode()
    if original.count(anchor) != 1 or original.count(b'</RESOURCE>') != 1:
        raise ValueError('Expected unique OEM menu anchors')
    result = original.replace(anchor, icon + anchor).replace(b'</RESOURCE>', group + b'</RESOURCE>')
    assert result.replace(icon, b'').replace(group, b'') == original
    before, after = ET.fromstring(original), ET.fromstring(result)
    old_groups = {g.attrib['id']: g for g in before.findall('bn:MENUGROUP', NS)}
    new_groups = {g.attrib['id']: g for g in after.findall('bn:MENUGROUP', NS)}
    assert set(new_groups) - set(old_groups) == {'NEXUS-CHANNEL-APPS',
        *('NEXUS-APP-STATUS-'+key for key, _ in SAMPLE_APPS)}
    def structure(element):
        return (element.tag, element.attrib, (element.text or '').strip(),
                tuple(structure(child) for child in element))
    for name, old in old_groups.items():
        new = new_groups[name]
        if name == 'GROUP-CHANNEL':
            new.remove(next(i for i in new if i.attrib.get('id') == 'NEXUS-APPS'))
        assert structure(new) == structure(old), name
    app = new_groups['NEXUS-CHANNEL-APPS']
    assert [i.attrib['label'] for i in app.findall('bn:ITEM', NS)] == [n for _, n in SAMPLE_APPS]
    assert all(i.attrib['link'] == 'subgroup' and 'href' not in i.attrib for i in app.findall('bn:ITEM', NS))
    return result
