"""Exercise ten-language control fitting with production metrics and renderer."""
from pathlib import Path
import json
import os
import re
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
LANGUAGES = ('en', 'zh-CN', 'ja', 'zh-TW', 'ko', 'de', 'fr', 'es', 'pt-BR', 'ru')


class I18nControlFittingTests(unittest.TestCase):
    def test_full_compact_native_fallback_and_screen_bounds(self):
        original = (ROOT / 'scripts/tests/test_list_layout.py').read_text()
        board = re.search(r"\(p/'board.h'\)\.write_text\(r'''(.*?)'''\)", original, re.S)[1]
        board = board.replace('if(!*t)return;', 'if(!*t)return;valid(t);')
        board = board.replace('  (void)top;(void)bottom;', '  valid(t);(void)top;(void)bottom;')
        board = board.replace('class Board{public:', '''inline void valid(const char *t){
 for(const char *p=t;*p;)assert(text_metrics::next(p)!=0xfffd);
}
class Board{public:''')
        labels = ('Open', 'Remove', 'Cancel installation', 'Retry download', 'Install app',
                  'Update app', 'Connect account', 'Confirm remove', 'Keep app',
                  'Open installed apps', 'Mine', 'About this app', 'Save', 'Unsave',
                  'System information', 'Device information', 'Change Wi-Fi',
                  'Read', 'Registration', 'Community picks', 'Search results',
                  'BACK', 'UP', 'Confirm', 'DOWN', 'HOLD MIC')
        harness = r'''
#include "list_renderer.hpp"
#include <string>
#include <vector>
#include <cstdio>
int heading_width(const char *text, int size){
 int n=0;for(const char*p=text;*p;)n+=heading_font::advance(text_metrics::next(p),size);return n;
}
int main(){
 int compact_cases=0,fallback_cases=0;
 const char* keys[]={KEYS};
 for(const char* locale:{LANGUAGES}){
  i18n_set_lang(locale);
  for(auto size:{std::pair{128,160},std::pair{240,135},std::pair{240,240},std::pair{480,320}}){
   Board b;b.w=size.first;b.h=size.second;b.pointer=true;
   auto check_scan=[&](const char* value){
    assert(std::any_of(b.draws.begin(),b.draws.end(),[&](const Draw& d){return d.text==value;}));
    assert(std::any_of(b.rects.begin(),b.rects.end(),[](const Shape& r){
     return r.color==0xffff&&r.width==r.height&&r.width>=base_ui::SetupQR::min_side;
    }));
   };
   base_ui::wifi_setup(b,"Xiaoke-1234",i18n_text("Connect your phone"),"",true,0,true,
                       false,base_ui::StatusTone::Notice,true);
   check_scan("Xiaoke-1234");check_scan("192.168.4.1");
   const base_ui::ActionLabel back{"BACK",base_ui::ActionStyle::Back};
   base_ui::render_actions(b,i18n_text("Register device"),"001927","Community",nullptr,&back,1,0,
      false,false,nullptr,-1,nullptr,0,base_ui::TaskView::None,false,nullptr,nullptr,false,true,
      false,nullptr,false,-1,base_ui::StatusTone::Notice,"https://hub.test",1767225600);
   check_scan("001927");
  }
  // On short displays the update notice shares one header row with progress.
  // Exercise the widest percentage even when a preview uses 0 or 42.
  {
   Board b;b.w=128;b.h=32;
   const auto header=base_ui::page_header(b);
   auto fits=[&](const std::string &copy){
    const int width=base_ui::styled_width(copy.c_str(),header.size);
    if(width>header.row.width)
     fprintf(stderr,"%s update header: %s (%d > %d)\n",locale,copy.c_str(),width,header.row.width);
    assert(width<=header.row.width);
   };
   for(const char *key:{"Keep power on","Apps kept","Pairing kept"})
    fits(i18n_text(key));
   for(const char *key:{"Downloading / verifying","Verify package","Prepare storage","Install app"})
    fits(std::string(i18n_compact(i18n_text(key)))+" 100%");
  }
  if(std::string(locale)=="de"){
   for(const auto &dimensions:{std::pair<int,int>{64,64},{128,32},{160,80}}){
    Board b;
    b.w=dimensions.first;b.h=dimensions.second;b.animated=false;
    const char *connecting=i18n_text("Connecting...");
    const int pages=base_ui::wifi_setup(b,"Xiaoke-1234",connecting,"",true,0,false,true);
    bool complete=false;
    for(int page=0;page<pages;++page){
     b.draws.clear();
     base_ui::wifi_setup(b,"Xiaoke-1234",connecting,"",true,page,true,true);
     for(const auto &text:b.draws)
      complete|=text.text==connecting;
    }
    assert(complete); // Never leave half of the status on a different page.
   }
  }
  {
   Board b;b.w=b.h=200;b.animated=false;
   const auto layout=base_ui::layout(b);
   const auto palette=base_ui::display_palette(b);
   const char* keys[]={"Retry download","Cancel installation","Free up space","Back"};
   for(int i=0;i<4;++i){
    const auto box=base_ui::action_box(layout,i,4);
    base_ui::ActionLabel action;
    snprintf(action.text,sizeof(action.text),"%s",i18n_text(keys[i]));
    b.draws.clear();
    base_ui::draw_action(b,box,action.text,action.style,palette,i==0,12);
    assert(b.draws.size()==1);
    const auto& label=b.draws[0];
    assert(label.text==action.text||label.text==i18n_compact(action.text));
    assert(abs(2*(label.x-box.x)+label.width-box.width)<=1);
    assert(box.contains(label.x,label.y)&&box.contains(label.x+label.width-1,label.y+label.height-1));
   }
  }
  // App names remain data even if their content exactly matches a lookup key
  // or the current locale's translated UI label. Only UI callers opt in.
  for(const char* collision_key:{"Open installed apps","System information","About this app","Cancel installation"}){
   for(const char* dynamic:{collision_key,i18n_text(collision_key)}){
    int full_width=text_metrics::width(dynamic);
    Board b;b.w=1600;b.h=64;b.animated=false;
    for(int available:{24,36,48,60,72,96,128,240,full_width}){
     char expected[512],visible[512];
     text_metrics::clip(expected,sizeof(expected),dynamic,available);
     base_ui::visible_text(visible,sizeof(visible),b,dynamic,available);
     assert(std::string(visible)==expected);valid(visible);
     b.draws.clear();base_ui::text_in(b,0,0,available,24,dynamic,0xffff);
     assert(b.draws.size()==1&&b.draws[0].text==expected);
     b.draws.clear();
     if(heading_width(dynamic,18)>available){
      base_ui::heading_in(b,0,0,available,30,dynamic,0xffff,0,18);
      assert(b.draws.size()==1&&b.draws[0].text==expected);
     }
    }
    b.animated=true;b.draws.clear();base_ui::begin_text_frame();
    base_ui::text_in(b,0,0,36,24,dynamic,0xffff);base_ui::finish_text_frame();
    assert(b.draws.size()>=1&&b.draws[0].text==dynamic);
   }
  }
  for(const char* key:keys){
   const char*full=i18n_text(key);const char*shorter=i18n_compact(full);
   int fw=text_metrics::width(full),sw=text_metrics::width(shorter);
   assert(fw>0&&sw>0);
   assert(std::string(base_ui::fitting_label(full,fw))==full);
   assert(std::string(base_ui::fitting_label(full,fw+200))==full);
   if(sw<fw){
    assert(std::string(base_ui::fitting_label(full,sw))==shorter);
    assert(std::string(base_ui::fitting_label(full,fw-1))==shorter);
    ++compact_cases;
   }
   for(int available:{1,5,6,7,11,12,17,18,23,24,31,32,47,48,63,64,96,128,240,320,800}){
    char clipped[512];Board b;b.w=available+6;b.h=64;
    base_ui::visible_text(clipped,sizeof(clipped),b,full,available,1,true);
    valid(clipped);assert(text_metrics::width(clipped)<=available);
   }
   // At native width the full text stays full. A native label that exceeds
   // its box but fits as body text must be rendered once as complete body.
   for(int size:{18,24}){
    Board b;b.w=1600;b.h=64;b.animated=false;
    int hw=heading_width(full,size);
    base_ui::heading_in(b,0,0,hw,40,full,0xffff,0,size,true);
    assert(b.draws.size()==1&&b.draws[0].text==full);
    assert(b.draws[0].height==heading_font::height(size));
    b.draws.clear();
    int narrow=std::min(hw,heading_width(shorter,size))-1;
    if(narrow>=fw){
     base_ui::heading_in(b,0,0,narrow,40,full,0xffff,0,size,true);
     assert(b.draws.size()==1&&b.draws[0].text==full);
     assert(b.draws[0].height==text_metrics::height(full));
     ++fallback_cases;
    }
    // Height alone can require a body font even when native width fits.
    b.draws.clear();base_ui::heading_in(b,0,0,1200,12,full,0xffff,0,size,true);
    assert(b.draws.size()==1&&b.draws[0].text==full&&b.draws[0].height<=12);
   }
   for(auto surface:{std::pair<int,int>{64,64},{128,32},{128,64},{80,160},{128,128},
                     {160,80},{240,240},{240,320},{320,240},{480,320},{800,480},{1024,600}}){
    for(bool animated:{false,true}){
     Board b;b.w=surface.first;b.h=surface.second;b.animated=animated;
     // The actual buttons keep eight pixels of horizontal insets.
     int height=std::min(32,b.h-4);
     base_ui::begin_text_frame();
     base_ui::draw_action(b,{2,2,b.w-4,height},full,base_ui::ActionStyle::Back,base_ui::display_palette(b));
     base_ui::finish_text_frame();
     assert(!b.draws.empty());
     for(const auto&draw:b.draws){valid(draw.text.c_str());assert(draw.x>=2&&draw.x+draw.width<=b.w-2);}
     for(int phase=0;phase<4;++phase){test_time+=1000000;base_ui::animate_footer(b);}
     b.draws.clear();
     base_ui::text_in(b,2,2,b.w-4,std::min(24,b.h-4),full,0xffff,1,true);
     assert(!b.draws.empty());
     b.draws.clear();
     base_ui::heading_in(b,2,2,b.w-4,std::min(30,b.h-4),full,0xffff,0,18,true);
     assert(!b.draws.empty());
    }
   }
  }
 }
 assert(compact_cases>=50);assert(fallback_cases>=100);
 std::printf("10 languages, %zu control labels, %d compact and %d native-to-body cases\n",sizeof(keys)/sizeof(keys[0]),compact_cases,fallback_cases);
}
'''
        with tempfile.TemporaryDirectory(prefix='xiaoke-i18n-fitting-') as temporary:
            folder = Path(temporary)
            (folder / 'board.h').write_text(board)
            (folder / 'esp_timer.h').write_text('#pragma once\n#include <cstdint>\ninline int64_t test_time=0;\ninline int64_t esp_timer_get_time(){return test_time;}\n')
            source = folder / 'check.cc'
            source.write_text(harness.replace('KEYS', ','.join(json.dumps(k) for k in labels))
                              .replace('LANGUAGES', ','.join(json.dumps(k) for k in LANGUAGES)))
            binary = folder / 'check'
            compiler = shlex.split(os.environ.get('CXX', 'c++'))
            result = subprocess.run([*compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                                     '-I'+str(folder), '-I'+str(ROOT/'main/ui'),
                                     '-I'+str(ROOT/'main/boards/common'), '-I'+str(ROOT/'main/i18n'),
                                     '-x', 'c++', str(source), str(ROOT/'main/i18n/i18n_strings.c'),
                                     str(ROOT/'main/ui/qr/qrcodegen.c'),
                                     '-o', str(binary)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            ran = subprocess.run([str(binary)], capture_output=True, text=True)
            self.assertEqual(ran.returncode, 0, ran.stderr)
            print(ran.stdout.strip())


if __name__ == '__main__':
    unittest.main(verbosity=2)
