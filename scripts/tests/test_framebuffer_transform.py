"""Exercise real framebuffer copies, including a non-square rotated display."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class FramebufferTests(unittest.TestCase):
    def test_all_orientations_and_canaries(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-framebuffer-') as directory:
            path = Path(directory)
            (path/'test.cc').write_text(r'''#include "framebuffer_transform.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <vector>
int main() {
    // Physical glass: 2 columns x 3 rows. Source is numbered in logical order.
    const std::array<std::array<uint16_t, 6>, 8> expected = {{
        {{1,2,3,4,5,6}}, {{2,1,4,3,6,5}}, {{5,6,3,4,1,2}}, {{6,5,4,3,2,1}},
        {{1,4,2,5,3,6}}, {{4,1,5,2,6,3}}, {{3,6,2,5,1,4}}, {{6,3,5,2,4,1}}
    }};
    const uint16_t source[] = {1,2,3,4,5,6};
    for (unsigned mask = 0; mask < 8; ++mask) {
        FramebufferTransform transform{bool(mask & 4), bool(mask & 1), bool(mask & 2)};
        uint16_t destination[8] = {0xabcd, 0,0,0,0,0,0, 0xdcba};
        transform.Copy(destination + 1, source, 2, 3);
        assert(destination[0] == 0xabcd && destination[7] == 0xdcba);
        assert(std::equal(expected[mask].begin(), expected[mask].end(), destination + 1));
        // Assemble non-overlapping physical stripes; their mapping must match
        // independently specified physical matrices in all eight orientations.
        uint16_t stripes[8] = {0xabcd,0,0,0,0,0,0,0xdcba};
        transform.CopyRows(stripes+1, source, 2, 3, 0, 2);
        transform.CopyRows(stripes+5, source, 2, 3, 2, 1);
        assert(stripes[0] == 0xabcd && stripes[7] == 0xdcba);
        assert(std::equal(expected[mask].begin(), expected[mask].end(), stripes+1));
        assert(transform.Width(2,3) == ((mask & 4) ? 3 : 2));
        assert(transform.Height(2,3) == ((mask & 4) ? 2 : 3));
    }
    // Full production size: preserve every pixel once, including both edges.
    std::vector<uint16_t> logical(960*376), physical(376*960 + 2, 0xf00d);
    for (size_t i = 0; i < logical.size(); ++i) logical[i] = uint16_t(i);
    FramebufferTransform{true,true,false}.Copy(physical.data()+1, logical.data(), 376, 960);
    assert(physical.front() == 0xf00d && physical.back() == 0xf00d);
    for (int y = 0; y < 960; ++y)
        for (int x = 0; x < 376; ++x)
            assert(physical[1 + y*376+x] == logical[(375-x)*960+y]);
    std::vector<uint16_t> streamed(376*960 + 2, 0xf00d);
    for (int y = 0; y < 960; y += 8)
        FramebufferTransform{true,true,false}.CopyRows(streamed.data()+1+y*376,
            logical.data(),376,960,y,std::min(8,960-y));
    assert(streamed == physical);
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(ROOT/'main/boards/common'), str(path/'test.cc'),
                            '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
