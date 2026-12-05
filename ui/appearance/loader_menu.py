# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
"""Default Game Loader submenu using the signed Top Menu's existing links."""
import re
from xml.etree import ElementTree as ET


COLLECTION_OPTIONS = (
    ('nexus_favorite', 'Add to Favorites'),
    ('nexus_game_settings', 'Game Settings'),
    ('msggame_optmenu_info', 'Information'),
)
LEGACY_COLLECTION_OPTIONS = COLLECTION_OPTIONS + (
    ('msggame_navimenu_add_title', 'Add to Navigator Menu'),
    ('msggame_optmenu_delete', 'Delete'),
)
NAVIGATOR_COLLECTION_OPTIONS = COLLECTION_OPTIONS + (('nexus_navigator', 'Add to Navigator Menu'),)


def remove_stock_game_actions(page):
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    groups = ('optmenu1', 'optmenu2', 'optmenu4')

    def option_rows(xml, group):
        rows = xml.findall(f".//b:MENUGROUP[@id='{group}']/b:ITEM", ns)
        return tuple((row.get('id'), row.get('label')) for row in rows)

    original = ET.fromstring(page)
    count = 0
    for group in groups:
        rows = option_rows(original, group)
        assert rows in (LEGACY_COLLECTION_OPTIONS, COLLECTION_OPTIONS), group
        count += len(rows) - len(COLLECTION_OPTIONS)
    retired = rb'(?m)^[ \t]*<ITEM id="(?:msggame_navimenu_add_title|msggame_optmenu_delete)"[^>\r\n]*/>[ \t]*(?=\r?$)'
    # Keep the existing XML length so an image update can reuse its blocks.
    updated, removed = re.subn(retired, lambda match: b' ' * len(match[0]), page)
    assert removed == count
    parsed = ET.fromstring(updated)
    for group in groups:
        assert option_rows(parsed, group) == COLLECTION_OPTIONS, group
    return updated


def add_navigator_game_options(page):
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    root = ET.fromstring(page)
    groups = ('optmenu1', 'optmenu2', 'optmenu4')

    def rows(xml, group):
        return tuple((item.get('id'), item.get('label')) for item in
                     xml.findall(f".//b:MENUGROUP[@id='{group}']/b:ITEM", ns))

    if all(rows(root, group) == NAVIGATOR_COLLECTION_OPTIONS for group in groups):
        return page
    page = remove_stock_game_actions(page)
    entry = b'\t    <ITEM id="nexus_navigator" label="Add to Navigator Menu" />'
    for group in groups:
        start = page.index(f'<MENUGROUP id="{group}"'.encode())
        end = page.index(b'</MENUGROUP>', start)
        menu = page[start:end]
        info = re.search(rb'(?m)^[ \t]*<ITEM id="msggame_optmenu_info"[^\r\n]*\r?\n', menu)
        assert info, group
        after = info.end()
        blank = re.match(rb' +(?=\r?\n)', menu[after:])
        if blank and blank.end() >= len(entry):
            replacement = entry.ljust(blank.end())
            page = page[:start + after] + replacement + page[start + after + blank.end():]
        else:
            newline = b'\r\n' if info[0].endswith(b'\r\n') else b'\n'
            page = page[:start + after] + entry + newline + page[start + after:]
    updated = ET.fromstring(page)
    assert all(rows(updated, group) == NAVIGATOR_COLLECTION_OPTIONS for group in groups)
    return page


def add_disc_picker_options(page):
    for group in (b'optmenu1', b'optmenu2', b'optmenu4'):
        marker = b'<MENUGROUP id="' + group + b'"'
        alternate = marker.replace(b'optmenu', b'gptmenu')
        if alternate in page:
            continue
        start = page.index(marker)
        end = page.index(b'</MENUGROUP>', start)
        menu = page[start:end]
        assert b'id="nexus_navigator"' in menu and menu.count(b'<ITEM ') == 4
        extra = menu.replace(marker, alternate, 1) + b'<ITEM id="nexus_launch_disc" label="Launch Disc" />\n</MENUGROUP>\n'
        page = page[:start] + extra + page[start:]
    ET.fromstring(page)
    return page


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


def enable_opl_default(top):
    disabled = b'<ITEM id="NEXUS-DEFAULT-OPL" label="OPL" link="disable" />'
    enabled = b'<ITEM id="NEXUS-DEFAULT-OPL" label="OPL" link="subgroup" subgroup="GROUP-UTILITY" />'
    assert top.count(disabled) == 1
    updated = top.replace(disabled, enabled)
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    group = ET.fromstring(updated).find("b:MENUGROUP[@id='NEXUS-DEFAULT-LOADER']", ns)
    assert [(row.get('label'), row.get('link'), row.get('subgroup')) for row in group.findall('b:ITEM', ns)] == [
        ('Neutrino', 'subgroup', 'GROUP-UTILITY'), ('OPL', 'subgroup', 'GROUP-UTILITY')]
    return updated


def add_default_memory_card(top):
    top = enable_opl_default(top)
    end = top.index(b'  </MENUGROUP>', top.index(b'<MENUGROUP id="NEXUS-DEFAULT-LOADER"'))
    top = top[:end] + b'    <ITEM id="NEXUS-DEFAULT-CARD" label="Memory Card" link="subgroup" subgroup="NEXUS-CARD-DEFAULT" />\n' + top[end:]
    group = b'''  <MENUGROUP id="NEXUS-CARD-DEFAULT" menutype="label" order="left" bgm="continue" mediadetect="false" retgroup="NEXUS-DEFAULT-LOADER" retitem="NEXUS-DEFAULT-CARD">
    <TITLE id="TITLE-NEXUS-CARD-DEFAULT" label="Default Memory Card" />
    <ITEM id="NEXUS-CARD-PHYSICAL" label="Physical Memory Card" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />
    <ITEM id="NEXUS-CARD-SHARED" label="Shared 64 MB" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />
  </MENUGROUP>
'''
    updated = top.replace(b'</RESOURCE>', group+b'</RESOURCE>')
    ET.fromstring(updated)
    return updated


def add_default_ps1_memory_card(top):
    anchor = b'<MENUGROUP id="NEXUS-DEFAULT-LOADER"'
    if anchor not in top or b'id="NEXUS-PS1-CARD-DEFAULT"' in top:
        return top
    end = top.index(b'  </MENUGROUP>', top.index(anchor))
    row = b'    <ITEM id="NEXUS-DEFAULT-PS1-CARD" label="PS1 Memory Card" link="subgroup" subgroup="NEXUS-PS1-CARD-DEFAULT" />\n'
    group = b'''  <MENUGROUP id="NEXUS-PS1-CARD-DEFAULT" menutype="label" order="left" bgm="continue" mediadetect="false" retgroup="NEXUS-DEFAULT-LOADER" retitem="NEXUS-DEFAULT-PS1-CARD">
    <TITLE id="TITLE-NEXUS-PS1-CARD-DEFAULT" label="Default PS1 Memory Card" />
    <ITEM id="NEXUS-PS1-CARD-VIRTUAL" label="PS1 Virtual Memory Card" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />
    <ITEM id="NEXUS-PS1-CARD-PHYSICAL" label="PS1 Physical Memory Card" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />
  </MENUGROUP>
'''
    updated = (top[:end] + row + top[end:]).replace(b'</RESOURCE>', group + b'</RESOURCE>')
    ET.fromstring(updated)
    return updated


def add_default_ps2_logo(top):
    anchor = b'    <ITEM id="NEXUS-DEFAULT-CARD"'
    entry = b'    <ITEM id="NEXUS-DEFAULT-PS2LOGO" label="Show PS2 Logo" link="subgroup" subgroup="NEXUS-PS2LOGO-DEFAULT" />\n'
    group = b'''  <MENUGROUP id="NEXUS-PS2LOGO-DEFAULT" menutype="label" order="left" bgm="continue" mediadetect="false" retgroup="NEXUS-DEFAULT-LOADER" retitem="NEXUS-DEFAULT-PS2LOGO">
    <TITLE id="TITLE-NEXUS-PS2LOGO-DEFAULT" label="Show PS2 Logo" />
    <ITEM id="NEXUS-PS2LOGO-ON" label="PS2 Logo On" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />
    <ITEM id="NEXUS-PS2LOGO-OFF" label="PS2 Logo Off" link="subgroup" subgroup="NEXUS-DEFAULT-LOADER" />
  </MENUGROUP>
'''
    assert top.count(anchor) == 1 and top.count(b'</RESOURCE>') == 1
    updated = top.replace(anchor, entry + anchor).replace(b'</RESOURCE>', group + b'</RESOURCE>')
    ET.fromstring(updated)
    return updated


def add_jacket_refresh(top):
    entry = b'      <ITEM id="NEXUS-REFRESH-LIBRARY" label="Refresh Library" link="href" linkargs="mode=correction" href="file:/opt0/bn/script/game/nexus-refresh.xml" />\n'
    anchor = b'      <ITEM id="NEXUS-APPEARANCE" label="Customize" link="subgroup" subgroup="NEXUS-CUSTOMIZE" />\n'
    ns = {'b': 'http://www.scei.co.jp/bn/2002/'}
    assert top.count(anchor) == 1 and top.count(entry) <= 1
    base = top.replace(entry, b'')
    updated = base.replace(anchor, anchor + entry)
    root = ET.fromstring(updated)
    item = "b:ITEM[@id='NEXUS-REFRESH-LIBRARY']"
    utility = root.find("b:MENUGROUP[@id='GROUP-UTILITY']", ns)
    assert utility.find(item, ns).attrib == {
        'id': 'NEXUS-REFRESH-LIBRARY', 'label': 'Refresh Library', 'link': 'href',
        'linkargs': 'mode=correction', 'href': 'file:/opt0/bn/script/game/nexus-refresh.xml',
    }
    assert len(root.findall(f'.//{item}', ns)) == 1
    assert updated.replace(entry, b'') == base
    return updated
