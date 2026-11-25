# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
import hashlib
from xml.etree import ElementTree as ET

NS = {'b': 'http://www.scei.co.jp/bn/2002/'}


def move_browser(top, expected_sha):
    assert hashlib.sha256(top).hexdigest() == expected_sha, 'Unexpected retained Top Menu'
    lines = top.splitlines(keepends=True)
    original = next(line for line in lines if b'id="UTILITY-BROWSER"' in line)
    anchor = next(line for line in lines if b'id="ITEM-CHANNEL"' in line)
    assert top.count(original) == top.count(anchor) == 1
    relocated = original.replace(b'label="Save Data Management"', b'label="Browse"')
    # Keep inode size/allocation unchanged with insignificant XML whitespace.
    padding = len(original)-len(relocated)
    assert padding > 0 and relocated.endswith(b'\n')
    relocated = relocated[:-1]+b' '*padding+b'\n'
    updated = top.replace(original, b'').replace(anchor, relocated+anchor)
    assert len(updated) == len(top)
    before, after = ET.fromstring(top), ET.fromstring(updated)
    groups = lambda tree: {g.attrib['id']: g for g in tree.findall('b:MENUGROUP', NS)}
    old_groups, new_groups = groups(before), groups(after)
    item = new_groups['GROUP-TOPMENU'].find("b:ITEM[@id='UTILITY-BROWSER']", NS)
    assert item is not None and item.attrib == {
        'id': 'UTILITY-BROWSER', 'label': 'Browse', 'link': 'href',
        'href': 'file:/opt0/bn/script/utility/browser.xml'}
    assert new_groups['GROUP-UTILITY'].find("b:ITEM[@id='UTILITY-BROWSER']", NS) is None
    assert len(after.findall(".//b:ITEM[@id='UTILITY-BROWSER']", NS)) == 1
    # Undo only the requested move/label in the parsed tree; everything must match.
    new_groups['GROUP-TOPMENU'].remove(item)
    item.set('label', 'Save Data Management')
    old_items = list(old_groups['GROUP-UTILITY'])
    index = next(i for i, row in enumerate(old_items) if row.attrib.get('id') == 'UTILITY-BROWSER')
    new_groups['GROUP-UTILITY'].insert(index, item)
    def structure(node):
        return node.tag, node.attrib, (node.text or '').strip(), tuple(map(structure, node))
    assert structure(before) == structure(after), 'Unrelated XML structure changed'
    return updated
