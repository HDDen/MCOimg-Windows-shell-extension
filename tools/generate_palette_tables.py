"""Capture canonical palette constants and independent raw-global wire examples.

No Dart, Flutter, compiler, package installation or native decoder is invoked.
Existing palette fixtures are immutable: a differing corpus is never replaced.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import uuid

PROFILES = (
    'mono', 'master4', 'master8', 'master16', 'master32', 'master64',
    'grayscale16', 'grayscale32', 'grayscale8', 'dynamicGlobal8',
    'dynamicGlobal16', 'dynamicGlobal32', 'dynamicGlobal64',
    'dynamicGlobal128', 'dynamicGlobal256', 'dynamicGlobal512',
)
SIZES = (2, 4, 8, 16, 32, 64, 16, 32, 8, 8, 16, 32, 64, 128, 256, 512)
SOURCES = ('lib/helpers/mcoimg_palette.dart', 'lib/helpers/mcoimg_dynamic_palettes.dart',
           'lib/helpers/mcoimg_types.dart')


def without_comments(source):
    return re.sub(r'/\*.*?\*/|//[^\n]*', '', source, flags=re.S)


def table_body(source, kind, name):
    pattern = rf'static\s+const\s+List<{kind}>\s+{name}\s*=\s*\[(.*?)\];'
    matches = re.findall(pattern, without_comments(source), flags=re.S)
    if len(matches) != 1:
        raise ValueError(f'Expected exactly one literal {name} table')
    return matches[0]


def colors(source, name):
    body = table_body(source, 'Color', name)
    pattern = re.compile(r'Color\s*(?:\.fromARGB\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)|\(\s*(0x[0-9a-fA-F]+)\s*\))')
    values, end = [], 0
    for match in pattern.finditer(body):
        if body[end:match.start()].strip(' \r\n\t,'):
            raise ValueError(f'Nonliteral color in {name}')
        if match[5]:
            value = int(match[5], 16)
        else:
            channels = [int(match[i]) for i in range(1, 5)]
            if any(channel > 255 for channel in channels):
                raise ValueError(f'Invalid ARGB channel in {name}')
            value = sum(channel << shift for channel, shift in zip(channels, (24, 16, 8, 0)))
        if value > 0xffffffff:
            raise ValueError(f'Invalid ARGB constant in {name}')
        values.append(value)
        end = match.end()
    if body[end:].strip(' \r\n\t,'):
        raise ValueError(f'Nonliteral color in {name}')
    return values


def indices(source, name):
    body = table_body(source, 'int', name)
    if re.sub(r'\b\d+\b|[\s,]', '', body):
        raise ValueError(f'Nonliteral index in {name}')
    return [int(value) for value in re.findall(r'\b\d+\b', body)]


def load(root, shell_root=None):
    source = {path: (root / path).read_text(encoding='utf-8') for path in SOURCES}
    digests = {path: hashlib.sha256((root / path).read_bytes()).hexdigest() for path in SOURCES}
    enum = re.search(r'enum\s+PaletteProfile\s*\{([^}]+)\}', without_comments(source[SOURCES[2]]))
    if enum is None or tuple(re.findall(r'\b\w+\b', enum[1])) != PROFILES:
        raise ValueError('PaletteProfile wire IDs changed; review the port before generating')
    captured = (shell_root or Path(__file__).resolve().parents[1]) / 'tests/fixtures/reference/manifest.json'
    if captured.exists():
        pinned = json.loads(captured.read_text(encoding='utf-8'))['sources']
        for path, digest in digests.items():
            if pinned.get(path) != digest:
                raise ValueError(f'{path} differs from the captured reference; review baseline first')
    global_colors = colors(source[SOURCES[1]], 'global512')
    if len(global_colors) != 512:
        raise ValueError('Expected 512 global colors')
    palettes, mappings = [], []
    for name, size in zip(PROFILES, SIZES):
        if name.startswith('dynamic'):
            mapping = indices(source[SOURCES[1]], name + 'Indices')
            if len(mapping) != size or len(set(mapping)) != size or any(i >= 512 for i in mapping):
                raise ValueError(f'Invalid mapping for {name}')
            palette = [global_colors[i] for i in mapping]
        else:
            mapping = None
            palette = colors(source[SOURCES[0]], name)
        if len(palette) != size or palette[0] != 0xffffffff or 0xff000000 not in palette:
            raise ValueError(f'Invalid canonical palette {name}')
        palettes.append(palette)
        mappings.append(mapping)
    if mappings[-1] != list(range(512)):
        raise ValueError('Global512 reference mapping is no longer identity')
    for fixed, dynamic in ((2, 9), (3, 10), (4, 11), (5, 12)):
        if palettes[fixed] != palettes[dynamic]:
            raise ValueError('Dynamic master profile compatibility changed')
    return palettes, mappings, global_colors, digests


def header(palettes, mappings, global_colors, digests):
    lines = ['// Generated from canonical Dart constants. Do not edit.', '#pragma once',
             '#include <array>', '#include <cstddef>', '#include <cstdint>', 'namespace mcoimg {']
    lines += [f'// {path} SHA-256: {digest}' for path, digest in digests.items()]
    def array(name, values, kind, as_hex=False):
        lines.append(f'inline constexpr std::array<{kind}, {len(values)}> {name} = {{{{')
        for at in range(0, len(values), 8):
            chunk = values[at:at + 8]
            lines.append('    ' + ', '.join(f'0x{x:08x}u' if as_hex else str(x) for x in chunk) + ',')
        lines.append('}};')
    array('kGlobal512Colors', global_colors, 'std::uint32_t', True)
    for i, palette in enumerate(palettes):
        array(f'kProfileColors{i}', palette, 'std::uint32_t', True)
        if mappings[i] is not None:
            array(f'kProfileIndices{i}', mappings[i], 'std::uint16_t')
    lines += ['struct PaletteTable { const std::uint32_t* colors; const std::uint16_t* global_indices; std::size_t size; };',
              'inline constexpr std::array<PaletteTable, 16> kProfileTables = {{']
    for i, size in enumerate(SIZES):
        mapping = 'nullptr' if mappings[i] is None else f'kProfileIndices{i}.data()'
        lines.append(f'    {{kProfileColors{i}.data(), {mapping}, {size}}},')
    lines += ['}};', '}', '']
    return '\n'.join(lines).encode('utf-8')


def raw_wire(profile, count):
    """Independent field assembly of one canonical compactBlock/rawGlobal wire."""
    width, height = min(count, 256), max(1, count // 256)
    bits = []
    def put(value, length):
        if value < 0 or value >= 1 << length:
            raise ValueError('Invalid literal wire field')
        bits.extend((value >> shift) & 1 for shift in range(length))
    if width == height and width <= 64:
        put(0, 2); put(width - 1, 6)
    elif width <= 32 and height <= 32:
        put(1, 2); put(width - 1, 5); put(height - 1, 5)
    elif width <= 64 and height <= 64:
        put(2, 2); put(width - 1, 6); put(height - 1, 6)
    else:
        put(3, 2); put(1, 1); put(width - 1, 8); put(height - 1, 8)
    put(0x20, 8)  # compactBlock, algorithm rawGlobal
    for color_ref in range(count):
        put(color_ref, (count - 1).bit_length())
    packed = bytearray((len(bits) + 7) // 8)
    for i, bit in enumerate(bits):
        packed[i // 8] |= bit << (i % 8)
    return bytes([0x13, 0, profile]) + bytes(packed), width, height


def corpus(palettes, digests):
    files, records = {}, []
    for i, palette in enumerate(palettes):
        wire, width, height = raw_wire(i, len(palette))
        rgba = bytes(channel for argb in palette for channel in
                     ((argb >> 16) & 255, (argb >> 8) & 255, argb & 255, argb >> 24))
        name = f'profile_{i}'
        files[name + '.mcoimg'], files[name + '.rgba'] = wire, rgba
        records.append({'profile': i, 'name': PROFILES[i], 'width': width, 'height': height,
                        'input': name + '.mcoimg', 'rgba': name + '.rgba',
                        'inputSha256': hashlib.sha256(wire).hexdigest(),
                        'rgbaSha256': hashlib.sha256(rgba).hexdigest()})
    files['manifest.json'] = (json.dumps({'schema': 1, 'sources': digests,
        'description': 'Independent rawGlobal field assembly; expected RGBA from canonical Dart palette constants',
        'fixtures': records}, indent=2) + '\n').encode('utf-8')
    return files


def publish_corpus(destination, files):
    if destination.exists():
        if {p.name for p in destination.iterdir()} != set(files) or any(
                not (destination / name).is_file() or (destination / name).read_bytes() != data
                for name, data in files.items()):
            raise ValueError('Palette corpus differs; refusing to overwrite the baseline')
        return
    destination.parent.mkdir(parents=True, exist_ok=True)
    stage = destination.parent / ('.staging-palettes-' + uuid.uuid4().hex)
    stage.mkdir()
    for name, data in files.items():
        (stage / name).write_bytes(data)
    stage.rename(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true', help='Write tables and capture missing palette fixtures')
    parser.add_argument('--app-root', type=Path, default=Path(__file__).resolve().parents[2] / 'meshcore-open',
                        help='Application checkout used only for reference capture; not needed to build this project')
    args = parser.parse_args()
    root = args.app_root.resolve()
    shell_root = Path(__file__).resolve().parents[1]
    palettes, mappings, global_colors, digests = load(root, shell_root)
    files = corpus(palettes, digests)
    output = shell_root / 'src/decoder/generated/palette_tables.h'
    destination = shell_root / 'tests/fixtures/palettes'
    if args.write:
        publish_corpus(destination, files)
        output.parent.mkdir(parents=True, exist_ok=True)
        temporary = output.with_name(output.name + '.' + uuid.uuid4().hex + '.tmp')
        temporary.write_bytes(header(palettes, mappings, global_colors, digests))
        os.replace(temporary, output)
    print(('Prepared' if args.write else 'Would prepare') + ' 16 profiles, Global512, and 16 immutable palette fixtures')
    print('Validate the fixtures against the unchanged Dart decoder before native integration.')


if __name__ == '__main__':
    main()
