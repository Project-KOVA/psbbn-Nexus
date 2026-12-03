"""Fetch NetLink's reviewed, pinned Libretro artwork into a local preview directory."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import time
from urllib.parse import quote
from urllib.request import urlopen

COMMIT = '9425fc0bb53dc2db2ccde4eb4a5172e9ee43f01f'
BASE = f'https://raw.githubusercontent.com/libretro-thumbnails/Sony_-_PlayStation_2/{COMMIT}/'

def blob_hash(raw):
    return hashlib.sha1(f'blob {len(raw)}\0'.encode()+raw).hexdigest()

def fetch(asset, target):
    sha = asset['blob']
    dest = target / (sha+'.png')
    if dest.exists() and blob_hash(dest.read_bytes()) == sha:
        return
    for attempt in range(3):
        try:
            with urlopen(BASE+quote(asset['path']), timeout=30) as stream:
                raw = stream.read()
            if blob_hash(raw) != sha:
                raise ValueError(f"Wrong artwork hash for {asset['path']}")
            temp = dest.with_suffix('.tmp')
            temp.write_bytes(raw)
            temp.replace(dest)
            return
        except OSError:
            if attempt == 2:
                raise
            time.sleep(2**attempt)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target', type=Path)
    target = parser.parse_args().target
    target.mkdir(parents=True, exist_ok=True)
    entries = json.loads(Path(__file__).with_name('artwork.json').read_text(encoding='utf8'))
    unique = {a['blob']:a for a in entries.values()}
    with ThreadPoolExecutor(max_workers=4) as workers:
        list(workers.map(lambda a: fetch(a,target),unique.values()))
    print(f'{len(entries)} title mappings, {len(unique)} verified artwork files')
