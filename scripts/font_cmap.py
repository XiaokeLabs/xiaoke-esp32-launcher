#!/usr/bin/env python3
"""Read Unicode SFNT cmap formats 4/12 with only the Python standard library.

This intentionally reads coverage from the source font, rather than assuming
every codepoint in a Unicode block has a glyph. It is suitable for the official
SourceHanSansSC-Normal.otf used by the UI font generators (single-font SFNT).
It does not rasterize, shape, normalize, or claim visual quality for a glyph.
"""
from __future__ import annotations

from pathlib import Path
import struct


def read_unicode_cmap(font_path: str | Path) -> dict[int, int]:
    """Return {Unicode codepoint: nonzero glyph id} from an OTF/TTF file.

    Reads Unicode-platform and Windows Unicode BMP/full-repertoire subtables.
    Prefer format 12 over format 4 when their coverage overlaps. Format 14
    variation selectors are deliberately excluded from nominal coverage.
    """
    data = Path(font_path).read_bytes()

    def u16(offset: int) -> int:
        return struct.unpack_from(">H", data, offset)[0]

    def u32(offset: int) -> int:
        return struct.unpack_from(">I", data, offset)[0]

    if data[:4] not in (b"OTTO", b"\0\1\0\0", b"true"):
        raise ValueError("Expected a single-font SFNT OTF/TTF file")
    cmap_start = None
    cmap_length = None
    for index in range(u16(4)):
        tag, _checksum, offset, length = struct.unpack_from(
            ">4sIII", data, 12 + index * 16
        )
        if tag == b"cmap":
            cmap_start, cmap_length = offset, length
            break
    if cmap_start is None or cmap_length is None:
        raise ValueError("Source font has no cmap table")
    if cmap_start + cmap_length > len(data):
        raise ValueError("cmap table extends beyond source font")

    subtables: list[tuple[int, int, int]] = []
    seen: set[int] = set()
    for index in range(u16(cmap_start + 2)):
        platform, encoding, relative = struct.unpack_from(
            ">HHI", data, cmap_start + 4 + index * 8
        )
        if platform != 0 and not (platform == 3 and encoding in (1, 10)):
            continue
        start = cmap_start + relative
        if start in seen:
            continue
        seen.add(start)
        kind = u16(start)
        if kind in (4, 12):
            subtables.append((kind, platform, start))

    result: dict[int, int] = {}
    for kind, platform, start in sorted(
        subtables, key=lambda item: (item[0], item[1] == 0)
    ):
        if kind == 12:
            length = u32(start + 4)
            groups = u32(start + 12)
            if 16 + groups * 12 > length or start + length > cmap_start + cmap_length:
                raise ValueError("Invalid format-12 cmap bounds")
            for group in range(groups):
                first, last, initial_glyph = struct.unpack_from(
                    ">III", data, start + 16 + group * 12
                )
                if first > last or last > 0x10FFFF:
                    raise ValueError("Invalid format-12 Unicode range")
                for codepoint in range(first, last + 1):
                    glyph = initial_glyph + codepoint - first
                    if glyph:
                        result[codepoint] = glyph
            continue

        length = u16(start + 2)
        segments = u16(start + 6) // 2
        if 16 + segments * 8 > length or start + length > cmap_start + cmap_length:
            raise ValueError("Invalid format-4 cmap bounds")
        for segment in range(segments):
            last = u16(start + 14 + segment * 2)
            first = u16(start + 16 + segments * 2 + segment * 2)
            delta = struct.unpack_from(
                ">h", data, start + 16 + segments * 4 + segment * 2
            )[0]
            indirect_location = start + 16 + segments * 6 + segment * 2
            indirect = u16(indirect_location)
            if first > last:
                raise ValueError("Invalid format-4 Unicode range")
            for codepoint in range(first, last + 1):
                if codepoint == 0xFFFF:
                    continue
                if indirect:
                    location = indirect_location + indirect + 2 * (codepoint - first)
                    if location + 2 > start + length:
                        raise ValueError("Invalid format-4 glyph offset")
                    glyph = u16(location)
                    if glyph:
                        glyph = (glyph + delta) & 0xFFFF
                else:
                    glyph = (codepoint + delta) & 0xFFFF
                if glyph:
                    result[codepoint] = glyph

    if not subtables:
        raise ValueError("Source font has no supported Unicode cmap (format 4/12)")
    return result


if __name__ == "__main__":
    import argparse
    import json

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path)
    parser.add_argument("--check", nargs="*", default=[], help="Hex codepoints to check")
    args = parser.parse_args()
    coverage = read_unicode_cmap(args.font)
    print(json.dumps({
        "unicode_codepoints": len(coverage),
        "requested": {
            f"U+{int(code, 16):04X}": int(code, 16) in coverage
            for code in args.check
        },
    }, indent=2))
