#!/bin/sh
# Exercise the importer with existing read-only fixtures and disposable catalogs.
set -eu
cd "$(dirname "$0")/../.."
build=build/music-refresh-v01
sqlite=build/mp3-v02/sqlite2-stage
stock=build/mp3-preview-v02/original-music.db
populated=build/mp3-preview-v02/appearance.img
if [ ! -f "$populated" ]; then
    python.exe -B tools/installer/archived_music_fixture.py
fi
empty=build/nexus-pregame-selector-emulator-v03/appearance.img
mkdir -p "$build"
check=$(mktemp -d "$build/check.XXXXXX")
mkdir "$check/catalog" "$check/albums"

gcc -O1 -g -fsanitize=address,undefined -no-pie -Wall -Wextra -Werror \
    -DINTPTR_TYPE=long -DNX_MUSIC_HOST_TEST -Iinclude -Ivendor/minimp3 \
    -Ibuild/library-launch-v01/worker/sqlite2 src/media/music_refresh.c src/media/music_tags.c \
    src/media/music_map.c src/media/mp3_stream.c src/discovery/exfat.c src/discovery/layout.c \
    src/discovery/catalog.c build/mp3-v02/sqlite-host/*.o -o "$check/worker"
# The pinned host SQLite 2 objects retain small process-lifetime allocations.
export ASAN_OPTIONS=detect_leaks=0:handle_segv=0:handle_sigbus=0
db="$check/catalog/music.db"
map="$check/catalog/nexus-music.nxm"
pending="$check/catalog/nexus-music.pending"
checkpoint="$db.nexus-checkpoint"
cp "$stock" "$db"

worker() { "$check/worker" "$1" "$check/catalog" "$check/albums" "$2"; }
query() { "$sqlite" "$db" "$1"; }

worker boot "$populated"
cmp "$stock" "$checkpoint"
checkpoint_inode=$(ls -i "$checkpoint" | awk '{print $1}')
worker boot "$populated" 2>"$check/reuse.log"
grep -Fx 'Music catalog checkpoint reused' "$check/reuse.log"
test "$(ls -i "$checkpoint" | awk '{print $1}')" = "$checkpoint_inode"
test "$(worker refresh "$populated")" = '1 added, 0 removed, 0 skipped'
cmp "$db" "$checkpoint"
cp "$map" "$check/expected.nxm"
test "$(worker refresh "$populated")" = '0 added, 0 removed, 0 skipped'
worker refresh-ui "$populated" > "$check/result.bin"
python3 -c 'import struct,sys; assert (5,0,0,0) in struct.iter_unpack("<4I",open(sys.argv[1],"rb").read())' "$check/result.bin"
uri=$(query "SELECT url FROM SCEI_Jukebox WHERE songname='Evening Tone';")
test "$uri" = /opt2/MusicCh/contents/NEXUS_MP3/R00000001/track01.mp3
query "INSERT INTO SCEI_Jukebox_favorite_color VALUES(1,'$uri',1,NULL);"
worker boot "$populated"
cmp "$db" "$checkpoint"

# A healthy checkpoint must never suppress playback-map repair on boot.
checkpoint_inode=$(ls -i "$checkpoint" | awk '{print $1}')
printf 'damaged map' > "$map"
worker boot "$populated"
cmp "$check/expected.nxm" "$map"
test "$(ls -i "$checkpoint" | awk '{print $1}')" = "$checkpoint_inode"

rm "$checkpoint"
worker boot "$populated"
cmp "$db" "$checkpoint"

# Simulate damaged SQLite allocation with a missing publication marker.
if [ "$#" -gt 0 ]; then cp "$1" "$db"; else printf 'NXM1\n' > "$db"; fi
cp "$db" "$check/captured-damage.db"
rm "$map" "$check/albums/R00000001/bitrate"
test ! -e "$pending"
worker boot "$populated"
cmp "$check/captured-damage.db" "$db.nexus-damaged"
cmp "$db" "$checkpoint"
cmp "$check/expected.nxm" "$map"
test "$(wc -c < "$check/albums/R00000001/bitrate")" = 4
test "$(query "SELECT count(*) FROM SCEI_Jukebox_favorite_color WHERE url='$uri';")" = 1
test ! -e "$pending"

printf 'damaged live\n' > "$db"
cp "$checkpoint" "$check/good-checkpoint.db"
printf 'damaged checkpoint\n' > "$checkpoint"
if worker boot "$populated"; then exit 1; fi
test "$(cat "$db")" = 'damaged live'
cp "$check/good-checkpoint.db" "$checkpoint"
worker boot "$populated"
cmp "$db" "$checkpoint"

printf 'NXM1\n' > "$pending"
printf 'interrupted' > "$map"
worker recover "$populated"
cmp "$check/expected.nxm" "$map"
test ! -e "$pending"
if worker refresh "$db"; then exit 1; fi
cmp "$check/expected.nxm" "$map"

test "$(worker refresh "$empty")" = '0 added, 1 removed, 0 skipped'
test "$(query "SELECT count(*) FROM SCEI_Jukebox WHERE url='$uri';")" = 0
test "$(worker refresh "$populated")" = '1 added, 0 removed, 0 skipped'
cmp "$check/expected.nxm" "$map"
test "$(query "SELECT count(*) FROM SCEI_Jukebox_favorite_color WHERE url='$uri';")" = 1
test "$(query "SELECT count(*) FROM SCEI_Jukebox WHERE songname='440 Hz Test Tone';")" = 1
printf 'Music refresh, Favorites, map repair, checkpoint restore and invalid checkpoint checks passed.\n'

gcc -O1 -g -fsanitize=address,undefined -no-pie -Wall -Wextra -Werror -pthread \
    -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast \
    -Iinclude -Isrc/media -Ivendor/minimp3 tests/media/test_music_library.c src/media/player_adapter.c \
    src/media/music_source.c src/media/music_map.c src/media/mp3_stream.c src/discovery/exfat.c \
    src/discovery/layout.c src/discovery/catalog.c -o "$check/player"
"$check/player" "$populated" build/mp3-v02/local build/mp3-v02/exfat "$map" --refresh
