"""Verify the compiled language repertoire and every raw/compact glyph.

Run from a complete checkout with:
    python3 scripts/tests/test_language_fonts.py

XIAOKE_TEST_FONT_ROOT may point at a temporary checkout/fixture. These tests
need a host C++17 compiler, but no OTF, Pillow, SDK, network or system fonts.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import struct
import subprocess
import sys
import zlib
import tempfile
import unittest


ROOT = Path(os.environ.get("XIAOKE_TEST_FONT_ROOT", Path(__file__).resolve().parents[2]))
LANGUAGES = ("en", "zh-CN", "ja", "zh-TW", "ko", "de", "fr", "es", "pt-BR", "ru")


def cpp_array(text, name):
    """Read a reviewed generated array without using the generator's parser."""
    declaration = re.search(r"\b" + re.escape(name) + r"\s*\[\s*\]\s*=\s*\{([^}]+)\}", text, re.S)
    if declaration is None:
        raise AssertionError("Missing C++ array: " + name)
    content = re.sub(r"//[^\n]*|/\*.*?\*/", "", declaration[1], flags=re.S)
    return [int(token.strip(), 0) for token in content.split(",") if token.strip()]


def locale_characters(language):
    record = json.loads((ROOT / "i18n/locales" / (language + ".json")).read_text())
    return {ord(char) for group in ("device", "ui", "ui_compact") for value in record.get(group, {}).values()
            for char in value if char.isprintable()}


class LanguageFontTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sys.path.insert(0, str(ROOT / "scripts"))
        spec = importlib.util.spec_from_file_location(
            "language_fonts_under_test", ROOT / "scripts/generate_language_font.py")
        cls.generator = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.generator)
        cls.required = {language: locale_characters(language) for language in LANGUAGES}
        cls.fonts = ROOT / "main/ui/fonts"
        cls.asset_meta = json.loads((cls.fonts / "DEVICE-FONT-ASSETS.json").read_text())
        cls.expected = {}
        for language, record in cls.asset_meta.items():
            cps = [cp for first, last in record["ranges"] for cp in range(first, last + 1)]
            data = zlib.decompress((cls.fonts / "device" / f"{language}.bin").read_bytes())
            if len(data) != len(cps) * 18 or hashlib.sha256(data).hexdigest() != record["body_sha256"]:
                raise AssertionError("Invalid reviewed atlas: " + language)
            cls.expected[language] = {cp: data[i * 18:(i + 1) * 18] for i, cp in enumerate(cps)}
        cls.temporary = tempfile.TemporaryDirectory(prefix="xiaoke-language-font-tests-")
        cls.folder = Path(cls.temporary.name)
        cls.generated = {}
        for language in LANGUAGES:
            for compact in (False, True):
                output = cls.folder / language / ("compact" if compact else "raw")
                metadata = cls.generator.generate(ROOT, language, output, compact=compact)
                cls.generated[language, compact] = (output, metadata)

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def test_all_ten_complete_languages_are_accepted(self):
        self.assertEqual(set(self.generator.LANGUAGES), set(LANGUAGES))
        for language in ("", "ja-JP", "unknown", "en,ja"):
            with self.subTest(language=language), self.assertRaises(ValueError):
                self.generator.generate(ROOT, language, self.folder / "unsupported")

    def test_locale_coverage_and_dynamic_script_boundaries(self):
        for language in LANGUAGES:
            selected, source, required = self.generator.select(ROOT, language)
            with self.subTest(language=language):
                self.assertEqual(required, self.required[language])
                self.assertEqual(selected, self.expected[language])
                self.assertLessEqual(required, selected.keys())
                # Preserve real dynamic glyph coverage from the prior release.
                legacy, _, _ = self.generator.select_legacy(ROOT, language)
                self.assertEqual(set(legacy) - selected.keys(), set(source["legacy_missing_glyphs"]))
                old_notdef = bytes.fromhex("7fe60650a49249246246249259a50a6067fe")
                self.assertTrue(all(legacy[cp] == old_notdef for cp in source["legacy_missing_glyphs"]))
                for cp in range(32, 127):
                    self.assertEqual(selected[cp], self.expected["en"][cp])
                han = {cp for cp in selected if 0x4E00 <= cp <= 0x9FFF}
                if language in ("zh-CN", "zh-TW", "ja"):
                    self.assertGreaterEqual(len(han), 20000)
                else:
                    self.assertFalse(han)
                self.assertEqual(0x3042 in selected, language == "ja")
                self.assertEqual(0xAC00 in selected, language == "ko")
                self.assertEqual(0x0410 in selected, language == "ru")

    def test_supported_printable_glyphs_have_ink(self):
        for language, selected in self.expected.items():
            with self.subTest(language=language):
                empty = {cp for cp, pixels in selected.items() if not any(pixels)}
                self.assertLessEqual(empty, {0x20, 0xA0, 0xAD, 0x115F, 0x1160, 0x3164, 0x3000, 0xFFA0})
                self.assertTrue(any(selected[0xfffd]))

    def test_manifest_describes_actual_language_data(self):
        for (language, compact), (folder, metadata) in self.generated.items():
            with self.subTest(language=language, compact=compact):
                self.assertEqual(metadata, json.loads((folder / "ui-language-font.json").read_text()))
                self.assertEqual(metadata["languages"], [language])
                expected = self.expected[language]
                ranges = metadata["ranges"]
                actual_codepoints = [cp for first, last in ranges for cp in range(first, last + 1)]
                self.assertEqual(actual_codepoints, sorted(expected))
                bitmap = b"".join(expected[cp] for cp in sorted(expected))
                self.assertEqual(metadata["bitmap_bytes"], len(bitmap))
                self.assertEqual(metadata["non_ascii_glyphs"], sum(cp >= 128 for cp in expected))
                self.assertEqual(metadata["bitmap_sha256"], hashlib.sha256(bitmap).hexdigest())
                self.assertEqual(metadata["locale_missing_glyphs"], [])
                self.assertEqual(metadata["dynamic_han_coverage_preserved"], language in ("zh-CN", "zh-TW", "ja"))
                if compact and language in ("zh-CN", "zh-TW", "ja"):
                    expected_format = "canonical-huffman-12bit-banded-v1"
                    self.assertLess(metadata["storage_bytes"], 250000)
                else:
                    expected_format = ("canonical-huffman-12bit-rows-v1"
                                       if compact and len(expected) > 512 else "raw-12x12-1bit")
                self.assertEqual(metadata["format"], expected_format)
                for filename, digest in metadata["generated_sha256"].items():
                    self.assertEqual(hashlib.sha256((folder / filename).read_bytes()).hexdigest(), digest)
                self.assertEqual(metadata["native_heading"], {})
                self.assertEqual(metadata["ascii_license"], "SIL Open Font License 1.1")

    def test_cpp_decoder_matches_every_reviewed_glyph_in_raw_and_compact(self):
        compiler = shlex.split(os.environ.get("CXX") or shutil.which("c++") or "")
        self.assertTrue(compiler, "A host C++17 compiler is required for the real decoder test")
        harness = r'''#include "ui_language_font.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    std::FILE *input = std::fopen(argv[1], "rb");
    if (!input) return 3;
    uint8_t record[22];
    size_t total = 0;
    for (;;) {
        const size_t size = std::fread(record, 1, sizeof(record), input);
        if (!size) break;
        if (size != sizeof(record)) return 4;
        const uint32_t cp = uint32_t(record[0]) | uint32_t(record[1]) << 8 |
                            uint32_t(record[2]) << 16 | uint32_t(record[3]) << 24;
        uint8_t decoded[18];
        const auto *glyph = xiaoke_font::language_glyph(cp, decoded);
        if (!glyph || std::memcmp(glyph, record + 4, 18)) {
            std::fprintf(stderr, "Different glyph U+%04X\n", unsigned(cp));
            return 5;
        }
        ++total;
    }
    if (std::ferror(input) || std::fclose(input)) return 6;
    for (uint32_t cp : {MISSING_CODEPOINTS}) {
        uint8_t decoded[18];
        if (xiaoke_font::language_glyph(cp, decoded)) return 7;
    }
#ifdef TEST_COMPACT
    uint8_t decoded[18];
    if (xiaoke_font::compact_glyph(xiaoke_font::kCompactGlyphs, decoded)) return 8;
    if (xiaoke_font::compact_glyph(0, nullptr)) return 9;
#endif
    std::printf("%zu\n", total);
    return 0;
}
'''
        # A braced range used by the C++ harness needs this standard header.
        harness = harness.replace("#include <cstdint>", "#include <cstdint>\n#include <initializer_list>")
        cases = [(language, folder, metadata, self.expected[language])
                 for (language, _), (folder, metadata) in self.generated.items()]
        for language in ("zh-CN", "zh-TW", "ja"):
            folder = self.folder / language / "solid"
            metadata = self.generator.generate(ROOT, language, folder, compact=True, solid_body=True)
            bitmap = zlib.decompress((self.fonts / "device" / f"{language}-compact.bin").read_bytes())
            points = sorted(self.expected[language])
            self.assertEqual(len(bitmap), 18 * len(points))
            self.assertEqual(hashlib.sha256(bitmap).hexdigest(), self.asset_meta[language]["compact_body_sha256"])
            self.assertEqual(metadata["format"], "canonical-huffman-12bit-banded-v1")
            self.assertLess(metadata["storage_bytes"], 230000)
            expected = {cp: bitmap[i * 18:(i + 1) * 18] for i, cp in enumerate(points)}
            cases.append((language, folder, metadata, expected))
        for language, folder, metadata, expected in cases:
            with self.subTest(language=language, variant=folder.name):
                reference = folder / "reviewed-glyphs.bin"
                reference.write_bytes(b"".join(struct.pack("<I", cp) + expected[cp] for cp in sorted(expected)))
                probes = {0, 0x20, 0x7F, 0x80, 0x3042, 0x4E00, 0xFFFF, 0x10000, 0x10FFFF}
                for first, last in metadata["ranges"]:
                    probes.update((first - 1, last + 1))
                missing = sorted(probes - expected.keys())
                source = folder / "decoder.cpp"
                source.write_text(harness.replace("MISSING_CODEPOINTS", ",".join(hex(cp) + "u" for cp in missing)))
                binary = folder / "decoder"
                command = [*compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                           "-I", str(folder), "-I", str(ROOT / "main/ui"), str(source), "-o", str(binary)]
                if metadata["format"].startswith("canonical-"):
                    command.insert(len(compiler), "-DTEST_COMPACT=1")
                result = subprocess.run(command, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                decoded = subprocess.run([str(binary), str(reference)], capture_output=True, text=True)
                self.assertEqual(decoded.returncode, 0, decoded.stderr)
                self.assertEqual(int(decoded.stdout.strip()), len(expected))

    def test_native_headings_keep_selected_locale_and_same_latin_shapes(self):
        harness = r'''
#include "ui_language_heading.hpp"
#include <cstdio>
#include <cstdint>
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    FILE *file = std::fopen(argv[1], "rb");
    if (!file) return 2;
    uint32_t fields[6];
    while (std::fread(fields, sizeof(fields), 1, file) == 1) {
        const auto native = device_font::native(fields[0], fields[1]);
        if (!native.glyph || native.codepoint != fields[1] || native.glyph->width != fields[2] ||
            native.glyph->top != fields[3] || native.glyph->bottom != fields[4]) return 3;
        device_font::GlyphReader reader(native);
        for (unsigned i = 0; i < fields[5]; ++i) {
            const int expected = std::fgetc(file);
            if (expected < 0 || !reader.more()) return 4;
            const auto value = reader.next();
            if (value != expected) return 5;
            std::putchar(value);
        }
        if (reader.more()) return 6;
    }
    std::fclose(file);
    device_font::GlyphReader absent(device_font::native(999, 0x10ffff));
    if (absent.more() || absent.next()) return 7;
    auto truncated = device_font::native(32, 'A');
    truncated.bytes = 0;
    device_font::GlyphReader short_data(truncated);
    if (short_data.next() || short_data.more()) return 8;
}
'''
        for language in LANGUAGES:
            folder = self.folder / language / "native"
            metadata = self.generator.generate(ROOT, language, folder, heading_size=32)
            text = (folder / "ui_language_heading.hpp").read_text()
            reference = bytearray()
            for size in self.generator.NATIVE_SIZES:
                asset = zlib.decompress((self.fonts / "device" / f"{language}-{size}.bin").read_bytes())
                cursor = 0
                while cursor < len(asset):
                    cp, width, top, bottom, length = struct.unpack_from("<HBBBH", asset, cursor)
                    cursor += 7
                    reference.extend(struct.pack("<6I", size, cp, width, top, bottom, length))
                    reference.extend(asset[cursor:cursor + length])
                    cursor += length
            (folder / "native-reference.bin").write_bytes(reference)
            (folder / "native-test.cc").write_text(harness)
            subprocess.run([shutil.which("c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            "-I" + str(folder), str(folder / "native-test.cc"),
                            "-o", str(folder / "native-test")], check=True, capture_output=True)
            decoded = subprocess.check_output([str(folder / "native-test"), str(folder / "native-reference.bin")])
            decoded_offset = 0
            for size in self.generator.NATIVE_SIZES:
                with self.subTest(language=language, heading=size):
                    asset = zlib.decompress((self.fonts / "device" / f"{language}-{size}.bin").read_bytes())
                    reference = zlib.decompress((self.fonts / "device" / f"en-{size}.bin").read_bytes())
                    self.assertEqual(hashlib.sha256(asset).hexdigest(),
                                     self.asset_meta[language]["headings"][str(size)])
                    required = self.required[language] | set(range(32, 127))
                    manifest = metadata["native_heading"][size]
                    data = decoded[decoded_offset:decoded_offset + manifest["bitmap_bytes"]]
                    decoded_offset += len(data)
                    self.assertEqual(manifest["format"], "contextual-huffman-rle-v1")
                    self.assertEqual(manifest["stored_bytes"], len(cpp_array(text, f"data{size}")))
                    expected = manifest["codepoints"]
                    self.assertEqual(expected, sorted(set(expected)))
                    self.assertLessEqual(required, set(expected))
                    self.assertLessEqual(set(expected), self.expected[language].keys())
                    if language != 'zh-CN':
                        self.assertEqual(required, set(expected))
                    self.assertEqual(manifest["bitmap_sha256"], hashlib.sha256(data).hexdigest())
                    cursor = emitted_offset = reference_cursor = 0
                    for cp in sorted(expected):
                        actual, width, top, bottom, length = struct.unpack_from("<HBBBH", asset, cursor)
                        self.assertEqual(actual, cp)
                        self.assertLessEqual(top, bottom)
                        self.assertLessEqual(bottom, size)
                        self.assertLessEqual(width, size)
                        end = cursor + 7 + length
                        self.assertEqual(asset[cursor + 7:end], data[emitted_offset:emitted_offset + length])
                        if cp < 127:
                            self.assertEqual(asset[cursor:end], reference[reference_cursor:reference_cursor + 7 + length])
                            reference_cursor += 7 + length
                        cursor = end
                        emitted_offset += length
                    self.assertEqual(cursor, len(asset))
                    self.assertEqual(emitted_offset, len(data))
            self.assertEqual(decoded_offset, len(decoded))
            headings = metadata["native_heading"].values()
            self.assertLess(sum(row["stored_bytes"] for row in headings),
                            sum(row["bitmap_bytes"] for row in headings))


if __name__ == "__main__":
    unittest.main(verbosity=2)
