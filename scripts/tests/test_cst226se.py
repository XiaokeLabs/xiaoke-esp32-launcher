"""Physical CST226SE packets: nibble decoding, bad frames and buffer bounds."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class Cst226seTests(unittest.TestCase):
    def test_contact_packets_and_malformed_input(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-cst226se-') as directory:
            path = Path(directory)
            (path/'test.cc').write_text(r'''#include "cst226se_frame.hpp"
#include <cassert>
#include <vector>
int main() {
    uint16_t x=0xdead,y=0xbeef;
    assert(Cst226seContact(nullptr,28,221,479,x,y)==-1);
    for (size_t n=0;n<7;++n) {
        std::vector<uint8_t> short_packet(n,0xff);
        assert(Cst226seContact(short_packet.data(),n,221,479,x,y)==-1);
    }
    // Every physical pixel, including every low nibble, must round-trip exactly.
    for (unsigned px=0;px<222;++px) for(unsigned py=0;py<480;++py) {
        uint8_t packet[]={6,uint8_t(px>>4),uint8_t(py>>4),
            uint8_t(((px&15)<<4)|(py&15)),90,1,0xab};
        assert(Cst226seContact(packet,7,221,479,x,y)==1);
        assert(x==px && y==py);
    }
    uint8_t packet[]={6,0,0,0,90,1,0xab};
    auto rejected=[&](int expected) {
        x=0xdead;y=0xbeef;
        assert(Cst226seContact(packet,7,221,479,x,y)==expected);
        assert(x==0xdead && y==0xbeef);
    };
    for (unsigned count : {0,2,5,6,127}) {packet[5]=count;rejected(-1);}
    packet[5]=0x80; rejected(0); // released or home button
    packet[0]=0x83;packet[1]=0x17;rejected(0);
    packet[0]=0xab;rejected(0);
    packet[0]=0;rejected(0);
    packet[0]=6;packet[5]=1;packet[6]=0;rejected(-1);
    packet[6]=0xab;packet[1]=0xff;rejected(-1);
    packet[1]=0;packet[2]=0xff;rejected(-1);
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(ROOT/'components/esp_lcd_touch_cst226se/include'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
