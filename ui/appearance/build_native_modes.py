"""Install exclusive Collection/List modes on owned ordinary-file previews."""

import argparse
import hashlib
import json
import re
import struct
import sys

sys.dont_write_bytecode = True
from prepare_preview import (
    CHUNK, DASHBOARD_OFFSET, EXT2_BYTES, HANDLER_ADDRESS, HERE,
    WHITE_MENU_PREVIEW_HASH, Ext2Reader, copy_range, filesystem_check, wsl, wsl_path,
)
from list_assets import disc, glow
from collection_entry_pages import make_pages

FIXTURE = HERE / 'build/collection-list-test'
# The pinned appearance segment ends at +0xa7c. Use part of the original
# alignment gap so adding the return callback fits the existing ELF allocation.
CODE_ADDRESS = HANDLER_ADDRESS + 0xe00
STATE_ADDRESS = HANDLER_ADDRESS + 0x10000
PAGE = 4096
STATE_BYTES = 16384
FAVORITES_STATE_ADDRESS = HANDLER_ADDRESS + 0x14000
# The combined layout includes Collection, Navigator and Clouds code.
COMBINED_STATE_ADDRESS = HANDLER_ADDRESS + 0x1c000
SHUTDOWN_STATE_ADDRESS = HANDLER_ADDRESS + 0x20000
BROWSE_ICON_CALLS = ((0x5974e0, 'nx_icon_job'), (0x5951b8, 'nx_icon_model'),
                     (0x5953ac, 'nx_icon_model'), (0x597fdc, 'nx_icon_read_entry'))
FAVORITES_STATE_BYTES = 49152
CALLBACKS = ((0x57af1c, 0x509f70, 'collection_receive'), (0x57b0a4, 0x519330, 'collection_pad'),
             (0x57aa30, 0x4e9468, 'collection_album_mode'),
             (0x57b104, 0x51c9b0, 'collection_frame_rate'),
             (0x57a7e0, 0x4d1ea8, 'collection_import_start'),
             (0x57a7e8, 0x4d1ee0, 'collection_import_status'),
             (0x57a39c, 0x4cb028, 'collection_anim_state'),
             (0x57b298, 0x527f38, 'collection_xml_load'),
             (0x57ac04, 0x4fad00, 'collection_jacket_lstat'),
             (0x57acc8, 0x4fe848, 'carousel_img_start'),
             (0x57acd8, 0x5008e0, 'carousel_img_sync'),
             (0x57ad28, 0x500e30, 'carousel_img_width'),
             (0x57ad30, 0x500ec8, 'carousel_img_height'),
             (0x57ad40, 0x500ff8, 'carousel_img_texture'),
             (0x57a2fc, 0x4c76f0, 'carousel_apply_texture'))
ACTION_CACHE_CALLS = (
    (0x532550, (0x8f99992c, 0x0320f809, 0), 'collection_action_uri'),
    (0x5326c8, (0x8f999fec, 0x0320f809, 0), 'collection_action_image'),
)
CREATORS = (
    (0x93f66c, 0x4c2cf8, 'collection_null'),
    (0x93f690, 0x4c2f10, 'collection_plane'),
    (0x93f69c, 0x4c2f10, 'collection_plane'),
    (0x93f6d8, 0x4c4160, 'collection_hermite'),
    (0x93f6bc, 0x4c3110, 'collection_plain_label'),
    (0x93fb38, 0x4c3260, 'collection_label'),
)
VISIBILITY = (
    (0x4c51e8, 'collection_show'), (0x4c5368, 'collection_hide'),
    (0x4c52a8, 'collection_show_children'), (0x4c53d8, 'collection_hide_children'),
    (0x51ae60, 'collection_system'),
    (0x519908, 'collection_attach'),
    (0x4c5f38, 'collection_position'),
    (0x4c9ae0, 'collection_move'),
)
FAVORITES_CALLBACKS = (
    (0x4e7870, 'collection_catalog_query'),
    (0x4f24e8, 'collection_dom_data'),
    (0x4f38d0, 'collection_dom_set_data'),
    (0x51a3b0, 'collection_category_cursor'),
    (0x50a280, 'collection_option_reply'),
)
NAVIGATOR_CALLBACKS = (
    (0x50e330, 'collection_navigator_count'),
    (0x50d9d8, 'collection_navigator_get'),
    (0x50df88, 'collection_navigator_remove'),
)
SONIC_SETTINGS_CALLBACKS = ((0x4ce888, 'collection_sonic_path'),
                            (0x4d1048, 'collection_sonic_commit'))
SCRIPTS = {
    '/bn/script/game/game.bnx': '565ac969323e456a551d022884215febfcc8156ccd9499f5d4255aba8e0ec5c2',
    '/bn/script/parts/general_menu.bnx': 'f8028b0ca1f8f18f5afd708c28a59a677e3771f743d1da87b7ad6a9eb2cb85df',
    '/bn/script/parts/radio_button_v.bnx': '823e3ddbcfa683e723b64c3ba5aec4e8f93700b9b0eb839bb603b5fa3c553205',
    '/bn/script/system/fg.bnx': '7db2266c54a345b1cca0c54dcdf859007ba71da2d338c66a29ba8043b96d1510',
    '/bn/script/game/game_dialog.bnx': '844a2387030e5a5efa4407b0b434178e12a1210d9e64b8ecc1a1f47a98019a87',
    '/bn/script/game/infomenu.bnx': '2bfa7eb8edab9e3ba0e9fc2065f6252fa596b25bbe17d9901a94a14579f49bbe',
    '/bn/script/parts/focus.bnx': '6bc360841f5897fdbc450cdea2fc7588a397022836e0405ad5a6704faf1eb8c6',
}
NAVIGATOR_SCRIPTS = {
    '/bn/script/system/navimenu/navimenu.bnx': '95a6af8fe998834fab5fc01c36fa55e40ebe04f466c53c1d4f9e1fe222d7e707',
    '/bn/script/system/navimenu/list.bnx': '5f24d00daa830c45f8ee8ff020a39643147d01aa8bede6ea9df396e71c3e6fb5',
}


def build_extension(output, *, favorites=False, opl_settings=False, logo_effects=False, library=False, ps1=False,
                    oem_game_settings=False, combined_layout=False, apps=False, navigator_shutdown=False,
                    browse_icon_reuse=False, vmc_console=False, music_refresh=False, stock_refresh=False):
    state_address = collection_state_address(favorites, combined_layout, navigator_shutdown or music_refresh)
    state_bytes = (FAVORITES_STATE_BYTES if favorites else STATE_BYTES) + (PAGE if stock_refresh else 0)
    main = output / 'collection-view.o'
    actions = output / 'collection-action-modules.o'
    calls = output / 'collection-call.o'
    elf = output / 'collection-view.elf'
    binary = output / 'collection-view.bin'
    linker = output / 'collection-view.ld'
    linker.write_text(
        'SECTIONS { '
        f'.text {CODE_ADDRESS:#x} : {{ *(.text .text.*) *(.rodata .rodata.*) }} '
        f'.bss {state_address:#x} (NOLOAD) : {{ *(.bss .bss.* COMMON) state_end = .; }} '
        '/DISCARD/ : { *(*) } }\n', encoding='ascii')
    # R5900 has single-precision FPU registers. Generic MIPS II emits
    # unsupported ldc1/sdc1 callee saves even for float-only C functions.
    compiler = ('mipsel-linux-gnu-gcc', '-std=gnu99', '-O2', '-march=r5900', '-msingle-float', '-mabi=32',
                '-mno-abicalls', '-fno-pic', '-fno-pie', '-fno-builtin', '-ffreestanding',
                '-fno-tree-loop-distribute-patterns', '-fno-stack-protector', '-G0', '-Wall', '-Wextra', '-Werror',
                f'-DNEXUS_FAVORITES_PREVIEW={int(favorites)}', f'-DNEXUS_OPL_PREVIEW={int(opl_settings)}',
                f'-DNEXUS_LOGO_EFFECTS={int(logo_effects)}', '-c')
    compiler=(*compiler[:-1],f'-DNEXUS_LIBRARY_PREVIEW={int(library)}',f'-DNEXUS_PS1_PREVIEW={int(ps1)}',
              f'-DNEXUS_OEM_GAME_SETTINGS={int(oem_game_settings)}', f'-DNEXUS_APPS_PREVIEW={int(apps)}',
              f'-DNEXUS_NAVIGATOR_SHUTDOWN={int(navigator_shutdown)}', f'-DNEXUS_VMC_CONSOLE={int(vmc_console)}',
              f'-DNEXUS_MUSIC_REFRESH={int(music_refresh)}', f'-DNEXUS_STOCK_REFRESH={int(stock_refresh)}', '-c')
    commands = [
        (*compiler, wsl_path(HERE / 'collection_modes.c'), '-o', wsl_path(main)),
        (*compiler, wsl_path(HERE / 'collection_action_modules.c'), '-o', wsl_path(actions)),
        ('mipsel-linux-gnu-as', '-march=r5900', *(('--defsym', 'NX_STOCK_REFRESH=1') if stock_refresh else ()),
         '-o', wsl_path(calls), wsl_path(HERE / 'collection_call.S')),
    ]
    objects = [main, actions, calls]
    if browse_icon_reuse:
        source = HERE.parents[1] / 'src/browse'
        models, bridge = output / 'browse-models.o', output / 'browse-bridge.o'
        commands.extend([
            (*compiler, wsl_path(source / 'icon_reuse.c'), '-o', wsl_path(models)),
            ('mipsel-linux-gnu-as', '-march=r5900', '-o', wsl_path(bridge), wsl_path(source / 'icon_reuse.S')),
        ])
        objects.extend([models, bridge])
    commands.extend([
        ('mipsel-linux-gnu-ld', '-T', wsl_path(linker), '-o', wsl_path(elf), *(wsl_path(obj) for obj in objects)),
        ('mipsel-linux-gnu-objcopy', '-O', 'binary', '-j', '.text', wsl_path(elf), wsl_path(binary)),
    ])
    for command in commands:
        result = wsl(*command)
        if result.returncode:
            raise ValueError((result.stdout + result.stderr).decode(errors='replace'))
    disassembly = wsl('mipsel-linux-gnu-objdump', '-d', wsl_path(elf))
    if disassembly.returncode:
        raise ValueError(disassembly.stderr.decode(errors='replace'))
    listing = disassembly.stdout.decode('ascii')
    (output / 'extension.asm').write_text(listing, encoding='ascii')
    invalid = re.findall(r'(?m)^\s*[0-9a-f]+:\s+[0-9a-f]+\s+((?:ldc1|sdc1|\w+\.d)\b[^\n]*)', listing)
    if invalid:
        raise ValueError('Unsupported PS2 floating-point instructions: ' + str(invalid))
    (output / 'isa-audit.json').write_text(json.dumps(dict(
        processor='r5900', floating_point='single precision',
        unsupported_double_precision_instructions=invalid,
        object_sha256=hashlib.sha256(main.read_bytes()).hexdigest()), indent=2) + '\n')
    result = wsl('mipsel-linux-gnu-nm', '--defined-only', wsl_path(elf))
    if result.returncode:
        raise ValueError(result.stderr.decode(errors='replace'))
    symbols = {name: int(address, 16) for address, _, name in
               (line.split() for line in result.stdout.decode('ascii').splitlines())}
    (output / 'symbols.json').write_text(json.dumps(symbols, indent=2) + '\n')
    if symbols['state_end'] > state_address + state_bytes:
        raise ValueError('Mode state exceeds its mapped pages')
    return symbols, binary.read_bytes()


def collection_state_address(favorites, combined_layout, expanded=False):
    if combined_layout:
        assert favorites
        return SHUTDOWN_STATE_ADDRESS if expanded else COMBINED_STATE_ADDRESS
    return FAVORITES_STATE_ADDRESS if favorites else STATE_ADDRESS


def patch_dashboard(dashboard, output, *, favorites=False, sonic_settings=False, opl_settings=False, logo_effects=False,
                    library=False, ps1=False, oem_game_settings=False, combined_layout=False, apps=False,
                    navigator_shutdown=False, browse_icon_reuse=False, vmc_console=False, music_refresh=False, stock_refresh=False):
    assert not opl_settings or (favorites and sonic_settings)
    assert not ps1 or (library and favorites and sonic_settings)
    assert not navigator_shutdown or (library and combined_layout)
    assert not browse_icon_reuse or navigator_shutdown  # Use the expanded preview address range.
    assert not music_refresh or combined_layout
    assert not stock_refresh or (music_refresh and library and ps1)
    state_address = collection_state_address(favorites, combined_layout, navigator_shutdown or music_refresh)
    state_bytes = (FAVORITES_STATE_BYTES if favorites else STATE_BYTES) + (PAGE if stock_refresh else 0)
    if hashlib.sha256(dashboard).hexdigest() != WHITE_MENU_PREVIEW_HASH:
        raise ValueError('The game view requires the audited white-menu preview')
    reference = (HERE.parents[1] / 'private/open-bn-v01/verified/bn-english.elf').read_bytes()
    if hashlib.sha256(reference).hexdigest() != '18eb1e3eb69668ceceecea3296b9a5a6819dc676a2963884803ff8d2cfe6195f':
        raise ValueError('Unexpected read-only native research baseline')
    def code_range(executable, address, length):
        phoff = struct.unpack_from('<I', executable, 28)[0]
        phnum = struct.unpack_from('<H', executable, 44)[0]
        for index in range(phnum):
            kind, offset, start, _, size, _, _, _ = struct.unpack_from('<8I', executable, phoff + index*32)
            if kind == 1 and start <= address and address + length <= start + size:
                return executable[offset + address-start:offset + address-start + length]
        raise ValueError('Native input range is not file-backed')
    entries = []
    for address, length in ((0x51a660, 0x748), (0x4e9468, 0xa0c), (0x519330, 0x5d8), (0x519908, 0x700),
                            (0x51c9b0, 0x18), (0x4d1ea8, 0x38), (0x4d1ee0, 0x38),
                            (0x4cb028, 0x108),
                            (0x527f38, 0x564), (0x528fc0, 0x24c),
                            (0x532260, 0x25d8), (0x480cc8, 0x7c), (0x480d48, 0x134),
                            (0x483ec0, 0xc8), (0x5a4b80, 0x1c0), (0x5c6420, 0xcbc),
                            (0x535070, 0x80), (0x5350f0, 0x27c), (0x535370, 0x27c),
                            (0x913228, 0x37c),
                            (0x4fe848, 0x199c), (0x5008e0, 0xa0), (0x500ff8, 0xac),
                            (0x5010a8, 0x10c), (0x5011b8, 0x138),
                            (0x7892b0, 0x1e3c), (0x78b530, 0x78),
                            (0x51a148, 0x268), (0x4e56b8, 0x1d08),
                            (0x4c5f38, 0x150), (0x4c9ae0, 0x8e0), (0x5012f0, 0x100),
                            (0x4fad00, 0x5e0), (0x911ba0, 0x10), (0x500e30, 0x98),
                            (0x4e7870, 0x5c0), (0x4f24e8, 0x13e4), (0x4f38d0, 0x5e0), (0x51a3b0, 0x2ac),
                            (0x50a280, 0x15c), (0x537ab0, 0x368), (0x4ca3c0, 0x1c0),
                            (0x500ec8, 0x98), (0x4c76f0, 0x180)):
        actual = code_range(dashboard, address, length)
        if actual != code_range(reference, address, length):
            raise ValueError('Collection-entry API differs from the pinned research input')
        entries.append(dict(address=hex(address), bytes=length, sha256=hashlib.sha256(actual).hexdigest()))
    if navigator_shutdown:
        # Match main, its cleanup loop, the named dialog functions and the
        # final bnReboot GOT entry against the independently rebuilt control.
        for address, length in ((0x4ba638, 0x2268), (0x4b4168, 0x730), (0x4b5078, 0x48),
                                (0x4d0050, 0x54), (0x100d48f0, 4)):
            actual = code_range(dashboard, address, length)
            if actual != code_range(reference, address, length):
                raise ValueError(f'Unexpected original shutdown path at {address:#x}')
            entries.append(dict(address=hex(address), bytes=length, sha256=hashlib.sha256(actual).hexdigest()))
    if browse_icon_reuse:
        # The hooks use the stock o32 stack and string layouts. Pin their full
        # functions and the guest read/allocator imports to the rebuilt control.
        for address, length in ((0x593f48, 0x1ae4), (0x596b88, 0xb38), (0x597eb8, 0x298),
                                (0x79b1e0, 0x7fcc), (0x7c84c0, 0x38), (0x100d23cc, 4),
                                (0x100d5204, 4), (0x100d9794, 4)):
            actual = code_range(dashboard, address, length)
            if actual != code_range(reference, address, length):
                raise ValueError(f'Unexpected original Browse icon path at {address:#x}')
            entries.append(dict(address=hex(address), bytes=length, sha256=hashlib.sha256(actual).hexdigest()))
    (output / 'entry-api-audit.json').write_text(json.dumps(entries, indent=2) + '\n')
    if sonic_settings:
        for address, length in ((0x4ce888, 5012), (0x4d0ee0, 356), (0x4d1048, 160), (0x4949a8, 668)):
            assert code_range(dashboard, address, length) == code_range(reference, address, length)
        signed = HERE.parents[1] / 'private/launch-v15/game-expanded.cells'
        cells = signed.read_bytes()
        assert hashlib.sha256(cells).hexdigest() == '8c3d4d04f2087986b5929992aed93298c794dbe15a53ccd8e54db27591ccd1fd'
        for address, index in ((0x14264, 81), (0x14770, 99), (0x148bc, 100), (0x14904, 101)):
            assert struct.unpack_from('<2I', cells, address) == (123, index)
    if favorites:
        from workspace_paths import UNBOUND_ROOT
        top = UNBOUND_ROOT / 'private/analysis/script-index-r2/cells/psbbn-definitive-patch-v4.3.0/__linux.4/bn/script/top_list.cells.bin'
        cells = top.read_bytes()
        assert hashlib.sha256(cells).hexdigest() == '378a8cddcf9eb21181707a9c759925418bdefdef3ce8601e6e0f2753b886ce69'
        for address, words in ((0x2e08, (123, 11)), (0xe130, (39, 2872)), (0xe148, (49, 0x2cac)),
                               (0xe160, (39, 2876)), (0xe178, (49, 0x2cac)),
                               (0x5ce8, (49, 0xe0c8)), (0x7cf4, (49, 0xe0c8)), (0xef10, (49, 0xe0c8)),
                               (0xde64, (49, 0x2344)), (0x23d0, (39, 304)), (0x23e8, (123, 35)),
                               (0x2400, (39, 316)), (0x2418, (123, 35))):
            assert struct.unpack_from('<2I', cells, address) == words, hex(address)
    def code_word(address):
        phoff = struct.unpack_from('<I', dashboard, 28)[0]
        phnum = struct.unpack_from('<H', dashboard, 44)[0]
        for i in range(phnum):
            kind, offset, start, _, size, _, _, _ = struct.unpack_from('<8I', dashboard, phoff+i*32)
            if kind == 1 and start <= address <= start+size-4:
                return struct.unpack_from('<I', dashboard, offset+address-start)[0]
        raise ValueError('Native audit address is not file-backed')
    audit = {0x7198f8: 0x8c82003c, 0x719910: 0x8c820040,
             0x4c53ac: 0xac40003c, 0x4c5464: 0xae000040,
             0x4cb120: 0x24020001, 0x4cb128: 0x24020002}
    for address, expected in audit.items():
        if code_word(address) != expected:
            raise ValueError('Unexpected native visibility implementation')
    (output / 'native-api-audit.json').write_text(json.dumps(
        {'object_table_get': '0x4b5930', 'visibility_words': {hex(k): hex(v) for k, v in audit.items()}}, indent=2)+'\n')
    symbols, code = build_extension(output, favorites=favorites, opl_settings=opl_settings,
                                    logo_effects=logo_effects, library=library, ps1=ps1,
                                    oem_game_settings=oem_game_settings, combined_layout=combined_layout, apps=apps,
                                    navigator_shutdown=navigator_shutdown, browse_icon_reuse=browse_icon_reuse,
                                    vmc_console=vmc_console, music_refresh=music_refresh, stock_refresh=stock_refresh)
    if not code or CODE_ADDRESS + len(code) > state_address:
        raise ValueError('Collection code overlaps its state')
    if dashboard[308:340] != bytes(32) or struct.unpack_from('<H', dashboard, 44)[0] != 8:
        raise ValueError('No room for the Collection state program header')
    _, offset, address, _, current_size, _, flags, _ = struct.unpack_from('<8I', dashboard, 180)
    if (address != HANDLER_ADDRESS or flags != 5 or offset + current_size != len(dashboard)
            or address + current_size > CODE_ADDRESS):
        raise ValueError('Unexpected appearance code segment')
    result = bytearray(dashboard)
    result.extend(bytes(CODE_ADDRESS - HANDLER_ADDRESS - current_size))
    result.extend(code)
    end = len(result)
    state_file_offset = (end + PAGE - 1) & ~(PAGE - 1)
    result.extend(bytes(state_file_offset - end + state_bytes))
    struct.pack_into('<II', result, 196, end - offset, end - offset)
    result[244:340] = dashboard[212:308]
    struct.pack_into('<8I', result, 212, 1, state_file_offset, state_address, state_address, state_bytes, state_bytes, 6, PAGE)
    struct.pack_into('<H', result, 44, 9)
    struct.pack_into('<II', result, 68, 288, 288)
    callbacks = list(CALLBACKS)
    if oem_game_settings:
        # Navigator and Game Settings colors wrap the existing appearance shims.
        callbacks += [(0x57a26c, HANDLER_ADDRESS + 0x600, 'collection_settings_set_color'),
                      (0x57a354, HANDLER_ADDRESS + 0x610, 'collection_settings_title_fade')]
    for name, entry, symbol in CREATORS:
        pattern = struct.pack('<II', name, entry)
        location = dashboard.find(pattern)
        if location < 0 or dashboard.find(pattern, location + 1) >= 0:
            raise ValueError(f'Expected one native registration for {name:#x}')
        callbacks.append((location + 4, entry, symbol))
    for entry, symbol in (VISIBILITY + (FAVORITES_CALLBACKS if favorites else ()) +
                          (NAVIGATOR_CALLBACKS if library else ()) +
                          (SONIC_SETTINGS_CALLBACKS if sonic_settings else ())):
        matches = [offset for offset in range(0x579000, 0x57c000, 4)
                   if struct.unpack_from('<I', dashboard, offset)[0] == entry]
        if len(matches) != 1:
            raise ValueError(f'Expected one callback for {entry:#x}')
        callbacks.append((matches[0], entry, symbol))
    for location, original, symbol in callbacks:
        if struct.unpack_from('<I', result, location)[0] != original:
            raise ValueError('Unexpected Collection callback')
        target = symbols[symbol]
        if not CODE_ADDRESS <= target < CODE_ADDRESS + len(code) or target % 4:
            raise ValueError('Collection callback outside its code segment')
        struct.pack_into('<I', result, location, target)
    for address, expected, symbol in ACTION_CACHE_CALLS:
        assert code_range(dashboard, address - 4, 12) == struct.pack('<3I', *expected)
        for index in range(struct.unpack_from('<H', dashboard, 44)[0]):
            kind, offset, start, _, size, *_ = struct.unpack_from('<8I', dashboard, 52 + index*32)
            if kind == 1 and start <= address < start + size:
                target = symbols[symbol]
                assert CODE_ADDRESS <= target < CODE_ADDRESS + len(code) and target % 4 == 0
                struct.pack_into('<I', result, offset + address - start, 0x0c000000 | (target >> 2))
                break
        else:
            raise ValueError('Missing action cache call site')
    if navigator_shutdown:
        address = 0x4ba7f0
        target = symbols['navigator_finish_dashboard']
        assert CODE_ADDRESS <= target < CODE_ADDRESS + len(code) and target % 4 == 0
        assert code_word(address) == 0x0320f809 and code_word(0x4ba808) == 0x00001021
        # The original RX segment starts at virtual 0x400000, file offset 0.
        assert struct.unpack_from('<4I', dashboard, 52 + 3 * 32) == (1, 0, 0x400000, 0x400000)
        struct.pack_into('<I', result, address - 0x400000, 0x0c000000 | (target >> 2))
        struct.pack_into('<I', result, 0x4ba808 - 0x400000, 0)  # Keep the new return status in v0.
    if browse_icon_reuse:
        for address, symbol in BROWSE_ICON_CALLS:
            target = symbols[symbol]
            assert CODE_ADDRESS <= target < CODE_ADDRESS + len(code) and target % 4 == 0
            assert code_word(address) == 0x0320f809 and code_word(address + 4) == 0
            struct.pack_into('<I', result, address - 0x400000, 0x0c000000 | (target >> 2))
    (output / 'callbacks.json').write_text(json.dumps([
        {'offset': hex(location), 'original': hex(original), 'symbol': symbol,
         'replacement': hex(symbols[symbol])} for location, original, symbol in callbacks], indent=2)+'\n')
    return bytes(result)


def install(image, output, previous=None):
    output.mkdir(exist_ok=False)
    payload = output / 'bn'
    snapshot = output / 'dashboard.ext2'
    with image.open('r+b') as disk:
        fs = Ext2Reader(disk, DASHBOARD_OFFSET, EXT2_BYTES)
        original = fs.contents(fs.lookup('/bn/bn'))
        pages = make_pages(fs.contents(fs.lookup('/bn/script/top.xml')),
                           fs.contents(fs.lookup('/bn/script/game/game.xml')))
        (output / 'original-bn').write_bytes(original)
        for path, expected in SCRIPTS.items():
            if hashlib.sha256(fs.contents(fs.lookup(path))).hexdigest() != expected:
                raise ValueError('Unexpected collection script: ' + path)
        if previous:
            if original != (previous / 'bn').read_bytes():
                raise ValueError('The test fixture differs from the previous staged executable')
            original = (FIXTURE / 'assets/bn').read_bytes()
        payload.write_bytes(patch_dashboard(original, output))
        (output / 'list-disc.tm2').write_bytes(disc())
        (output / 'list-glow.tm2').write_bytes(glow())
        disk.seek(DASHBOARD_OFFSET)
        copy_range(disk, snapshot, EXT2_BYTES)
        batch = output / 'install.debugfs'
        operations = [f'rm /bn/bn', f'write "{wsl_path(payload)}" /bn/bn',
                      'set_inode_field /bn/bn mode 0100755']
        for name, data in pages.items():
            destination = '/bn/script/' + ('game/' if name == 'nexus-disc.xml' else '') + name
            (output / name).write_bytes(data)
            try:
                current = fs.contents(fs.lookup(destination))
            except (ValueError, FileNotFoundError):
                pass
            else:
                if current == data:
                    continue
                operations.append('rm ' + destination)
            operations.extend([f'write "{wsl_path(output / name)}" {destination}',
                               f'set_inode_field {destination} mode 0100644'])
        for name in ('list-disc.tm2', 'list-glow.tm2'):
            destination = '/bn/nexus/appearance/' + name
            try:
                current = fs.contents(fs.lookup(destination))
            except (ValueError, FileNotFoundError):
                pass
            else:
                if current == (output / name).read_bytes():
                    continue
                operations.append('rm ' + destination)
            operations.extend([f'write "{wsl_path(output / name)}" {destination}',
                               f'set_inode_field {destination} mode 0100644'])
        batch.write_text('\n'.join(operations) + '\n', encoding='ascii')
        result = wsl('debugfs', '-w', '-f', wsl_path(batch), wsl_path(snapshot))
        (output / 'debugfs.log').write_bytes(result.stdout + result.stderr)
        if result.returncode or re.search(rb'not found|Usage:|Invalid argument', result.stderr, re.I):
            raise ValueError('Could not stage the list view')
        filesystem_check(snapshot, output / 'fsck.log')
        with snapshot.open('rb') as staged:
            fs = Ext2Reader(staged, 0, EXT2_BYTES)
            if fs.contents(fs.lookup('/bn/bn')) != payload.read_bytes():
                raise ValueError('List view executable readback differs')
            for name, data in pages.items():
                path = '/bn/script/' + ('game/' if name == 'nexus-disc.xml' else '') + name
                if fs.contents(fs.lookup(path)) != data:
                    raise ValueError('Collection-entry page readback differs')
            for name in ('list-disc.tm2', 'list-glow.tm2'):
                if fs.contents(fs.lookup('/bn/nexus/appearance/' + name)) != (output / name).read_bytes():
                    raise ValueError('List artwork readback differs')
            staged.seek(0)
            position = DASHBOARD_OFFSET
            changed_pages = 0
            while data := staged.read(CHUNK):
                disk.seek(position)
                before = disk.read(len(data))
                if len(before) != len(data):
                    raise ValueError('Short preview partition read')
                if before != data:
                    for page in range(0, len(data), PAGE):
                        after_page = data[page:page+PAGE]
                        if before[page:page+PAGE] != after_page:
                            disk.seek(position + page)
                            disk.write(after_page)
                            changed_pages += 1
                position += len(data)
            (output / 'writeback.json').write_text(json.dumps(
                {'changed_pages': changed_pages, 'bytes_written': changed_pages * PAGE,
                 'ordinary_preview_image_only': True}, indent=2) + '\n')
    print(image)
    report = {'image': str(image), 'dashboard_sha256': hashlib.sha256(payload.read_bytes()).hexdigest(),
              'pinned_scripts': SCRIPTS, 'physical_disk_accessed': False,
              'files': {name: hashlib.sha256((output / name).read_bytes()).hexdigest()
                        for name in ('bn', 'list-disc.tm2', 'list-glow.tm2')},
              'pages': {name: hashlib.sha256(data).hexdigest() for name, data in pages.items()},
              'sources': {name: hashlib.sha256((HERE / name).read_bytes()).hexdigest()
                          for name in ('collection_modes.c', 'native_mode_controller.inc', 'list_options.inc', 'text_selector.inc', 'collection_call.S', 'list_assets.py', 'build_native_modes.py', 'collection_entry_pages.py')}}
    (output / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage')
    parser.add_argument('--retest-from')
    parser.add_argument('--preview', action='store_true', help='Update the existing Customize preview, after fixture verification')
    args = parser.parse_args()
    output = FIXTURE / args.stage
    previous = FIXTURE / args.retest_from if args.retest_from else None
    for directory in (output, previous):
        if directory and (directory.parent != FIXTURE or directory.name in ('', '.', '..')):
            raise ValueError('Build directories must be inside the dedicated fixture')
    image = HERE / 'build/appearance.img' if args.preview else FIXTURE / 'appearance.img'
    install(image, output, previous)


if __name__ == '__main__':
    main()
