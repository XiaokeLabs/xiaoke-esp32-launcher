"""Execute packed SPI ownership, wire-direction and read-frequency handling."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class PackedSpiTests(unittest.TestCase):
    def test_half_duplex_io_and_release(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-packed-spi-') as directory:
            path = Path(directory)
            shutil.copyfile(ROOT/'main/boards/common/packed_spi_board.hpp', path/'packed_spi_board.hpp')
            for name in ('driver', 'freertos'):
                (path/name).mkdir()
            (path/'board.h').write_text(r'''#pragma once
#include <cstdint>
#define XIAOKE_BOARD_NAME "host-board"
enum class BoardButton{Ok,Back};
class Board{
public:
 virtual ~Board()=default;
 virtual void Initialize()=0;
 virtual const char *name() const=0;
 virtual const char *type() const=0;
 virtual int DisplayWidth() const=0;
 virtual int DisplayHeight() const=0;
 virtual bool MonochromeDisplay() const=0;
 virtual bool AllowsTextAnimation() const{return true;}
 virtual const char *PhysicalNavigationHint() const {return NavigationHint();}
 virtual const char *NavigationHint() const=0;
 virtual bool ButtonRead(BoardButton)=0;
 virtual bool ButtonPressed(BoardButton)=0;
 virtual bool ButtonLongPress(BoardButton,uint32_t)=0;
 virtual void FlushDisplay(const uint16_t *)=0;
};
''')
            (path/'navigation_input.hpp').write_text(r'''#pragma once
#include "board.h"
struct NavigationInput{
 explicit NavigationInput(int){}
 void Initialize(){}
 const char *Hint() const{return "host";}
 bool Read(BoardButton){return false;}
 bool Pressed(BoardButton){return false;}
 bool LongPress(BoardButton,uint32_t){return false;}
};
''')
            (path/'driver/gpio.h').write_text(r'''#pragma once
#include <cstddef>
#include <cstdint>
constexpr int ESP_OK=0,ESP_ERR_INVALID_ARG=1,ESP_ERR_NO_MEM=2,ESP_ERR_INVALID_STATE=3;
#define ESP_ERROR_CHECK(value) do{int e=(value);if(e)throw e;}while(0)
#define GPIO_IS_VALID_OUTPUT_GPIO(value) ((value)>=0 && (value)<48)
constexpr int GPIO_MODE_OUTPUT=1;
using gpio_num_t=int;
struct gpio_config_t{uint64_t pin_bit_mask;int mode;};
inline int dc=0;
inline int gpio_set_level(gpio_num_t pin,int high){if(pin==4)dc=high;return ESP_OK;}
inline int gpio_config(const gpio_config_t *){return ESP_OK;}
''')
            (path/'driver/spi_master.h').write_text(r'''#pragma once
#include "gpio.h"
#include <vector>
#include <cassert>
constexpr int SPI2_HOST=2,SPI_DMA_CH_AUTO=1,SPI_DEVICE_3WIRE=4,SPI_DEVICE_HALFDUPLEX=16,SPI_TRANS_USE_RXDATA=4;
using spi_host_device_t=int;
using spi_device_handle_t=void*;
struct spi_bus_config_t{int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz;};
struct spi_device_interface_config_t{int spics_io_num,clock_speed_hz,queue_size,flags;};
struct spi_transaction_t{size_t length,rxlength;uint32_t override_freq_hz;int flags;const void *tx_buffer;uint8_t rx_data[4];};
struct Transfer{int direction;size_t tx,rx;uint32_t frequency;};
inline std::vector<Transfer> transfers;
inline int buses=0,devices=0,device_flags=0;
inline int spi_bus_initialize(int,const spi_bus_config_t *c,int){assert(c->miso_io_num==-1);++buses;return ESP_OK;}
inline int spi_bus_add_device(int,const spi_device_interface_config_t *c,spi_device_handle_t *d){
 device_flags=c->flags;*d=reinterpret_cast<void*>(1);++devices;return ESP_OK;
}
inline int spi_device_polling_transmit(spi_device_handle_t,spi_transaction_t *t){
 transfers.push_back({dc,t->length,t->rxlength,t->override_freq_hz});
 if(t->rxlength){assert(t->flags&SPI_TRANS_USE_RXDATA);assert(t->length==0);t->rx_data[0]=23;}
 return ESP_OK;
}
inline int spi_bus_remove_device(spi_device_handle_t){--devices;return ESP_OK;}
inline int spi_bus_free(int){assert(devices==0);--buses;return ESP_OK;}
''')
            (path/'esp_heap_caps.h').write_text(r'''#pragma once
#include <cstdlib>
constexpr int MALLOC_CAP_DMA=1,MALLOC_CAP_INTERNAL=2;
inline int allocations=0;
inline void *heap_caps_malloc(size_t n,int){++allocations;return std::malloc(n);}
inline void heap_caps_free(void *p){if(p)--allocations;std::free(p);}
''')
            (path/'freertos/FreeRTOS.h').write_text('#pragma once\n')
            (path/'freertos/task.h').write_text('#pragma once\n')
            (path/'test.cc').write_text(r'''#include "packed_spi_board.hpp"
#include <cassert>
class Test:public PackedSpiBoard{
public:
 explicit Test(bool bidi):PackedSpiBoard({"test",8,4,1,2,3,4,5,40000000,0,bidi}){}
 using PackedSpiBoard::ReadDataByte;
 using PackedSpiBoard::Command;
protected:
 void InitializePanel() override {Command(0x12);}
 void PackFrame(uint8_t *out,const uint16_t *) override {for(unsigned i=0;i<4;++i)out[i]=i;}
 void WriteFrame(const uint8_t *pixels,size_t n) override {Command(0x24);Data(pixels,n);}
};
int main(){
 for(bool bidi:{false,true}){
  transfers.clear();
  {
   Test board(bidi);board.Initialize();
   assert(buses==1 && devices==1 && allocations==1);
   assert(device_flags==(bidi ? SPI_DEVICE_3WIRE|SPI_DEVICE_HALFDUPLEX : 0));
   assert(transfers[0].direction==0 && transfers[0].tx==8);
   if(bidi){
    assert(board.ReadDataByte()==23);
    assert(transfers.back().direction==1 && transfers.back().rx==8 && transfers.back().frequency==8000000);
   }else{
    bool rejected=false;try{board.ReadDataByte();}catch(int e){rejected=e==ESP_ERR_INVALID_STATE;}
    assert(rejected);
   }
   uint16_t source[32]{};board.FlushDisplay(source);
   assert(transfers.back().direction==1 && transfers.back().tx==32);
   assert(transfers.back().frequency==(bidi ? 40000000U : 0));
   // Reject oversized commands before hardware transfer.
   const auto count=transfers.size();bool rejected=false;
   try{board.Command(0x10,source,5);}catch(int e){rejected=e==ESP_ERR_INVALID_ARG;}
   assert(rejected && transfers.size()==count);
  }
  assert(buses==0 && devices==0 && allocations==0);
 }
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-DXIAOKE_LCD_SPI_HOST=SPI2_HOST',
                            '-I'+str(path), str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
