"""Every production glyph must survive compression, including uncommon CJK."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]


class CompactFontTests(unittest.TestCase):
    def test_reproducible_licensed_source(self):
        spec=importlib.util.spec_from_file_location('compact_font_generator',ROOT/'scripts/compress_base_font.py')
        generator=importlib.util.module_from_spec(spec);spec.loader.exec_module(generator)
        data=generator.read_bitmap();packed,*_=generator.encode(data)
        meta=json.loads((ROOT/'main/ui/fonts/COMPACT.json').read_text())
        self.assertEqual(hashlib.sha256(packed).hexdigest(),meta['packed_sha256'])
        self.assertEqual(meta['glyphs']*18,len(data))
        self.assertLess(meta['encoded_bytes'],len(data))

    def test_every_glyph_matches_with_bounded_concurrent_decoder(self):
        with tempfile.TemporaryDirectory() as temporary:
            path=Path(temporary);source=path/'test.cc'
            source.write_text(r'''
#include "fonts/cjk12.hpp"
#include "fonts/compact_font.hpp"
#include <cassert>
#include <cstring>
#include <thread>
void check(size_t glyph) {
    struct { unsigned char before=123; unsigned char pixels[18]; unsigned char after=234; } result;
    assert(xiaoke_font::compact_glyph(glyph,result.pixels));
    assert(result.before==123 && result.after==234);
    assert(!std::memcmp(result.pixels,xiaoke_font::kCjk12+glyph*18,18));
}
int main() {
    assert(sizeof(xiaoke_font::kCjk12)==xiaoke_font::kCompactGlyphs*18);
    for(size_t glyph=0;glyph<xiaoke_font::kCompactGlyphs;++glyph) check(glyph);
    unsigned char output[18]{};
    assert(!xiaoke_font::compact_glyph(xiaoke_font::kCompactGlyphs,output));
    assert(!xiaoke_font::compact_glyph(size_t(-1),output));
    assert(!xiaoke_font::compact_glyph(0,nullptr));
    auto run=[](){for(size_t i=0;i<10000;++i) check((i*7919)%xiaoke_font::kCompactGlyphs);};
    std::thread left(run),right(run);left.join();right.join();
}
''')
            compiler=os.environ.get('CXX') or shutil.which('c++')
            subprocess.run([compiler,'-std=c++17','-O2','-Wall','-Wextra','-Werror','-pthread',
                '-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(ROOT/'main/ui'),
                str(source),'-o',str(path/'test')],check=True)
            subprocess.run([str(path/'test')],check=True)
