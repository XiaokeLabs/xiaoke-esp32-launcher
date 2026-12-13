"""Verify physical resistor-ladder windows, including gaps and noisy readings."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class KorvoAdcTests(unittest.TestCase):
    def test_calibrated_millivolt_boundaries(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-korvo-adc-') as directory:
            path = Path(directory)
            (path/'board.h').write_text('#pragma once\nenum class BoardButton { Up, Down, Ok, Back };\n')
            (path/'test.cc').write_text(r'''#include "adc_keys.hpp"
#include "sampled_navigation.hpp"
#include "primary_click.hpp"
#include <vector>
#include <cassert>
int main() {
    // The oracle lists physical native key windows, not rounded nearest keys.
    for (int mv = -100; mv <= 3400; ++mv) {
        int expected = 0;
        if (mv >= 280 && mv <= 480) expected = 1;
        if (mv >= 720 && mv <= 920) expected = 2;
        if (mv >= 1015 && mv <= 1215) expected = 8;
        if (mv >= 1550 && mv <= 1750) expected = 4;
        if (mv >= 2310 && mv <= 2510) expected = 4;
        assert(Korvo3AdcKeys(mv) == expected);
        assert(Korvo3AdcBoot(mv) == (mv >= 0 && mv <= 100));
    }
    // MUTE is deliberately left to App business, never a Base navigation key.
    assert(Korvo3AdcKeys(1980) == 0);
    assert(Korvo3AdcKeys(3300) == 0);

    using Action = base_ui::PrimaryAction;
    SampledNavigation keys;
    base_ui::PrimaryClick click;
    std::vector<Action> actions;
    std::vector<uint8_t> sources;
    const auto feed = [&](int mv, int from, int until) {
        for (int t = from; t < until; t += 10000) {
            if (mv < 0) keys.Reset();
            else {
                const bool boot = Korvo3AdcBoot(mv);
                keys.Update(boot ? 4 : Korvo3AdcKeys(mv), t, boot ? 1 : 2);
            }
            click.Replay(keys.TakePrimary(), t, true, [&](bool, Action a, uint8_t source) {
                if (a != Action::None) { actions.push_back(a); sources.push_back(source); }
            });
        }
    };
    feed(1115, 0, 120000);
    assert(keys.Read(BoardButton::Back) && !keys.Read(BoardButton::Ok));
    feed(3300, 120000, 500000);
    feed(20, 500000, 580000); feed(3300, 580000, 1000000);
    feed(1650, 1000000, 1080000); feed(3300, 1080000, 1500000);
    feed(20, 1500000, 2300000);
    assert(keys.Read(BoardButton::Ok) && !keys.Read(BoardButton::Back));
    feed(3300, 2300000, 2700000);
    assert((actions == std::vector<Action>{Action::Execute, Action::Execute, Action::Hold}));
    assert((sources == std::vector<uint8_t>{1, 2, 1}));
    actions.clear();
    feed(20, 2700000, 2780000); feed(-1, 2780000, 2820000);
    feed(20, 2820000, 3700000); feed(3300, 3700000, 4100000);
    assert(actions.empty());
    feed(20, 4100000, 4180000); feed(1650, 4180000, 4900000);
    feed(3300, 4900000, 5350000);
    assert(actions.empty());
    feed(20, 5350000, 5430000); feed(3300, 5430000, 5530000);
    feed(20, 5530000, 5610000); feed(3300, 5610000, 6010000);
    assert((actions == std::vector<Action>{Action::Back}));
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), '-I'+str(ROOT/'main/boards/espressif/esp32-s3-korvo-2-v3.0'),
                            '-I'+str(ROOT/'main/boards/common'), '-I'+str(ROOT/'main/ui'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
