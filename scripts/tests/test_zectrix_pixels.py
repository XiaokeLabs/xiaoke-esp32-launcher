"""Verify native 2683 pixel codes and every temperature boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class ZectrixPixelsTests(unittest.TestCase):
    def test_wire_codes_and_temperature_ranges(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-zectrix-') as directory:
            path = Path(directory)
            (path/'test.cc').write_text(r'''#include "pixels.hpp"
#include <cassert>
int main(){
 for(unsigned packed=0;packed<256;++packed){
  const auto hi=zectrix_epaper::ExpandFour(packed>>4);
  const auto lo=zectrix_epaper::ExpandFour(packed&15);
  for(unsigned pixel=0;pixel<8;++pixel){
   const unsigned output=pixel<4 ? hi : lo;
   const unsigned code=(output>>(6-(pixel%4)*2))&3;
   assert(code==((packed>>(7-pixel))&1));
  }
 }
 for(unsigned raw=0;raw<256;++raw){
  const unsigned expected=raw>=128 || raw<6 ? 232 : raw<11 ? 235 : raw<21 ? 238 : raw<31 ? 241 : 244;
  assert(zectrix_epaper::TemperatureSetting(raw)==expected);
 }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(ROOT/'main/boards/zectrix/zectrix-s3-epaper-4.2'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
