"""Execute the real sequential refresh class against a capturing panel boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class SequentialSpiTests(unittest.TestCase):
    def test_complete_physical_frame_no_partial_and_released_buffer(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-sequential-spi-') as directory:
            path = Path(directory)
            # Copy unmodified production headers; replace only the hardware boundary.
            for name in ('sequential_spi_board.hpp', 'framebuffer_transform.hpp'):
                shutil.copyfile(ROOT/'main/boards/common'/name, path/name)
            (path/'esp_heap_caps.h').write_text(r'''#pragma once
#include <cstdlib>
inline int allocations=0;
constexpr int MALLOC_CAP_8BIT=1;
inline void *heap_caps_malloc(size_t n,int) {++allocations;return std::malloc(n);}
inline void heap_caps_free(void *p) {if(p)--allocations;std::free(p);}
''')
            (path/'touch_spi_board.hpp').write_text(r'''#pragma once
#include <cstdint>
#include <vector>
#include <stdexcept>
constexpr int ESP_OK=0,ESP_ERR_NO_MEM=1,ESP_ERR_INVALID_STATE=2,ESP_ERR_NOT_SUPPORTED=3;
#define ESP_ERROR_CHECK(result) do {if(result)throw std::logic_error("ESP error");} while(0)
struct SpiBoardConfig {int width,height;};
struct TouchConfig {};
struct PanelBoard {
    using PanelFactory=int;
    explicit PanelBoard(int width):width(width){}
    virtual ~PanelBoard()=default;
    virtual void Initialize(){}
    virtual int DisplayWidth() const{return width;}
    virtual int DisplayHeight() const{return 0;}
    virtual bool SupportsPartialFlush() const{return true;}
    virtual void FlushDisplay(const uint16_t *){}
    virtual void FlushDisplayRows(const uint16_t *pixels,int y,int rows) {
        if(y!=int(captured.size()/width))throw std::logic_error("nonsequential frame");
        captured.insert(captured.end(),pixels,pixels+width*rows);
        stripe_sizes.push_back(rows);
    }
    int width;
    std::vector<uint16_t> captured;
    std::vector<int> stripe_sizes;
};
struct TouchSpiBoard:PanelBoard {
    using TouchFactory=int;
    TouchSpiBoard(const SpiBoardConfig &s,int,const TouchConfig &,int):PanelBoard(s.width){}
};
''')
            (path/'test.cc').write_text(r'''#include "sequential_spi_board.hpp"
#include <cassert>
int main() {
    // One normal-sized AXS15231B and a tail stripe that is smaller than eight.
    for (int height : {480,13}) {
        const int physical_width=320;
        {
            SequentialSpiBoard panel({physical_width,height},0,{},0,{true,true,false});
            panel.Initialize();
            assert(allocations==1);
            assert(panel.DisplayWidth()==height && panel.DisplayHeight()==320);
            assert(!panel.SupportsPartialFlush());
            std::vector<uint16_t> source(physical_width*height+2,0xabcd);
            for(int y=0;y<320;++y)for(int x=0;x<height;++x)
                source[1+y*height+x]=uint16_t(y*height+x);
            panel.FlushDisplay(source.data()+1);
            assert(panel.captured.size()==size_t(physical_width*height));
            for(int y=0;y<height;++y)for(int x=0;x<320;++x)
                assert(panel.captured[y*320+x]==source[1+(319-x)*height+y]);
            assert(source.front()==0xabcd && source.back()==0xabcd);
            assert(panel.stripe_sizes.back()==(height%8 ? height%8 : 8));
            // External row updates must fail without writing into the live cursor.
            const auto count=panel.captured.size();bool rejected=false;
            try {panel.FlushDisplayRows(source.data(),8,1);}catch(const std::logic_error &){rejected=true;}
            assert(rejected && panel.captured.size()==count);
            panel.captured.clear();panel.stripe_sizes.clear();
            panel.FlushDisplay(source.data()+1); // Next frame restarts at y=0.
        }
        assert(allocations==0);
        {
            // Existing unrotated 3.49-inch boards need no extra row buffer.
            SequentialSpiBoard panel({320,height},0,{},0,{});
            panel.Initialize();assert(allocations==0);
            std::vector<uint16_t> source(320*height);
            for(size_t i=0;i<source.size();++i)source[i]=uint16_t(i);
            panel.FlushDisplay(source.data());
            assert(panel.captured==source);
        }
        assert(allocations==0);
    }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
