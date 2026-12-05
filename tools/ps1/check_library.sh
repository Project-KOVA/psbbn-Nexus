#!/bin/sh
# Targeted library/SQLite/selected-source checks. No target or physical disk.
set -eu
cd "$(dirname "$0")/../.."
out=build/ps1-library-v01/host
core=build/ps1-library-v01/psxcore
sql=build/ps1-library-v01/worker/sqlite2
mkdir -p "$out/sqlite"
units='btree build delete expr func hash insert main os pager printf random select table tokenize trigger update util vdbe where opcodes parse'
for name in $units; do
    if test ! -f "$out/sqlite/$name.o" || test "$sql/$name.c" -nt "$out/sqlite/$name.o"; then
        # Historical pointer-width fix is host-only; the PS2 target is 32-bit.
        gcc -std=gnu89 -O1 -g -w -DINTPTR_TYPE=long -fsanitize=address,undefined -fno-sanitize-recover=all \
            -fno-pie -I"$sql" -c "$sql/$name.c" -o "$out/sqlite/$name.o"
    fi
done
flags='-std=gnu99 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie'
sources="src/ps1/request.c src/ps1/catalog.c src/ps1/probe.c src/ps1/resolve.c src/ps1/publish.c src/ps1/frame.c src/discovery/catalog.c src/discovery/exfat.c src/discovery/layout.c $core/src/sha1.c $core/src/boot_sha256.c $core/src/vcd.c"
sh tools/ps1/build_refresh_host.sh "$out/worker" build/ps1-library-v01/generated
gcc $flags -Iinclude -I"$core/include" $sources tests/ps1/test_catalog.c -lz -o "$out/test-catalog"
gcc $flags -I"$core/include" tools/ps1/format_cards.c "$core/src/card.c" -o "$out/format-cards"
gcc $flags -Iinclude -I"$core/include" $sources tests/ps1/resolve_host.c -lz -o "$out/resolve"
"$out/test-catalog" > "$out/catalog.log" 2>&1
python3 -B tests/ps1/test_worker.py > "$out/worker.log" 2>&1
cat "$out/catalog.log" "$out/worker.log"
