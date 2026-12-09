"""Check real expander bit-banging against a simulated register-level device."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class ThreeWireTests(unittest.TestCase):
    def test_mode_zero_nine_bit_framing_and_unrelated_outputs(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-three-wire-') as directory:
            path = Path(directory)
            (path/'driver').mkdir()
            (path/'esp_err.h').write_text('#pragma once\n#include <cassert>\nusing esp_err_t = int;\n#define ESP_OK 0\n#define ESP_ERR_INVALID_ARG 1\n#define ESP_ERROR_CHECK(x) assert((x) == ESP_OK)\n')
            (path/'driver/i2c_master.h').write_text(r'''#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
using i2c_master_bus_handle_t = void*;
using i2c_master_dev_handle_t = void*;
constexpr int I2C_ADDR_BIT_LEN_7 = 7;
struct i2c_device_config_t { int dev_addr_length = 0, device_address = 0, scl_speed_hz = 0; };
inline uint8_t registers_[4] = {0, 0xa0, 0, 0xff};
inline std::vector<uint8_t> output;
inline int devices = 0;
inline int i2c_master_bus_add_device(void*, const i2c_device_config_t *config, void **device) {
    assert(config->device_address == 0x20 && config->scl_speed_hz == 100000);
    *device = registers_; ++devices; return 0;
}
inline int i2c_master_bus_rm_device(void*) { --devices; return 0; }
inline int i2c_master_transmit(void*, const uint8_t *data, size_t count, int timeout) {
    assert(count == 2 && data[0] < 4 && timeout == 100);
    registers_[data[0]] = data[1];
    if (data[0] == 1) output.push_back(data[1]);
    return 0;
}
inline int i2c_master_transmit_receive(void*, const uint8_t *address, size_t tx,
                                      uint8_t *value, size_t rx, int timeout) {
    assert(tx == 1 && rx == 1 && *address < 4 && timeout == 100);
    *value = registers_[*address]; return 0;
}
''')
            (path/'test.cc').write_text(r'''#include "tca9554_three_wire.hpp"
#include <cassert>
int main() {
    {
        Tca9554ThreeWire io(reinterpret_cast<void*>(1), 0x20, 2, 4, 8);
        assert(registers_[3] == 0xf1); // only command pins become outputs
        io.Send(false, 0xb1);
        io.Send(true, 0x60);
        assert(devices == 1);
    }
    assert(devices == 0 && registers_[3] == 0xfd); // retain CS, release CLK/DATA
    unsigned bits = 0, word = 0;
    std::vector<unsigned> words;
    uint8_t previous = 0xa2;
    for (uint8_t value : output) {
        assert((value & 0xf1) == 0xa0); // preserve every unrelated output bit
        if (!(previous & 4) && (value & 4) && !(value & 2)) {
            word = (word << 1) | bool(value & 8); ++bits;
        }
        if (!(previous & 2) && (value & 2)) {
            assert(bits == 9); words.push_back(word); bits = word = 0;
        }
        previous = value;
    }
    assert((words == std::vector<unsigned>{0x0b1, 0x160}));
    assert(registers_[1] == 0xa2);
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-include', 'cassert', '-I'+str(path),
                            '-I'+str(ROOT/'main/boards/common'), str(path/'test.cc'),
                            '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)

    def test_gpio_framing_timing_and_release_before_rgb(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-gpio-wire-') as directory:
            path = Path(directory)
            (path/'driver').mkdir()
            (path/'esp_err.h').write_text('#pragma once\n#include <cassert>\nusing esp_err_t = int;\n#define ESP_OK 0\n#define ESP_ERR_INVALID_ARG 1\n#define ESP_ERROR_CHECK(x) assert((x) == ESP_OK)\n')
            (path/'esp_rom_sys.h').write_text('#pragma once\ninline unsigned delays = 0;\ninline void esp_rom_delay_us(unsigned us) { assert(us >= 1); ++delays; }\n')
            (path/'driver/gpio.h').write_text(r'''#pragma once
#include <cstdint>
#include <vector>
using gpio_num_t = int;
constexpr int GPIO_MODE_INPUT = 1, GPIO_MODE_OUTPUT = 2;
#define GPIO_IS_VALID_OUTPUT_GPIO(pin) ((pin) >= 0 && (pin) < 49)
struct gpio_config_t { uint64_t pin_bit_mask = 0; int mode = 0; };
inline int levels[49]{}, modes[49]{};
struct Edge { int pin, value; };
inline std::vector<Edge> edges;
inline int gpio_config(const gpio_config_t *config) {
    for (unsigned i=0; i<49; ++i) if (config->pin_bit_mask & (1ULL<<i)) modes[i]=config->mode;
    return 0;
}
inline int gpio_set_level(gpio_num_t pin, int value) {
    assert(pin >= 0 && pin < 49); levels[pin] = value; edges.push_back({pin, value}); return 0;
}
''')
            (path/'test.cc').write_text(r'''#include "gpio_three_wire.hpp"
#include <cassert>
int main() {
    modes[3] = GPIO_MODE_OUTPUT; levels[3] = 1; // unrelated power hold
    {
        GpioThreeWire io(48, 17, 16);
        assert(levels[48] == 1 && levels[17] == 0);
        assert(modes[48] == 2 && modes[17] == 2 && modes[16] == 2);
        io.Send(false, 0x01); io.Send(true, 0xa5); io.Send(false, 0x29);
    }
    assert(levels[48] == 1 && modes[48] == 2);
    assert(modes[17] == 1 && modes[16] == 1); // safe RGB takeover
    assert(modes[3] == 2 && levels[3] == 1);
    std::vector<unsigned> words;
    unsigned word = 0, bits = 0; int cs = 1, clk = 0, data = 0;
    for (const auto &edge : edges) {
        if (edge.pin == 16) data = edge.value;
        if (edge.pin == 17) {
            if (!cs && !clk && edge.value) { word = (word << 1) | data; ++bits; }
            clk = edge.value;
        }
        if (edge.pin == 48) {
            if (!cs && edge.value) {
                assert(bits == 9); words.push_back(word); word = bits = 0;
            }
            cs = edge.value;
        }
    }
    assert((words == std::vector<unsigned>{0x001, 0x1a5, 0x029}));
    assert(delays == 3*19);
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-include', 'cassert', '-I'+str(path),
                            '-I'+str(ROOT/'main/boards/common'), str(path/'test.cc'),
                            '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
