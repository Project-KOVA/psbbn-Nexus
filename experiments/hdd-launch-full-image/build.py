"""Assemble the signed hardware experiment from the pinned third-party RC7 asset."""
import gzip
from hashlib import sha256, file_digest
import json
from pathlib import Path
import shutil
import struct
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

RC7_ZIP = "fd190990629475f57fbd9db38c80d4cf8028515fb659ddef0ff2a845650a8137"
RC7_IMAGE = "af3ec6168f31eb3b7338dc8743a34a9895cb9813a1966f8c00374fa60a5a9fe1"
DELTA = "9b712d05a46e2d995f816ec874714ad4ebc6bc2f9dd108c866596cd48cfd52d5"
IMAGE = "f0582015fe81aadab6d5084204f040534a1b75b2b0c3bc69cb9207958c22bab0"
MANIFEST = "7baee87f8c88c9b3282a49b026ad0afc60ca620ffb2d660dd08a1f39da33c1f2"
SIGNATURE = "7ada72ad214cda1e814d84e9a92f34da5515b34d98f4094b025107e4b80d0f2d"
EXFAT = "ab9139d54a12f7fee41cdf7b87f7e2a9222d7de36cc4396f9c07f3622882bded"
BOOT = "3baad7a3c024ca0da6f10e58026c1943dea00d45f7e0f0390ee91f4ae0f6ab32"
IMAGE_BYTES = 7 * 1024**3
BLOCK = 4096
BATCH = 1024**2
BOOT_AT = 284884992
BOOT_BYTES = 806908
EXFAT_NAME = "exfat-metadata.bin"
IMAGE_NAME = "nexus-third-party-hdd-launch-retry-experiment-v01-system.img"
OUTPUT_NAME = "PSBBN-Nexus-Third-Party-HDD-Launch-Retry-Experiment-v01.zip"


def check_hash(path, expected):
    with path.open("rb") as stream:
        if file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError(f"Hash differs for {path.name}")


def extract_base(archive, image, metadata):
    with ZipFile(archive) as rc7:
        entry = rc7.getinfo("nexus-third-party-v20-system.img")
        if entry.file_size != IMAGE_BYTES:
            raise ValueError("Unexpected RC7 image length")
        digest = sha256()
        with rc7.open(entry) as source, image.open("xb") as disk:
            while chunk := source.read(BATCH):
                digest.update(chunk)
                if chunk.strip(b"\0"):
                    disk.write(chunk)
                else:
                    disk.seek(len(chunk), 1)
            disk.truncate(IMAGE_BYTES)
        if digest.hexdigest() != RC7_IMAGE:
            raise ValueError("The RC7 image hash differs")
        entry = rc7.getinfo(EXFAT_NAME)
        if entry.file_size != 20578304:
            raise ValueError("Unexpected exFAT template length")
        with rc7.open(entry) as source, metadata.open("xb") as target:
            shutil.copyfileobj(source, target)
    check_hash(metadata, EXFAT)


def apply_delta(image, delta):
    spans = {0: 1, 32: 3, 36: 605, 37: 768, 40: 3, 53: 58, 54: 593}
    counts = dict.fromkeys(spans, 0)
    last = -1
    with gzip.open(delta, "rb") as changes, image.open("r+b") as disk:
        if changes.read(8) != b"NXDELTA1":
            raise ValueError("Invalid block delta signature")
        while index := changes.read(4):
            offset = struct.unpack("<I", index)[0] * BLOCK
            chunk = changes.read(BLOCK)
            span = offset // (128 * BATCH)
            if (offset <= last or span not in spans or len(chunk) != BLOCK or
                BOOT_AT - BLOCK < offset < BOOT_AT + BOOT_BYTES):
                raise ValueError("Unexpected block in the delta")
            disk.seek(offset)
            old = disk.read(BLOCK)
            if offset < 128 * BATCH:
                changed = [i for i, (before, after) in enumerate(zip(old, chunk)) if before != after]
                if offset != 0 or changed != [2, 14]:
                    raise ValueError("Unexpected change to MBR partition")
            counts[span] += 1
            disk.seek(offset)
            disk.write(chunk)
            last = offset
        if counts != spans:
            raise ValueError("Delta block counts differ")
        disk.seek(BOOT_AT)
        if sha256(disk.read(BOOT_BYTES)).hexdigest() != BOOT:
            raise ValueError("Compiled boot binary differs")
    check_hash(image, IMAGE)


def main(rc7, output):
    inputs = Path(__file__).resolve().parent
    manifest = inputs / "nexus-package.json"
    signature = inputs / "nexus-package.sig"
    delta = inputs / "full-image-delta-v01.gz"
    for path, pin in ((rc7, RC7_ZIP), (manifest, MANIFEST), (signature, SIGNATURE), (delta, DELTA)):
        check_hash(path, pin)

    doc = json.loads(manifest.read_bytes())
    if (doc["system"]["name"], doc["system"]["sha256"], doc["fresh"]["sha256"]) != (IMAGE_NAME, IMAGE, EXFAT):
        raise ValueError("Manifest does not describe the verified package")
    output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as folder:
        staging = Path(folder)
        image = staging / IMAGE_NAME
        metadata = staging / EXFAT_NAME
        extract_base(rc7, image, metadata)
        apply_delta(image, delta)
        bundle = output / OUTPUT_NAME
        members = [image, metadata, manifest, signature, inputs / "README.txt"]
        with ZipFile(bundle, "x", ZIP_DEFLATED, compresslevel=6) as artifact:
            for member in members:
                artifact.write(member, member.name)
        with ZipFile(bundle) as artifact:
            if artifact.namelist() != [member.name for member in members]:
                raise ValueError("Unexpected artifact member")
            for path, pin in [(image, IMAGE), (metadata, EXFAT), (manifest, MANIFEST), (signature, SIGNATURE)]:
                with artifact.open(path.name) as stream:
                    if file_digest(stream, "sha256").hexdigest() != pin:
                        raise ValueError(f"Artifact readback differs for {path.name}")
            if artifact.read("README.txt") != members[-1].read_bytes():
                raise ValueError("Artifact instructions differ")
        with bundle.open("rb") as stream:
            print(file_digest(stream, "sha256").hexdigest(), bundle.name, bundle.stat().st_size)


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
