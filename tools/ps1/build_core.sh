#!/bin/sh
# Offline, separate native build. The image and source inputs are pinned.
set -eu
export PATH="$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2DEV/bin:$PS2SDK/bin:$PATH"
cd "/nexus/${1:-build/psxcore-launch-v01}"
case "${2:-single}" in
    single) swap=0; snapshot=0 ;;
    disc-set) swap=1; snapshot=0 ;;
    physical-card) swap=1; snapshot=1 ;;
    *) exit 2 ;;
esac
{
    mips64r5900el-ps2-elf-gcc --version
    git -C /src/libs/ps2sdk rev-parse HEAD
    git -C /src/libs/ps2sdk status --porcelain -uno
    sha256sum "$PS2SDK/ee/startup/linkfile"
} > toolchain.txt
for module in iomanX fileXio ps2dev9 bdm bdmfs_fatfs ata_bd usbd usbmass_bd poweroff; do
    sha256sum "$PS2SDK/iop/irx/$module.irx"
done > sdk-module-hashes.txt
if [ "$snapshot" = 1 ]; then
    sha256sum "$PS2SDK/iop/irx/sio2man.irx" "$PS2SDK/iop/irx/mmceman.irx" >> sdk-module-hashes.txt
fi
for library in fileXio iopreboot patches debug kernel cglue; do
    sha256sum "$PS2SDK/ee/lib/lib$library.a"
done > sdk-library-hashes.txt
sha256sum /src/libs/ps2sdk/iop/system/iomanx/src/iomanX.c \
    /src/libs/ps2sdk/iop/system/iomanx/src/exports.tab > sdk-source-hashes.txt
if ! make -C psxcore runtime NP_BDMA_MODULE_DIR="$PWD/drivers" \
    NP_PS2SDK_SOURCE=/src/libs/ps2sdk NP_IGR_RETURN=0 NP_CD_SWAP="$swap" \
    NP_MMCE_READONLY="$snapshot" > build.log 2>&1; then
    tail -18 build.log
    exit 1
fi
mips64r5900el-ps2-elf-readelf -h -l psxcore/build/runtime/psxcore.elf > core-elf.txt
mips64r5900el-ps2-elf-nm -n psxcore/build/runtime/psxcore.elf > core-symbols.txt
sha256sum psxcore/build/runtime/psxcore.elf
