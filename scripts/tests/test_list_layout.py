"""Render production menus/messages on all published board surfaces."""
from pathlib import Path
import json,os,shlex,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class ListLayoutTest(unittest.TestCase):
 def test_all_boards_utf8_row_bounds_and_vertical_centers(self):
  adapters=json.loads((ROOT/'main/boards/adapters.json').read_text());cases=[]
  for v in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']:
   port=json.loads((ROOT/'main/boards'/adapters[v['name']]['directory']/'port.json').read_text());screen={**port['screen'],**port.get('screen_variants',{}).get(v['name'],{})}
   cases.append('Surface{'+','.join(map(str,[screen['width'],screen['height'],int(screen.get('round',False)),int('touch'in port['controls'].get('navigation',[])),screen.get('safe_inset_px',0),int(screen['driver'] not in {'ssd1681','epaper','uc-like-native-2683'})]))+'}')
  self.assertEqual(len(cases),len(adapters))
  statuses=[]
  for locale in ('zh-CN','en','ja'):
   strings=json.loads((ROOT/'i18n/locales'/f'{locale}.json').read_text())['ui']
   statuses.append(strings['Downloading / verifying'])
   for stage in ('Verify package','Installing'):
    statuses.extend(f'{strings[stage]} {percent}%' for percent in (0,42,100))
  with tempfile.TemporaryDirectory()as folder:
   p=Path(folder)
   (p/'i18n_strings.h').write_text('#pragma once\ninline const char* i18n_text(const char*s){return s;}\ninline const char* i18n_compact(const char*s){return s;}\n')
   (p/'esp_timer.h').write_text('#pragma once\n#include <cstdint>\ninline int64_t test_time=0;\ninline int64_t esp_timer_get_time(){return test_time;}\n')
   (p/'board.h').write_text(r'''#pragma once
#include <cassert>
#include <tuple>
#include <string>
#include <vector>
#include "heading.hpp"
#include "text_metrics.hpp"
struct Draw {int x,y,width,height;std::string text;};
struct Shape {int x,y,width,height;unsigned color;};
struct BoardPointer {int x=0,y=0;bool down=false;};
class Board{public:
 static Board&GetInstance(){static Board b;return b;}
 const char*name()const{return "test";}
 const char*PrimaryControlLabel()const{return nullptr;}
 const char*NextControlLabel()const{return nullptr;}
 int w=160,h=80,inset=0;bool pointer=false,round=false,animated=true;std::string hint="上下键选择；确认键打开；双击返回，长按对话";std::vector<Draw>draws;
 std::vector<Shape> rects,rounded,rings;
 int last_ring_percent=-1;
 int DisplayWidth()const{return w;}int DisplayHeight()const{return h;}
 bool RoundDisplay()const{return round;}bool HasPointer()const{return pointer;}
 bool HasPhysicalColumnGesture()const{return true;}
 int DisplaySafeInset()const{return inset;}bool MonochromeDisplay()const{return h<=64;}
 bool AllowsTextAnimation()const{return animated;}
 const char*PhysicalNavigationHint()const{return hint.c_str();}
 void DisplayClear(unsigned){draws.clear();rects.clear();rounded.clear();rings.clear();}void DisplayFlush(){}
 void DisplayRect(int x,int y,int w,int h,unsigned c){rects.push_back({x,y,w,h,c});}
 void DisplayRoundedRect(int x,int y,int w,int h,int,unsigned c,unsigned){rounded.push_back({x,y,w,h,c});}
 void DisplayProgressRing(int x,int y,int d,int percent,unsigned c,unsigned,unsigned){last_ring_percent=percent;rings.push_back({x,y,d,d,c});}
 std::vector<std::pair<int,int>> flushed_rows;
 bool partial_flush=true;
 bool SupportsPartialFlush() const {return partial_flush;}
 void DisplayFlushRows(int y,int height){flushed_rows.emplace_back(y,height);}

 void DisplayHeading(int x,int y,const char*t,unsigned,unsigned,int size,bool app=false){
  if(!*t)return;
  if(app && size==12){DisplayText(x,y+3,t,0,1);return;}
  int width=0;for(const char*p=t;*p;)width+=heading_font::advance(text_metrics::next(p),size);
  const int height=heading_font::height(size);
  assert(x>=0&&x+width<=w&&y>=0&&y+height<=h);
  draws.push_back({x,y,width,height,t});
 }
 void DisplayTextClipped(int x,int y,const char*t,unsigned,int left,int right,int top=0,int bottom=0x7fffffff){
  (void)top;(void)bottom;
  int glyph=text_metrics::height(t),width=text_metrics::width(t);
  int start=std::max(x,left),end=std::min(x+width,right);assert(start>=0&&end<=w&&y>=0&&y+glyph<=h);
  if(start<end)draws.push_back({start,y,end-start,glyph,t});
 }
 void DisplayText(int x,int y,const char*t,unsigned,int scale){
  if(!*t)return;int glyph=text_metrics::height(t),width=text_metrics::width(t);
  assert(x>=0&&x+width*scale<=w);assert(y>=0&&y+glyph*scale<=h);
  draws.push_back({x,y,width*scale,glyph*scale,t});
 }
};
''')
   code=r'''
#define HOST_TEST 1
#include "list_renderer.hpp"
#include "pointer_gestures.hpp"
#include "wifi_keyboard_view.hpp"
struct Surface{int w,h,round,pointer,inset;int animated=1;};
bool has_qr(const Board& b) {
 return std::any_of(b.rects.begin(),b.rects.end(),[](const Shape& r){
  return r.width==r.height&&r.width>=base_ui::SetupQR::min_side&&r.color==0xffff;
 });
}
void verify_qr(const Board& b,const char* expected) {
 uint8_t data[qrcodegen_BUFFER_LEN_FOR_VERSION(6)],matrix[sizeof(data)];
 assert(qrcodegen_encodeText(expected,data,matrix,qrcodegen_Ecc_MEDIUM,1,6,qrcodegen_Mask_AUTO,true));
 const auto qr=std::find_if(b.rects.begin(),b.rects.end(),[](const Shape& r){
  return r.width==r.height&&r.width>=base_ui::SetupQR::min_side&&r.color==0xffff;
 });
 assert(qr!=b.rects.end());
 const auto span=base_ui::layout(b).span(qr->y,qr->height);
 assert(qr->x>=span.x&&qr->x+qr->width<=span.x+span.width&&qr->y>=0&&qr->y+qr->height<=b.h);
 const int modules=qrcodegen_getSize(matrix)+8,pitch=qr->width/modules;
 assert(pitch>=2&&modules*pitch==qr->width);
 std::vector<bool> ink(modules*modules);
 for(auto i=qr+1;i!=b.rects.end();++i){
  if(i->x>=qr->x+qr->width||i->y>=qr->y+qr->height||i->x+i->width<=qr->x||i->y+i->height<=qr->y)continue;
  int x=i->x-qr->x,y=i->y-qr->y;
  assert(i->color==0&&x>=0&&y>=0&&x+i->width<=qr->width&&y+i->height<=qr->height);
  assert(x%pitch==0&&y%pitch==0&&i->width%pitch==0&&i->height==pitch);
  for(int col=x;col<x+i->width;col+=pitch)ink[y/pitch*modules+col/pitch]=true;
 }
 for(int row=0;row<modules;++row)for(int col=0;col<modules;++col)
  assert(ink[row*modules+col]==qrcodegen_getModule(matrix,col-4,row-4));
 for(const auto& d:b.draws)
  assert(d.x+d.width<=qr->x||d.x>=qr->x+qr->width||d.y+d.height<=qr->y||d.y>=qr->y+qr->height);
}
void check(const Board&b){for(size_t i=1;i<b.draws.size();++i)if(b.h<=80&&b.draws[i-1].x+b.draws[i-1].width>b.draws[i].x&&b.draws[i].x+b.draws[i].width>b.draws[i-1].x)assert(b.draws[i-1].y+b.draws[i-1].height<=b.draws[i].y);}
void gaps(const Board& b,int x,int top,int height,bool app=false){
 std::vector<Draw> lines;for(auto d:b.draws)if(d.x==x&&d.y>=top&&d.y+d.height<=top+height)lines.push_back(d);
 assert(!lines.empty());int previous=top,minimum=height,maximum=0;
 if(app)for(size_t i=1;i<lines.size();++i)if(lines[i].height<12){
  lines[i].y-=(12-lines[i].height)/2;lines[i].height=12;
 }
 for(auto d:lines){int gap=d.y-previous;assert(gap>=0);minimum=std::min(minimum,gap);maximum=std::max(maximum,gap);previous=d.y+d.height;}
 int tail=top+height-previous;
 if(app && lines.size()>=2){int outer=lines[0].y-top,inner=lines[1].y-lines[0].y-lines[0].height;assert(abs(outer-tail)<=1);assert(inner<=3);for(size_t i=2;i<lines.size();++i)assert(lines[i].y-lines[i-1].y-lines[i-1].height==2);return;}
 minimum=std::min(minimum,tail);maximum=std::max(maximum,tail);assert(maximum-minimum<=1);
}
int main(){
 for(auto s:{Surface{240,240,0,0,0},Surface{240,240,1,1,0},Surface{240,135,0,0,0},
             Surface{296,128,0,0,0,0},Surface{480,320,0,1,0},Surface{128,64,0,0,0},
             Surface{64,64,0,0,0},Surface{160,80,0,0,0}}){
  Board b;b.w=s.w;b.h=s.h;b.round=s.round;b.pointer=s.pointer;b.animated=s.animated;
  const auto wifi=[&](bool offer,bool paint,bool connecting=false){
   return base_ui::wifi_setup(b,"Xiaoke-1234","Connect your phone","Back",true,0,paint,
                              connecting,base_ui::StatusTone::Notice,offer);
  };
  int pages=wifi(true,false);assert(b.draws.empty()&&b.rects.empty());
  assert(wifi(true,true)==pages);
  if(s.h<=80){
   assert(!has_qr(b)&&pages==wifi(false,false));
   auto before=b.draws;wifi(false,true);
   assert(before.size()==b.draws.size());
   for(size_t i=0;i<before.size();++i)assert(before[i].text==b.draws[i].text);
  }else{
   assert(pages==1);verify_qr(b,"WIFI:T:nopass;S:Xiaoke-1234;;");
   wifi(true,true,true);assert(!has_qr(b));
  }
  const auto registration=[&](const char* code,const char* origin,uint32_t expiry=1767225600){
   base_ui::ActionLabel back{"BACK",base_ui::ActionStyle::Back};
   base_ui::render_actions(b,"Register device",code,"Community",nullptr,&back,1,0,false,false,
     nullptr,-1,nullptr,0,base_ui::TaskView::None,false,nullptr,nullptr,false,true,false,
     nullptr,false,-1,base_ui::StatusTone::Notice,origin,expiry);
  };
  registration("001927","https://hub.test");
  if(s.h<=80)assert(!has_qr(b));
  else verify_qr(b,"https://hub.test/account/?view=devices#r=001927.1767225600");
  registration("002028","https://hub.test");
  if(s.h>80)verify_qr(b,"https://hub.test/account/?view=devices#r=002028.1767225600");
  for(const char* invalid:{"","12345","12345x","1234567"}){
   registration(invalid,"https://hub.test");assert(!has_qr(b));
  }
  registration("001927","https://hub.test",0);assert(!has_qr(b));
  registration("001927","http://hub.test");assert(!has_qr(b));
 }
 for(const auto surface:{Surface{240,240,0,0,0},Surface{240,240,1,1,0},
                         Surface{240,135,0,0,0},Surface{128,64,0,0,0},Surface{128,32,0,0,0}}){
  Board b;b.w=surface.w;b.h=surface.h;b.round=surface.round;b.pointer=surface.pointer;
  const auto native=base_ui::layout(b);
  const auto list=base_ui::catalog_layout(native,b,nullptr,true,b.pointer);
  const auto chrome=base_ui::page_header(b);
  const auto colors=base_ui::display_palette(b);
  const char* title="WIFI SETUP";
  const auto verify=[&](){
   const auto text=std::find_if(b.draws.begin(),b.draws.end(),[&](const Draw& d){return d.text==title;});
   assert(text!=b.draws.end()&&text->x==chrome.row.x);
   assert(abs(2*text->y+text->height-2*chrome.row.y-chrome.row.height)<=1);
   const int edge=chrome.row.y+chrome.row.height-1;
   const auto rules=std::count_if(b.rects.begin(),b.rects.end(),[&](const Shape& p){
    return p.x==chrome.row.x&&p.y==edge&&p.width==chrome.row.width&&p.height==1&&p.color==colors.line;
   });
   assert(rules==(b.h>40?1:0));
   return text->height;
  };
  base_ui::render(b,title,"",0,1,0,[](int,base_ui::Row*r){strcpy(r->title,"App");},
                  false,1,true,1,true,false,nullptr,&list);
  const auto height=verify();
  base_ui::render_actions(b,title,nullptr,nullptr,nullptr,nullptr,0,-1,false,false,nullptr,-1,
                          nullptr,0,base_ui::TaskView::None,false,nullptr,nullptr,false,false,true);
  assert(verify()==height);
  base_ui::message(b,title,"Ready",nullptr,nullptr,nullptr);
  assert(verify()==height);
  base_ui::wifi_setup(b,"Xiaoke-1234","Connect","Back",false);
  assert(verify()==height);
 }
 for(const auto surface:{Surface{240,240,0,1,0},Surface{480,320,0,1,0}}){
  Board b;b.w=surface.w;b.h=surface.h;b.pointer=true;
  const auto l=base_ui::layout(b);
  const auto colors=base_ui::display_palette(b);
  const auto back_style=base_ui::ActionStyle::Back;
  const base_ui::ActionLabel back{"BACK",back_style};
  const auto verify_back=[&](){
   const auto text=std::find_if(b.draws.begin(),b.draws.end(),[&](const Draw& d){return d.text==back.text;});
   assert(text!=b.draws.end());
   assert(std::any_of(b.rounded.begin(),b.rounded.end(),[&](const Shape& p){
    const base_ui::Box box{p.x,p.y,p.width,p.height};
    return p.height==l.type().control&&p.color==colors.secondary&&box.contains(text->x,text->y);
   }));
   return text->height;
  };
  base_ui::render_actions(b,"Ready",nullptr,nullptr,nullptr,&back,1,-1,false);
  const auto height=verify_back();
  base_ui::wifi_setup(b,"Xiaoke-1234","Connect","Back",true);
  assert(verify_back()==height);
  const auto list=base_ui::cleanup_layout(base_ui::catalog_layout(l,b,nullptr));
  base_ui::render(b,"Cleanup","",0,2,0,[](int i,base_ui::Row*r){strcpy(r->title,i?"BACK":"App");},
                  false,1,false,1,true,false,nullptr,&list);
  assert(verify_back()==height);
 }
 {
  Board b;b.w=b.h=240;
  base_ui::Row short_name{}, long_name{};
  short_name.app=long_name.app=true;
  std::strcpy(short_name.title,"小智");
  std::strcpy(long_name.title,"龘字应用名称很长也用同一个标题字号");
  std::strcpy(long_name.subtitle,"This description may occupy more than one line.");
  assert(base_ui::app_text_group(b,10,20,100,31,short_name,1,2,false,14,0,14));
  assert(base_ui::app_text_group(b,10,70,100,31,long_name,1,2,false,14,0,14));
  assert(b.draws.size()>=2);
  assert(b.draws[0].height==heading_font::height(14));
  assert(b.draws[1].height==b.draws[0].height);
  assert(b.draws[1].text!=long_name.title);
 }
 {
  Board b;b.w=b.h=240;
  auto layout=base_ui::layout(b);
  layout.height-=base_ui::kNoticeFooterHeight;
  const auto colors=base_ui::display_palette(b);
  base_ui::draw_column_key_hint(b,layout,colors,12);
  auto& feedback=base_ui::column_key_press_feedback;
  const auto underline=feedback.underline;
  assert(underline.width>0&&underline.y+underline.height<=layout.height);
  feedback.Set(b,true);
  assert(b.rects.back().color==colors.accent&&b.flushed_rows.size()==1);
  feedback.Set(b,true);
  assert(b.flushed_rows.size()==1);
  feedback.Set(b,false);
  assert(b.rects.back().color==colors.background&&b.flushed_rows.size()==2);
  assert(b.flushed_rows.back()==std::make_pair(underline.y,2));
  feedback={};
  for (const bool animated : {false,true}) {
   b.animated=animated;
   b.partial_flush=!animated;
   base_ui::draw_column_key_hint(b,layout,colors,12);
   feedback.Set(b,true);
   assert(b.flushed_rows.size()==2);
  }
  b.partial_flush=true;b.round=true;
  const auto round_layout=base_ui::layout(b);
  base_ui::draw_column_key_hint(b,round_layout,colors,12);
  const auto round_underline=feedback.underline;
  const auto chord=round_layout.span(round_underline.y,round_underline.height);
  assert(round_underline.width>0&&round_underline.x>=chord.x);
  assert(round_underline.x+round_underline.width<=chord.x+chord.width);
  feedback={};
 }
 for (const bool saved : {false, true}) {
  Board b;b.w=240;b.h=135;
  cardputer_setup::Setup setup;
  const auto contains=[&](const char *part) {
   return std::any_of(b.draws.begin(),b.draws.end(),[&](const auto& d){return d.text.find(part)!=std::string::npos;});
  };
  const auto draw=[&](const auto& networks,bool complete=true,bool failed=false){
   base_ui::reset_text_pages();
   cardputer_setup::Draw(b,setup,networks,complete,failed,"Xiaoke-1234","Connect your phone");
  };
  std::vector<cardputer_setup::Network> networks;
  draw(networks);
  assert(contains("Xiaoke-1234")&&contains("192.168.4.1")&&contains("W scans"));
  cardputer_setup::Draw(b,setup,networks,true,false,"Xiaoke-1234","Connect your phone",
                        base_ui::StatusTone::Notice,true);
  verify_qr(b,"WIFI:T:nopass;S:Xiaoke-1234;;");
  assert(contains("Xiaoke-1234")&&contains("192.168.4.1")&&contains("W scans"));
  setup.page=saved?cardputer_setup::Page::Saved:cardputer_setup::Page::Scan;
  if(!saved){draw(networks,false);assert(contains("Scanning Wi-Fi"));}
  draw(networks);
  assert(contains("No Wi-Fi networks"));
  networks={{"Network one",true},{"Network two",false},{"Network three",true},
            {"Network four",true},{"End of list",true}};
  setup.selected=4;
  draw(networks);
  assert(contains("End of list")&&!contains("Network one")&&!contains("Delete: return"));
  assert(contains(saved?"Del":"W"));
  assert(std::count_if(b.rounded.begin(),b.rounded.end(),[&](const auto& rect){
   return rect.color==base_ui::display_palette(b).selected;
  })==1);
  setup.ssid="Selected network";
  setup.password="never draw this";
  for(auto page:{cardputer_setup::Page::Manual,cardputer_setup::Page::Password,
                cardputer_setup::Page::Connecting,cardputer_setup::Page::Failed,
                cardputer_setup::Page::Success}){
   setup.page=page;
   draw(networks);
   assert(contains("Selected network")&&!contains("never draw this"));
   if(setup.Editing())assert(contains("****"));
   if(page==cardputer_setup::Page::Failed){
    assert(contains("Connection failed"));
    draw(networks,true,true);
    assert(contains("Cannot save network"));
   }
  }
 }
 for(const auto& [w,h] : {std::pair{320,240}, {480,320}, {1024,600}}){
  Board b;b.w=w;b.h=h;b.pointer=true;
  const auto ready=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  const auto top=ready.item_box(0,3,false,true).y;
  for(const char* status : {"Offline: installed apps","Listening...","Thinking...","Speaking...","Removed"}){
   const auto l=base_ui::catalog_layout(base_ui::layout(b),b,status,true);
   const auto first=l.item_box(0,3,false,true);
   assert(first.y==top);
   assert(l.list_notice_height>=base_ui::styled_height(l.type().body));
  }
 }
 for(const auto& [w,h,height] : {std::tuple{128,64,18}, {128,128,16}, {160,80,16},
                                 {240,135,16}, {320,172,36}, {400,300,52}}){
  Board b;b.w=w;b.h=h;
  for(const char* status : {static_cast<const char*>(nullptr),"Offline"}){
   const auto l=base_ui::catalog_layout(base_ui::layout(b),b,status,true);
   const auto first=l.item_box(0,3,b.MonochromeDisplay(),false);
   assert(first.height==height);
   for(int i=0;i<l.capacity();++i){
    const auto card=l.item_box(i,l.capacity(),b.MonochromeDisplay(),false);
    assert(card.height==height);
    assert(l.row_at(card.x+card.width/2,card.y+card.height/2,0,l.capacity(),b.MonochromeDisplay(),false)==i);
   }
  }
 }
 for(const auto& [w,h,round,gap] : {std::tuple{320,480,false,6}, {368,448,false,12},
                                   {466,466,true,6}, {480,480,true,6},
                                   {800,800,true,16}, {1024,600,false,16}}){
  Board b;b.w=w;b.h=h;b.round=round;b.pointer=true;
  const auto l=base_ui::layout(b);
  const auto check_gap=[expected_gap=gap](const auto& first,const auto& second){
   assert(first.y==second.y&&first.height==second.height);
   assert(second.x-first.x-first.width==expected_gap);
  };
  check_gap(base_ui::action_box(l,0,2,true),base_ui::action_box(l,1,2,true));
  check_gap(base_ui::remove_action_box(l,0),base_ui::remove_action_box(l,1));
 }
 for(const auto& surface : {Surface{135,240,0,0,0}, Surface{172,640,0,1,0},
                           Surface{466,466,1,0,56}}){
  Board b;b.w=surface.w;b.h=surface.h;b.round=surface.round;b.pointer=surface.pointer;b.inset=surface.inset;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  const auto heading=surface.round?22:16;
  base_ui::render(b,"小壳","",0,3,0,[](int,base_ui::Row*r){strcpy(r->title,"离线时钟");},
                  false,3,true,1,true,false,nullptr,&l);
  assert(b.draws.front().text=="小壳"&&b.draws.front().height==heading_font::height(heading));
  if(surface.round){
   assert(l.columns==2&&l.type().body==16&&l.type().caption==14);
   const auto first=l.item_box(0,3,false,false),next=l.item_box(1,3,false,false),below=l.item_box(2,3,false,false);
   assert(first.y==next.y&&first.x==below.x&&first.width==below.width);
  }
 }
 {Board b;b.w=b.h=466;b.round=true;b.inset=56;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  base_ui::render(b,"小壳","",0,2,0,[](int i,base_ui::Row*r){
   strcpy(r->title,i==0?"暂无已安装应用":"连接Wi-Fi");
   r->placeholder=i==0;r->interactive=i!=0;
  },false,0,true,0,true,false,nullptr,&l);
  const auto caption=std::find_if(b.draws.begin(),b.draws.end(),
      [](const Draw& d){return d.text=="暂无已安装应用";});
  assert(caption!=b.draws.end()&&caption->height==heading_font::height(16));
 }
 {const auto l=base_ui::layout(128,128,false,false);
  const auto box=base_ui::action_box(l,0,3);
  assert(box.y==102&&box.height==24);
 }
 {Board b;b.w=b.h=64;
  const auto l=base_ui::layout(b);
  base_ui::ActionLabel actions[]={{"重试"},{"取消"},{"清理"},{"返回"}};
  const auto box=[&](int i){return base_ui::action_box(l,i,4);};
  assert(box(0).y==box(1).y&&box(2).y==box(3).y&&box(0).y+box(0).height<box(2).y);
  const int size=base_ui::action_row_caption(actions,4,l.type().caption,box);
  assert(size==12);
  for(int i=0;i<4;++i){
   const auto fit=base_ui::action_label_fit(box(i),actions[i].text,size);
   assert(fit.fits&&!strcmp(fit.text,actions[i].text));
  }
 }
 for(int height:{128,160}){
  Board b;b.w=128;b.h=height;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,height==160?"离线可用":nullptr,true);
  const auto first=l.item_box(0,l.capacity(),false,false);
  assert(first.x==2&&first.y==18&&first.height==(height==128?16:30));
 }
 {Board b;b.w=240;b.h=240;
  base_ui::ActionLabel actions[]={{"连接Wi-Fi"}};
  const int preferred=base_ui::styled_width(actions[0].text,14);
  const base_ui::Box box{25,100,preferred+2,32};
  assert(base_ui::action_row_caption(actions,1,14,[&](int){return box;})==14);
  base_ui::draw_action(b,box,actions[0].text,actions[0].style,base_ui::display_palette(b),true,14);
  const auto& label=b.draws.back();
  assert(label.text==actions[0].text&&label.x>=box.x&&label.x+label.width<=box.x+box.width);
  assert(label.y>=box.y&&label.y+label.height<=box.y+box.height);
 }
 {Board b;b.w=b.h=64;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,"离线可用");
  assert(l.capacity()==2);
  const auto first=l.cell(0),second=l.cell(1);
  assert(first.x==2&&first.y==18&&first.width==60&&first.height-l.row_gap==18);
  assert(second.x==2&&second.y==38&&second.width==60);
  assert(l.row_at(12,second.y,0,3,false,false)==1);
  assert(l.row_at(12,36,0,3,false,false)==-1);
  const auto final_card=l.card_box(0,1);
  assert(final_card.x==2&&final_card.y==18&&final_card.height==16);
  base_ui::render(b,"小壳","",0,3,0,[](int i,base_ui::Row*r){
    strcpy(r->title,i==0?"小智 AI":"贪吃蛇");strcpy(r->subtitle,"摘要");r->selected=i==0;
  },false,3,true,1,true,false,"离线可用",&l);
  assert(b.draws.size()==3&&b.draws[0].text=="离线可用"&&b.draws[1].text=="小智 AI"&&b.draws[2].text=="贪吃蛇");
  for(const auto& data : {std::tuple<int,int,int,const char*>{2,2,1,"1/2"},
                         {8,9,1,"1/9"}, {1,9,9,"9/9"}}){
   const auto [count,hub_total,position,page]=data;
   base_ui::render(b,"Mine","",0,count,0,[](int index,base_ui::Row*r){
     strcpy(r->title,index?"Clock":"Client");r->selected=index==0;
   },false,hub_total,true,position,true,false,nullptr,&l);
   assert(b.draws.size()==size_t(2+std::min(count,l.capacity())));
   assert(b.draws[1].text==page);
  }
 }
 {Board b;b.w=800;b.h=480;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  assert(l.columns>=2&&l.capacity()>2*l.columns);
  base_ui::render(b,"Home","",0,2*l.columns,0,[&](int i,base_ui::Row*r){
   if(i<l.columns){strcpy(r->title,"App");return;}
   if(i==2*l.columns-1){strcpy(r->title,"Back");return;}
   strcpy(r->title,"Registration");strcpy(r->subtitle,"Registered");r->interactive=false;
  },false,-1,true,-1,true,false,nullptr,&l);
  const auto fields=l.card_box(l.columns,2*l.columns);
  const auto back=l.card_box(2*l.columns-1,2*l.columns);
  assert(fields.y==back.y);
  for(const auto& d:b.draws)if(d.text=="Registration"||d.text=="Registered"||d.text=="Back")
   assert(d.y>=fields.y&&d.y+d.height<=fields.y+fields.height);
 }
 for(int side : {160,240,360,466}) {
  Board b;b.w=b.h=side;b.pointer=true;b.round=true;
  const auto online=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true,true);
  const auto offline=base_ui::catalog_layout(base_ui::layout(b),b,"Offline",true,false);
  const auto empty=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true,false);
  const auto height=online.item_box(0,online.capacity(),false,true).height;
  if(side==240){
   base_ui::render(b,"XiaoKe","",0,3,0,[](int,base_ui::Row*r){
    strcpy(r->title,"App");r->app=true;
   },true,3,true,1,true,false,nullptr,&online);
   const auto header=base_ui::page_header(b).row;
   const auto title=std::find_if(b.draws.begin(),b.draws.end(),[](const Draw& d){return d.text=="XiaoKe";});
   const auto page=std::find_if(b.draws.begin(),b.draws.end(),[](const Draw& d){return d.text=="1/3";});
   assert(title!=b.draws.end()&&page!=b.draws.end());
   assert(title->x==header.x&&page->x+page->width==header.x+header.width);
  }
  for(const auto& view : {online,offline,empty}) {
   for(int i=0;i<view.capacity();++i) {
    const auto card=view.item_box(i,view.capacity(),false,true);
    assert(card.height==height);
    assert(view.row_at(card.x+card.width/2,card.y+card.height/2,0,view.capacity(),false,true)==i);
   }
  }
 }
 for(bool animated:{false,true}){
  Board b;b.w=animated?64:296;b.h=animated?64:128;b.animated=animated;
  const char* notice=animated?nullptr:"Offline. Open installed apps or return to network setup to connect again.";
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,notice,true);
  base_ui::render(b,"小壳","",0,2,0,[](int i,base_ui::Row*r){
   strcpy(r->title,i==0?"基座版本":"网络");
   strcpy(r->subtitle,i==0?"2.5.3":"已连接");
   r->interactive=false;r->selected=i==0;
  },false,0,true,0,true,false,notice,&l);
  if(animated){
   bool version=false,network=false;
   for(const auto& line:base_ui::line_marquees){
    version|=std::string(line.text)=="基座版本: 2.5.3";
    network|=std::string(line.text)=="网络: 已连接";
   }
   assert(version&&network);
   test_time+=10000000;
   assert(base_ui::animate_footer(b));
  }else{
   bool version=false,network=false;
   std::string shown_notice;
   for(const auto& draw:b.draws){
    version|=draw.text=="2.5.3";network|=draw.text=="已连接";
    if(draw.y>=l.y+l.height-l.items.footer&&draw.y+draw.height<=l.y+l.height)shown_notice+=draw.text;
   }
   assert(version&&network&&shown_notice==notice);
  }
 }
 {Board b;b.w=b.h=160;b.round=true;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  base_ui::render(b,"小壳","",0,2,0,[](int i,base_ui::Row*r){
   strcpy(r->title,i==0?"暂无已安装应用":"返回");
   r->interactive=i!=0;r->placeholder=i==0;
  },false,0,true,0,true,false,nullptr,&l);
  bool centered=false;
  for(const auto& draw:b.draws)if(draw.text=="暂无已安装应用")
   centered=abs(2*draw.x+draw.width-b.w)<=1;
  assert(centered);
 }
 {Board b;b.w=128;b.h=32;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr);
  assert(l.capacity()==1&&l.cell(0).y==16);
  base_ui::render(b,"小壳","",1,3,1,[](int,base_ui::Row*r){
    strcpy(r->title,"贪吃蛇");r->selected=true;
  },false,3,true,2,true,false,nullptr,&l);
  bool page=false,app=false;
  for(const auto& draw:b.draws){page|=draw.text=="2/3";app|=draw.text=="贪吃蛇"&&draw.y>=16;}
  assert(page&&app);
 }
 {Board b;b.w=800;b.h=480;b.pointer=true;
  const auto l=base_ui::layout(b);
  const auto first=base_ui::action_box(l,0,3,true,true);
  assert(first.x==486&&first.y==84&&first.width==94&&first.height==48);
 }
 {Board b;b.w=1024;b.h=600;b.pointer=true;
  const auto l=base_ui::layout(b);
  const auto first=base_ui::action_box(l,0,2,true);
  const auto back=base_ui::action_box(l,1,2,true);
  assert(first.x==16&&first.y==544&&first.width==488&&first.height==48);
  assert(back.x==520&&back.y==first.y&&back.width==first.width&&back.height==first.height);
  const auto wide=base_ui::action_box(l,0,4,true,true);
  assert(wide.x==621&&wide.y==84&&wide.width==85&&wide.height==48);
 }
 for(int h:{32,64}){
  const auto l=base_ui::layout(h==32?128:64,h,false,false);
  const auto first=base_ui::action_box(l,0,2),last=base_ui::action_box(l,1,2);
  assert(first.x==2&&last.x+last.width==l.width-2);
  assert(first.y==(h==32?16:46)&&first.y==last.y);
  assert(last.x-first.x-first.width==(h==32?1:2));
 }
 {Board b;b.w=b.h=128;
  base_ui::ActionLabel buttons[2];
  strcpy(buttons[0].text,"检查登记");strcpy(buttons[1].text,"返回");
  base_ui::render_actions(b,"登记设备","123456","社区 → 我的设备 → 登记设备",
                          "检查登记中…",buttons,2,0,false,false,nullptr,-1,
                          nullptr,0,base_ui::TaskView::None,false,nullptr,
                          nullptr,false,true);
  std::string shown;
  for(const auto& draw:b.draws)shown+=draw.text;
  assert(shown.find("123456")!=std::string::npos&&shown.find("登记设备",shown.find("123456"))!=std::string::npos);
 }
 {Board b;b.w=b.h=240;b.round=true;
  const auto l=base_ui::layout(b);
  const auto first=base_ui::action_box(l,0,2),last=base_ui::action_box(l,1,2);
  assert(first.x==38&&last.x+last.width==202);
  assert(first.y==178&&first.y==last.y&&first.height==24);
  base_ui::ActionLabel buttons[]={{"Retry"},{"Cancel"}};
  base_ui::render_actions(b,"Register","123456",nullptr,nullptr,buttons,2,0,false);
  bool code=false;
  for(const auto& d:b.draws) {
   if(d.text==b.hint)assert(d.y>=first.y+first.height);
   if(d.text=="123456")code=d.y+d.height<=first.y;
  }
  assert(code);
 }
 {Board b;b.w=480;b.h=320;b.pointer=true;
  base_ui::InfoField fields[]={{"Base","2.5.3"},{"Network","Connected"}};
  base_ui::ActionLabel actions[]={{"Back"}};
  base_ui::render_actions(b,"System information",nullptr,nullptr,nullptr,actions,1,-1,
                          false,false,nullptr,-1,fields,2);
  int values=0;
  for(const auto& d:b.draws)if(d.text=="2.5.3"||d.text=="Connected"){
   assert(d.height==heading_font::height(16));
   ++values;
  }
  assert(values==2);
 }
 for(const int w:{320,480}){
  Board b;b.w=w;b.h=w==320?240:320;
  const auto l=base_ui::layout(b);
  base_ui::ActionLabel actions[]={{"重试下载"},{"取消安装"},{"选择清理应用"},{"返回"}};
  const int size=base_ui::action_row_caption(actions,4,l.type().caption,
         [&](int i){return base_ui::action_box(l,i,4);});
  assert(w==320?size<=12:size==l.type().caption);
  for(int i=0;i<4;++i)assert(base_ui::action_label_fit(base_ui::action_box(l,i,4),actions[i].text,size).fits);
  base_ui::render_actions(b,"安装暂停","App",nullptr,nullptr,actions,4,0,false,false,
                          nullptr,-1,nullptr,0,base_ui::TaskView::Result);
  int labels=0;
  for(const auto& d:b.draws)for(const auto& action:actions)if(d.text==action.text){
   assert(d.height==(size==12?text_metrics::height(action.text):heading_font::height(size)));
   ++labels;
  }
  assert(labels==4);
 }
 for(const int w:{480,800}){
  Board b;b.w=w;b.h=w==480?320:480;b.pointer=true;
  const auto l=base_ui::layout(b);
  base_ui::ActionLabel actions[]={{"Open"},{"Remove"}};
  const auto reader=base_ui::detail_reader_layout(l,2,"v2.5.3",false,true,"Details");
  const auto link=reader.link;
  assert(reader.target.x<link.x&&reader.target.contains(link.x+link.width-1,link.y+link.height-1));
  assert(reader.target.x>l.x+l.spacing()&&reader.target.height<=link.height+l.spacing());
  const int right=base_ui::wide_detail(l)?base_ui::action_box(l,0,2,true,true).x-3*l.spacing()
                                        :l.x+l.width-2*l.spacing();
  assert(reader.target.x+reader.target.width==right);
  base_ui::render_actions(b,"Client","v2.5.3","Summary",nullptr,actions,2,-1,false,
                          true,nullptr,-1,nullptr,0,base_ui::TaskView::None,false,
                          nullptr,"Details",true);
  bool rendered=false;
  for(const auto& d:b.draws)if(d.text=="Details") {
   rendered=link.contains(d.x,d.y)&&link.contains(d.x+d.width-1,d.y+d.height-1);
   assert(d.height==heading_font::height(l.type().caption));
  }
  assert(rendered);
  assert(std::any_of(b.rounded.begin(),b.rounded.end(),[&](const Shape& shape){
   const auto box=reader.target;
   return shape.x==box.x&&shape.y==box.y&&shape.width==box.width&&shape.height==box.height&&
          shape.color==base_ui::palette(false).selected;
  }));
  base_ui::render_actions(b,"Register","123456","Community",nullptr,actions,2,0,false,
                          false,nullptr,-1,nullptr,0,base_ui::TaskView::None,false,
                          nullptr,nullptr,false,true);
  bool code=false,guide=false;
  for(const auto& d:b.draws) {
   if(d.text=="123456") {
    code=true;
    assert(d.height==heading_font::height(l.type().title));
    assert(abs(2*d.x+d.width-b.w)<=1);
   }
   if(d.text=="Community")guide=code&&d.height==heading_font::height(l.type().body);
  }
  assert(code&&guide);
 }
 for(auto s:{__SURFACES__}){
  Board b;b.w=s.w;b.h=s.h;b.round=s.round;b.pointer=s.pointer;b.inset=s.inset;b.animated=s.animated;
  auto l=base_ui::layout(b);assert(l.items.header+l.items.count*l.items.row+l.items.footer==l.height);
  if (b.pointer) {
   using base_ui::PointerAction;
   const auto back=base_ui::message_back_box(l);
   const int right=back.x+back.width,bottom=back.y+back.height;
   const int mid_x=back.x+back.width/2,mid_y=back.y+back.height/2;
   assert(back.width>0&&back.height>0);
   assert(base_ui::provisioning_back({PointerAction::Back,0,0},back));
   assert(!base_ui::provisioning_back({PointerAction::Next,mid_x,mid_y},back));
   assert(!base_ui::provisioning_back({PointerAction::None,mid_x,mid_y},back));
   for(const auto &point:{std::pair{back.x,mid_y},{right-1,mid_y},{mid_x,back.y},{mid_x,bottom-1}})
    assert(base_ui::provisioning_back({PointerAction::Tap,point.first,point.second},back));
   for(const auto &point:{std::pair{back.x-1,mid_y},{right,mid_y},{mid_x,back.y-1},{mid_x,bottom}})
    assert(!base_ui::provisioning_back({PointerAction::Tap,point.first,point.second},back));
   const int pages=base_ui::wifi_setup(b,"XiaoKe-1234","Connect your phone","",true,0,false);
   for(int part=0;part<pages;++part){
    base_ui::wifi_setup(b,"XiaoKe-1234","Connect your phone","",true,part,true);
    auto label=std::find_if(b.draws.begin(),b.draws.end(),[](const Draw &draw){return draw.text=="BACK";});
    assert(label!=b.draws.end());
    assert(back.contains(label->x,label->y));
    assert(back.contains(label->x+label->width-1,label->y+label->height-1));
   }
  }
  for(bool notice:{false,true}){
   const auto catalog=base_ui::catalog_layout(l,b,notice ? "Offline" : nullptr);
   assert(catalog.items.footer>=0);
  }
  for(int i=0;i<l.capacity();++i){
   auto cell=l.item_box(i,l.capacity(),b.MonochromeDisplay(),b.pointer);
   assert(l.row_at(cell.x,cell.y,2,l.capacity()+2,b.MonochromeDisplay(),b.pointer)==i+2);
   assert(l.row_at(cell.x+cell.width-1,cell.y+cell.height-1,2,l.capacity()+2,b.MonochromeDisplay(),b.pointer)==i+2);
  }
  for(int focus:{0,1}){
   base_ui::ActionLabel buttons[]={{"Retry"},{"Cancel"}};
   base_ui::render_actions(b,"Installing","App",nullptr,"42%",buttons,2,focus,false,false,
                           nullptr,42,nullptr,0,base_ui::TaskView::Running);
   check(b);
   int appearances=0;
   for(const auto &d:b.draws)if(d.text.find("42%")!=std::string::npos)++appearances;
   assert(appearances==1);
   if(!b.rings.empty()){
    assert(b.rings.size()==1);
    const auto ring=b.rings.front();
    assert(abs(2*ring.x+ring.width-(2*l.x+l.width))<=1);
    assert(ring.y>=l.y+l.items.header);
    for(const auto& d:b.draws)if(d.text=="App"||d.text=="42%"){
     if(d.text=="App")assert(d.y>=ring.y+ring.height);
     else assert(d.y>=ring.y&&d.y+d.height<=ring.y+ring.height);
      assert(d.y+d.height<=base_ui::action_box(l,0,2,b.pointer&&b.round).y);
     assert(abs(2*d.x+d.width-(2*l.x+l.width))<=1);
    }
   }
   for(int i=0;i<2;++i){
    const bool footer=b.pointer&&b.round;
    auto box=base_ui::action_box(l,i,2,footer);
    assert(box.y==base_ui::action_box(l,1-i,2,footer).y);
    assert(!box.contains(base_ui::action_box(l,1-i,2,footer).x,box.y));
    bool shown=false;for(auto&d:b.draws)if(d.text==buttons[i].text)shown|=box.contains(d.x,d.y);
    if(!shown)fprintf(stderr,"Missing action %s on %dx%d in a %dx%d box\n",buttons[i].text,s.w,s.h,box.width,box.height);
    assert(shown);
   }
   for(const char* phase:{__STATUSES__}){
    base_ui::render_actions(b,"Installing","Element Atlas",nullptr,phase,buttons,2,focus,false,false,
                            nullptr,-1,nullptr,0,base_ui::TaskView::Running);
    check(b);
   }
  }
  for(const char*name:{"Xiaozhi","中文应用","日本語アプリ"}){
   b.hint=std::string(name)=="Xiaozhi"?"Up/down: choose; confirm: open":std::string(name)=="日本語アプリ"?"上下で選択、決定で開く、ダブルクリックで戻る":"上下键选择；确认键打开；双击返回，长按对话";
   l=base_ui::layout(b);std::string expected_hint=base_ui::navigation_hint(b,false);
   base_ui::render(b,"小壳","",0,8,0,[&](int,base_ui::Row*r){snprintf(r->title,sizeof(r->title),"%s",name);snprintf(r->subtitle,sizeof(r->subtitle),"v2.5.3 / 已安装");r->selected=true;});check(b);
   const bool cards=l.draws_cards(b.MonochromeDisplay());
   const auto row=cards?l.item_box(0,8,b.MonochromeDisplay(),b.pointer):l.cell(0);
   gaps(b,row.x+(cards?l.spacing():5),row.y+(cards?0:1),row.height-(cards?0:2),true);
   if(!b.animated){std::string shown;for(auto &d:b.draws)if(d.y>=l.y+l.height-l.items.footer)shown+=d.text;assert(shown==expected_hint);assert(!base_ui::animate_footer(b));}
   for(int frame=0;frame<64;++frame){
    b.draws.clear();test_time+=100000;base_ui::animate_footer(b);
    for(auto &d:b.draws){assert(d.x>=l.x&&d.x+d.width<=l.x+l.width);assert(d.y>=l.y&&d.y+d.height<=l.y+l.height);}
   }
   base_ui::message(b,"连接Wi-Fi","连接中…","","","");check(b);
   base_ui::message(b,"网络设置","XiaoKe-1234","192.168.4.1","请用手机连接热点","返回：离线使用");check(b);
   for(const char*label:{"打开","安装应用","移除"}){
    base_ui::ActionLabel button;
    strcpy(button.text,label);
    base_ui::render_actions(b,name,nullptr,"应用简介与版本信息","",&button,1,0,false,true,b.HasPointer()&&l.width>=96?"收藏":nullptr);check(b);
    bool body=false,action=false;
    for(auto&d:b.draws){body|=d.text.find("应用简介")!=std::string::npos;action|=d.text==label;}
    assert((body||l.height<=40)&&action);
   }
  }
 }
 {
  Board b;b.w=480;b.h=320;b.pointer=true;
  const auto l=base_ui::layout(b);
  const auto box=base_ui::action_box(l,0,1,b.pointer);
  const auto colors=base_ui::palette(false);
  base_ui::render(b,"Apps","",0,2,0,[](int i,base_ui::Row*r){
   strcpy(r->title,i?"Snake":"Timer");
   r->selected=i==0;
  });
  assert(b.rounded.size()==2);
  for(const auto& card:b.rounded){
   const int bottom=card.y+card.height;
   assert(std::none_of(b.rects.begin(),b.rects.end(),[&](const Shape& edge){
    return edge.x>=card.x&&edge.x+edge.width<=card.x+card.width&&
           (edge.y==card.y||(edge.y>=bottom-1&&edge.y<=bottom+1));
   }));
  }
  for(auto style:{base_ui::ActionStyle::Primary,base_ui::ActionStyle::Secondary,
                  base_ui::ActionStyle::Back,base_ui::ActionStyle::Cancel}){
   b.DisplayClear(colors.background);
   base_ui::draw_action(b,box,"Action",style,colors,false);
   assert(b.rounded.size()==1&&b.rounded[0].color==base_ui::rgb565(0xd8d8dc));
  }
  b.DisplayClear(colors.background);
  base_ui::ActionLabel button{"Remove",base_ui::ActionStyle::Destructive};
  base_ui::draw_action(b,box,button.text,button.style,colors,false);
  assert(b.rounded.size()==1&&b.rounded[0].color==colors.destructive_surface);
  b.DisplayClear(colors.background);
  base_ui::draw_action(b,box,"Confirm remove",base_ui::ActionStyle::ConfirmRemove,colors,false);
  assert(b.rounded.size()==1&&b.rounded[0].color==colors.confirmation_surface);
  b.DisplayClear(colors.background);
  base_ui::draw_action(b,box,button.text,button.style,colors,true);
  assert(b.rounded.size()==1&&b.rounded[0].color==colors.danger_fill);
  assert(b.rects.empty());
  b.DisplayClear(colors.background);
  button.style=base_ui::ActionStyle::Primary;
  base_ui::draw_action(b,box,button.text,button.style,colors,true);
  assert(b.rounded.size()==1&&b.rounded[0].color==colors.primary);
  assert(b.rects.empty());
  b.DisplayClear(colors.background);
  button.style=base_ui::ActionStyle::Cancel;
  base_ui::draw_action(b,box,button.text,button.style,colors,true);
  assert(b.rounded.size()==1&&b.rounded[0].color==colors.primary);
  assert(b.rects.empty());
  base_ui::render_actions(b,"Installing","App",nullptr,"Downloading",&button,1,0,
                          false,false,nullptr,-1,nullptr,0,base_ui::TaskView::Running);
  assert(b.rings.size()==1);
  const auto ring=b.rings.front();
  assert(2*ring.x+ring.width==2*l.x+l.width);
  const auto type=l.type();
  const int copy=base_ui::styled_height(type.body)+base_ui::styled_height(type.caption)+3*type.gap;
  const int header_bottom=base_ui::status_header_bottom(base_ui::page_header(b));
  assert(abs(1000*(ring.y-header_bottom)+382*(ring.height+copy)-382*(b.h-header_bottom))<=1000);
  base_ui::render_actions(b,"Installing","App",nullptr,"Waiting to resume installation",&button,1,0,
                          false,false,nullptr,-1,nullptr,0,base_ui::TaskView::Running,false,nullptr,nullptr,
                          false,false,false,&l,true);
  assert(b.rings.size()==1&&b.last_ring_percent==100&&!base_ui::activity.visible);
  for(const auto& draw:b.draws)assert(draw.text.find('%')==std::string::npos);
  base_ui::render_actions(b,"Remove","App",nullptr,"Please wait",nullptr,0,-1,
                          false,false,nullptr,-1,nullptr,0,base_ui::TaskView::Running);
  assert(b.rings.size()==1);
  const auto wait=std::find_if(b.draws.begin(),b.draws.end(),[](const Draw& d){return d.text=="Please wait";});
  assert(wait!=b.draws.end()&&abs(2*wait->x+wait->width-2*l.x-l.width)<=1);
  assert(wait->y>b.rings[0].y&&wait->y<3*b.h/4);
 }
 {Board b;b.w=96;b.h=80;
  base_ui::render_actions(b,"Installing","App","Share Wi-Fi","Verifying the local installation package",
                          nullptr,0,-1,false,false,nullptr,42,nullptr,0,base_ui::TaskView::Running);
  const auto text=[&](const char* value){
   return std::find_if(b.draws.begin(),b.draws.end(),[&](const Draw& d){return d.text==value;});
  };
  const auto app=text("App"), note=text("Share Wi-Fi"), percent=text("42%");
  assert(b.rings.empty()&&app!=b.draws.end()&&note!=b.draws.end()&&percent!=b.draws.end());
  assert(app->y+app->height<=note->y&&note->y+note->height<=percent->y);
 }
 {Board b;b.w=b.h=240;
  const auto l=base_ui::layout(b);
  const base_ui::ActionLabel buttons[]={{"Keep app",base_ui::ActionStyle::Primary},
                                        {"Confirm remove",base_ui::ActionStyle::ConfirmRemove}};
  base_ui::render_actions(b,"Remove","Snake · 2.5.2","Play offline",nullptr,buttons,2,0,
                          false,false,nullptr,-1,nullptr,0,base_ui::TaskView::Confirmation);
  assert(b.rings.empty());
  const auto text=[&](const char* value)->const Draw& {
   const auto draw=std::find_if(b.draws.begin(),b.draws.end(),[&](const Draw& d){return d.text==value;});
   assert(draw!=b.draws.end());
   return *draw;
  };
  const auto& identity=text("Snake · 2.5.2");
  const auto& summary=text("Play offline");
  assert(abs(2*identity.x+identity.width-b.w)<=1);
  assert(abs(2*summary.x+summary.width-b.w)<=1);
  assert(identity.y>=l.items.header&&summary.y>=identity.y+identity.height);
  assert(summary.y+summary.height<base_ui::action_box(l,0,2).y);
  for(int i=0;i<2;++i){
   const auto& action=text(buttons[i].text);
   const auto hit=base_ui::action_box(l,i,2);
   assert(hit.contains(action.x,action.y));
   assert(hit.contains(action.x+action.width-1,action.y+action.height-1));
  }
 }
 {Board b;b.w=320;b.h=480;
  for(int height:{8,18,26,46,60,100})for(int page=0;page<5;++page){
   test_time=page*2000000LL;b.draws.clear();
   const base_ui::TextLine rows[]={{"ASCII",0xffff},{"中文English",0xffff},{"日本語",0xffff}};
   if(base_ui::text_group(b,0,3,300,height,rows))gaps(b,0,3,height);else assert(b.draws.empty());
   b.draws.clear();const base_ui::TextLine empty[]={{"",0xffff},{"Xiaozhi",0xffff},{nullptr,0xffff}};
   assert(base_ui::text_group(b,0,3,300,height,empty));gaps(b,0,3,height);
  }
 }
 {Board b;b.w=240;b.h=320;const char*description="A longer application summary wraps over several lines, keeps its preview static, and preserves this end-marker.";
  base_ui::render(b,"Small shell","",0,1,0,[&](int,base_ui::Row*r){strcpy(r->title,"Example");strcpy(r->subtitle,description);r->selected=true;});
  auto l=base_ui::layout(b);int descriptions=0;bool ellipsis=false;
  for(auto&d:b.draws)if(d.y>=l.items.header && d.y<l.items.header+l.items.row){if(d.text!="Example"){++descriptions;ellipsis|=d.text.size()>=3&&d.text.substr(d.text.size()-3)=="...";}}
  assert(descriptions==2 && ellipsis);gaps(b,l.x+3*l.spacing(),l.y+l.items.header+2,l.items.row-4,true);
  for(auto&m:base_ui::line_marquees)assert(m.y<l.items.header || m.y>=l.items.header+l.items.row);
  bool end_visible=false;
  base_ui::read_text(b,"Example",description,0);
  for(int offset=0;offset<=base_ui::reading_limit();++offset){base_ui::read_text(b,"Example",description,offset);for(auto&d:b.draws)if(d.text.find("end-marker")!=std::string::npos)end_visible=true;}
  assert(end_visible);b.animated=false;base_ui::read_text(b,"Example",description,0);assert(!base_ui::animate_footer(b));
 }
 {Board b;b.w=160;b.h=240;b.pointer=true;
  base_ui::read_text(b,"App","Description",0,false);bool up=false,mic=false;for(auto&d:b.draws){up|=d.text=="UP";mic|=d.text=="HOLD MIC";}assert(!up&&!mic);
  base_ui::read_text(b,"App","Description",0,true);mic=false;for(auto&d:b.draws)mic|=d.text=="HOLD MIC";assert(mic);
 }
 {
  for(int round:{0,1}) {
   Board b;b.w=round?360:241;b.h=round?360:320;b.pointer=true;b.round=round;
   auto l=base_ui::layout(b);
   assert(base_ui::touch_toolbar(l));
   const auto back=base_ui::touch_back_box(l);
   const auto header=l.span(l.y,l.items.header);
   assert(back.contains(header.x,l.y));
   const auto list=base_ui::catalog_layout(l,b,nullptr,true,true);
   const auto mic=base_ui::touch_list_voice_box(list);
   assert(mic.y>=list.y+list.height-list.items.footer);
   for(bool voice:{false,true}){
    const auto current=base_ui::catalog_layout(l,b,nullptr,true,voice);
    base_ui::render(b,"Apps","",0,1,0,[](int,base_ui::Row*r){strcpy(r->title,"Test app");},
                    voice,1,true,1,true,false,nullptr,&current);
    int shown=0;
    for(const auto& d:b.draws){
     assert(d.text!="UP"&&d.text!="DOWN"&&d.text!="Confirm"&&d.text!="BACK");
     if(d.text=="Voice apps")shown+=mic.contains(d.x,d.y);
    }
    assert(shown==int(voice));
   }
   base_ui::read_text(b,"App","Description",0,true);
   int voice=0;
   const auto voice_box=base_ui::touch_voice_box(l);
   for(const auto &d:b.draws) {
    assert(d.text!="BOOT"&&d.text!="UP"&&d.text!="DOWN");
    if(d.text!="HOLD MIC")continue;
    ++voice;
    assert(voice_box.contains(d.x,d.y));
   }
   assert(voice==1);
   base_ui::ActionLabel options[]={{"Keep app",base_ui::ActionStyle::Cancel},
                                   {"Confirm remove",base_ui::ActionStyle::ConfirmRemove}};
   base_ui::render_remove_dialog(b,"Remove","App","Please wait",options,-1);
   const auto dialog=base_ui::remove_dialog(l);
   assert(b.rects.size()==1&&b.rects.front().height==1);
   assert(b.rects.front().y==base_ui::remove_action_box(l,0).y-l.type().gap);
   assert(dialog.contains(b.rects.front().x,b.rects.front().y));
   bool waiting=false;
   for(const auto& d:b.draws) waiting|=d.text=="Please wait";
   assert(waiting);
   for(int i=0;i<2;++i){
    const auto box=base_ui::remove_action_box(l,i);
    assert(dialog.contains(box.x,box.y));
    bool shown=false;for(const auto& d:b.draws)
     if(d.text==options[i].text)shown=box.contains(d.x,d.y);
    assert(shown);
   }
  }
 }
 {Board b;b.w=b.h=240;b.round=b.pointer=true;
  const auto l=base_ui::layout(b);
  assert(l.y==24&&l.height==192&&l.capacity()==3);
  const auto top=l.span(l.y,l.items.header);
  assert(top.width>=132&&l.cell(0).width>=180);
  for(int i=1;i<l.capacity();++i)
   assert(l.cell(i).x==l.cell(0).x&&l.cell(i).width==l.cell(0).width);
  const auto footer=base_ui::compact_footer_slot(l,2);
  assert(footer.y+footer.height==206&&footer.width>=46);
  for(int i=0;i<2;++i){
   const auto slot=base_ui::compact_footer_slot(l,i);
   assert(slot.y==footer.y&&slot.height==footer.height);
  }
  base_ui::draw_touch_footer(b,l,true);
  assert(b.rounded.size()==1);
  assert(b.rounded[0].height==footer.height);
  assert(b.draws.size()==1&&b.draws[0].text=="HOLD MIC");
  const auto voice=base_ui::touch_voice_box(l);
  assert(voice.contains(b.draws[0].x,b.draws[0].y));
  assert(l.row_at(0,l.cell(0).y,0,3,false,true)==-1);
  for(int i=0;i<4;++i){
   const auto a=base_ui::action_box(l,i,4);
   const auto band=l.span(a.y,a.height);
   assert(band.contains(a.x,a.y)&&band.contains(a.x+a.width-1,a.y+a.height-1));
  }
 }
 {Board b;b.w=b.h=466;b.round=b.pointer=true;
  const auto l=base_ui::layout(b);
  assert(l.type().caption>12);
  base_ui::draw_touch_footer(b,l,true);
  assert(b.draws.size()==1&&b.draws[0].text=="HOLD MIC");
  assert(b.draws[0].height==heading_font::height(l.type().caption));
 }
 {Board b;b.w=172;b.h=640;b.pointer=true;
  const auto l=base_ui::layout(b);
  const auto voice=base_ui::touch_voice_box(l);
  const auto back=base_ui::message_back_box(l);
  assert(voice.width>0&&voice.y>=l.y+l.height-l.items.footer);
  base_ui::message(b,"Network","Access point","192.168.4.1","Connect your phone","",true);
  bool shown=false;for(auto&d:b.draws)if(d.text=="BACK")shown=back.contains(d.x,d.y);
  assert(shown&&!back.contains(l.x,back.y));
 }
 {Board b;b.w=480;b.h=320;b.pointer=true;
  const auto l=base_ui::layout(b);
  assert(base_ui::wifi_setup(b,"XiaoKe-1234","Connect your phone","",true)==1);
  int native_values=0;
  for(const auto& draw:b.draws)if(draw.text=="XiaoKe-1234"||draw.text=="192.168.4.1"){
   assert(draw.height==heading_font::height(l.type().body));
   ++native_values;
  }
  assert(native_values==2);
  b.w=b.h=64;b.pointer=false;
  int pages=base_ui::wifi_setup(b,"XiaoKe-1234","Connect your phone","",true,0,false);
  assert(pages>1);
  std::string values;
  for(int i=0;i<pages;++i){
   assert(base_ui::wifi_setup(b,"XiaoKe-1234","Connect your phone","",true,i)==pages);
   for(const auto& draw:b.draws)if(draw.text!="WIFI SETUP"&&draw.text!="BACK"&&draw.y>=14&&draw.y<44)
    values+=draw.text;
  }
  assert(values.find("XiaoKe-1234")!=std::string::npos&&values.find("192.168.4.1")!=std::string::npos);
 }
 {Board b;b.w=480;b.h=320;b.pointer=true;
  assert(base_ui::status_group_top({0,30,240,174},20,240,30)==102);
  assert(base_ui::status_group_top({0,30,240,144},20,240,30)==102);
  assert(base_ui::status_group_top({0,30,240,70},20,240,30)==80);
  assert(base_ui::status_group_top({0,36,240,168},20,240,36)==106);
  assert(base_ui::status_group_top({0,30,240,174},20,240,26)==100);
  assert(base_ui::status_group_top({0,105,240,80},20,240,26)==105);
  assert(base_ui::status_group_top({0,0,128,16},12,32,0)==4);
  const int header_bottom=base_ui::status_header_bottom(base_ui::page_header(b));
  const int content_anchor=header_bottom+((b.h-header_bottom)*382+500)/1000;
  for(bool loading:{false,true}){
   base_ui::render(b,"Apps","",0,1,0,[](int,base_ui::Row*r){
     strcpy(r->title,"No apps");r->interactive=false;
   },false,0,true,0,true,loading);
   const auto activity=base_ui::activity;
   assert(activity.visible==loading);
   int matches=0;
   for(const auto& d:b.draws)if(d.text=="No apps"){
    ++matches;
    assert(abs(2*d.x+d.width-b.w)<=1);
    if(loading) assert(d.y>=activity.y+base_ui::ActivityIndicator::size);
    else assert(abs(d.y+(d.height*382+500)/1000-content_anchor)<=1);
   }
   assert(matches==1);
   test_time+=125000;
   assert(base_ui::animate_footer(b)==loading);
  }
  b.animated=false;
  base_ui::render(b,"Apps","",0,1,0,[](int,base_ui::Row*r){
    strcpy(r->title,"Loading");r->interactive=false;
  },false,0,true,0,true,true);
  assert(!base_ui::activity.visible);
 }
 {Board b;b.w=b.h=240;b.round=b.pointer=true;
  const auto layout=base_ui::layout(b);
  const auto target=base_ui::touch_back_box(layout,true);
  base_ui::ActionLabel actions[2]={{"Keep app",base_ui::ActionStyle::Primary},
                                  {"Confirm remove",base_ui::ActionStyle::ConfirmRemove}};
  for(const char* title:{"Remove","Update app"}){
   base_ui::render_actions(b,title,"App",nullptr,nullptr,actions,2,-1,false,
                           false,nullptr,-1,nullptr,0,base_ui::TaskView::Confirmation);
   const auto label=std::find_if(b.draws.begin(),b.draws.end(),[&](const auto& d){return d.text==title;});
   assert(label!=b.draws.end());
   int top=b.h,bottom=0;
   for(const auto& rect:b.rects)if(rect.color==base_ui::display_palette(b).accent&&rect.width==2&&rect.height==1){
    assert(target.contains(rect.x,rect.y)&&target.contains(rect.x+1,rect.y));
    top=std::min(top,rect.y);bottom=std::max(bottom,rect.y+rect.height);
   }
   assert(bottom-top==11&&abs(top+bottom-(2*label->y+label->height))<=1);
  }
 }
 for(const auto& [w,h,round,touch] : {std::tuple{128,32,false,false}, {240,240,false,false},
                                        {240,240,true,true}, {480,320,false,true}}){
  Board b;b.w=w;b.h=h;b.round=round;b.pointer=touch;
  const auto layout=base_ui::layout(b);
  const auto full=base_ui::cleanup_layout(base_ui::catalog_layout(layout,b,nullptr,false,touch));
  const auto failed=base_ui::cleanup_layout(base_ui::catalog_layout(layout,b,"Cannot remove app",false,touch));
  const auto target=base_ui::cleanup_control_box(full,touch);
  assert(target.y==base_ui::cleanup_control_box(failed,touch).y);
  assert(full.y+full.height-full.items.footer<=target.y);
  assert(failed.y+failed.height-failed.items.footer<=target.y);
  for(const int apps:{0,1,3}){
   base_ui::render(b,"Free space","",apps,1+std::max(1,apps),0,[&](int i,base_ui::Row* row){
    const bool back=i==std::max(1,apps);
    strcpy(row->title,back?"Back":apps?"App":"No apps");
    row->selected=back;row->interactive=back||apps;row->placeholder=!apps&&!back;
   },touch,apps,false,0,true,false,nullptr,&full);
   const auto back=std::find_if(b.draws.begin(),b.draws.end(),[](const auto& d){return d.text=="Back";});
   assert(back!=b.draws.end()&&target.contains(back->x,back->y));
  }
 }
 {Board b;b.w=b.h=240;
  const auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  assert(l.reference_list);
  const auto verify_inventory=[&](int count,int focus,int position,const char*expected){
   b.draws.clear();
   base_ui::render(b,"小壳","",focus,std::max(1,count)+1,focus/l.capacity()*l.capacity(),
                   [&](int i,base_ui::Row*r){strcpy(r->title,i<count?"App":"Network");},
                   false,count,true,position,true,false,nullptr,&l);
   const auto counter=std::find_if(b.draws.begin(),b.draws.end(),[&](const Draw&d){
     return d.text.find('/')!=std::string::npos&&d.y<l.items.header;
   });
   if(expected) assert(counter!=b.draws.end()&&counter->text==expected);
   else assert(counter==b.draws.end());
  };
  verify_inventory(0,0,0,"0/0");
  verify_inventory(1,0,1,"1/1");
  verify_inventory(2,1,2,"2/2");
  verify_inventory(2,2,0,nullptr);
  verify_inventory(-2,0,0,"-/-");
  verify_inventory(-1,0,0,nullptr);
  const int last=l.capacity()+1;
  const std::string final_item=std::to_string(last)+"/"+std::to_string(last);
  verify_inventory(last,last-1,last,final_item.c_str());
 }
 {Board b;b.w=b.h=240;
  setenv("XIAOKE_PREVIEW_SCREEN_CLASS","medium",1);
  auto l=base_ui::catalog_layout(base_ui::layout(b),b,nullptr,true);
  assert(base_ui::show_column_key_hint(b,true)&&l.capacity()==4);
  const char* names[]={"Xiaozhi","COIL ENERGY","Hex Connect","Tally Counter"};
  const std::string key_hint=base_ui::column_key_hint(b);
  const auto render=[&]{
   base_ui::render(b,"小壳","",3,4,0,[&](int i,base_ui::Row*r){
     strcpy(r->title,names[i]);r->app=true;r->selected=i==3;
   },false,4,true,4,true,false,nullptr,&l);
  };
  const auto find=[&](const std::string&text){
   return std::find_if(b.draws.begin(),b.draws.end(),[&](const Draw&d){return d.text==text;});
  };
  render();
  assert(find(key_hint)!=b.draws.end()&&find("4/4")!=b.draws.end());
  std::vector<int> positions;
  for(const char*name:names){
   const auto item=find(name);assert(item!=b.draws.end());
   assert(item->y+item->height<=b.h-base_ui::kNoticeFooterHeight);
   positions.push_back(item->y);
  }
  l.footer_notice="Listening";
  l.notice_replaces_navigation=true;
  render();
  assert(find(key_hint)==b.draws.end()&&find("4/4")!=b.draws.end());
  const auto status=find("Listening");
  assert(status!=b.draws.end()&&status->y>=b.h-base_ui::kNoticeFooterHeight);
  for(int i=0;i<4;++i){const auto item=find(names[i]);assert(item!=b.draws.end()&&item->y==positions[i]);}
  const std::string first="搜到两款小智，原版和瘦身版都支持语音聊天。要打开已安装的应用，请说出名字。";
  const std::string extended=first+" 也可以说打开第一项。";
  test_time=0;
  l.footer_notice=first.c_str();
  render();
  const auto footer=std::find_if(base_ui::line_marquees.begin(),base_ui::line_marquees.end(),
   [&](const auto& line){return std::string(line.text)==first;});
  assert(footer!=base_ui::line_marquees.end());
  assert(footer->y>=b.h-base_ui::kNoticeFooterHeight&&footer->y+footer->height<=b.h);
  test_time=1100000;
  assert(base_ui::animate_footer(b)&&footer->last==1);
  l.footer_notice=extended.c_str();
  test_time=1300000;
  render();
  const auto continued=std::find_if(base_ui::line_marquees.begin(),base_ui::line_marquees.end(),
   [&](const auto& line){return std::string(line.text)==extended;});
  assert(continued!=base_ui::line_marquees.end()&&continued->last==3);
  test_time=(continued->span+continued->kGap)*continued->kPixelUs+continued->kInitialHoldUs;
  assert(base_ui::animate_footer(b)&&continued->last==0);
  b.animated=false;
  render();
  assert(base_ui::line_marquees.empty());
  unsetenv("XIAOKE_PREVIEW_SCREEN_CLASS");
 }
 {Board b;b.w=b.h=466;b.round=true;
  auto l=base_ui::layout(b);
  l.footer_notice="Listening";
  l.notice_replaces_navigation=true;
  const auto colors=base_ui::display_palette(b);
  base_ui::draw_footer_notice(b,l,colors);
  assert(b.draws.size()==1);
  const auto home=b.draws.front();
  b.draws.clear();
  l.notice_replaces_navigation=false;
  l.height-=base_ui::kNoticeFooterHeight;
  base_ui::draw_footer_notice(b,l,colors);
  assert(b.draws.size()==1);
  const auto detail=b.draws.front();
  assert(home.x==detail.x&&home.y==detail.y&&home.width==detail.width&&home.height==detail.height);
 }
 {Board b;b.w=160;b.h=80;
  for(const auto& pair:{std::pair<int,int>{0,0},{1,1},{137,9},{-2,-1}}){
   base_ui::render(b,"小壳","",0,1,0,[&](int,base_ui::Row*r){strcpy(r->title,"App");},false,pair.first,false,pair.second);
   const std::string expected=pair.first==-2?"-/-":pair.first==0?"0/0":std::to_string(pair.second)+"/"+std::to_string(pair.first);
   bool found=false;for(auto&d:b.draws)if(d.text==expected&&d.y<16)found=true;assert(found);
  }
 }
 for(auto surface:{Surface{128,32,0,0,0},Surface{128,40,0,0,0},Surface{128,64,0,0,0},Surface{160,80,0,0,0}}){
  Board b;b.w=surface.w;b.h=surface.h;
  for(const char*text:{"1/8","ASCII only","中文English","日本語"}){
   for(int height:{12,14,16,24}){
    for(int page=0;page<8;++page){test_time=page*2000000LL;b.draws.clear();base_ui::text_in(b,0,0,24,height,text,0xffff);
     if(!b.draws.empty()){auto d=b.draws[0];assert(d.y==(height-d.height)/2);}
    }
   }
  }
 }
}
'''
   (p/'test.cc').write_text(code.replace('__SURFACES__',','.join(cases)).replace(
    '__STATUSES__',','.join(json.dumps(phase,ensure_ascii=False) for phase in statuses)))
   compile=subprocess.run(shlex.split(os.environ.get('CXX','c++'))+['-std=c++17','-Wall','-Wextra','-Werror','-I'+str(p),'-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main/boards/common'),'-I'+str(ROOT/'main/boards/m5stack/cardputer-adv'),str(p/'test.cc'),'-x','c++',str(ROOT/'main/ui/qr/qrcodegen.c'),'-o',str(p/'test')],capture_output=True,text=True)
   self.assertEqual(compile.returncode,0,compile.stderr);subprocess.run([str(p/'test')],check=True)
