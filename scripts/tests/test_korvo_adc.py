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
            (path/'test.cc').write_text(r'''#include "startup_boot.hpp"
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

    const auto feed = [](KorvoStartupBoot &boot, int mv, int from, int until) {
        for (int t = from; t < until; t += 10000) boot.Sample(true, mv, t);
    };
    KorvoStartupBoot click;
    feed(click, 1115, 0, 120000); // SET uses only its own ADC ladder window.
    feed(click, 3300, 120000, 500000);
    assert(!click.Take());
    feed(click, 20, 500000, 560000);
    feed(click, 3300, 560000, 940000);
    assert(!click.Take());
    click.Sample(true, 3300, 940000);
    assert(click.Take() && !click.Take());

    KorvoStartupBoot failed;
    feed(failed, 20, 100000, 160000);
    failed.Sample(false, 0, 160000);
    feed(failed, 20, 170000, 300000);
    feed(failed, 3300, 300000, 1000000);
    assert(!failed.Take());
    feed(failed, 20, 1000000, 1060000);
    feed(failed, 3300, 1060000, 1470000);
    assert(failed.Take());

    KorvoStartupBoot double_press, hold;
    feed(double_press, 20, 100000, 160000);
    feed(double_press, 3300, 160000, 260000);
    feed(double_press, 20, 260000, 320000);
    feed(double_press, 3300, 320000, 1000000);
    assert(!double_press.Take());
    feed(hold, 20, 100000, 900000);
    feed(hold, 3300, 900000, 1400000);
    assert(!hold.Take());
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), '-I'+str(ROOT/'main/boards/espressif/esp32-s3-korvo-2-v3.0'),
                            '-I'+str(ROOT/'main/boards/common'), '-I'+str(ROOT/'main/ui'),
                            str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
