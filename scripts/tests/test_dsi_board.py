"""Run the production DSI class with a capturing scan-engine boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class DsiBoardTests(unittest.TestCase):
    def test_frame_ownership_scan_wait_and_lifecycle(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ host compiler unavailable')
        with tempfile.TemporaryDirectory(prefix='xiaoke-dsi-') as directory:
            path = Path(directory)
            for name in ('dsi_board.hpp', 'dsi_board.cpp', 'framebuffer_transform.hpp'):
                shutil.copyfile(ROOT/'main/boards/common'/name, path/name)
            (path/'freertos').mkdir()
            (path/'esp_attr.h').write_text('#pragma once\n#define IRAM_ATTR\n')
            (path/'board.h').write_text(r'''#pragma once
#include <cstdint>
#define XIAOKE_BOARD_NAME "test"
enum class BoardButton{Ok,Back};
struct BoardPointer{};
class Board{
public:
 virtual ~Board()=default;
 virtual void Initialize()=0;
 virtual const char *name() const=0;
 virtual const char *type() const=0;
 virtual int DisplayWidth() const=0;
 virtual int DisplayHeight() const=0;
 virtual bool HasPointer() const=0;
 virtual bool ReadPointer(BoardPointer &)=0;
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
 const char *Hint() const{return "test";}
 bool Read(BoardButton){return false;}
 bool Pressed(BoardButton){return false;}
 bool LongPress(BoardButton,uint32_t){return false;}
};
''')
            (path/'i2c_bus.hpp').write_text(r'''#pragma once
using i2c_port_num_t=int;
using i2c_master_bus_handle_t=void*;
constexpr int I2C_NUM_0=0;
struct BoardI2cBus{
 BoardI2cBus(int,int,int){}
 void *Get(){return reinterpret_cast<void*>(1);}
};
''')
            (path/'touch_input.hpp').write_text(r'''#pragma once
#include "board.h"
struct TouchConfig{int sda=0,scl=0;};
struct esp_lcd_touch_config_t{};
struct TouchInput{
 using Factory=int;
 bool Available() const{return false;}
 bool Read(BoardPointer &,int,int){return false;}
 void Initialize(void *,const TouchConfig &,Factory,void(*)(void*,esp_lcd_touch_config_t &,uint8_t),void*){}
};
''')
            (path/'esp_lcd_mipi_dsi.h').write_text(r'''#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
constexpr int ESP_OK=0,ESP_ERR_INVALID_ARG=1,ESP_ERR_NO_MEM=2,ESP_ERR_NOT_FOUND=3,ESP_ERR_INVALID_STATE=4,ESP_ERR_TIMEOUT=5;
#define ESP_ERROR_CHECK(value) do{int e=(value);if(e)throw e;}while(0)
using esp_err_t=int;
using gpio_num_t=int;
#define GPIO_IS_VALID_OUTPUT_GPIO(value) ((value)>=0 && (value)<55)
constexpr int GPIO_MODE_OUTPUT=1,LCD_COLOR_FMT_RGB565=16;
struct gpio_config_t{int mode;uint64_t pin_bit_mask;};
inline int gpio_set_level(int,bool){return ESP_OK;}
inline int gpio_config(const gpio_config_t *){return ESP_OK;}
using esp_lcd_panel_handle_t=void*;
using esp_lcd_panel_io_handle_t=void*;
using esp_lcd_dsi_bus_handle_t=void*;
struct esp_lcd_video_timing_t{int h_size=0,v_size=0;};
struct esp_lcd_dpi_panel_config_t{esp_lcd_video_timing_t video_timing;int num_fbs=0,in_color_format=0;};
struct esp_lcd_dsi_bus_config_t{int bus_id,num_data_lanes;float lane_bit_rate_mbps;};
struct esp_lcd_dbi_io_config_t{int virtual_channel,lcd_cmd_bits,lcd_param_bits;};
struct esp_lcd_dpi_panel_event_data_t{};
using FrameCallback=bool(*)(void *,esp_lcd_dpi_panel_event_data_t *,void *);
struct esp_lcd_dpi_panel_event_callbacks_t{FrameCallback on_refresh_done;};
inline uint16_t frame_a[14],frame_b[14];
inline unsigned active=0,pending=0,waits=0,phase=0;
inline FrameCallback callback=nullptr;
inline void *callback_context=nullptr;
inline bool panel_live=false,io_live=false,dsi_live=false,power_live=false;
inline int esp_lcd_new_dsi_bus(const esp_lcd_dsi_bus_config_t *,void **p){assert(power_live);dsi_live=true;*p=reinterpret_cast<void*>(1);return ESP_OK;}
inline int esp_lcd_new_panel_io_dbi(void *,const esp_lcd_dbi_io_config_t *,void **p){io_live=true;*p=reinterpret_cast<void*>(1);return ESP_OK;}
inline int esp_lcd_dpi_panel_get_frame_buffer(void *,int n,void **a,void **b){assert(n==2);*a=frame_a+1;*b=frame_b+1;return ESP_OK;}
inline int esp_lcd_dpi_panel_register_event_callbacks(void *,const esp_lcd_dpi_panel_event_callbacks_t *c,void *ctx){callback=c->on_refresh_done;callback_context=ctx;return ESP_OK;}
inline int esp_lcd_panel_draw_bitmap(void *,int,int,int w,int h,const void *pixels){
 assert(w==4 && h==3);pending=pixels==frame_a+1 ? 0 : 1;assert(pending!=active);return ESP_OK;
}
inline int esp_lcd_panel_del(void *){panel_live=false;callback=nullptr;return ESP_OK;}
inline int esp_lcd_panel_io_del(void *){assert(!panel_live);io_live=false;return ESP_OK;}
inline int esp_lcd_del_dsi_bus(void *){assert(!io_live);dsi_live=false;return ESP_OK;}
''')
            (path/'esp_lcd_panel_ops.h').write_text(r'''#pragma once
#include "esp_lcd_mipi_dsi.h"
inline int esp_lcd_panel_reset(void *){return ESP_OK;}
inline int esp_lcd_panel_init(void *){return ESP_OK;}
inline int esp_lcd_panel_mirror(void *,bool,bool){return ESP_OK;}
''')
            (path/'esp_ldo_regulator.h').write_text(r'''#pragma once
#include "esp_lcd_mipi_dsi.h"
using esp_ldo_channel_handle_t=void*;
struct esp_ldo_channel_config_t{int chan_id,voltage_mv;};
inline int esp_ldo_acquire_channel(const esp_ldo_channel_config_t *,void **p){power_live=true;*p=reinterpret_cast<void*>(1);return ESP_OK;}
inline int esp_ldo_release_channel(void *){assert(!dsi_live);power_live=false;return ESP_OK;}
''')
            (path/'freertos/FreeRTOS.h').write_text(r'''#pragma once
using BaseType_t=int;
constexpr int pdFALSE=0,pdTRUE=1;
#define pdMS_TO_TICKS(ms) (ms)
''')
            (path/'freertos/semphr.h').write_text(r'''#pragma once
#include "FreeRTOS.h"
#include "esp_lcd_mipi_dsi.h"
struct StaticSemaphore_t{};
using SemaphoreHandle_t=StaticSemaphore_t*;
inline int semaphores=0;
inline SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *p){++semaphores;return p;}
inline void xSemaphoreGiveFromISR(SemaphoreHandle_t,int *wake){*wake=pdTRUE;}
inline int xSemaphoreTake(SemaphoreHandle_t,int timeout){
 if(timeout==0){phase=0;return pdFALSE;}
 ++waits;++phase;assert(callback);assert(callback(nullptr,nullptr,callback_context));
 if(phase==2)active=pending;
 return pdTRUE;
}
inline void vSemaphoreDelete(SemaphoreHandle_t){assert(!panel_live);--semaphores;}
''')
            (path/'test.cc').write_text(r'''#include "dsi_board.hpp"
#include <algorithm>
#include <cassert>
class Test:public DsiBoard{
public:
 Test():DsiBoard(Config(),{},0){}
 static DsiBoardConfig Config(){DsiBoardConfig c{};c.type="test";c.dpi.video_timing={4,3};
  c.dpi.num_fbs=2;c.dpi.in_color_format=LCD_COLOR_FMT_RGB565;c.lanes=2;c.action=0;return c;}
protected:
 int CreatePanel(void *,void *,const esp_lcd_dpi_panel_config_t &,void **p) override{
  panel_live=true;*p=reinterpret_cast<void*>(1);return ESP_OK;
 }
};
int main(){
 std::fill_n(frame_a,14,0xabcd);std::fill_n(frame_b,14,0xabcd);
 {
  Test board;board.Initialize();assert(semaphores==1);
  uint16_t pixels[12];for(unsigned i=0;i<12;++i)pixels[i]=i;
  board.FlushDisplay(pixels);
  assert(active==1 && waits==2 && std::equal(pixels,pixels+12,frame_b+1));
  assert(std::all_of(frame_a,frame_a+14,[](auto v){return v==0xabcd;}));
  for(unsigned i=0;i<12;++i)pixels[i]=100+i;
  board.FlushDisplay(pixels);
  assert(active==0 && waits==4 && std::equal(pixels,pixels+12,frame_a+1));
  for(unsigned i=0;i<12;++i)assert(frame_b[1+i]==i);
  assert(frame_a[0]==0xabcd && frame_a[13]==0xabcd && frame_b[0]==0xabcd && frame_b[13]==0xabcd);
 }
 assert(!panel_live && !io_live && !dsi_live && !power_live && semaphores==0);
}
''')
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(path), str(path/'test.cc'), str(path/'dsi_board.cpp'),
                            '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
