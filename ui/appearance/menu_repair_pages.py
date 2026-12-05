"""Correct the stock Movie and Photo resources and incomplete Top Menu copies."""
import hashlib
import re

from loader_menu import add_default_ps2_logo


def repair_menu_page(path, page):
    if path == '/bn/script/movie/infomenu.xml':
        if not re.search(rb'id="INFO_DATE"\s+group="info_item"[^>]*retid="album_info"', page):
            return page
        assert hashlib.sha256(page).hexdigest() == '2936da9f98f31e2b6a6022c3b6765298fc2c1cb8cf5a4451389a437767bde228'
        return re.sub(rb'(<TEXT id="INFO_DATE"\s+group="info_item"[^>]*retid=")album_info"', rb'\1info"', page)
    if path == '/bn/script/photo/photo.xml' and b'label="Infomation"' in page:
        assert hashlib.sha256(page).hexdigest() == '04cbe69002aa7bb07aa2c791e7079707fd1c5d9fb509fdd79c60a992806f6cfb'
        return page.replace(b'label="Infomation"', b'label="Information"')
    if b'<ITEM id="NEXUS-DEFAULT-CARD"' in page and b'id="NEXUS-DEFAULT-PS2LOGO"' not in page:
        return add_default_ps2_logo(page)
    return page
