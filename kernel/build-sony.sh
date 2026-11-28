#!/usr/bin/env bash
set -euo pipefail

repo=$(cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo"
inputs=${NEXUS_KERNEL_INPUT_DIR:-$repo/build}
out=$repo/build/sony-kernel

# Linux source from CosmicScale/PSBBN-Definitive-Patch-Kernel at 80b14105512ed6114c1defa8e9dee40679072874.
printf '%s  %s\n' \
    c3afc81b30e8d2c30f9e73c4314f696cf9caecf57baf45db58c9ffb1d20a9b7a "$inputs/kernel-source.tar" \
    e3990ee12125ae63c703d54c5a834f79a83be9f7daa834e801081da81c60af8a "$inputs/toolchains/binutils-2.9EE-cross.tar.gz" \
    2970813c5e5bdae69019a3b416f09c1a7dbcb69c8e523118e55ec77b9abcd373 "$inputs/toolchains/gcc-2.95.2-cross.tar.gz" \
    9a5d1bb85f7a86421cb7f5cb9c112978b08a43d92c0550ae2568189aee51b4a3 kernel/modern-binutils.patch \
    e18c9838905360608b6f502fb876e27a14921c60ec42d3f282e6512e54e41ac3 kernel/ps2-ata-lba48-pio.patch | sha256sum -c -

scratch=$(mktemp -d "${TMPDIR:-/tmp}/nexus-sony.XXXXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
binutils=$scratch/binutils
toolchain=$scratch/toolchain
mkdir -p "$binutils" "$toolchain" "$out"
tar -C "$toolchain" -xzf "$inputs/toolchains/binutils-2.9EE-cross.tar.gz"
tar -C "$toolchain" -xzf "$inputs/toolchains/gcc-2.95.2-cross.tar.gz"
tar -C "$scratch" -xf "$inputs/kernel-source.tar"

for tool in ar nm; do
    ln -s "$(command -v "mipsel-linux-gnu-$tool")" "$binutils/$tool"
done
cat > "$binutils/as" <<'ASM'
#!/usr/bin/env bash
args=()
for arg in "$@"; do
    case "$arg" in
        -mcpu=r5900) args+=(-march=r5900) ;;
        -mips2) ;;
        *) args+=("$arg") ;;
    esac
done
exec mipsel-linux-gnu-as "${args[@]}"
ASM
cat > "$binutils/ld" <<'LD'
#!/usr/bin/env bash
args=()
for arg in "$@"; do
    case "$arg" in
        elf32lr5900) args+=(elf32ltsmip) ;;
        *) args+=("$arg") ;;
    esac
done
exec mipsel-linux-gnu-ld "${args[@]}"
LD
chmod +x "$binutils/as" "$binutils/ld"

src=$scratch/linux-2.4.17_ps2
find "$src" -type f -exec perl -e '
    for my $path (@ARGV) {
        next unless -T $path;
        open my $in, "<", $path or die "$path: $!";
        local $/;
        my $source = <$in>;
        close $in;
        next unless defined $source && $source =~ s/\r\n/\n/g;
        open my $out, ">", $path or die "$path: $!";
        print {$out} $source;
        close $out or die "$path: $!";
    }' {} +
patch -d "$src" -p1 --batch --fuzz=0 < kernel/modern-binutils.patch > "$out/patch.log"
patch -d "$src" -p1 --batch --fuzz=0 < kernel/ps2-ata-lba48-pio.patch > "$out/lba48-patch.log"
sed -E 's/^# (CONFIG_PS2_ETHER(_SMAP)?) is not set$/\1=y/' kernel/nexus-pio.config > "$src/.config"

cd "$src"
args=(ARCH=mips "CROSS_COMPILE=$toolchain/ps2/bin/ee-"
    "CC=$toolchain/ps2/bin/ee-gcc -B$binutils/ -B$toolchain/ps2/lib/gcc-lib/mipsEEel-linux/2.95.2/"
    "LD=$binutils/ld -m elf32lr5900" "AS=$binutils/as" "AR=$binutils/ar" "NM=$binutils/nm")
set +o pipefail
yes '' | make "${args[@]}" oldconfig > "$out/config.log" 2>&1
set -o pipefail
for option in CONFIG_PS2_ETHER CONFIG_PS2_ETHER_SMAP CONFIG_PS2_SD CONFIG_SOUND CONFIG_BLK_DEV_PS2_IDE; do
    grep -qx "$option=y" .config
done
grep -qx '# CONFIG_BLK_DEV_PS2_IDEDMA is not set' .config
touch drivers/char/defkeymap.c
make "${args[@]}" dep > "$out/dep.log" 2>&1
make -j8 "${args[@]}" vmlinux > "$out/compile.log" 2>&1
for symbol in smap_probe ps2sd_init ps2_ide_select read_ext_intr; do
    grep -q " $symbol\$" System.map
done
if grep -q ' ps2_ide_setup_dma$' System.map; then
    echo 'Unexpected PS2 IDE DMA support' >&2
    exit 1
fi
cp vmlinux System.map .config "$out/"
