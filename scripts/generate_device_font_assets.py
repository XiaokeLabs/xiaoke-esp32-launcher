#!/usr/bin/env python3
"""Rasterize the pinned Noto families for Core. Only needed to rebuild assets."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib

from PIL import Image, ImageDraw, ImageFont

from font_cmap import read_unicode_cmap
from generate_language_font import LANGUAGES, NATIVE_SIZES, ranges, select_legacy
from generate_heading_font import pack

ROOT = Path(__file__).resolve().parents[1]
FONT_DIR = ROOT / 'main/ui/fonts'
ASCII = range(32, 127)
CATALOG_SIZES = (18, 22, 28, 32)


def open_font(path, size, weight):
    font = ImageFont.truetype(str(path), size)
    axes = font.get_variation_axes()
    font.set_variation_by_axes([weight if axis['name'] == b'Weight' else axis['default']
                                for axis in axes])
    return font


def advance(font, cp, size):
    if 0x3000 <= cp <= 0x9fff or 0xac00 <= cp <= 0xd7a3 or 0xff00 <= cp <= 0xffef:
        return size
    left, _, right, _ = font.getbbox(chr(cp), anchor='ls')
    return min(size, max(2, round(font.getlength(chr(cp))), right - min(0, left)))


def raster(font, cp, width, height, baseline):
    char = chr(cp)
    left, top, right, bottom = font.getbbox(char, anchor='ls')
    w = max(width, right - min(left, 0))
    # Keep the original baseline for every character in the line. Render tall
    # glyphs in an expanded cell, then fit the overflowing half of the cell
    # without moving the baseline or cutting off the outer stroke.
    above = max(baseline, -top)
    below = max(height - baseline, bottom)
    h = above + below
    image = Image.new('L', (w, h))
    ImageDraw.Draw(image).text((-min(left, 0), above), char, font=font, fill=255, anchor='ls')
    if h != height:
        fitted = Image.new('L', (w, height))
        fitted.paste(image.crop((0, 0, w, above)).resize((w, baseline), Image.Resampling.LANCZOS), (0, 0))
        fitted.paste(image.crop((0, above, w, h)).resize((w, height - baseline), Image.Resampling.LANCZOS),
                     (0, baseline))
        image = fitted
    if w != width:
        image = image.resize((width, height), Image.Resampling.LANCZOS)
    return list(image.getdata())


def bitmap(values, levels):
    stride = 8 // levels
    return bytes(sum(value << (8 - levels * (1 + col)) for col, value in enumerate(values[start:start + stride]))
                 for start in range(0, len(values), stride))


def heading_record(font, cp, size, proportional, codepoint_format='H'):
    width = advance(font, cp, size) if proportional else size
    pixels = raster(font, cp, width, size, (size * 10 + 6) // 12)
    coverage = [(value + 42) // 85 for value in pixels]
    if not any(coverage) and max(pixels):
        coverage[pixels.index(max(pixels))] = 1
    rows = [row for row in range(size) if any(coverage[row * width:(row + 1) * width])]
    if rows:
        first, end = rows[0], rows[-1] + 1
        coverage = coverage[first * width:end * width]
        coverage += [0] * (-len(coverage) % 4)
        packed = pack(bitmap(coverage, 2))
    else:
        first = end = 0
        packed = b''
    return struct.pack('<' + codepoint_format + 'BBBH', cp, width, first, end, len(packed)) + packed


def verify_source(path, source):
    if hashlib.sha256(path.read_bytes()).hexdigest() != source['source_sha256']:
        raise ValueError(f'{path} differs from its pinned source')


def update_catalog(names, paths, config):
    catalog_path = FONT_DIR / 'catalog-zh-CN.txt'
    metadata_path = FONT_DIR / 'DEVICE-FONT-ASSETS.json'
    metadata = json.loads(metadata_path.read_text())
    output = FONT_DIR / 'device'
    source = paths['zh-CN']
    verify_source(source, config['sources']['zh-CN'])
    cmap = read_unicode_cmap(source)
    chars = set(catalog_path.read_text().strip())
    chars.update(c for c in names.read_text() if c.isprintable() and not c.isspace())
    unsupported = [c for c in sorted(chars) if ord(c) not in cmap or ord(c) > 0xffff]
    if unsupported:
        raise ValueError(f'No device title glyph for {"".join(unsupported)}')

    # The ordinary heading sizes all share this character index.
    headings = zlib.decompress((output / 'zh-CN-18.bin').read_bytes())
    native = set()
    offset = 0
    while offset < len(headings):
        cp, _, _, _, length = struct.unpack_from('<HBBBH', headings, offset)
        native.add(cp)
        offset += 7 + length
    catalog = sorted({ord(c) for c in chars} - native)
    atlases = {}
    for size in CATALOG_SIZES:
        font = open_font(source, size, config['weight'])
        data = b''.join(heading_record(font, cp, size, True) for cp in catalog)
        metadata['zh-CN']['catalog'][str(size)] = hashlib.sha256(data).hexdigest()
        atlases[size] = zlib.compress(data, level=9)

    for size, data in atlases.items():
        (output / f'zh-CN-catalog-{size}.bin').write_bytes(data)
    catalog_path.write_text(''.join(sorted(chars)) + '\n')
    metadata_path.write_text(json.dumps(metadata, indent=2) + '\n')
    print(f'zh-CN: {len(catalog)} catalogue glyphs')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source_dir', type=Path)
    parser.add_argument('--headings-only', action='store_true',
                        help='Update the heading atlases and their digests without rebuilding the body font')
    parser.add_argument('--language', action='append', choices=LANGUAGES)
    parser.add_argument('--catalog-names', type=Path,
                        help='Refresh the zh-CN catalogue atlases from a UTF-8 file with one name per line')
    args = parser.parse_args()
    if args.language and not args.headings_only:
        parser.error('--language requires --headings-only')
    config = json.loads((FONT_DIR / 'DEVICE-FONT-SOURCES.json').read_text())
    paths = {key: args.source_dir / row['file'] for key, row in config['sources'].items()}
    if args.catalog_names:
        if args.headings_only or args.language:
            parser.error('--catalog-names updates the zh-CN catalogue separately')
        update_catalog(args.catalog_names, paths, config)
        return
    for key, path in paths.items():
        verify_source(path, config['sources'][key])
    cmaps = {key: read_unicode_cmap(path) for key, path in paths.items()}
    sizes = NATIVE_SIZES
    fonts = {key: {px: open_font(path, px, config['weight']) for px in sizes}
             for key, path in paths.items()}
    output = FONT_DIR / 'device'
    output.mkdir(exist_ok=True)
    metadata_path = FONT_DIR / 'DEVICE-FONT-ASSETS.json'
    metadata = json.loads(metadata_path.read_text()) if args.headings_only else {}
    glyph_cache = {}
    regular = {key: open_font(path, 12, config['body_weight']) for key, path in paths.items()}
    # The reference uses the same SC face for Chinese, numerals and ASCII.
    # Other scripts keep their own Noto glyphs.
    preview_words = '官方精选 虾哥小智瘦身 AI 贪吃蛇 离线时钟语音聊天随时陪你聊一聊不用联网也能轻松玩时间日期一眼看清'


    def body(source, cp, compact=False):
        if (source, cp, compact) not in glyph_cache:
            latin = cp < 127 or source == 'latin'
            font = fonts[source][12] if compact and not latin else regular[source]
            width = advance(font, cp, 12) if latin else 12
            # Proportional Latin plus full-width CJK. Preserve the regular 12 px
            # cell in the decoder, including ascenders and descenders.
            pixels = raster(font, cp, width, 12, 10)
            threshold = min(106, max(pixels))
            mask = [int(value >= threshold > 0)
                    for index in range(12) for value in pixels[index * width:(index + 1) * width] + [0] * (12 - width)]
            glyph_cache[source, cp, compact] = bitmap(mask, 1)
        return glyph_cache[source, cp, compact]

    for language in args.language or LANGUAGES:
        old, _, required = select_legacy(ROOT, language)
        preferred = language if language in paths else 'latin'
        # The same Latin and Cyrillic shapes are used in every locale. Han,
        # kana and Hangul keep the locale's Noto Sans CJK glyph conventions.
        repertoire = set(old) | set(ASCII) | required | {0xfffd}
        sources = {cp: ('zh-CN' if cp in ASCII else next(
            (key for key in ('latin', preferred, 'zh-CN', 'zh-TW', 'ja', 'ko') if cp in cmaps[key]), None))
            for cp in repertoire}
        missing = sorted(cp for cp, source in sources.items() if source is None)
        if set(missing) & required:
            raise ValueError(f'{language}: missing locale characters {set(missing) & required}')
        # Legacy ranges include unassigned slots rendered as .notdef.
        cps = sorted(cp for cp in sources if sources[cp] is not None)
        if args.headings_only:
            info = metadata[language]
        else:
            data = b''.join(body(sources[cp], cp) for cp in cps)
            info = {'ranges': ranges(cps), 'body_sha256': hashlib.sha256(data).hexdigest(),
                    'legacy_missing_glyphs': missing, 'headings': {}}
            (output / f'{language}.bin').write_bytes(zlib.compress(data, level=9))
            if language in ('zh-CN', 'zh-TW', 'ja'):
                # Use the established solid CJK raster on 4 MB factory profiles.
                compact = b''.join(body(sources[cp], cp, compact=True) for cp in cps)
                info['compact_body_sha256'] = hashlib.sha256(compact).hexdigest()
                (output / f'{language}-compact.bin').write_bytes(zlib.compress(compact, level=9))

        native_cps = set(ASCII) | required
        # Include common display names and summaries even when they are
        # dynamic content and are absent from the translation table.
        if language == 'zh-CN':
            native_cps |= {ord(c) for c in preview_words}
        variants = [(size, native_cps, 'headings', f'{language}-{size}') for size in NATIVE_SIZES]
        if language == 'zh-CN':
            catalog = {ord(c) for c in (FONT_DIR / 'catalog-zh-CN.txt').read_text().strip()} - native_cps
            for size in CATALOG_SIZES:
                variants.append((size, catalog, 'catalog', f'{language}-catalog-{size}'))
        for size, characters, group, filename in variants:
            data = bytearray()
            for cp in sorted(characters):
                source = preferred if group == 'catalog' else sources[cp]
                proportional = group == 'catalog' or cp in ASCII or source == 'latin'
                font = regular[source] if size == 12 else fonts[source][size]
                data.extend(heading_record(font, cp, size, proportional))
            info.setdefault(group, {})[str(size)] = hashlib.sha256(data).hexdigest()
            (output / f'{filename}.bin').write_bytes(zlib.compress(data, level=9))

        metadata[language] = info
        print(language, len(cps), len(native_cps), flush=True)

    if args.headings_only:
        metadata_path.write_text(json.dumps(metadata, indent=2) + '\n')
        return

    codepoints = sorted({cp for cp in cmaps['latin']
                         if (cp in ASCII or 0xa0 <= cp < 0x250 or 0x400 <= cp <= 0x52f
                             or 0x2010 <= cp <= 0x2027 or cp in (0x20ac, 0x2122, 0xfffd))})
    lines = ['// Generated by scripts/generate_device_font_assets.py. SIL OFL 1.1.',
             '#pragma once', '#include <algorithm>', '#include <cstdint>',
             '#ifdef ESP_PLATFORM', '#include "sdkconfig.h"', '#endif', 'namespace device_font {']
    for sizes in ((12, 14, 18, 24), NATIVE_SIZES):
        lines.append('#if CONFIG_ESPTOOLPY_FLASHSIZE_4MB' if sizes != NATIVE_SIZES else '#else')
        lines.extend([f'struct Advance {{ uint16_t codepoint; uint8_t widths[{len(sizes)}]; }};',
                      'inline constexpr Advance advances[] = {'])
        for cp in codepoints:
            source = 'zh-CN' if cp in ASCII else 'latin'
            widths = [advance(regular[source], cp, 12)]
            widths.extend(advance(fonts[source][size], cp, size) for size in sizes[1:])
            lines.append(f'    {{{cp}, {{{", ".join(map(str, widths))}}}}},')
        lines.extend(['};', 'inline int advance(uint32_t cp, int size = 12) {',
                      '    const auto *end = advances + sizeof(advances) / sizeof(*advances);',
                      '    const auto *found = std::lower_bound(advances, end, cp,',
                      '        [](const Advance &value, uint32_t codepoint) { return value.codepoint < codepoint; });',
                      '    if (found == end || found->codepoint != cp) return size;',
                      '    switch (size) {'])
        lines.extend(f'    case {size}: return found->widths[{i}];' for i, size in enumerate(sizes))
        lines.extend([f'    default: return std::max(1, (found->widths[{sizes.index(24)}] * size + 12) / 24);',
                      '    }', '}'])
    lines.extend(['#endif', '}', ''])
    (FONT_DIR / 'device_font_metrics.hpp').write_text('\n'.join(lines))
    metadata_path.write_text(json.dumps(metadata, indent=2) + '\n')


if __name__ == '__main__':
    main()
