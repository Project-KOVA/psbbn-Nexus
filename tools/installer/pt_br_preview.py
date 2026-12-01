"""Build the pt-BR Game Collection preview from one verified Nexus release ZIP."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import tempfile
import xml.etree.ElementTree as ET
from zipfile import ZIP_DEFLATED, ZipFile


BASES = {
    "Third-Party-HDD-SATA-v20": "fd190990629475f57fbd9db38c80d4cf8028515fb659ddef0ff2a845650a8137",
    "Official-Sony-Network-Adapter-IGR-v02": "b59c6636b1f996e7a1eb26e60a2e6fb77dd6dc2a1863c9475c43e4984a1fd017",
}
# Logical file order from the ext2 inodes in both pinned images. Editing the
# existing data blocks preserves inode metadata, allocation and boot profiles.
PAGES = {
    "top": (16508, "96c35f8da0f756a134e7202d8802338b1c1ed7e1ba997356e06775cf84ba7b9e",
            (4943761408, 4943765504, 4960387072, 4960391168, 4965703680)),
    "game": (13660, "e5a04eca551026bd674e5061d6e31a1e61dd2ff1cac25b5c66ca7af91a101b5e",
             (4937699328, 4937703424, 4937707520, 4964438016)),
}
COLLECTION = "Coleção de jogos"
# The native menu uses the English Add to Favorites, Add to Navigator Menu
# and No data. strings for state detection. Preserve them in this XML preview.
GAME_TEXT = {
    "Game Collection": COLLECTION, "Collections": "Coleções", "Favorites": "Favoritos",
    "Favorite": "Favorito", "Options": "Opções", "Game Settings": "Configurações do jogo",
    "Information": "Informações", "Enter": "Confirmar", "Back": "Voltar",
    "Channel": "Canal", "Channel selection": "Seleção de canal", "Display": "Exibição",
    "Change Sort Order": "Alterar ordem", "Sort By": "Ordenar por",
    "Newest First": "Mais recentes", "Oldest First": "Mais antigos",
    "Yes": "Sim", "No": "Não", "Cancel": "Cancelar", "Unknown": "Desconhecido",
    "File Type": "Tipo de arquivo", "File Size": "Tamanho do arquivo", "Title": "Título",
    "Publisher": "Distribuidora", "Install Date": "Data de instalação",
    "Product Number": "Código do produto", "Corrupt Data": "Dados corrompidos",
    "Disc Speed": "Velocidade do disco", "Texture Mapping": "Mapeamento de texturas",
    "Standard": "Padrão", "Fast": "Rápida", "Smooth": "Suave",
    "Loading data...": "Carregando dados...", "Reading disc...": "Lendo o disco...",
    "No disc.": "Sem disco.", "Please wait.": "Aguarde.", "Play": "Jogar",
    "Do not play": "Não jogar",
}
CHUNK = 4 * 1024**2


def sha(data):
    return hashlib.sha256(data).hexdigest()


def translate(page, original):
    glossary = GAME_TEXT if page == "game" else {"Game Collection": COLLECTION}
    counts = set()

    def attribute(match):
        prefix, quote, value = match.groups()
        if value not in glossary:
            return match.group()
        counts.add(value)
        return prefix + quote + glossary[value] + quote

    text = re.sub(r"""(\b(?:label|value)=)(["'])(.*?)\2""", attribute, original.decode("utf-8"))
    if counts != glossary.keys():
        raise ValueError(f"Missing source strings in {page}: {glossary.keys() - counts}")
    # Recover space from whitespace-only lines left by previous menu edits.
    data = re.sub(rb"(?m)^[ \t]+(?=\r?$)", b"", text.encode("utf-8"))
    if len(data) > len(original):
        raise ValueError(f"Translated {page} exceeds its allocated file size")
    data = data.ljust(len(original), b" ")
    old, new = ET.fromstring(original), ET.fromstring(data)
    for before, after in zip(old.iter(), new.iter(), strict=True):
        expected = dict(before.attrib)
        for key in ("label", "value"):
            if key in expected:
                expected[key] = glossary.get(expected[key], expected[key])
        if before.tag != after.tag or expected != after.attrib:
            raise ValueError(f"Unexpected XML change in {page}")
    return data


def read_page(stream, length, offsets):
    blocks = []
    for index, position in enumerate(offsets):
        stream.seek(position)
        blocks.append(stream.read(min(4096, length - index * 4096)))
    return b"".join(blocks)


def patch_pages(stream):
    for name, (length, checksum, offsets) in PAGES.items():
        original = read_page(stream, length, offsets)
        if sha(original) != checksum:
            raise ValueError(f"Unexpected source for {name}")
        updated = translate(name, original)
        for index, position in enumerate(offsets):
            stream.seek(position)
            stream.write(updated[index * 4096:(index + 1) * 4096])
        if read_page(stream, length, offsets) != updated:
            raise ValueError(f"Readback failed for {name}")


def image_hashes(stream):
    full = hashlib.sha256(stream.read(1024))
    body = hashlib.sha256()
    while block := stream.read(CHUNK):
        full.update(block)
        body.update(block)
    return full.hexdigest(), body.hexdigest()


def build(profile, source, output):
    with source.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != BASES[profile]:
            raise ValueError("Input ZIP differs from the pinned adapter release")
    output.mkdir(parents=True, exist_ok=True)
    stem = f"PSBBN-Nexus-{profile}-pt-BR-preview"
    target = output / (stem + ".zip")
    with tempfile.TemporaryDirectory(dir=output) as temporary:
        scratch = Path(temporary)
        image = scratch / "system.img"
        manifest_name = "nexus-package.json"
        with ZipFile(source) as archive:
            manifest = json.loads(archive.read(manifest_name))
            system, fresh = manifest["system"], manifest["fresh"]
            if sorted(archive.namelist()) != sorted([manifest_name, system["name"], fresh["name"]]):
                raise ValueError("Unexpected source package contents")
            template = archive.read(fresh["name"])
            if sha(template) != fresh["sha256"] or len(template) != fresh["bytes"]:
                raise ValueError("Invalid exFAT template")
            with archive.open(system["name"]) as original, image.open("xb") as copy:
                shutil.copyfileobj(original, copy, CHUNK)
        with image.open("r+b") as stream:
            if image.stat().st_size != system["bytes"] or image_hashes(stream) != (system["sha256"], system["bodySha256"]):
                raise ValueError("Invalid input image")
            patch_pages(stream)
            stream.seek(0)
            system["sha256"], system["bodySha256"] = image_hashes(stream)
        system["name"] = Path(system["name"]).stem + "-pt-BR-preview.img"
        manifest["release"] += " pt-BR preview"
        encoded = (json.dumps(manifest, indent=2) + "\n").encode()
        bundle = scratch / target.name
        with ZipFile(bundle, "x", ZIP_DEFLATED, compresslevel=3) as archive:
            archive.writestr(manifest_name, encoded)
            archive.writestr(fresh["name"], template)
            archive.write(image, system["name"])
        with ZipFile(bundle) as archive:
            if archive.read(manifest_name) != encoded or archive.read(fresh["name"]) != template:
                raise ValueError("Package metadata readback failed")
            with archive.open(system["name"]) as stream:
                if image_hashes(stream) != (system["sha256"], system["bodySha256"]):
                    raise ValueError("Packaged image readback failed")
        bundle.replace(target)
    with target.open("rb") as stream:
        print(hashlib.file_digest(stream, "sha256").hexdigest(), target.name, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=BASES)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.profile, args.source, args.output)
