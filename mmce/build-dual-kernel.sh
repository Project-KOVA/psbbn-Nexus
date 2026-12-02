#!/usr/bin/env bash
# Build the sound-enabled MMCE kernel with a separate physical IDE interface.
set -euo pipefail
if [ "$#" -ne 2 ]; then
    echo 'Usage: bash mmce/build-dual-kernel.sh MMCE_REFERENCE NEXUS_INPUT_DIR' >&2
    exit 1
fi
reference=$(cd -- "$1" && pwd)
inputs=$(cd -- "$2" && pwd)
repo=$(cd -- "$(dirname -- "$0")/.." && pwd)
binutils=${NEXUS_KERNEL_BINUTILS_DIR:-/opt/psbbn-binutils}
out=$repo/build/mmce-dual-kernel-v01
if [ "${NEXUS_MMCE_LIVE_LIBRARY:-0}" = 1 ]; then out=$repo/build/mmce-library-kernel-v05; fi
test ! -e "$out/vmlinux"
mkdir -p "$out"

(
    cd "$reference"
    # PSBBN-MMCE source export a141be72790a5a03b1a2f8349aad224df899abc2.
    sha256sum -c <<'PINS'
ae099da939f096ce7e9590d431224c41b15c1f7939294e129c254c012d2334bf kernel/early-boot.patch
863187ba956bab21972cd9179d4400e7a2ca854246340cc610527bbb29e1eb9f kernel/slim-rpc-irq.patch
602490f393bd68642096b9c3a02e00de0049fdcf8bcbf73f64b6c6e1995dcbbc kernel/instrument_restart.pl
bd95db69c5e48564e5d2d5dd5d163f416eb74922e8cbccfbe9df1f304bd3c95f kernel/boot_trace.c
59824a211eca6b7002912132bb2273ff66aa79a6fd3cc2742ba50ac29b2bb88b kernel/boot_trace_font.c
a4ebf99083bd881a56cff5c2f20e07045f27e4c7008df17ce02e045ad0eb7e3b include/boot_trace.h
fe6acc0acb85effc9a5f5f160dab78d1b695be9d1cb802bb2adf57f797ce049f include/block_rpc.h
afdb1f8b596dd7cf0561f37f82646c4e7c888fe17bad267c200f211062954b17 kernel/psbbn_mmce.c
PINS
)
printf '%s  %s\n' \
    c3afc81b30e8d2c30f9e73c4314f696cf9caecf57baf45db58c9ffb1d20a9b7a "$inputs/kernel-source.tar" \
    2970813c5e5bdae69019a3b416f09c1a7dbcb69c8e523118e55ec77b9abcd373 "$inputs/toolchains/gcc-2.95.2-cross.tar.gz" | sha256sum -c -

scratch=$(mktemp -d "${TMPDIR:-/tmp}/nexus-mmce-dual.XXXXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
tar -C "$scratch" -xzf "$inputs/toolchains/gcc-2.95.2-cross.tar.gz"
tar -C "$scratch" -xf "$inputs/kernel-source.tar"
src=$scratch/linux-2.4.17_ps2
find "$src" -type f -exec perl -e '
    for my $file (@ARGV) {
        next unless -T $file;
        open my $in, "<", $file or die "$file: $!";
        local $/;
        my $text = <$in>;
        close $in;
        next unless defined $text && $text =~ s/\r\n/\n/g;
        open my $out, ">", $file or die "$file: $!";
        print {$out} $text;
        close $out or die "$file: $!";
    }' {} +

cp "$reference/kernel/psbbn_mmce.c" "$reference/include/block_rpc.h" "$src/drivers/block/"
if [ "${NEXUS_MMCE_LIVE_LIBRARY:-0}" = 1 ]; then
    cp "$repo/mmce/linux_card_browse.h" "$repo/include/nexus_mmce_browse.h" "$src/drivers/block/"
    sed -i '/^static int block_ioctl/i #include "linux_card_browse.h"' "$src/drivers/block/psbbn_mmce.c"
    sed -i '/if (minor >= MMCE_MINORS) return -ENODEV;/a\    if (cmd == NX_MMCE_IOCTL) return minor ? -ENODEV : browse_ioctl(arg);' "$src/drivers/block/psbbn_mmce.c"
fi
cp "$reference/include/boot_trace.h" "$src/include/asm-mips/ps2/"
cp "$reference/kernel/boot_trace.c" "$reference/kernel/boot_trace_font.c" "$src/arch/mips/ps2/"
perl "$reference/kernel/instrument_restart.pl" "$src"
{
    for file in "$reference/kernel/early-boot.patch" "$repo/kernel/modern-binutils.patch" \
        "$reference/kernel/slim-rpc-irq.patch" "$repo/kernel/ps2-ata-lba48-pio.patch" \
        "$repo/mmce/patches/dual-storage-ide.patch"; do
        tr -d '\r' < "$file" | patch -d "$src" -p1 --batch --fuzz=0
    done
} > "$out/patch.log"
sed -i '/include $(TOPDIR)\/Rules.make/i obj-$(CONFIG_PSBBN_MMCE) += psbbn_mmce.o' "$src/drivers/block/Makefile"
sed -i '/comment .Block devices./a\if [ "$CONFIG_PS2" = "y" ]; then\n   bool "PSBBN MMCE virtual HDD" CONFIG_PSBBN_MMCE\nfi' "$src/drivers/block/Config.in"
sed 's/^CONFIG_BLK_DEV_PS2_IDEDMA=y/# CONFIG_BLK_DEV_PS2_IDEDMA is not set/' "$repo/kernel/nexus-offline.config" > "$src/.config"
printf '\nCONFIG_PSBBN_MMCE=y\n' >> "$src/.config"

cd "$src"
args=(ARCH=mips "CROSS_COMPILE=$scratch/ps2/bin/ee-"
    "CC=$scratch/ps2/bin/ee-gcc -B$binutils/ -B$scratch/ps2/lib/gcc-lib/mipsEEel-linux/2.95.2/"
    "LD=$binutils/ld -m elf32lr5900" "AS=$binutils/as" "AR=$binutils/ar" "NM=$binutils/nm")
set +o pipefail
yes '' | make "${args[@]}" oldconfig > "$out/config.log" 2>&1
set -o pipefail
for option in CONFIG_PSBBN_MMCE CONFIG_BLK_DEV_PS2_IDE CONFIG_PS2_SD CONFIG_SOUND; do
    grep -qx "$option=y" .config
done
grep -qx '# CONFIG_BLK_DEV_PS2_IDEDMA is not set' .config
touch drivers/char/defkeymap.c
make "${args[@]}" dep > "$out/dep.log" 2>&1
make -j8 "${args[@]}" vmlinux > "$out/compile.log" 2>&1
for symbol in psbbn_mmce_init ps2_ide_select read_ext_intr ps2sd_init handleRPCIRQ; do
    grep -q " $symbol\$" System.map
done
cp vmlinux System.map .config "$out/"
sha256sum "$out/vmlinux"
