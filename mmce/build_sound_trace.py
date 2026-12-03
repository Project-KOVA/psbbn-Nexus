"""Build the SDRDRV trace ELF with the pinned offline PS2 SDK container."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess

ROOT = Path('/nexus')
REF = Path('/reference')
PILOT = ROOT / 'build/dev9-pilot-v01'
OUT = Path('/out')
CC = 'mips64r5900el-ps2-elf-gcc'


def digest(data):
    return hashlib.sha256(data).hexdigest()


def extract(file, names):
    blob = file.read_bytes()
    segments = []
    phoff = struct.unpack_from('<I', blob, 28)[0]
    step, count = struct.unpack_from('<HH', blob, 42)
    for i in range(count):
        kind, off, addr, _, size = struct.unpack_from('<5I', blob, phoff+i*step)
        if kind == 1:
            segments.append((off, addr, size))
    symbols = {}
    nm = subprocess.check_output(['mips64r5900el-ps2-elf-nm','-S',file],text=True)
    for line in nm.splitlines():
        fields = line.split()
        if len(fields) != 4 or fields[3] not in names:
            continue
        addr, length = int(fields[0],16), int(fields[1],16)
        offsets = [off+addr-start for off,start,n in segments if start <= addr and addr+length <= start+n]
        assert len(offsets) == 1
        symbols[fields[3]] = blob[offsets[0]:offsets[0]+length]
    assert symbols.keys() == names.keys()
    return symbols


def main():
    os.chdir('/tmp')
    Path('src').mkdir()
    for name,pin in {
        'real_image.c':'da5cfa110bd9670d93498cc39be7283c003526969d35666c844b82fb070980b1',
        'boot_launch.h':'324c9c635cdf6372fdadd0385981f10f5498be9e9aabfd80f5579908fa1f0ab1',
    }.items():
        source = PILOT/'src'/name
        assert digest(source.read_bytes()) == pin
        shutil.copyfile(source, Path('src')/name)
    shutil.copyfile(REF/'src/sound_start.h', 'src/sound_start.h')
    shutil.copytree(REF/'vendor/sdrdrv', 'vendor/sdrdrv')
    Path('build/sdrdrv').mkdir(parents=True)
    pins = {'src/sound_start.h':'8fb6060774a7b2c847356d47464c75a3e36729b16dd0cea42069c5bd16cff32a',
            'vendor/sdrdrv/src/sdd_main.c':'82395453f677c53f536f4bd1aeb5a29e7a070dec657426bf8b1055716f657cb8',
            'vendor/sdrdrv/src/sdd_com.c':'3f46f5fd3ecffdc72c508f8ce8ab7ac24dc155b55c9a3c264b056f694a4eac7f',
            'vendor/sdrdrv/src/imports.lst':'3c3296486885737a3f037400548bb957a4dff69efe825b7c188952c7567ae903'}
    for name,pin in pins.items():
        assert digest(Path(name).read_bytes()) == pin
    # The build image has no patch executable. Apply the reviewed diff on the
    # host with Git and verify each resulting input before it enters the build.
    for name, pin in {
        'src/sound_start.h':'6291a0c7e290723ce3e13f02f9e40d2e7492a8478cc5ba4bb74dad20f30d68ff',
        'vendor/sdrdrv/src/imports.lst':'a316070e222d8f5bbaa09788269abdc01d0db00defbbad65048cb240fea12be4',
        'vendor/sdrdrv/src/nexus_sound_trace.h':'ff91084d9a3038c54f9376969849b66fb053678dd06828acaf4888e0226157ee',
        'vendor/sdrdrv/src/sdd_com.c':'e630692d51b7719d9fa90ca30227b4db80332d79a816f9fa0159f42a17c96c15',
        'vendor/sdrdrv/src/sdd_main.c':'e68849490bfb62464fba72f95f04d29ff00d4da322e2b7dff0029bc82d3b14d7',
    }.items():
        content = (OUT/'prepared'/name).read_bytes().replace(b'\r\n',b'\n')
        assert digest(content) == pin, name
        Path(name).write_bytes(content)
    subprocess.run(['make','-C','vendor/sdrdrv','-f','Makefile.preflight'],check=True)
    pins = json.loads((PILOT/'link-receipt.json').read_text())['embedded_payloads']
    donor = PILOT/'nexus-mmce-dual.elf'
    assert digest(donor.read_bytes()) == '5947a37a6e3a1b002a0f2b5bf7102a93af050ee17fd4f9aebc5fc617cfd8776d'
    payloads = extract(donor,pins)
    assert {name:digest(data) for name,data in payloads.items()} == pins
    payloads['sdrdrv_irx'] = Path('build/sdrdrv.irx').read_bytes()
    asm = ['.data']
    for name,data in payloads.items():
        Path(name+'.bin').write_bytes(data)
        asm += ['.p2align 6', '.global '+name, '.type '+name+', @object', name+':',
                '.incbin "'+name+'.bin"', '.size '+name+', .-'+name, '.p2align 4',
                '.global size_'+name, 'size_'+name+':', '.word '+str(len(data))]
    Path('modules.S').write_text('\n'.join(asm)+'\n')
    sdk = Path(os.environ['PS2SDK'])
    flags = ['-D_EE','-G0','-O2','-Wall','-Wextra','-Werror',
             '-DPSBBN_BOOT_BUILD','-DPSBBN_SOUND_BUILD','-DPSBBN_NEXUS_MMCE_CARD','-DPSBBN_NEXUS_MMCE_DEV9',
             '-I'+str(sdk/'ee/include'),'-I'+str(sdk/'common/include'),'-I'+str(REF/'include'),
             '-I'+str(REF/'vendor/common'),'-I'+str(ROOT/'mmce'),'-I'+str(REF/'src')]
    for source,obj in [('src/real_image.c','main.o'),(REF/'src/boot_handoff.S','handoff.o'),('modules.S','modules.o')]:
        subprocess.run([CC,*flags,'-c',source,'-o',obj],check=True)
    link = Path('/linkfile')
    assert digest(link.read_bytes()) == '02fdf315527b15de82ab50542af99c6b1df7ff2917e08cc6c81299a49f881d96'
    candidate = Path('NEXUS-SDR-TRACE.ELF')
    subprocess.run([CC,'-T'+str(link),'-O2','-o',candidate,'handoff.o','main.o','modules.o','-L'+str(sdk/'ee/lib'),
                    '-Wl,-zmax-page-size=128','-Wl,--defsym,_stack=0x01f80000','-Wl,--defsym,_stack_size=0x20000',
                    '-ldebug','-lfileXio','-lpatches','-lkernel'],check=True)
    assert extract(candidate,pins) == payloads
    subprocess.run(['python3',REF/'tests/test_mode_gate.py',candidate],check=True)
    blob = candidate.read_bytes()
    assert b'Nexus SDR trace v01' in blob and b'SDR RPC: %s' in blob
    shutil.copyfile(candidate,OUT/candidate.name)
    receipt = {'elf_sha256':digest(blob),'sdrdrv_sha256':digest(payloads['sdrdrv_irx']),
               'v01_payloads_preserved':len(pins)-1,'hardware_tested':False}
    (OUT/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    print(receipt)


if __name__ == '__main__':
    main()
