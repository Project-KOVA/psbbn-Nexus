"""Prepare the two MMCE resident storage modules from the v10 reference."""
from pathlib import Path
import argparse
import shutil
import re

from build_card_scan import WORK, checked, replace_once


def prepare(ref):
    out = WORK / 'live-iop-v05'
    out.mkdir(exist_ok=True)
    for d in ('vendor/mmcefhi', 'vendor/common', 'include', 'iop'):
        shutil.copytree(ref / d, out / d, dirs_exist_ok=True)
    scanner = checked(ref / 'vendor/mmceman_scan/src/mmce_fs.c',
                      'a0e707dc92b4459d6a028c03eddddf75cedd1960ecbbeaf82ad8174bb932aef8').decode()
    # Use the wire implementation for precisely these read-only calls. Its
    # device registration and filesystem write entry points are unnecessary.
    code = [scanner[:scanner.index('#define NOT_SUPPORTED_OP')],
            scanner[scanner.index('static int mmce_fs_fds'):scanner.index('int mmce_fs_deinit')]]
    for fn in ('open', 'close', 'dopen', 'dclose', 'dread'):
        match = re.search(r'^int mmce_fs_' + fn + r'\(.*?^\}', scanner, re.M | re.S)
        if not match:
            raise ValueError(fn)
        code.append(match.group())
    fhi = out / 'vendor/mmcefhi/src/mmce_fhi.c'
    data = checked(fhi, '5c18ecbaad1553fd9933479683ef7dac5c19d39d49627f5bea6f2632e400e58e')
    fhi.write_bytes(data + ('\n' + '\n'.join(code)).encode() + b'\n#include "iop_card_browse.h"\n' + b'''
int fhi_browse(const struct nx_mmce_browse *q, struct nx_mmce_browse *r)
{
    int result;
    if (WaitSema(mmce_io_sema) < 0) return -EIO;
    result = browse_card(q, r, fhi.devNr);
    SignalSema(mmce_io_sema);
    return result;
}
''')
    repo = WORK.parent
    shutil.copyfile(repo / 'include/nexus_mmce_browse.h', out / 'include/nexus_mmce_browse.h')
    shutil.copyfile(repo / 'mmce/iop_card_browse.h', fhi.parent / 'iop_card_browse.h')
    def edit(name, pin, old, new):
        path = out / name
        path.write_bytes(replace_once(checked(path, pin), old, new))
    edit('vendor/mmcefhi/src/exports.tab', '8409181a55a32c232fc4f8e30278bbaf42d511b0f3e90b4d787208f2d949b4f1',
         b'DECLARE_EXPORT(fhi_get_io_stats)', b'DECLARE_EXPORT(fhi_get_io_stats)\n    DECLARE_EXPORT(fhi_browse)')
    edit('iop/block_imports.h', '0f28ac084662e7f822eefc9bce7c3036d3eef546410939cfd8b45ad530a626a2',
         b'#define I_fhi_get_io_stats', b'#define I_fhi_browse DECLARE_IMPORT(9, fhi_browse)\n#define I_fhi_get_io_stats')
    edit('iop/block_imports.lst', '1abc81577b12af4655be2847080b4ced90c5c2bbb3835fb38f87b175cf9c7003',
         b'I_fhi_get_io_stats', b'I_fhi_get_io_stats\nI_fhi_browse')
    edit('iop/block.c', 'ee9c925c72b931240a6bd3bac4abf5c5bdc844d5672ddfa568e659547d451462',
         b'static void *handle(int function, void *data, int size)\n{', b'''
#include "nexus_mmce_browse.h"
extern int fhi_browse(const struct nx_mmce_browse *, struct nx_mmce_browse *);
static SifRpcServerData_t browse_server;
static struct nx_mmce_browse browse_request __attribute__((aligned(64)));
static struct nx_mmce_browse browse_reply __attribute__((aligned(64)));
static void *browse_handle(int function, void *data, int size)
{
        const struct nx_mmce_browse *q = data;
        memset(&browse_reply, 0, sizeof(browse_reply));
        browse_reply.result = -22;
        if (function == NX_MMCE_RPC && size == sizeof(*q) && q->abi == NX_MMCE_ABI) {
            browse_reply.abi = q->abi;
            browse_reply.sequence = q->sequence;
            browse_reply.operation = q->operation;
            browse_reply.result = fhi_browse(q, &browse_reply);
        }
        return &browse_reply;
}
static void *handle(int function, void *data, int size)
{''')
    block = out / 'iop/block.c'
    block.write_bytes(replace_once(block.read_bytes(), b'    sceSifRpcLoop(&queue);',
        b'    sceSifRegisterRpc(&browse_server, NX_MMCE_SERVICE, browse_handle, &browse_request, NULL, NULL, &queue);\n    sceSifRpcLoop(&queue);'))
    print(out)


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('reference', type=Path)
    prepare(p.parse_args().reference)
