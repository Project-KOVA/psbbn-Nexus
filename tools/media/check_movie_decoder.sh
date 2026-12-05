#!/bin/sh
# SPDX-License-Identifier: MIT
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$root"
out=build/movie-collection-v01
codec="$out/codecs-host"
cc -O2 -Wall -Wextra -Werror -Iinclude -Isrc/media -I"$codec/include" -DNX_PATH_ONLY \
    tools/media/check_movie_mp4.c src/media/movie_mp4.c src/discovery/exfat.c \
    src/discovery/layout.c src/discovery/catalog.c -L"$codec/lib" -lavformat -lavcodec -lavutil \
    -lm -o "$out/check-mp4"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
"$out/check-mp4" "$out/mp4-review/appearance.img" Movies/Motion.mp4 "$work/video.yuv" "$work/audio.pcm" >"$out/host-decoder.log"
python3 - "$work" "$out" <<'PY'
import array, hashlib, json, math, pathlib, sys
work, out = map(pathlib.Path, sys.argv[1:])
pcm = array.array('h', (work/'audio.pcm').read_bytes())
mono = pcm[::2]
assert len(mono) == 384000
# A one-second sample from the middle must carry the fixture's 440 Hz tone.
sample = mono[48000:96000]
energy = sum(v*v for v in sample)
phase = 2*math.pi*440/48000
power = sum(sum(v*f(i*phase) for i,v in enumerate(sample))**2 for f in (math.sin,math.cos))
ratio = 2*power/(len(sample)*energy)
assert ratio > .97
frame_size = 320*240*3//2
with (work/'video.yuv').open('rb') as f:
    hashes = [hashlib.sha256(frame).hexdigest() for frame in iter(lambda: f.read(frame_size), b'')]
assert len(hashes) == len(set(hashes)) == 240
summary = dict(result=(out/'host-decoder.log').read_text().strip(), distinct_frames=len(set(hashes)),
    pcm_sample_frames=len(mono), tone_power_fraction=ratio, cancel_and_reopen=True)
(out/'host-decoder.json').write_text(json.dumps(summary,indent=2)+'\n')
PY
