"""Exercise cold/retained AXP2101 rails using the actual board startup helper."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class C5PowerTests(unittest.TestCase):
    def test_voltages_before_enable_and_unrelated_bits_preserved(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-c5-power-') as directory:
            path = Path(directory)
            (path/'i2c_registers.hpp').write_text(r'''#pragma once
#include <array>
#include <cstdint>
#include <vector>
struct I2cRegisters {
    std::array<uint8_t,256> registers;
    std::vector<unsigned> writes;
    explicit I2cRegisters(uint8_t initial) { registers.fill(initial); }
    void Update(uint8_t reg, uint8_t mask, uint8_t value) {
        registers[reg]=(registers[reg]&~mask)|(value&mask); writes.push_back(reg);
    }
};
''')
            (path/'test.cc').write_text(r'''#include "power.hpp"
#include <algorithm>
#include <cassert>
int main() {
    for (int initial=0;initial<256;++initial) {
        I2cRegisters pmic(initial);
        InitializeC5Lcd35Power(pmic);
        const auto &r=pmic.registers;
        // Decode real AXP2101 voltage encodings back to physical millivolts.
        assert(1500+(r[0x82]&31)*100 == 3300);
        assert(500+(r[0x83]&127)*10 == 1000);
        assert(1600+((r[0x84]&127)-88)*100 == 3300);
        assert(500+(r[0x85]&127)*10 == 1000);
        assert(1400+(r[0x86]&31)*100 == 3300);
        const int ldo_mv[]={3300,3300,3300,1800,1500,2800,1000,3300};
        for (int i=0;i<8;++i) {
            assert(500+(r[0x92+i]&31)*(i==6 ? 50 : 100) == ldo_mv[i]);
            assert((r[0x92+i]&0xe0)==(initial&0xe0));
        }
        assert(r[0x9a]==initial); // Preserve DLDO2 voltage; never overvolt it.
        for (int reg : {0x61,0x62,0x63,0x64}) assert(r[reg]==initial);
        assert((r[0x80]&31)==31 && r[0x90]==255 && (r[0x91]&1)==1);
        assert((r[0x80]&0xe0)==(initial&0xe0));
        assert((r[0x91]&0xfe)==(initial&0xfe));
        assert((r[0x18]&0xfe)==(initial&0xfe) && !(r[0x18]&1));
        assert((r[0x81]&0xfb)==(initial&0xfb) && (r[0x81]&4));
        // Every rail voltage is programmed before any new output is enabled.
        auto first=std::find(pmic.writes.begin(),pmic.writes.end(),0x80);
        for (int reg : {0x82,0x83,0x84,0x85,0x86,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99})
            assert(std::find(pmic.writes.begin(),pmic.writes.end(),reg)<first);
    }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), '-I'+str(ROOT/'main/boards/waveshare/esp32-c5-touch-lcd-3.5'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
