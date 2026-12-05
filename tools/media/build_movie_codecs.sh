#!/bin/sh
# SPDX-License-Identifier: MIT
# Build only the MP4 demuxer and the codecs used by the Collection sample.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
out="$root/build/movie-collection-v01"
archive="$out/ffmpeg-6.1.4.tar.xz"
printf '%s  %s\n' a231e3d5742c44b1cdaebfb98ad7b6200d12763e0b6db9e1e2c5891f2c083a18 "$archive" | sha256sum -c -
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
tar -xJf "$archive" -C "$work"
source="$work/ffmpeg-6.1.4"
for target in ${1:-host ee}; do
    case "$target" in host|ee) ;; *) exit 2 ;; esac
    mkdir "$work/$target"
    cd "$work/$target"
    set -- --disable-everything --disable-autodetect --disable-network --disable-programs \
        --disable-doc --disable-debug --disable-avdevice --disable-avfilter --disable-swscale \
        --disable-swresample --disable-postproc --disable-asm --disable-pthreads \
        --enable-small --enable-demuxer=mov --enable-decoder=mpeg4,aac_fixed \
        --disable-iconv --disable-bzlib --disable-zlib --disable-lzma
    if [ "$target" = ee ]; then
        kit="$root/build/music-fast-sony-v01/kit-cache/data/docker/volumes/nexus-open-bn-v01/_data/docker/kit/rootfs/usr"
        runtime="$root/build/music-fast-sony-v01/kit-cache/data/docker/volumes/nexus-open-bn-v01/_data/build/relink/dl/dp41"
        cp -r "$kit/include" "$work/sysinclude"
        for pair in asm:asm-mips linux:linux asm-generic:asm-generic; do
            name=${pair%:*}
            rm -f "$work/sysinclude/$name"
            ln -s "$kit/src/linux-2.2.1_ps2/include/${pair#*:}" "$work/sysinclude/$name"
        done
        mkdir "$work/target-libs"
        ln -s "$runtime/libc-2.2.2.so" "$work/target-libs/libc.so"
        # Use the math library from the verified Hitachi system.
        ln -s "$out/ps2-lib/libm-2.2.2.so" "$work/target-libs/libm.so"
        set -- "$@" --enable-cross-compile --arch=mips --target-os=linux \
            --cross-prefix=mipsel-linux-gnu- --cpu=mips2 \
            --extra-ldflags="-nostdlib -Wl,-e,main -L$work/target-libs" \
            --extra-libs="-lc -lm $runtime/ld-2.2.2.so -lgcc" \
            --extra-cflags="-isystem $work/sysinclude -fgnu89-inline -march=mips2 -mabi=32 -msingle-float -G0 -fPIC -fno-stack-protector"
    fi
    dest="$out/codecs-$target"
    mkdir -p "$dest"
    if ! "$source/configure" "$@" --prefix="$dest" >"$dest/configure.log" 2>&1; then
        cp ffbuild/config.log "$dest/config.log"
        exit 1
    fi
    if [ "$target" = ee ]; then
        # The PS2 kit has prctl(), predating PR_SET_NAME. FFmpeg tests for
        # the function alone, then uses the later operation unconditionally.
        sed -i 's/^#define HAVE_PRCTL 1$/#define HAVE_PRCTL 0/' config.h
        sed -i 's/^#define HAVE_STRERROR_R 1$/#define HAVE_STRERROR_R 0/' config.h
    fi
    make -j4 install-libs install-headers >"$dest/build.log" 2>&1
    cp "$source/COPYING.LGPLv2.1" "$dest/"
done
