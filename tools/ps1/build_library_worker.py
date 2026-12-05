"""Build the PS1 worker using the cached original PS2 Linux kit."""
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys


def sha(path, algorithm='sha256'):
    return hashlib.new(algorithm, path.read_bytes()).hexdigest()


def container(root=Path('/nexus'), output=Path('/candidate/worker'),
              control=Path('/work'), scratch=Path('/build')):
    pins = json.loads((root/'build/launch-v07/input-contract.json').read_text())
    inputs = json.loads((output.parent/'inputs.json').read_text())
    runtime = control/'build/relink/dl/dp41'
    assert (control/'.nexus-owner').read_text().strip() == 'PSBBN-Nexus/open-bn-v01'
    for name, digest in pins['toolchain'].items():
        assert sha(control/name) == digest
    for name, digest in pins['runtime_sha1'].items():
        assert sha(runtime/name, 'sha1') == digest
    zlib = root/'build/jackets-v01/native/libz.so.1'
    assert sha(zlib) == '47c42ac4c95333346724e129f8bd583703e6d812a1b190d7e0f354939a2eac9c'
    source = scratch/'source'
    shutil.copytree(root/'include', source/'include')
    shutil.copytree(root/'src/ps1', source/'ps1')
    core = output.parent/'psxcore'
    for path in sorted((core/'include').glob('psxcore_*.h')):
        assert sha(path) == inputs['core_sources']['include/'+path.name]
        shutil.copyfile(path, source/'include'/path.name)
    normalized = {}
    # Keep the native track/lead-out checks; GCC 2.95 needs C89 declarations.
    toc=source/'include/psxcore_cdtoc.h'
    body=toc.read_text()
    marker='    if(!p || bytes!=1024'
    for before,after in [(marker,'    int tracks,lead,previous,i;\n'+marker),
                         ('int tracks=np_cd_bcd(p[17]),lead=', 'tracks=np_cd_bcd(p[17]);lead='),
                         ('int previous=149;', 'previous=149;'),('for(int i=0;', 'for(i=0;')]:
        assert body.count(before)==1
        body=body.replace(before,after)
    toc.write_text(body)
    normalized['psxcore_cdtoc.h']=dict(original=sha(core/'include'/toc.name),compiled=sha(toc))
    for name in ('vcd', 'sha1', 'boot_sha256'):
        path = core/'src'/f'{name}.c'
        assert sha(path) == inputs['core_sources'][f'src/{name}.c']
        content = path.read_text()
        if name != 'vcd':
            # Move declarations to the beginning of their existing blocks for GCC 2.95.
            lines = content.splitlines(keepends=True)
            count = 0
            for index, line in enumerate(lines):
                if line.startswith('static void block(') or line.startswith('void np_'+('sha1' if name=='sha1' else 'sha256')+'_final('):
                    assert line.rstrip().endswith('{')
                    lines[index] += '    unsigned i;\n'
                lines[index], changed = re.subn(r'(for\s*\()unsigned i=', r'\1i=', lines[index]);count += changed
            assert count == 5
            content = ''.join(lines)
            for pattern, replacement in [
                (r'(    uint32_t w\[\d+\];\n)(.*?)(    uint32_t a=[^\n]+\n)', r'\1\3\2'),
                (r'(    while\(size\) \{\n)([^\n]+\n)        size_t n=64-hash->used;', r'\1        size_t n;\n\2        n=64-hash->used;'),
            ]:
                content, count = re.subn(pattern,replacement,content,flags=re.S)
                assert count == 1
            anchor = '    unsigned end=hash->used<56?64:128;\n'
            assert content.count(anchor) == 1
            content = content.replace(anchor,'')
            final = content.index('_final(')
            at = content.index('    unsigned i;\n',final)+len('    unsigned i;\n')
            content = content[:at]+anchor+content[at:]
            if name == 'sha1':
                assert content.count('uint32_t f,k;') == content.count('uint32_t next=') == 1
                content = content.replace('uint32_t f,k;','uint32_t f,k,next;').replace('uint32_t next=','next=')
        target = source/'ps1'/path.name
        target.write_text(content)
        normalized[name] = dict(original=sha(path), compiled=sha(target))
    for name, digest in inputs['sqlite_sources'].items():
        assert sha(output/'sqlite2'/name) == digest
    shutil.copytree(output/'sqlite2', source/'sqlite2')
    shutil.copyfile(output.parent/'generated/nexus_ps1_runtime.h', source/'include/nexus_ps1_runtime.h')
    shutil.copyfile(root/'tools/discovery/compat/stdint.h', source/'include/stdint.h')
    (source/'include/nexus_abi_numbers.h').write_text(
        '#define NX_NR_FSTAT64 4215\n#define NX_BLKGETSIZE 0x20001260U\n#define NX_BLKGETSIZE64 0x40041272U\n')
    (source/'discovery').mkdir()
    discovery = ['catalog.c','exfat.c','layout.c','block.c','old_linux_io.c','old_linux_block.c','old_linux_syscall.S']
    for name in discovery:
        shutil.copyfile(root/'src/discovery'/name, source/'discovery'/name)
    compiler = control/'docker/toolchain/sony/gcc'
    binutils = control/'docker/toolchain/sonybinutils'
    (scratch/'as').symlink_to(binutils/'mipsEEel-linux-as')
    kit = control/'docker/kit/rootfs'
    gcc_lib = control/'build/relink/dl/gcc29/x/usr/lib/gcc-lib/mipsEEel-linux/2.95.2'
    flags = [compiler, '-B'+str(compiler.parent)+'/', '-B'+str(scratch)+'/', '-nostdinc',
        '-I'+str(source/'include'), '-I'+str(source/'sqlite2'),
        '-isystem',control/'docker/toolchain/include/ginclude', '-isystem',control/'docker/toolchain/include/fixinc',
        '-isystem',kit/'usr/include','-O1','-G0','-mips2','-msingle-float','-fno-builtin']
    units = ['ps1/'+name+'.c' for name in ('request','catalog','probe','resolve','publish','frame','worker','vcd','sha1','boot_sha256')]
    units += ['discovery/'+name for name in discovery]
    # Reuse the exact FatFs/formatter interface from the integrated Browse writer.
    writer = root/'build/vmc-fixed-browse-v01/worker'
    interface = writer/'create-card-interface.o'
    assert sha(interface) == 'b7f85b2740f7fb845fcbb7f3c4ccb9f5368faff99aa05851226d4a1734fdc30d'
    compat = scratch/'writer-include'
    shutil.copytree(writer/'include',compat)
    for name, pin in {
        'ff.h':'257e0befcbabf0eca19a035d1096b8c7619d1b1988a52823625e7a2b9a9b816e',
        'ffconf.h':'687672243cae0bc6e21a3ea7d8b98aceb54a1be13bf987b139c89c9af8527256',
        'diskio.h':'1c2b29f53e061c55d43b2e412c3a61320b2621bac7561a05e275514baa44785a',
    }.items():
        assert sha(compat/name)==pin
    header=compat/'ff.h'
    header.write_text(header.read_text().replace('|| defined(__cplusplus)','|| defined(__cplusplus) || defined(NEXUS_SONY_EXFAT)'))
    settings=(root/'include/nexus_sonic_settings.h').read_text()
    macros=re.findall(r'^#define NX_SHARED_VMC_(?:FILE|PATH|SLOT2_FILE|SLOT2_PATH|BYTES) .+$',settings,re.M)
    assert len(macros)==5
    (compat/'nexus_sonic_settings.h').write_text('\n'.join(macros)+'\n')
    (source/'vmc').mkdir()
    for name in ('create_console_worker.c','create_journal.c','reader.c','create_journal.h','internal_device.h'):
        shutil.copyfile(root/'src/vmc'/name,source/'vmc'/name)
    units += ['ps1/sets_refresh.c','vmc/create_console_worker.c','vmc/create_journal.c','vmc/reader.c']
    units += ['sqlite2/'+name+'.c' for name in 'btree build delete expr func hash insert main os pager printf random select table tokenize trigger update util vdbe where opcodes parse'.split()]
    objects = []
    with (output/'compile.log').open('wb') as log:
        for index, name in enumerate(units):
            obj = scratch/f'{index}.o'
            warnings = ['-w'] if name.startswith('sqlite2/') else ['-Wall','-Werror']
            extra = ['-I'+str(compat),'-DNX_VMC_CONSOLE_TRANSACTION','-DNX_PS1_SET_TRANSACTION',
                     '-DNEXUS_SONY_EXFAT','-Du64=uint64_t'] if name.startswith('vmc/') or name=='ps1/sets_refresh.c' else []
            result = subprocess.run(list(map(str, flags[:1]+extra+flags[1:]+warnings+['-c',source/name,'-o',obj])),capture_output=True)
            log.write(result.stdout+result.stderr)
            if result.returncode:
                raise RuntimeError(name+'\n'+result.stderr.decode(errors='replace'))
            objects.append(obj)
    binary = scratch/'worker'
    result = subprocess.run(list(map(str,[binutils/'mipsEEel-linux-ld','-dynamic-linker','/lib/ld.so.1','-o',binary,
        kit/'usr/lib/crt1.o',kit/'usr/lib/crti.o',gcc_lib/'crtbegin.o',*objects,interface,zlib,runtime/'libc-2.2.2.so',
        runtime/'ld-2.2.2.so',kit/'usr/lib/libc_nonshared.a',gcc_lib/'libgcc.a',gcc_lib/'crtend.o',kit/'usr/lib/crtn.o'])),capture_output=True)
    (output/'link.log').write_bytes(result.stdout+result.stderr)
    if result.returncode:
        raise RuntimeError(result.stderr.decode(errors='replace'))
    elf = subprocess.check_output(['mipsel-linux-gnu-readelf','-h','-l','-d','--dyn-syms','--wide',binary],text=True)
    assert all(name in elf for name in ('/lib/ld.so.1','libc.so.6','libz.so.1','compress2','uncompress','crc32'))
    (output/'elf.txt').write_text(elf)
    shutil.copyfile(binary, output/'worker')
    (output/'build.json').write_text(json.dumps(dict(binary_sha256=sha(binary),libz_sha256=sha(zlib),fatfs_interface_sha256=sha(interface),
        compiled_sources={name:sha(source/name) for name in units}, normalized=normalized, target_run=False),indent=2)+'\n')
    print('Built PS1 worker with original PS2 Linux libc, SQLite 2 and zlib.')


if __name__ == '__main__':
    if sys.argv[1:] == ['--container']:
        container()
    else:
        workspace = Path(__file__).resolve().parents[2]
        common = subprocess.check_output(['git', '-C', str(workspace), 'rev-parse',
                                          '--path-format=absolute', '--git-common-dir'], text=True).strip()
        shared = Path(common).parent
        if len(sys.argv) > 2:
            raise SystemExit('Usage: build_library_worker.py [candidate-directory]')
        if len(sys.argv) == 2:
            candidate = Path(sys.argv[1]).resolve(strict=True)
            output = candidate / 'worker'
        else:
            candidate = shared / 'build/ps1-auto-sets-v06/runtime'
            output = workspace / 'build/ps1-disc-worker/worker'
            output.mkdir(parents=True, exist_ok=True)
            shutil.copytree(candidate / 'worker/sqlite2', output / 'sqlite2', dirs_exist_ok=True)
        # The checked-out branch supplies all source. Only the worker output is writable.
        command = ['docker', 'run', '--rm', '--pull', 'never', '--network', 'none', '--read-only',
                   '--tmpfs', '/tmp', '--tmpfs', '/build',
                   '--mount', 'type=volume,source=nexus-open-bn-v01,target=/work,readonly',
                   '--mount', f'type=bind,source={workspace},target=/nexus,readonly']
        if shared != workspace:
            command += ['--mount', f'type=bind,source={shared / "build"},target=/nexus/build,readonly']
        command += ['--mount', f'type=bind,source={candidate},target=/candidate,readonly',
                    '--mount', f'type=bind,source={output},target=/candidate/worker',
                    'psbbn-nexus-open-bn-env:v01', 'python3', '/nexus/tools/ps1/build_library_worker.py', '--container']
        result = subprocess.run(command,capture_output=True)
        (output/'container.log').write_bytes(result.stdout+result.stderr)
        print((result.stdout+result.stderr).decode(errors='replace')[-3000:])
        raise SystemExit(result.returncode)
