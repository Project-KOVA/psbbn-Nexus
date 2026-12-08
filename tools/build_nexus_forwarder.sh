#!/bin/sh
set -eu
export LC_ALL=C
: "${PS2SDK:?Set PS2SDK and add the PS2DEV tools to PATH}"

cd "$(dirname "$0")/.."
out=build/nexus-forwarder-v01
mkdir -p "$out/modules"

# Build the standalone PS2SDK-derived storage driver from the vendored source.
make -C vendor/dev9
dev9=build/nexus_dev9.irx

module_files='iomanX fileXio bdm ata_bd ps2hdd-osd ps2fs'
set -- "$out/modules/ps2dev9_irx.c"
"$PS2SDK/bin/bin2c" "$dev9" "$1" ps2dev9_irx
for module in $module_files; do
    symbol=$(printf '%s' "$module" | tr '-' '_')_irx
    source="$out/modules/$symbol.c"
    "$PS2SDK/bin/bin2c" "$PS2SDK/iop/irx/$module.irx" "$source" "$symbol"
    set -- "$@" "$source"
done

{
    sha256sum "$dev9"
    for module in $module_files; do
        sha256sum "$PS2SDK/iop/irx/$module.irx"
    done
} > "$out/module-inputs.txt"

compiler=mips64r5900el-ps2-elf-gcc
"$compiler" --version > "$out/compiler.txt"
"$compiler" -D_EE -Os -G0 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
    -I"$PS2SDK/ee/include" -I"$PS2SDK/common/include" -L"$PS2SDK/ee/lib" \
    -T"$PS2SDK/ee/startup/linkfile" -Wl,--gc-sections \
    src/nexus_forwarder.c "$@" -o "$out/nexus-forwarder.unstripped.elf" \
    -ldebug -lfileXio -lpatches -lkernel -lcglue -lpthread -lpthreadglue

mips64r5900el-ps2-elf-strip --strip-all -o "$out/NEXUS-FORWARDER.ELF" "$out/nexus-forwarder.unstripped.elf"
mips64r5900el-ps2-elf-readelf -h -l "$out/NEXUS-FORWARDER.ELF" > "$out/elf-header.txt"
grep -Eq 'Flags:.*\b5900\b' "$out/elf-header.txt"
(cd "$out" && sha256sum NEXUS-FORWARDER.ELF > SHA256SUMS.txt)
