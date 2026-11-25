# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
"""Default Game Loader submenu using the signed Top Menu's existing links."""
from xml.etree import ElementTree as ET


def add_default_loader_menu(top):
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    root = ET.fromstring(top)
    utility = root.find("b:MENUGROUP[@id='GROUP-UTILITY']", ns)
    assert utility is not None and utility.find("b:ITEM[@id='NEXUS-APPEARANCE']", ns) is not None
    entry = b'      <ITEM id="NEXUS-DEFAULT" label="Default" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />\n'
    group = b'''  <MENUGROUP id="NEXUS-DEFAULT-LOADER" menutype="label" order="left" bgm="continue" mediadetect="false" retgroup="GROUP-UTILITY" retitem="NEXUS-DEFAULT">
    <TITLE id="TITLE-NEXUS-DEFAULT-LOADER" label="Default Game Loader" />
    <ITEM id="NEXUS-DEFAULT-NEUTRINO" label="Neutrino" link="subgroup" subgroup="GROUP-UTILITY" />
    <ITEM id="NEXUS-DEFAULT-OPL" label="OPL" link="disable" />
  </MENUGROUP>
'''
    anchor = b'      <ITEM id="NEXUS-APPEARANCE"'
    assert top.count(anchor) == top.count(b'</RESOURCE>') == 1 and b'id="NEXUS-DEFAULT' not in top
    updated = top.replace(anchor, entry + anchor).replace(b'</RESOURCE>', group + b'</RESOURCE>')
    parsed = ET.fromstring(updated)
    utility = parsed.find("b:MENUGROUP[@id='GROUP-UTILITY']", ns)
    submenu = parsed.find("b:MENUGROUP[@id='NEXUS-DEFAULT-LOADER']", ns)
    assert utility.find("b:ITEM[@id='NEXUS-DEFAULT']", ns).get('subgroup') == submenu.get('id')
    assert (submenu.get('retgroup'), submenu.get('retitem')) == ('GROUP-UTILITY', 'NEXUS-DEFAULT')
    options = submenu.findall('b:ITEM', ns)
    assert [(row.get('label'), row.get('link')) for row in options] == [('Neutrino', 'subgroup'), ('OPL', 'disable')]
    assert options[0].get('subgroup') == 'GROUP-UTILITY' and 'href' not in options[1].attrib
    assert updated.replace(entry, b'').replace(group, b'') == top
    return updated


def add_collection_settings(page):
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    original = ET.fromstring(page)
    row = b'\t    <ITEM id="nexus_game_settings" label="Game Settings" />\n'
    updated = page
    for group_id, old_count in (('optmenu1', 3), ('optmenu2', 1), ('optmenu4', 4)):
        group = original.find(f".//b:MENUGROUP[@id='{group_id}']", ns)
        assert group is not None and len(group.findall('b:ITEM', ns)) == old_count
        start = updated.index(f'<MENUGROUP id="{group_id}"'.encode())
        end = updated.index(b'\t</MENUGROUP>', start)
        updated = updated[:end] + row + updated[end:]
    parsed = ET.fromstring(updated)
    for group_id in ('optmenu1', 'optmenu2', 'optmenu4'):
        selector = f".//b:MENUGROUP[@id='{group_id}']/b:ITEM"
        assert [n.attrib for n in parsed.findall(selector, ns)[:-1]] == [n.attrib for n in original.findall(selector, ns)]
        assert parsed.findall(selector, ns)[-1].get('id') == 'nexus_game_settings'
    assert updated.replace(row, b'') == page
    return updated


def add_jacket_refresh(top):
    anchor = b'      <ITEM id="BNCH-GAME-COLLECTION" label="Game Collection" link="href" linkargs="mode=correction" href="file:/opt0/bn/script/game/game.xml" />'
    entry = b'      <ITEM id="NEXUS-REFRESH-LIBRARY" label="Refresh Library" link="href" linkargs="mode=correction" href="file:/opt0/bn/script/game/nexus-refresh.xml" />'
    assert top.count(anchor) == 1 and entry not in top
    updated = top.replace(anchor, anchor + b'\n' + entry)
    root = ET.fromstring(updated)
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    assert root.find(".//b:ITEM[@id='NEXUS-REFRESH-LIBRARY']", ns).get('linkargs') == 'mode=correction'
    return updated
