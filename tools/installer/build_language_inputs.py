"""Adapt pinned PSBBN language resources to an exact Nexus dashboard.

Upstream archives remain private inputs. Outputs preserve Nexus code changes
and XML actions and record every fallback for controller review.
"""
import argparse
from collections import defaultdict
import hashlib
import html
import json
from pathlib import Path, PurePosixPath
import re
import sys
import tarfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'ui/appearance'))
from prepare_preview import DASHBOARD_OFFSET, EXT2_BYTES, Ext2Reader

PROTECTED_LABELS = {'Add to Favorites', 'Remove from Favorites', 'Add to Navigator Menu', 'No data.'}
ATTRIBUTES = {'label', 'value', 'text', 'title', 'description'}
ATTRIBUTE = re.compile(r'''(\b(?:label|value|text|title|description)\s*=\s*)(["'])(.*?)\2''', re.DOTALL)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def pack_files(archive, expected):
    if sha(archive.read_bytes()) != expected:
        raise ValueError('Language archive differs from its pinned identity')
    result = {}
    with tarfile.open(archive, 'r:gz') as source:
        for member in source:
            name = member.name.removeprefix('./')
            parts = PurePosixPath(name).parts
            if name.startswith('/') or '..' in parts or '\\' in name:
                raise ValueError('Unsafe language archive path')
            if member.isfile():
                if name in result or member.size > 32 * 1024**2:
                    raise ValueError('Duplicate or oversized language member')
                result[name] = source.extractfile(member).read()
            elif not member.isdir() and not member.issym():
                raise ValueError('Unsupported language archive member')
    return result


def keyed_elements(root):
    def walk(node, prefix):
        yield prefix, node
        counts = defaultdict(int)
        for child in node:
            tag = child.tag.rsplit('}', 1)[-1]
            counts[tag] += 1
            identity = child.get('id') or str(counts[tag])
            yield from walk(child, prefix + '/' + tag + '#' + identity)
    return dict(walk(root, root.tag.rsplit('}', 1)[-1]))


def translate_xml(current, original, localized):
    before = keyed_elements(ET.fromstring(original))
    after = keyed_elements(ET.fromstring(localized))
    candidates = defaultdict(set)
    for key, node in before.items():
        other = after.get(key)
        if other is None or node.tag != other.tag:
            continue
        for attribute in ATTRIBUTES:
            source, target = node.get(attribute), other.get(attribute)
            if source and target and source != target and source not in PROTECTED_LABELS:
                candidates[(attribute, source)].add(target)
    mapping = {key: next(iter(values)) for key, values in candidates.items() if len(values) == 1}
    changes = 0

    def replace(match):
        nonlocal changes
        attribute = match[1].split('=')[0].strip()
        translated = mapping.get((attribute, html.unescape(match[3])))
        if translated is None:
            return match[0]
        changes += 1
        escaped = html.escape(translated, quote=True)
        return match[1] + match[2] + escaped + match[2]

    output = ATTRIBUTE.sub(replace, current.decode('utf-8')).encode('utf-8')
    left, right = list(ET.fromstring(current).iter()), list(ET.fromstring(output).iter())
    if len(left) != len(right):
        raise ValueError('Translation changed XML structure')
    for first, second in zip(left, right):
        if first.tag != second.tag or first.text != second.text or first.tail != second.tail:
            raise ValueError('Translation changed XML actions or content')
        for key in first.attrib.keys() | second.attrib.keys():
            if key not in ATTRIBUTES and first.get(key) != second.get(key):
                raise ValueError('Translation changed an XML control attribute')
    return output, changes


def merge_native(current, original, localized):
    if len(original) != len(localized) or len(current) < len(original):
        raise ValueError('Native language inputs have incompatible layouts')
    # All locale donors must retain the same ELF identity and program layout.
    header = 52 + int.from_bytes(original[44:46], 'little') * int.from_bytes(original[42:44], 'little')
    if original[:header] != localized[:header]:
        raise ValueError('Locale donor changes the original ELF layout')
    output = bytearray(current)
    changes = 0
    for offset, (source, target) in enumerate(zip(original, localized)):
        if source == target:
            continue
        if current[offset] not in (source, target):
            raise ValueError('Locale donor conflicts with a Nexus native change at ' + hex(offset))
        output[offset] = target
        changes += current[offset] != target
    return bytes(output), changes


def build(image, inventory, cache, output):
    records = json.loads(inventory.read_text(encoding='utf-8'))
    english = next(row for row in records if row['code'] == 'eng')
    original = pack_files(cache / english['name'], english['sha256'])
    output.mkdir(parents=True, exist_ok=False)
    reports = []
    with image.open('rb') as disk:
        fs = Ext2Reader(disk, DASHBOARD_OFFSET, EXT2_BYTES)
        for record in records:
            if record.get('available') is False:
                reports.append(record)
                continue
            localized = pack_files(cache / record['name'], record['sha256'])
            report = {key: record[key] for key in ('code', 'label', 'version', 'url', 'sha256')}
            report.update(files=[], fallbacks=[], protected_labels=sorted(PROTECTED_LABELS))
            for name, translated in localized.items():
                path = '/' + name[len('__linux.4/'):]
                if not name.startswith('__linux.4/bn/') or name not in original:
                    report['fallbacks'].append({'path': name, 'reason': 'requires a separate system or channel adaptation'})
                    continue
                try:
                    node = fs.lookup(path)
                    current = fs.contents(node)
                except (KeyError, ValueError, FileNotFoundError) as error:
                    report['fallbacks'].append({'path': path, 'reason': 'absent from this Nexus baseline'})
                    continue
                if node['mode'] & 0xf000 != 0x8000:
                    raise ValueError('Language destination is not a regular file ' + path)
                source = original[name]
                if path.endswith('.xml'):
                    try:
                        data, count = translate_xml(current, source, translated)
                    except ET.ParseError:
                        report['fallbacks'].append({'path': path, 'reason': 'upstream XML needs a reviewed compatibility repair'})
                        continue
                elif path in ('/bn/bn', '/bn/modules/player.so'):
                    data, count = merge_native(current, source, translated)
                elif current == source:
                    data, count = translated, int(current != translated)
                else:
                    report['fallbacks'].append({'path': path, 'reason': 'custom Nexus asset needs explicit adaptation'})
                    continue
                # Keep original English files as reversible language payloads too.
                destination = output / record['code'] / path.lstrip('/')
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes(data)
                report['files'].append({'path': path, 'name': record['code'] + path, 'sourceSha256': sha(current),
                    'sha256': sha(data), 'bytes': len(data), 'permissions': node['mode'] & 0o777,
                    'translated_fields_or_bytes': count})
            reports.append(report)
    (output / 'language-inputs.json').write_text(json.dumps(reports, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps([{'code': row['code'], 'files': len(row.get('files', [])),
                       'fallbacks': len(row.get('fallbacks', []))} for row in reports]))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, required=True)
    parser.add_argument('--inventory', type=Path, required=True)
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    build(args.image, args.inventory, args.cache, args.output)
