# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
"""Add a physical Disc entry while retaining the original signed game scripts."""

import hashlib
from xml.etree import ElementTree

TOP_HASH = 'feaba54f4ad6ecb4bc34b1166b6da2d2b93a8c26650bea01607d2d63f95a1b46'
GAME_HASH = '7f1cf0257392357f506d6c33d8837e0ac1af20b94353f6bb50bac72f8a44ec57'


def make_pages(top, game):
    if hashlib.sha256(game).hexdigest() != GAME_HASH:
        raise ValueError('Collection entry requires the pinned preview XML inputs')
    anchor = b'      <ITEM id="BNCH-GAME-COLLECTION" label="Game Collection" link="href" linkargs="mode=correction" href="file:/opt0/bn/script/game/game.xml" />'
    if top.count(anchor) != 1:
        raise ValueError('Expected one Game Collection Top Menu entry')
    disc = b'      <ITEM id="NEXUS-PLAY-DISC" label="Play Disc" link="href" linkargs="nexus_disc=1" href="file:/opt0/bn/script/game/nexus-disc.xml" />'
    if hashlib.sha256(top).hexdigest() == TOP_HASH:
        updated_top = top.replace(anchor, anchor + b'\n' + disc)
    elif top.count(disc) == 1 and hashlib.sha256(top.replace(anchor + b'\n' + disc, anchor)).hexdigest() == TOP_HASH:
        updated_top = top
    else:
        raise ValueError('Unexpected Top Menu layout; refuse to duplicate or replace entries')
    old_title = b'<TEXT id="msggame_ch_game"\tvalue=\'Game Collection\' />'
    if game.count(old_title) != 1:
        raise ValueError('Expected the original game-page title')
    disc_page = game.replace(old_title, b'<TEXT id="msggame_ch_game"\tvalue=\'Play Disc\' />')
    for page in (updated_top, disc_page):
        ElementTree.fromstring(page)
    return {'top.xml': updated_top, 'nexus-disc.xml': disc_page}
