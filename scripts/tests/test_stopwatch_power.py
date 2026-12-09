"""Verify actual board startup writes against both M5 register maps."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class StopwatchPowerTests(unittest.TestCase):
    def test_masked_outputs_pwm_and_reset_sequence(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-m5-power-') as directory:
            path = Path(directory)
            (path/'freertos').mkdir()
            (path/'freertos/FreeRTOS.h').write_text('#pragma once\n#define pdMS_TO_TICKS(ms) (ms)\n')
            (path/'freertos/task.h').write_text('#pragma once\n#include <vector>\ninline std::vector<int> delays;\ninline void vTaskDelay(int ms) { delays.push_back(ms); }\n')
            (path/'i2c_registers.hpp').write_text(r'''#pragma once
#include <array>
#include <cstdint>
#include <vector>
struct I2cRegisters {
    struct Write { uint8_t reg, mask, value; };
    std::array<uint8_t, 256> registers;
    std::vector<Write> writes;
    explicit I2cRegisters(uint8_t initial) { registers.fill(initial); }
    void Update(uint8_t reg, uint8_t mask, uint8_t value) {
        registers[reg] = (registers[reg] & ~mask) | (value & mask);
        writes.push_back({reg, mask, registers[reg]});
    }
};
''')
            (path/'test.cc').write_text(r'''#include "power.hpp"
#include <cassert>
#include <map>
int main() {
    for (uint8_t initial : {uint8_t(0), uint8_t(0xff), uint8_t(0xa5)}) {
        I2cRegisters pmic(initial), io(initial);
        delays.clear(); ConfigureStopwatchPower(pmic,io);
        assert((delays == std::vector<int>{100,10,120}));
        // PMIC: preserve all other power bits; GPIO3 low output, GPIO2 input.
        assert(pmic.registers[6] == (initial | 9));
        assert(pmic.registers[0x10] == ((initial & ~12) | 8));
        assert(pmic.registers[0x11] == (initial & ~8));
        assert(pmic.registers[0x13] == (initial & ~8));
        assert(pmic.registers[0x14] == (initial & ~0xf0));
        assert(pmic.registers[0x16] == (initial & ~0xf0));
        // IOE1: LCD IO8/IO5 high, codec IO3/PA IO10/motor IO9 low.
        constexpr unsigned mask = 0x394, high = 0x90;
        const unsigned output = io.registers[5] | (unsigned(io.registers[6])<<8);
        assert((output & mask) == high);
        assert((output & ~mask & 0xffff) == ((initial*0x101U) & ~mask & 0xffff));
        assert((io.registers[3] & 0x94) == 0x94 && (io.registers[4] & 3) == 3);
        // PWM2, PWM1, PWM4 disabled on IO8, IO9, IO10; other PWM untouched.
        for (unsigned reg : {0x1cU,0x1eU,0x22U}) assert(io.registers[reg] == (initial & 0x7f));
        assert(io.registers[0x20] == initial);
        // Output latch must be set before enabling direction; reset low then high.
        size_t first_output=999, first_mode=999;
        std::vector<unsigned> resets;
        for (size_t i=0; i<io.writes.size(); ++i) {
            const auto &w = io.writes[i];
            if(w.reg==5) { if(first_output==999)first_output=i; resets.push_back(bool(w.value&0x10)); }
            if(w.reg==3 && first_mode==999)first_mode=i;
        }
        assert(first_output < first_mode);
        assert((resets == std::vector<unsigned>{1,0,1}));
        for (unsigned reg : {9U,11U,19U}) {
            assert((io.registers[reg] & 0x94) == 0);
            assert((io.registers[reg+1] & 3) == 0);
        }
    }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), '-I'+str(ROOT/'main/boards/m5stack/stopwatch'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
