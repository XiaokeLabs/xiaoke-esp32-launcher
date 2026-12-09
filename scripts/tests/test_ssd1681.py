"""Exercise the production SSD1681 driver across its SPI/GPIO boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class Ssd1681Tests(unittest.TestCase):
    def test_pixels_refresh_cache_periodic_full_and_timeout(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-ssd1681-') as directory:
            path = Path(directory)
            for name in ('ssd1681_board.hpp', 'epaper154_waveform.hpp'):
                shutil.copyfile(ROOT/'main/boards/waveshare/common'/name, path/name)
            (path/'esp_timer.h').write_text('''#pragma once
#include <cstdint>
inline int64_t now_us=0;
inline int64_t esp_timer_get_time(){return now_us;}
''')
            (path/'packed_spi_board.hpp').write_text(r'''#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include "esp_timer.h"
constexpr int ESP_OK=0,ESP_ERR_INVALID_SIZE=1,ESP_ERR_TIMEOUT=2,GPIO_MODE_INPUT=0;
#define ESP_ERROR_CHECK(value) do{int e=(value);if(e)throw e;}while(0)
#define pdMS_TO_TICKS(value) (value)
using gpio_num_t=int;
struct gpio_config_t{int mode;uint64_t pin_bit_mask;};
inline int gpio_config(const gpio_config_t *){return ESP_OK;}
inline bool busy=false;
inline int gpio_get_level(gpio_num_t){return busy;}
inline void vTaskDelay(int ms){now_us+=ms*1000;}
struct PackedSpiConfig{};
struct Event{uint8_t command;std::vector<uint8_t> data;};
class PackedSpiBoard{
public:
 virtual bool AllowsTextAnimation() const{return true;}
 explicit PackedSpiBoard(const PackedSpiConfig &){}
 virtual ~PackedSpiBoard()=default;
 std::vector<Event> events;
protected:
 virtual void InitializePanel()=0;
 virtual void PackFrame(uint8_t *,const uint16_t *)=0;
 virtual void WriteFrame(const uint8_t *,size_t)=0;
 void Reset(bool){}
 void Command(uint8_t command,const void *data=nullptr,size_t size=0){
  events.push_back({command,{}});if(size)Data(data,size);
 }
 void Data(const void *data,size_t size){
  const auto *p=static_cast<const uint8_t *>(data);
  events.back().data.insert(events.back().data.end(),p,p+size);
 }
};
''')
            (path/'test.cc').write_text(r'''#include "ssd1681_board.hpp"
#include <cassert>
class TestBoard:public Ssd1681Board{
public:
 TestBoard():Ssd1681Board({},8){}
 using Ssd1681Board::InitializePanel;
 using Ssd1681Board::PackFrame;
 using Ssd1681Board::WriteFrame;
};
int count(const TestBoard &b,int cmd,int value=-1){
 int n=0;for(const auto &e:b.events)if(e.command==cmd &&
   (value<0 || (e.data.size()==1 && e.data[0]==value)))++n;
 return n;
}
int main(){
 TestBoard board;board.InitializePanel();
 assert(count(board,0x12)==1 && count(board,0x32)==1);
 bool x=false,y=false;
 for(const auto &e:board.events){
  if(e.command==0x44)x=e.data==std::vector<uint8_t>({0,24});
  if(e.command==0x45)y=e.data==std::vector<uint8_t>({199,0,0,0});
 }
 assert(x && y);
 std::vector<uint16_t> source(40002,0xbeef);
 std::vector<uint8_t> packed(5002,0xca);
 for(int pattern=0;pattern<4;++pattern){
  for(unsigned i=0;i<40000;++i)source[1+i]=
    (pattern==0 || (pattern==2 && i%3==0) || (pattern==3 && i==39999))?0xffff:0;
  board.PackFrame(packed.data()+1,source.data()+1);
  assert(source.front()==0xbeef && source.back()==0xbeef);
  assert(packed.front()==0xca && packed.back()==0xca);
  for(unsigned y=0;y<200;++y)for(unsigned x=0;x<200;++x)
   assert(bool(packed[1+y*25+x/8]&(0x80>>(x%8)))==(source[1+y*200+x]==0xffff));
 }
 board.events.clear();board.WriteFrame(packed.data()+1,5000);
 assert(count(board,0x24)==1 && count(board,0x26)==1);
 assert(count(board,0x22,0xc7)==1 && count(board,0x22,0xc0)==1);
 const auto unchanged=board.events.size();
 board.WriteFrame(packed.data()+1,5000);assert(board.events.size()==unchanged);
 board.events.clear();
 for(unsigned i=0;i<12;++i){packed[1]^=1;board.WriteFrame(packed.data()+1,5000);}
 assert(count(board,0x22,0xcf)==12 && count(board,0x26)==0);
 board.events.clear();packed[1]^=1;board.WriteFrame(packed.data()+1,5000);
 assert(count(board,0x12)==1 && count(board,0x26)==1 && count(board,0x22,0xc7)==1);
 // Every frame payload starts at the native RAM cursor; no stale end-of-frame cursor.
 for(size_t i=0;i<board.events.size();++i)if(board.events[i].command==0x24 || board.events[i].command==0x26){
  assert(i>=2 && board.events[i-2].command==0x4e && board.events[i-1].command==0x4f);
  assert(board.events[i-1].data==std::vector<uint8_t>({199,0}));
  assert(board.events[i].data.size()==5000);
 }
 bool rejected=false;try{board.WriteFrame(packed.data()+1,4999);}catch(int e){rejected=e==ESP_ERR_INVALID_SIZE;}
 assert(rejected);
 // Stuck-high BUSY terminates within the configured ten-second deadline.
 TestBoard stuck;busy=true;const auto start=now_us;rejected=false;
 try{stuck.InitializePanel();}catch(int e){rejected=e==ESP_ERR_TIMEOUT;}
 assert(rejected && now_us-start>=10000000 && now_us-start<=10200000);
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
