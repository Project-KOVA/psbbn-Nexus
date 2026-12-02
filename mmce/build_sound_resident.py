"""Create the resident-return test from the exact traced launcher and SDRDRV."""
import hashlib
import json
from pathlib import Path
import struct

WORK = Path(__file__).resolve().parents[1] / 'build'
TRACE_SHA = '482905509f271c2abee1dc4fc90ab7ee307c8dfadc3000e38e59ac559eff3560'
MODULE_SHA = 'd2ba295f70cbc2b0c22aef74829ac32e4533a32f6f241d6450bc70ba5561eee7'


def digest(data):
    return hashlib.sha256(data).hexdigest()


def embedded(elf, name):
    shoff = struct.unpack_from('<I', elf, 32)[0]
    step, count = struct.unpack_from('<HH', elf, 46)
    sections = [struct.unpack_from('<10I', elf, shoff+i*step) for i in range(count)]
    matches = []
    for table in sections:
        if table[1] != 2:
            continue
        strings = sections[table[6]]
        for at in range(table[4], table[4]+table[5], table[9]):
            key, address, size, _, _, section = struct.unpack_from('<IIIBBH', elf, at)
            start = strings[4]+key
            if elf[start:start+len(name)+1] == name+b'\0':
                header = sections[section]
                assert header[3] <= address and address+size <= header[3]+header[5]
                matches.append((header[4]+address-header[3], size))
    assert len(matches) == 1
    return matches[0]


def build():
    elf = (WORK/'sdr-start-trace-v01/NEXUS-SDR-TRACE.ELF').read_bytes()
    assert digest(elf) == TRACE_SHA
    start, length = embedded(elf, b'sdrdrv_irx')
    driver = elf[start:start+length]
    assert digest(driver) == MODULE_SHA
    # On StartThread failure SDRDRV takes the branch that returns 1. On
    # success it calls the stage-5 reporter (a0=5 in the delay slot), sets
    # v0=2, and restores the module entry frame. Stop/unload is separate.
    anchor = struct.pack('<7I', 0x10000004, 0x24020001, 0x0411ff55,
                         0x24040005, 0x24020002, 0x8fbf004c, 0x8fb50048)
    assert driver.count(anchor) == 1
    at = driver.index(anchor)+16
    assert at == 0x380
    updated = bytearray(elf)
    struct.pack_into('<I', updated, start+at, 0x24020000)
    old_label, new_label = b'Nexus SDR trace v01\n\0', b'Nexus SDR resid v02\n\0'
    assert elf.count(old_label) == 1 and len(new_label) == len(old_label)
    label = elf.index(old_label)
    assert label+len(old_label) <= start or label >= start+length
    updated[label:label+len(old_label)] = new_label
    out = WORK/'sdr-resident-v02'
    out.mkdir(exist_ok=True)
    path = out/'NEXUS-SDR-RESIDENT-V02.ELF'
    path.write_bytes(updated)
    check = bytearray(path.read_bytes())
    assert len(check) == len(elf) and embedded(check, b'sdrdrv_irx') == (start,length)
    assert sum(a!=b for a,b in zip(driver,check[start:start+length])) == 1
    receipt = dict(elf_sha256=digest(check),sdrdrv_sha256=digest(check[start:start+length]),
                   tested_trace_sha256=TRACE_SHA, irx_instruction_offset=at, hardware_tested=False)
    # Undo just the two intentional edits on the readback. Validate every
    # remaining byte, including all payloads, against the physical trace.
    assert struct.unpack_from('<I',check,start+at)[0] == 0x24020000
    assert check[label:label+len(new_label)] == new_label
    struct.pack_into('<I',check,start+at,0x24020002)
    check[label:label+len(old_label)] = old_label
    assert bytes(check) == elf
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print(receipt)


if __name__ == '__main__':
    build()
