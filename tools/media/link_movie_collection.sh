#!/bin/sh
# SPDX-License-Identifier: MIT
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
inputs=${NEXUS_MOVIE_INPUT_ROOT:-$root}
out="$inputs/build/movie-collection-v01"
dest=${1:-"$root/build/movie-refresh-v01/player"}
mkdir -p "$dest"
dest=$(CDPATH= cd -- "$dest" && pwd)
cache="$inputs/build/music-fast-sony-v01/kit-cache/data/docker/volumes/nexus-open-bn-v01/_data"
kit="$cache/docker/kit/rootfs/usr"
codec="$out/codecs-ee"
lib="$out/ps2-lib"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp -r "$kit/include" "$work/sysinclude"
for pair in asm:asm-mips linux:linux asm-generic:asm-generic; do
    name=${pair%:*}
    rm -f "$work/sysinclude/$name"
    ln -s "$kit/src/linux-2.2.1_ps2/include/${pair#*:}" "$work/sysinclude/$name"
done
mkdir -p "$work/asm"
# These ioctl records use only 32- and 64-bit fields. The stock header also
# declares two unused EE register types in a mode unavailable to GCC o32.
sed '/^typedef .* __[su]128 __attribute__((mode(TI)));$/d' \
    "$kit/src/linux-2.2.1_ps2/include/asm-mips/types.h" >"$work/asm/types.h"
printf '#define NX_NR_FSTAT64 4215\n#define NX_BLKGETSIZE 0x20001260U\n#define NX_BLKGETSIZE64 0x40041272U\n' >"$work/nexus_abi_numbers.h"
cd "$work"
for unit in media/movie_mp4.c media/movie_probe.c media/movie_collection.c media/movie_collection_output.c media/music_map.c \
    discovery/exfat.c discovery/block.c discovery/layout.c discovery/catalog.c \
    discovery/old_linux_io.c discovery/old_linux_block.c discovery/old_linux_syscall.S; do
    mipsel-linux-gnu-gcc -std=gnu11 -O2 -fgnu89-inline -fno-stack-protector \
        -fPIC -ffunction-sections -fdata-sections -march=mips2 -msingle-float -mabi=32 -G0 \
        -Wall -Wextra -Werror -Wno-error=overflow -DNX_PATH_ONLY -I. -I"$root/include" \
        -I"$root/src/media" -I"$root/vendor/minimp3" -I"$codec/include" \
        -isystem "$work/sysinclude" -c "$root/src/$unit"
done
printf '{ global: Init; Exit; FuncTable; nexusMovieInfoSize; local: *; };\n' >exports
rt="$out/compiler-rt-18.1.8.src.tar.xz"
printf '%s  %s\n' e054e99a9c9240720616e927cb52363abbc8b4f1ef0286bad3df79ec8fdf892f "$rt" | sha256sum -c -
tar -xJf "$rt" compiler-rt-18.1.8.src/lib/builtins compiler-rt-18.1.8.src/LICENSE.TXT
mkdir arithmetic
for unit in ashldi3 ashrdi3 lshrdi3 divdi3 moddi3 udivdi3 umoddi3 udivmoddi4 \
    clzsi2 clzdi2 ctzsi2 ctzdi2 adddf3 subdf3 divdf3 muldf3 comparedf2 fp_mode \
    extendsfdf2 truncdfsf2 fixdfsi fixdfdi fixunsdfsi fixunsdfdi \
    floatsidf floatunsidf floatdidf floatundidf floatdisf floatundisf; do
    mipsel-linux-gnu-gcc -O2 -march=mips2 -msingle-float -mabi=32 -G0 -fPIC -ffreestanding \
        -fno-stack-protector -fno-builtin -D__SOFTFP__=1 -c \
        "compiler-rt-18.1.8.src/lib/builtins/$unit.c" -o "arithmetic/$unit.o"
done
mipsel-linux-gnu-ar rcs ee-libgcc.a arithmetic/*.o
cp compiler-rt-18.1.8.src/LICENSE.TXT "$dest/compiler-rt-LICENSE.txt"
mipsel-linux-gnu-gcc -shared -nostdlib -Wl,--gc-sections,--hash-style=sysv,--version-script=exports,--wrap=posix_memalign \
    -o "$dest/nexus-movie.so" ./*.o -L"$codec/lib" -lavformat -lavcodec -lavutil \
    "$lib/libdl-2.2.2.so" "$lib/libm-2.2.2.so" "$lib/libpthread-0.9.so" "$lib/libc-2.2.2.so" "$lib/ld-2.2.2.so" ee-libgcc.a
mipsel-linux-gnu-strip --strip-unneeded "$dest/nexus-movie.so"
mipsel-linux-gnu-readelf -W -d -A --dyn-syms "$dest/nexus-movie.so" >"$dest/target-module.txt"
python3 - "$dest/target-module.txt" <<'PY'
from pathlib import Path
import struct, sys
text = Path(sys.argv[1]).read_text()
expected = set('amx_GetAddr amx_StrLen amx_GetString PadRead__5BNAPIv GetPadState__5BNAPIv fwGsCheckRegDBuf fwGsRegistDBuf fwGsGetBufAddr fwGsGetBufWidth fwGsGetBufHeight fwGsGetValueFRAME fwGsPutDispEnv EndFrame__5BNAPIv BeginFrame__5BNAPIv FlushTextureGSCache__5BNAPIv ps2_gs_get_gparam bnDspExit__Fv bnDspInit__Fv g_dspFd'.split())
imports = {line.split(' UND ',1)[1].strip() for line in text.split('MIPS ABI Flags')[0].splitlines() if ' UND ' in line and '@GLIBC_' not in line}
assert imports - {''} == expected, imports
assert '\nISA: MIPS2\n' in text and 'FP ABI: Hard float (single precision)' in text
binary = Path(sys.argv[1]).with_name('nexus-movie.so').read_bytes()
headers, = struct.unpack_from('<I',binary,32)
stride,count = struct.unpack_from('<HH',binary,46)
for i in range(count):
    section = struct.unpack_from('<10I',binary,headers+i*stride)
    if not section[2] & 4:
        continue
    for at in range(section[4],section[4]+section[5]-3,4):
        word, = struct.unpack_from('<I',binary,at)
        op, fmt, function = word>>26, (word>>21)&31, word&63
        assert op not in (0x35,0x3d), 'double FPU load/store'
        assert not (op==0x11 and (fmt==17 or fmt in (16,20,21) and function==33)), 'double FPU operation'
PY
