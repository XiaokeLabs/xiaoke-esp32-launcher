"""Check the actual RLCD physical packing against independently decoded cells."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RlcdPixelsTests(unittest.TestCase):
    def test_physical_cells_corners_and_canaries(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-rlcd-') as directory:
            path = Path(directory)
            (path/'test.cc').write_text(r'''#include "pixels.hpp"
#include <vector>
#include <cassert>
#include <algorithm>
int main(){
    std::vector<uint16_t> source(120002,0xabcd);
    std::vector<uint8_t> destination(15002,0xca);
    for(int pattern=0;pattern<5;++pattern){
        for(unsigned y=0;y<300;++y)for(unsigned x=0;x<400;++x){
            bool white=pattern==0 || (pattern==2 && (x+y)%2==0) ||
                (pattern==3 && x==399 && y==299) || (pattern==4 && x==0 && y==0);
            source[1+y*400+x]=white?0xffff:0;
        }
        PackRlcd42(destination.data()+1,source.data()+1);
        assert(destination.front()==0xca && destination.back()==0xca);
        assert(source.front()==0xabcd && source.back()==0xabcd);
        // A physical byte covers two columns and four rows, MSB at lower-left.
        for(unsigned cell=0;cell<15000;++cell)for(unsigned bit=0;bit<8;++bit){
            const unsigned x=(cell/75)*2+((7-bit)%2);
            const unsigned y=299-((cell%75)*4+(7-bit)/2);
            assert(bool(destination[1+cell]&(1U<<bit))==(source[1+y*400+x]==0xffff));
        }
        if(pattern==3) assert(destination[15000]==0); // last logical corner is first byte in last column pair
        if(pattern==4) assert(destination[75]==0x02); // logical top-left is physical cell74 bit1
    }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(ROOT/'main/boards/waveshare/esp32-s3-rlcd-4.2'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)

    def test_maza_landscape_ram_mapping(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-maza-pixels-') as directory:
            path = Path(directory)
            (path/'test.cc').write_text(r'''#include "pixels.hpp"
#include <cassert>
#include <vector>
int main(){
 std::vector<uint16_t> source(296*128+2,0xabcd);
 std::vector<uint8_t> packed(4738,0xca);
 for(unsigned pattern=0;pattern<5;++pattern){
  for(unsigned y=0;y<128;++y)for(unsigned x=0;x<296;++x)
   source[1+y*296+x]=(pattern==0 || (pattern==2 && (x+y)%3==0) ||
    (pattern==3 && x==0 && y==0) || (pattern==4 && x==295 && y==127))?0xffff:0;
  PackMazaEpaper(packed.data()+1,source.data()+1);
  for(unsigned y=0;y<296;++y)for(unsigned x=0;x<128;++x)
   assert(bool(packed[1+y*16+x/8]&(0x80>>(x%8)))==(source[1+x*296+295-y]==0xffff));
  assert(packed.front()==0xca && packed.back()==0xca);
  assert(source.front()==0xabcd && source.back()==0xabcd);
 }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(ROOT/'main/boards/common/epaper_2_9'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
