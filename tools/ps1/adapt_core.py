"""Apply the small Nexus entry/identity guard to the exact exported core."""
import difflib
import json
import shutil
import sys
from prepare_core import ROOT, OUT, digest


def once(text, before, after):
    assert text.count(before)==1, before[:100]
    return text.replace(before,after)


def patch_iop_wait(name, text):
    sync = 'for(i=0;i<300 && !SifIopSync();++i)usleep(10000);'
    if name == 'runtime/file_storage.c':
        text = once(text, 'static int storage_init(int reset,int pops);',
                    '#include "nexus_iop_wait.h"\n\n'
                    'static int reset_iop(void) { return SifIopReset("",0); }\n'
                    'static int storage_init(int reset,int pops);')
        text = once(text, '        unsigned i;\n        np_startup_begin(3', '        np_startup_begin(3')
        text = once(text, 'for(i=0;i<300 && !SifIopReset("",0);++i)usleep(10000);\n'
                    '        if(i==300)', 'if(!nx_ps1_iop_wait(reset_iop))')
        return once(text, sync+'\n        if(i==300)', 'if(!nx_ps1_iop_wait(SifIopSync))')
    if name == 'runtime/main.c':
        text = once(text, '#include "nexus_entry.inc"', '#include "nexus_entry.inc"\n#include "nexus_iop_wait.h"')
        return once(text, 'unsigned i;'+sync+'\n        if(i==300)', 'if(!nx_ps1_iop_wait(SifIopSync))')
    if name == 'Makefile':
        return once(text, 'nexus_entry.inc build/runtime/', 'nexus_entry.inc nexus_iop_wait.h build/runtime/')
    return text


def main(args=()):
    tree=OUT/'psxcore'
    manifest=json.loads((OUT/'inputs.json').read_text())
    owned={'include/nexus_ps1.h':'include/nexus_ps1.h',
           'include/nexus_ps1_core.h':'include/nexus_ps1_core.h',
           'src/ps1/request.c':'nexus_request.c', 'src/ps1/guard.c':'nexus_guard.c',
           'src/ps1/native_entry.inc':'nexus_entry.inc','src/ps1/iop_wait.h':'nexus_iop_wait.h'}
    if list(args)==['--refresh-owned']:
        previous=json.loads((OUT/'adapter.json').read_text())
        for name,value in previous['adapted_sources'].items():
            assert digest(tree/name)==value,name
        for source,target in owned.items():
            shutil.copyfile(ROOT/source,tree/target)
            previous['adapted_sources'][target]=digest(tree/target)
        previous['owned_sources']={n:digest(ROOT/n) for n in owned}
        (OUT/'adapter.json').write_text(json.dumps(previous,indent=2)+'\n')
        print('Refreshed checked Nexus-owned adapter files only.')
        return
    assert not args
    for name,value in manifest['sources'].items():
        assert digest(tree/name)==value,name
    for source,target in owned.items():
        shutil.copyfile(ROOT/source,tree/target)
    patches=[]
    adapted = ['runtime/main.c','runtime/file_storage.c','runtime/Makefile','Makefile']
    for name in adapted:
        p=tree/name;original=p.read_text();text=original
        if name=='runtime/main.c':
            text=once(text,'int main(int argc,char **argv) {',
                '#include "nexus_entry.inc"\n\nstatic int nx_psxcore_main(int argc,char **argv) {')
            text=once(text,'        const char *error=np_file_prepare(argc,argv,&file_request);',
                '        const char *error=np_file_prepare(argc,argv,&file_request);\n'
                '        if(!error)error=nx_ps1_native_guard(&nx_ps1_expected,&file_request);')
            text=once(text,'        error=np_file_reopen(&file_request);',
                '        error=np_file_reopen(&file_request);\n'
                '        if(!error)error=nx_ps1_native_guard(&nx_ps1_expected,&file_request);')
            text+='''
int main(int argc,char **argv) {
    if(!nx_ps1_entry(argc,argv)) {
        np_startup_init();np_startup_error("nexus-ps1-token");
        for(;;)nopdelay();
    }
    return nx_psxcore_main(nx_ps1_args.argc,nx_ps1_args.argv);
}
'''
        elif name=='runtime/Makefile':
            text=once(text,'EE_INCS = -I../../include',
                'EE_OBJS += nexus_request.o nexus_guard.o\nEE_INCS = -I../../include')
        elif name=='Makefile':
            text=once(text,'\tmkdir -p build/runtime\n',
                '\tmkdir -p build/runtime\n\tcp nexus_request.c nexus_guard.c nexus_entry.inc build/runtime/\n')
        elif name=='runtime/file_storage.c':
            if 'CARD0_PHYSICAL_WRITE' in text:
                text = once(text,
                    '    if (card0_source != CARD0_FILE && (request_path || np_file_probe_only || np_file_disc_set_selected() || card_seen[0]))\n',
                    '    /* The standard card snapshot remains bound when the disc changes.\n'
                    '     * Explicit card0 identifies the save binding and is never opened. */\n'
                    '    if (card0_source != CARD0_FILE && (request_path || np_file_probe_only ||\n'
                    '        (card0_source != CARD0_PHYSICAL_WRITE && (np_file_disc_set_selected() || card_seen[0]))))\n')
            text=once(text, '#include "file_storage.h"', '#include "file_storage.h"\n#include "nexus_ps1.h"')
            text=once(text,'        np_file_disc_save_binding(r->cards,',
                '        unsigned char digest[32];char expected_path[96];\n'
                '        np_boot_sha256(&launch_disc_set,sizeof(launch_disc_set),digest);\n'
                '        if(launch_disc_set.count<2 || !nx_ps1_descriptor_path(digest,expected_path) ||\n'
                '           strcmp(disc_set_path,expected_path))return "nexus-disc-set-identity";\n'
                '        np_file_disc_save_binding(r->cards,')
        text = patch_iop_wait(name,text)
        p.write_text(text,newline='\n')
        patches+=list(difflib.unified_diff(original.splitlines(True),text.splitlines(True),
            fromfile='upstream/'+name,tofile='nexus/'+name))
    (OUT/'nexus.patch').write_text(''.join(patches),newline='\n')
    report=dict(upstream_manifest_sha256=digest(OUT/'inputs.json'),
        owned_sources={n:digest(ROOT/n) for n in owned},
        adapted_sources={n:digest(tree/n) for n in [*adapted,*owned.values()]},
        patch_sha256=digest(OUT/'nexus.patch'),
        expected_identity_check_before_pops_reset=True,expected_identity_check_before_bridge=True)
    (OUT/'adapter.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Prepared bounded entry and both native identity guards.')


if __name__=='__main__':
    main(sys.argv[1:])
