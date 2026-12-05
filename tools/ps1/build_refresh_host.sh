#!/bin/sh
# Build the ordinary-file version of the same journaled PS1 refresh worker.
set -eu
cd "$(dirname "$0")/../.."
core=build/ps1-library-v01/psxcore
sqlite=build/ps1-library-v01/worker/sqlite2
fat=private/launch-v23/fatfs/source
gcc -std=gnu99 -O1 -fno-pie -no-pie -DNX_PS1_HOST_TEST -DNX_PS1_SET_TRANSACTION \
    -DNX_VMC_HOST_FIXTURE -DNX_VMC_CONSOLE_TRANSACTION -Du64=uint64_t \
    -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -I"$core/include" \
    -I"$2" -I"$sqlite" -Ibuild/vmc-fixed-browse-v01/worker/include \
    -Iprivate/launch-v23/sdk/iop/fs/bdmfs_fatfs/src/include \
    src/ps1/request.c src/ps1/catalog.c src/ps1/probe.c src/ps1/resolve.c src/ps1/publish.c \
    src/ps1/frame.c src/ps1/sets_refresh.c src/ps1/worker.c src/discovery/catalog.c \
    src/discovery/exfat.c src/discovery/layout.c src/vmc/create_console_worker.c \
    src/vmc/create_journal.c src/vmc/create_card.c src/vmc/create_ps1_pair.c src/vmc/reader.c \
    "$fat/ff.c" "$fat/ffunicode.c" "$core/src/card.c" "$core/src/vcd.c" \
    "$core/src/sha1.c" "$core/src/boot_sha256.c" build/ps1-library-v01/host/sqlite/*.o -lz -o "$1"
