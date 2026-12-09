"""Run native ST7123 report handling against malformed controller counts."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class St7123Tests(unittest.TestCase):
    def test_native_read_rejects_oversized_report(self):
        compiler = shutil.which('cc')
        if not compiler:
            self.skipTest('C compiler unavailable')
        source=(ROOT/'optional_components/esp_lcd_touch_st7123/esp_lcd_touch_st7123.c').read_text()
        start=source.index('static esp_err_t read_data(esp_lcd_touch_handle_t tp)\n{')
        brace=source.index('{',start);depth=1;end=brace+1
        while depth:
            depth+=(source[end]=='{')-(source[end]=='}');end+=1
        function=source[start:end]
        # Only the hardware boundary is replaced; the complete production reader is executed.
        setup=r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef int esp_err_t;
enum {ESP_OK,ESP_ERR_INVALID_SIZE};
#define CONFIG_ESP_LCD_TOUCH_MAX_POINTS 5
#define MAX_TOUCHES_REG 9
#define REPORT_COORD_0_REG 0x14
#define portENTER_CRITICAL(value) ((void)(value))
#define portEXIT_CRITICAL(value) ((void)(value))
#define ESP_RETURN_ON_ERROR(expr,...) do {int e=(expr);if(e)return e;}while(0)
#define ESP_RETURN_ON_FALSE(expr,error,...) do {if(!(expr))return error;}while(0)
struct Touch {struct {int lock,points;struct {uint16_t x,y,strength;}coords[5];}data;};
typedef struct Touch *esp_lcd_touch_handle_t;
static unsigned count=0,reads=0;static int present=1;
static int i2c_read_bytes(esp_lcd_touch_handle_t tp,unsigned reg,uint8_t *bytes,size_t length){
 (void)tp;
 if(reg==0x10){assert(length==1);*bytes=present ? 8 : 0;return ESP_OK;}
 if(reg==9){assert(length==1);*bytes=count;return ESP_OK;}
 assert(reg==0x14 && count<=10 && length==7*count);++reads;
 memset(bytes,0,length);
 for(unsigned i=0;i<count;i++) {
  bytes[i*7]=0x82;bytes[i*7+1]=0xcf; // x=719
  bytes[i*7+2]=4;bytes[i*7+3]=0xff; // y=1279
  bytes[i*7+4]=99;
 }
 return ESP_OK;
}
'''
        test=r'''
int main(void){
 struct {uint64_t before;struct Touch touch;uint64_t after;} c;
 for(count=0;count<256;count++) {
  memset(&c,0,sizeof c);c.before=c.after=UINT64_C(0xaabbccddeeff0011);reads=0;
  int result=read_data(&c.touch);
  assert(c.before==c.after && c.after==UINT64_C(0xaabbccddeeff0011));
  if(count>10){assert(result==ESP_ERR_INVALID_SIZE && !reads);continue;}
  assert(result==ESP_OK && reads==1);
  assert(c.touch.data.points==(count>5 ? 5 : (int)count));
  for(int i=0;i<c.touch.data.points;i++)assert(c.touch.data.coords[i].x==719 && c.touch.data.coords[i].y==1279);
 }
 present=0;count=255;reads=0;
 assert(read_data(&c.touch)==ESP_OK && c.touch.data.points==0 && !reads);
}
'''
        with tempfile.TemporaryDirectory(prefix='xiaoke-st7123-') as directory:
            path=Path(directory);(path/'test.c').write_text(setup+function+test)
            subprocess.run([compiler,'-std=c11','-Wall','-Wextra','-Werror',
                            '-fsanitize=address,undefined',str(path/'test.c'),'-o',str(path/'test')],
                           check=True,capture_output=True,text=True)
            subprocess.run([str(path/'test')],check=True,capture_output=True,text=True)

    def test_native_panel_command_payloads_are_bounded(self):
        # Every static payload in both native Tab5 panel variants must contain the
        # declared bytes. This catches the two upstream out-of-bounds literals.
        count=0
        for path in (ROOT/'main/boards/m5stack/tab5').glob('esp_lcd_st712*.c'):
            source=path.read_text()
            for match in re.finditer(r'\{\s*(0x[\da-fA-F]+),\s*\(uint8_t\s*\[\]\)\s*\{([^}]*)\},\s*(\d+)',source):
                actual=len([v for v in match[2].split(',') if v.strip()])
                self.assertLessEqual(int(match[3]),actual,f'{path.name}: {match[1]}')
                count+=1
        self.assertGreater(count,40)


if __name__ == '__main__':
    unittest.main()
