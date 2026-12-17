"""Run production ManagerUI transitions with SDK I/O replaced, under ASan/UBSan."""
from pathlib import Path
import json
import os,subprocess,tempfile,unittest,shutil
from host_prefix import library_flags
from test_wifi_reconnect import station_driver
ROOT=Path(__file__).resolve().parents[2]
class TerminalUITests(unittest.TestCase):
 def test_local_apps_registration_installation_and_background_transitions(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'freertos').mkdir()
   for name in ['FreeRTOS.h','task.h','semphr.h']:(p/'freertos'/name).write_text('#include "stubs.hpp"\n')
   for name in ['AppManager.hpp','board.h','config.h','esp_app_desc.h','esp_flash.h','esp_partition.h','esp_system.h','esp_timer.h','http_client.h','i18n_strings.h','list_renderer.hpp','market_auth.h','wifi_manager.h','lan_install.h']:(p/name).write_text('#include "stubs.hpp"\n')
   (p/'stubs.hpp').write_text(r'''
#pragma once
#include <atomic>
#include <functional>
#include <vector>
#include <cassert>
#include <cstring>
#include <cstdint>
#include <string>
#include <new>
#include "boards/common/primary_button_input.hpp"
#include "manifest_parser.h"
#include "AppRegistry.hpp"
#include "InstallTask.hpp"
#include "LauncherUpdateHint.hpp"
struct Stop{};
namespace lan_install {
inline bool present=false;
inline const char *address(){return present?"192.168.1.8":"";}
inline const char *pin(){return "001101";}
}
constexpr int ESP_OK=0,pdPASS=1,portMAX_DELAY=0;
#define CONFIG_IDF_TARGET "esp32s3"
#define XIAOKE_LAYOUT_ID "layout"
#define PLATFORM_BASE_URL "https://example.test"
#define APP_PARTITION_NAME "app"
#ifndef XIAOKE_DEDICATED_BACK
#define XIAOKE_DEDICATED_BACK 0
#endif
#ifndef XIAOKE_BACK_KEY_NAME
#define XIAOKE_BACK_KEY_NAME ""
#endif
#ifndef XIAOKE_CONFIRM_KEY_NAME
#define XIAOKE_CONFIRM_KEY_NAME ""
#endif
#define pdMS_TO_TICKS(x) (x)
using SemaphoreHandle_t=void*;using TaskHandle_t=void*;
inline void* xSemaphoreCreateMutex(){return (void*)1;}
inline std::function<void()> before_lock, before_pair;
inline void xSemaphoreTake(void*,int){
 if(before_lock){
  auto run=std::move(before_lock);
  before_lock=nullptr;
  run();
 }
}
inline void xSemaphoreGive(void*){}
inline bool create_ui_worker=false,ui_worker_created=false;
inline int xTaskCreate(void(*)(void*),const char*,int,void*,int,void**handle){
 if(!create_ui_worker)return 0;
 ui_worker_created=true;*handle=(void*)1;return pdPASS;
}
inline std::function<bool()> ui_frame;
inline std::function<void()> on_removal_yield;
inline void vTaskDelay(int ms){
 if(ms==1&&on_removal_yield){on_removal_yield();return;}
 if(ms==5&&ui_frame&&ui_frame())return;
 throw Stop{};
}
inline int64_t now_us=1000000;
inline int64_t esp_timer_get_time(){return now_us;}
constexpr int ESP_RST_SW=3;
inline int reset_reason=0;
inline int esp_reset_reason(){return reset_reason;}
inline const char *i18n_text(const char*s){return s;}
inline const char *i18n_compact(const char*s){return s;}
inline const char *i18n_current_lang(){return "en";}
struct Desc{const char*version="1.2.0";};inline const Desc*esp_app_get_description(){static Desc d;return &d;}
enum class BoardButton{Up,Down,Left,Right,Ok,Back};
struct BoardPointer{int x=0,y=0;bool down=false;};
struct PrimaryButtonInput;
struct Board{
 bool connected=false,touch=false,http=false,physical_columns=true,animated=true;
 int display_height=320,display_width=320;
 bool levels[6]{},edges[6]{};
 bool pointer_valid=false;
 BoardPointer pointer_sample{};
 PrimaryButtonInput primary_buffer{};
 bool use_primary_buffer=false;
 PrimaryButtonInput up_buffer{},down_buffer{};
 bool use_direction_buffer=false;
 const char *hint="Up/down: choose; confirm: open";
 static Board&GetInstance(){static Board b;return b;}
 const char*name()const{return "board";}
 const char*PhysicalNavigationHint()const{return hint;}
 const char*PrimaryControlLabel()const{return nullptr;}
 const char*NextControlLabel()const{return nullptr;}
 bool wifi_setup_capable=true;
 bool SupportsWifiSetup()const{return wifi_setup_capable;}
 const char*NetworkSetupHint()const{return "Connect or change Wi-Fi";}
 std::function<bool()> start;
 bool NetworkConnected()const{return connected;}bool StartNetwork(){return start?start():true;}
 int network_configurations=0;
 bool ConfigureNetwork(){++network_configurations;return false;}bool SynchronizeClock(){return true;}
 uint8_t primary_source=0;
 uint8_t PrimaryButtonSource()const{return primary_source;}
 bool HasPointer()const{return touch;}bool RoundDisplay()const{return false;}bool MonochromeDisplay()const{return false;}bool NeedsHttpTransport()const{return http;}
 bool HasPhysicalColumnGesture()const{return physical_columns;}
 int DisplayHeight()const{return display_height;}
 int DisplayWidth()const{return display_width;}
 bool AllowsTextAnimation()const{return animated;}
 bool cancelled[6]{};
 bool TakeNavigationCancellation(BoardButton key){
  const bool lost=cancelled[int(key)];cancelled[int(key)]=false;return lost;
 }
 bool TakePrimaryButtonInput(PrimaryButtonInput& out){
  if(!use_primary_buffer)return false;
  out=primary_buffer;primary_buffer.count=0;return true;
 }
 void DiscardDirectionEdges(){ButtonPressed(BoardButton::Up);ButtonPressed(BoardButton::Down);}
 bool TakeDirectionButtonInput(PrimaryButtonInput&up,PrimaryButtonInput&down){
  if(!use_direction_buffer)return false;
  up=up_buffer;down=down_buffer;up_buffer.count=down_buffer.count=0;
  up_buffer.overflow=down_buffer.overflow=false;return true;
 }
 bool ReadPointer(BoardPointer& out){out=pointer_sample;return pointer_valid;}bool ButtonPressed(BoardButton b){bool v=edges[int(b)];edges[int(b)]=false;return v;}bool ButtonRead(BoardButton b){return levels[int(b)];}
};
struct esp_partition_t{uint32_t address,size;int type,subtype;const char *label;};
using esp_partition_iterator_t=const esp_partition_t*;
constexpr int ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_TYPE_ANY=255,ESP_PARTITION_SUBTYPE_APP_FACTORY=0,ESP_PARTITION_SUBTYPE_APP_OTA_0=16,ESP_PARTITION_SUBTYPE_ANY=255;
inline esp_partition_t dynamic_partitions[2]{};
inline unsigned dynamic_partition_count=0;
inline const esp_partition_t*esp_partition_find_first(int type,int subtype,const char* label){
 if(type==ESP_PARTITION_TYPE_APP&&subtype==ESP_PARTITION_SUBTYPE_APP_FACTORY){
  static const esp_partition_t factory{0x20000,0x1c0000,0,0,"factory"};
  return &factory;
 }
 for(unsigned i=0;i<dynamic_partition_count;i++){
  const auto &part=dynamic_partitions[i];
  if(part.type==type&&part.subtype==subtype&&(!label||!strcmp(part.label,label)))return &part;
 }
 return nullptr;
}
inline esp_partition_iterator_t esp_partition_find(int,int,const char*){return dynamic_partition_count?dynamic_partitions:nullptr;}
inline const esp_partition_t*esp_partition_get(esp_partition_iterator_t p){return p;}
inline esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t p){return p+1<dynamic_partitions+dynamic_partition_count?p+1:nullptr;}
inline int esp_flash_get_size(void*,uint32_t*out){*out=16*1024*1024;return 0;}
inline AppRegistry registry;
inline bool registry_readable=true;
inline bool app_registry_load(AppRegistry*r){assert(!create_ui_worker||ui_worker_created);*r=registry;return registry_readable;}
inline const InstalledAppRecord*app_registry_find(const AppRegistry&r,const char*id){for(unsigned i=0;i<r.count;i++)if(!strcmp(id,r.apps[i].id))return &r.apps[i];return nullptr;}
struct PendingLayout{uint32_t address=0;};
struct AppManager{
 int opened=0;bool pending=false,save_requests=false;
 std::string opened_label, opened_id;
 ManifestApp saved_app{}; InstallTask saved_task{};
 uint32_t reserved_address=0;
 bool load_pending_layout(PendingLayout* layout) const{
  layout->address=reserved_address;return reserved_address!=0;
 }
 std::string unstartable;
 bool switch_to_app(const char* label,const char* id=nullptr){opened_label=label;opened_id=id?id:"";++opened;return true;}
 bool take_pending_install(ManifestApp* app,InstallTask* task=nullptr){
  if(pending&&saved_app.id[0]){
   *app=saved_app;
   if(task)*task=saved_task;
  }
  return pending;
 }
 bool queue_install(const ManifestApp& app,const InstallTask& task){
  if(save_requests){pending=true;saved_app=app;saved_task=task;}
  return true;
 }
 bool set_install_phase(InstallPhase){return true;}
 bool app_startable(const char* label)const{return unstartable.empty()||unstartable!=label;}
 void abort_write(){}
};
inline bool account_required=false,install_ok=false,catalog_changed=false;
inline constexpr char kInstallReplaceRequired[]="The old version may be lost if the update fails";
inline const char* http_base_code(){return "test-core";}
inline const char* http_ui_theme(){return "light";}
inline bool http_manifest_catalog_changed(){return catalog_changed;}
inline bool http_manifest_account_required(){return account_required;}
inline const char*market_index_url(){return "https://example.test/api/v1/device/index.json";}
inline std::string last_app_id;
inline bool app_registry_last_id(char* out,size_t size){
 if(last_app_id.empty())return false;
 snprintf(out,size,"%s",last_app_id.c_str());return true;
}
inline unsigned startup_display_reads=0;
inline void app_registry_display(const InstalledAppRecord&,InstalledDisplay& out,bool reconcile){
  if(reconcile)++startup_display_reads;
  strcpy(out.description,"Voice chat and conversations");
  strcpy(out.publisher,"Test publisher");
}
inline std::string search_filter;
inline ManifestApp lookup_release{};
inline unsigned lookup_failures=0;
inline bool lookup_installed_catalog=false;
#if XIAOKE_CARD_ARTWORK
inline CardIcon lookup_icon;
inline CardIcon install_icon;
inline unsigned persisted_icon_count=0;
inline unsigned lookup_icon_delay=0;
#endif
inline bool app_registry_save_display(const InstalledAppRecord&,const char*,const char*,const CardIcon*,uint32_t){
#if XIAOKE_CARD_ARTWORK
 ++persisted_icon_count;
#endif
 return true;
}
inline void manifest_clear(ManifestIndex* value) {
 if(value){value->~ManifestIndex();::new (value) ManifestIndex{};}
}
inline void (*during_search)()=nullptr;
inline bool http_search_manifest(const char* filter,unsigned,uint64_t,ManifestIndex* output,unsigned page_size=5){
 search_filter=filter;
 if(during_search) during_search();
 if(lookup_failures){--lookup_failures;return false;}
 if(!lookup_release.id[0] || (page_size!=1 && !lookup_installed_catalog))return false;
 output->count=1;output->apps[0]=lookup_release;
#if XIAOKE_CARD_ARTWORK
 if(lookup_icon_delay) --lookup_icon_delay;
 else output->card_icons[0]=lookup_icon;
#endif
 return true;
}
inline std::string manifest_url;
inline bool http_check_ota(ManifestApp*){return false;}
inline bool (*catalog_fetch)(ManifestIndex*)=nullptr;
inline bool http_fetch_manifest(const char*url,ManifestIndex*out){manifest_url=url;return catalog_fetch&&catalog_fetch(out);}
struct CardIcon;
inline const ManifestApp *refresh_release = nullptr;
inline bool http_refresh_artifact(ManifestApp *app,CardIcon *icon = nullptr,const InstallTask* = nullptr){
 if(refresh_release)*app=*refresh_release;
#if XIAOKE_CARD_ARTWORK
 if(icon)*icon=install_icon;
#else
 (void)icon;
#endif
 return true;
}
inline const char*http_install_error(){return "Download failed";}
inline bool wifi_available=true;
inline uint8_t http_wifi_share_notice(const ManifestNVS &rule){return wifi_available?wifi_share_fields(rule):0;}
inline unsigned install_attempts = 0;
inline uint8_t last_install_wifi_share = 0;
inline bool install_commits=false,install_restarts=false;
inline bool http_install_artifact(const ManifestApp&,AppManager*,bool& restart,void(*)(const char*,unsigned,void*),void*,const std::atomic<bool>*,bool,const InstallTask*task,bool* committed,const CardIcon* artwork){
 restart=install_restarts;
#if XIAOKE_CARD_ARTWORK
 assert(artwork && artwork->state==install_icon.state);
#else
 assert(!artwork);
#endif
 if(committed)*committed=install_commits;
 ++install_attempts;last_install_wifi_share=task?task->settings_share:0;return install_ok;
}
inline const char *http_handle_failed_install(const ManifestApp&,AppManager*m,const InstallTask*,const char*e){if(!strcmp(e,kInstallReplaceRequired)) m->set_install_phase(InstallPhase::Replace);return "install";}
inline bool http_cancel_install(AppManager*,bool* =nullptr){return true;}
inline bool http_reconcile_installed_tail(AppManager*,const InstalledAppRecord&,const ManifestApp&){return true;}
inline void http_recover_committed_install(AppManager*){}
inline bool http_uninstall_artifact(const char*,AppManager*,void(*progress)(int,void*),void*ctx){progress(99,ctx);registry.count=0;return true;}
inline int market_auth_favorite(const char*,bool){return 1;}
inline int pair_result=0, pair_calls=0;
inline LauncherUpdateHint pair_update;
inline int market_auth_pair(char code[7],uint32_t& ms,uint32_t* expires,LauncherUpdateHint* update){
 ++pair_calls;
 if(before_pair)before_pair();
 *update=pair_update;
 if(!pair_result){*expires=1767225600;strcpy(code,"123456");ms=600000;}
 return pair_result;
}
inline bool portal_active=false,portal_done=false;
inline unsigned portal_shown=0;
inline bool retry_saved=false;
inline bool wifi_manager_retry_pending(){return retry_saved&&!portal_active;}
inline bool wifi_manager_portal_active(){return portal_active;}
inline bool wifi_manager_finish_setup(){
 if(!portal_active||!portal_done)return false;
 portal_done=portal_active=false;
 Board::GetInstance().connected=true;
 return true;
}
inline bool complete_during_setup=false;
inline bool wifi_manager_show_setup(){
 ++portal_shown;
 if(complete_during_setup)portal_done=true;
 return wifi_manager_finish_setup();
}
inline uint64_t auth_user=1,auth_device=1;
inline bool market_auth_binding(uint64_t& user,uint64_t& device){user=auth_user;device=auth_device;return user&&device;}
inline int market_auth_wait(char[7],bool,const std::atomic<bool>&,uint32_t*,uint32_t*,LauncherUpdateHint*){return 2;}
namespace text_metrics{inline void trim_invalid_tail(char*){}}
#include "theme.hpp"
namespace base_ui{
enum class AppIcon{Generic};
inline AppIcon app_icon(const char*){return AppIcon::Generic;}
struct Row{char title[160]{},subtitle[256]{};bool app=false;bool selected=false;bool localized_title=false;bool interactive=true;bool placeholder=false;bool back_action=false;const CardIcon* art=nullptr;bool attention=false;};
struct Layout{int x=0,y=0,width=160,height=80;bool cards=false;struct{int count=1,header=16,footer=32;}items;const char* footer_notice=nullptr;bool notice_replaces_navigation=false,touch_status=false;int countdown_seconds=0;StatusTone inline_tone=StatusTone::Notice;bool round()const{return false;}int row_at(int,int,int,int,bool,bool)const{return 0;}int capacity()const{return items.count;}struct Type{int control=32;};Type type()const{return {};}};
inline constexpr int kNoticeFooterHeight=24;
inline bool test_toolbar=false;
inline bool touch_toolbar(const Layout&){return test_toolbar;}
inline bool test_list_footer=false;
inline bool list_footer(const Layout&){return test_list_footer;}
inline Box touch_back_box(const Layout&,bool browse=false){return {0,0,test_toolbar||browse?16:0,13};}
inline Box touch_voice_box(const Layout&){return {54,64,52,16};}
inline Box touch_list_voice_box(const Layout&){return {54,64,52,16};}
inline Box action_favorite_box(const Layout&,bool visible){return {108,0,visible?52:0,13};}
inline Box action_box(const Layout&,int i,int count,bool=false,bool=false){return {160*i/count,32,160/count,16};}
inline bool detail_reader_link(const Layout&){return test_list_footer;}
inline bool wide_detail(const Layout&){return false;}
inline int detail_cover(const Layout&,Box){return 48;}
struct DetailReaderLayout { Box link,target; };
inline DetailReaderLayout detail_reader_layout(const Layout&,int,const char*,bool,bool,const char*,bool){
 return {{45,17,60,14},{41,16,116,16}};
}
inline Box remove_action_box(const Layout&l,int index){return action_box(l,index,2);}
enum class ActionStyle { Secondary, Primary, Destructive, ConfirmRemove, Cancel, Back };
struct ActionLabel { char text[96]{}; ActionStyle style; bool attention=false; };
struct TextLine { const char *value; unsigned color; };
struct InfoField { char label[96]{}; char value[128]{}; bool fit_value=false; const char *supporting=nullptr; StatusTone tone=StatusTone::Notice; };
inline void render_remove_dialog(Board&,const char*,const char*,const char*,const ActionLabel*,int,StatusTone){}
enum class TaskView { None, Running, Result, Confirmation };
inline bool test_info_actions=false;
inline bool action_screen_info(const Layout&){return test_info_actions;}
struct ColumnKeyPressFeedback {
 bool pressed=false;
 void Set(Board&,bool down){pressed=down;}
};
inline ColumnKeyPressFeedback column_key_press_feedback;
inline int renders=0,test_list_rows=1;inline Layout layout(const Board &board){Layout l;l.height=board.DisplayHeight();l.items.count=test_list_rows;return l;}
inline Layout catalog_layout(Layout l,const Board&,const char*,bool=false,bool=false){return l;}
inline Layout cleanup_layout(Layout l){return l;}
inline Box cleanup_control_box(const Layout&,bool=false,bool=false){return {0,0,0,0};}
inline std::string detail_first,detail_body,detail_action,selected_status,header_status,list_title;
inline std::string system_last_label,system_last_value,system_last_supporting;
inline std::function<void()> on_page;
inline std::string selected_row;
inline bool show_loading=false, rendered_install_handoff=false, rendered_progress=false;
inline int rendered_height=0, rendered_percent=-1;
inline void message(Board&,const char*title,const char*first,const char*,const char*,const char*,
                    bool,bool loading,bool,StatusTone,uint16_t){
 list_title=title;selected_status=first;show_loading=loading;++renders;
}
inline bool rendered_notice_in_footer=false;
inline std::string rendered_notice;
inline int reading_limit(){return 4;}
inline int reading_page_step(){return 3;}
inline void read_text(Board&,const char*,const char*body,int,bool,const Layout*,const char*,const CardIcon*){detail_body=body;}
inline void render_actions(Board&,const char*title,const char*first,const char*body,const char*status,
                           const ActionLabel *actions,int count,int selected,bool,bool,const char*,int percent,const InfoField*fields,int field_count,TaskView task,bool loading,const CardIcon*,const char*,bool,bool,bool,const Layout* provided=nullptr,bool handoff=false,int=-1,StatusTone=StatusTone::Notice,const char* =nullptr,uint32_t=0){
 if(on_page)on_page();
 list_title=title;detail_first=first?first:"";detail_body=body?body:"";detail_action=selected>=0&&selected<count?actions[selected].text:"";
 rendered_height=provided?provided->height:0;
 rendered_notice_in_footer=provided&&provided->notice_replaces_navigation;
 rendered_notice=provided&&provided->footer_notice?provided->footer_notice:"";
 system_last_label=field_count?fields[field_count-1].label:"";
 system_last_value=field_count?fields[field_count-1].value:"";
 system_last_supporting=field_count&&fields[field_count-1].supporting?fields[field_count-1].supporting:"";
 rendered_percent=percent;selected_status=status?status:"";show_loading=loading;rendered_progress=task==TaskView::Running;rendered_install_handoff=handoff;++renders;
}
inline void reset_text_pages(){} inline uint64_t text_page(){return 0;}
inline bool animated_text(Board&){return false;}inline bool animate_footer(Board&){return false;}
inline int list_total=-1,list_position=-1;
template<class F>
void render(Board&,const char*title,const char*status,int selected,int count,int,F draw,bool,
            int total=-1,bool=false,int position=-1,bool=true,
            bool loading=false,const char*header=nullptr,const Layout* provided=nullptr,bool=false){
 if(on_page)on_page();
 assert(count>0&&selected>=0&&selected<count);
 Row row;draw(selected,&row);selected_row=row.title;
 list_title=title;selected_status=status;header_status=header?header:"";show_loading=loading;
 list_total=total;list_position=position;
 rendered_height=provided?provided->height:0;
 rendered_notice_in_footer=provided&&provided->notice_replaces_navigation;
 rendered_notice=provided&&provided->footer_notice?provided->footer_notice:"";
 ++renders;
}
}
''')
   (p/'station.cc').write_text(station_driver((ROOT/'main/network/wifi_manager.cpp').read_text())+r'''
bool replay_station(const std::vector<int>& events,void(*tick)()){
  s_connected=false;s_events=0;reasons=events;before_event=tick;
  return connect_sta("saved","pass",8000);
}
''')
   (p/'startup_replay.cc').write_text(Path(__file__).with_name('startup_replay.cc').read_text())
   (p/'manager.cpp').write_text((ROOT/'main/ui/manager_ui.cpp').read_text())
   (p/'test.cc').write_text(r'''
#include <memory>
#include <atomic>
#include "stubs.hpp"
#define private public
#include "manager_ui.h"
#undef private
VoiceClient&VoiceClient::Instance(){static VoiceClient v;return v;}
inline int favorite_requests=0;inline std::string favorite_target;inline bool favorite_add=false, voice_available=true;
bool VoiceClient::Favorite(const char*id,bool add){++favorite_requests;favorite_target=id;favorite_add=add;return true;}
bool VoiceClient::Available()const{return voice_available;}
bool VoiceClient::CloseAndWait(uint32_t){return true;}
inline std::string announced_code;
inline unsigned announcements=0;
void VoiceClient::AnnounceRegistrationCode(const char *code){
 announced_code=code?code:"";
 if(code) ++announcements;
}
void VoiceClient::Close(){active_=false;announced_code.clear();}
void VoiceClient::Snapshot(VoiceSnapshot &out){out=state_;}
void VoiceClient::StatusText(char *out,size_t capacity){if(capacity)snprintf(out,capacity,"%s",state_.status);}
bool VoiceClient::ToggleConversation(){active_=!active_;return active_;}
inline const char *next_voice_action=nullptr;
inline const char *next_voice_target="";
inline uint64_t next_voice_revision=0;
bool VoiceClient::TakeAction(VoiceAction &out){
 if(!next_voice_action)return false;
 snprintf(out.kind,sizeof(out.kind),"%s",next_voice_action);
 snprintf(out.id,sizeof(out.id),"%s",next_voice_target);
 out.revision=next_voice_revision;
 next_voice_action=nullptr;
 next_voice_target="";
 next_voice_revision=0;
 return true;
}
static bool is_voice_root=false;
static bool voice_app_detail=false;
static std::string voice_focus;
static int voice_screen_first,voice_screen_last;
void VoiceClient::View(const char*,uint64_t,bool at_root,const char*focus,const char*,int,uint64_t,uint64_t,const VoiceEntry*,int,const char*,const char*,const char*,bool app_detail,int first,int last){
 voice_screen_first=first;voice_screen_last=last;
 is_voice_root=at_root;voice_app_detail=app_detail;voice_focus=focus;
}
void VoiceClient::Context(uint32_t,const char*,const char*,const char*,const char*){}
int main(){
 #include "startup_replay.cc"
 {
  AppManager manager;
  ManagerUI system(&manager);
  system.refresh_installed();
  constexpr uint32_t pool_begin=0x1e0000,flash=16<<20,initial_slot_size=6<<20;
  dynamic_partitions[0]={pool_begin,initial_slot_size,ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,APP_PARTITION_NAME};
  dynamic_partition_count=1;
  assert(system.free_bytes()==flash-pool_begin);
  char title[32],value[32];
  system.system_text(2,title,sizeof(title),value,sizeof(value));
  assert(!strcmp(title,"Available space")&&!strcmp(value,"14.1 MiB"));

  manager.reserved_address=pool_begin;
  dynamic_partitions[0].size=0xa0000;
  assert(system.free_bytes()==flash-pool_begin-0xa0000);
  manager.reserved_address=0;
  registry.count=1;
  registry.apps[0].valid=1;
  strcpy(registry.apps[0].label,APP_PARTITION_NAME);
  system.refresh_installed();
  dynamic_partitions[1]={pool_begin+0xa0000,0x80000,1,0x82,"assets"};
  dynamic_partition_count=2;
  assert(system.free_bytes()==flash-pool_begin-0xa0000-0x80000);
  system.system_text(2,title,sizeof(title),value,sizeof(value));
  assert(!strcmp(value,"13.0 MiB"));
  registry_readable=false;
  system.refresh_installed();
  assert(system.free_bytes()==flash-pool_begin-0xa0000-0x80000);
  registry_readable=true;
  registry=AppRegistry{};
  dynamic_partition_count=0;
  system.refresh_installed();
  assert(system.free_bytes()==flash-pool_begin);
 }
 registry.count=1;auto &r=registry.apps[0];strcpy(r.id,"xiaozhi");strcpy(r.name,"Xiaozhi");strcpy(r.label,"app0");strcpy(r.version,"2.5.3");
 {
  auto &board=Board::GetInstance();
  board.connected=true;
  struct ShareCase { uint8_t fields; const char *labels; bool approve, change_target, cancel, unavailable; };
  for (const auto &test : {ShareCase{0,"",false,false,false,false},
       {kShareWifiName,"Wi-Fi name",false,false,false,false},
       {kShareWifiPassword,"Wi-Fi password",true,false,false,false},
       {kShareWifiName|kShareWifiPassword|kShareLanguage|kShareTheme,
        "Wi-Fi name · Wi-Fi password · Language · Theme",true,true,false,false},
       {kShareWifiName|kShareWifiPassword,"Wi-Fi name · Wi-Fi password",false,false,true,false},
       {kShareWifiPassword|kShareTheme,"Wi-Fi password · Theme",true,false,false,true},
       {kShareLanguage,"Language",true,false,false,false},
       {kShareTheme,"Theme",false,false,false,false}}) {
   const auto fields=test.fields;
   wifi_available=!test.unavailable;
   AppManager manager;
   manager.save_requests=true;
   ManagerUI wifi(&manager);
   wifi.worker_mutex_=(void*)1;
   wifi.access_=terminal::Access::Registered;
   ManifestApp release{};
   strcpy(release.id,"native-app");
   strcpy(release.name,"Native App");
   ManifestApp current = release;
   strcpy(current.nvs.partition,"nvs");
   strcpy(current.nvs.name_space,"wifi");
   if(fields & kShareLanguage)strcpy(current.nvs.language_key,"locale");
   if(fields & kShareTheme)strcpy(current.nvs.theme_key,"theme");
   if (fields & kShareWifiName) strcpy(current.nvs.ssid_key,"net_name");
   if (fields & kShareWifiPassword) strcpy(current.nvs.password_key,"net_password");
   refresh_release = &current;
   const unsigned before=install_attempts;
   wifi.install(release);
   try {wifi.work();} catch(const Stop&) {}
   assert(wifi.screen_==ManagerUI::Screen::Transfer);
   if(fields){
    assert(install_attempts==before);
    wifi.background_tick();
    assert(wifi.awaiting_share_choice()&&wifi.selected_==1);
    assert(base_ui::list_title=="Share Launcher settings?"&&base_ui::detail_first==test.labels);
    assert(wifi.action(1)==ManagerUI::Action::InstallWithoutSharing);
    assert(wifi.action(2)==ManagerUI::Action::InstallWithSharing);
    assert(wifi.action(3)==ManagerUI::Action::Cancel);
    if(test.cancel){
     wifi.selected_=3;wifi.choose();
     assert(wifi.queued_==ManagerUI::Job::Cancel);
     try {wifi.work();} catch(const Stop&) {}
     wifi.background_tick();
     assert(!wifi.pending_valid_&&install_attempts==before);
     refresh_release=nullptr;
     continue;
    }
    if(test.approve)wifi.selected_=2;
    wifi.choose();
    if(test.change_target)strcpy(current.nvs.name_space,"other");
    try {wifi.work();} catch(const Stop&) {}
    if(test.change_target){
     assert(install_attempts==before);
     wifi.background_tick();
     assert(wifi.awaiting_share_choice()&&wifi.selected_==1);
     wifi.selected_=2;wifi.choose();
     try {wifi.work();} catch(const Stop&) {}
    }
    assert(manager.saved_task.has_share_choice());
   }
   assert(install_attempts==before+1);
   assert(manager.saved_task.allows_sharing(fields)==test.approve);
   assert(last_install_wifi_share==manager.saved_task.settings_share);
   const auto expected_notice=test.approve&&wifi_available?wifi_share_fields(current.nvs):0;
   assert(wifi.pending_wifi_share_==expected_notice&&wifi.queued_==ManagerUI::Job::None);
   const auto finished=wifi.finished_;
   wifi.finished_=ManagerUI::Job::None;
   wifi.active_=ManagerUI::Job::Install;
   wifi.background_tick();wifi.redraw();
   assert(wifi.wifi_share_notice_==expected_notice&&base_ui::rendered_progress);
   assert((base_ui::detail_body.find("Share Wi-Fi")!=std::string::npos)==bool(expected_notice));
   wifi.active_=ManagerUI::Job::None;
   wifi.finished_=finished;wifi.background_tick();
   assert(wifi.wifi_share_notice_==0&&wifi.screen_==ManagerUI::Screen::Transfer);
   if(fields){
    ManagerUI resumed(&manager);
    resumed.worker_mutex_=(void*)1;
    resumed.access_=terminal::Access::Registered;
    resumed.pending_valid_=manager.take_pending_install(&resumed.pending_,&resumed.install_task_);
    assert(resumed.pending_valid_);
    resumed.install(resumed.pending_,false,true);
    try {resumed.work();} catch(const Stop&) {}
    assert(install_attempts==before+2&&manager.saved_task.allows_sharing(fields)==test.approve);
   }
   refresh_release = nullptr;
  }
  InstallTask legacy{};
  legacy.settings_share=kShareWifiName|kShareWifiPassword;
  assert(!legacy.has_share_choice()&&!legacy.allows_sharing(legacy.settings_share));
  wifi_available=true;
  board.connected=false;
 }
#if XIAOKE_CARD_ARTWORK
 {
  AppManager manager;
  ManagerUI ui(&manager);
  ui.refresh_installed();
  assert(ui.installed_.count);
  auto &cached=ui.installed_icons_[0];
  cached.state=CardIcon::Available; cached.side=48;
  cached.data.reset(new uint8_t[CardIcon::bytes(48)]{});
  const auto installed_pixels=cached.data;
  ManifestIndex page{};
  page.count=1;
  strcpy(page.apps[0].id,ui.installed_.apps[0].id);
  strcpy(page.apps[0].version,ui.installed_.apps[0].version);
  page.card_icons[0].state=CardIcon::Missing;
  ui.apply_installed_display(page);
  assert(cached.data==installed_pixels);
  strcpy(page.apps[0].version,"9.9.9");
  page.card_icons[0].state=CardIcon::Available; page.card_icons[0].side=48;
  page.card_icons[0].data.reset(new uint8_t[CardIcon::bytes(48)]{});
  ui.apply_installed_display(page);
  assert(cached.data==installed_pixels);
 }
 {
  auto &board=Board::GetInstance();board.connected=true;
  install_ok=install_restarts=true;
  install_icon.state=CardIcon::Missing;
  for(bool committed:{false,true}) {
   AppManager manager;
   ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;
   ui.access_=terminal::Access::Registered;
   ManifestApp release{};
   strcpy(release.id,registry.apps[0].id);
   strcpy(release.version,registry.apps[0].version);
   install_commits=committed;
   const auto before=persisted_icon_count;
   ui.install(release);
   try {ui.work();} catch(const Stop&) {}
   assert(ui.reply_restart_&&persisted_icon_count==before);
  }
  install_ok=install_restarts=install_commits=false;
  install_icon={};board.connected=false;
 }
#endif
 {
  auto &board=Board::GetInstance();board.connected=true;
  for(int scenario : {0,1,2,3}) {
   AppManager manager;
   ManagerUI installed(&manager);
   installed.worker_mutex_=(void*)1;
   installed.refresh_installed();
   installed.access_=terminal::Access::Registered;
   installed.screen_=ManagerUI::Screen::Installed;
   strcpy(lookup_release.id,"xiaozhi");strcpy(lookup_release.name,"Xiaozhi");
   strcpy(lookup_release.version,scenario==1?"2.5.3":scenario==3?"2.5.1":"2.5.7");
   strcpy(lookup_release.sha256,"latest-sha");
   strcpy(lookup_release.description,"Live app introduction");
   strcpy(lookup_release.publisher,"Release uploader");
   lookup_failures=scenario==3?1:0;
#if XIAOKE_CARD_ARTWORK
   lookup_icon.side=48;
   lookup_icon.state=CardIcon::Available;
   lookup_icon.data.reset(new uint8_t[CardIcon::bytes(lookup_icon.side)]{});
   lookup_icon_delay=scenario==3?0:1;
#endif
   installed.publish_context();assert(is_voice_root);
   installed.choose();
   installed.publish_context();assert(!is_voice_root);
   assert(installed.screen_==ManagerUI::Screen::App && !installed.detail_.sha256[0]);
   installed.selected_=installed.item_count()-1;
   assert(installed.action(installed.selected_)==ManagerUI::Action::Back);
   if(scenario==1) {
    board.http=true;
    auto &voice=VoiceClient::Instance();
    voice.active_=true;
    installed.background_tick();
    assert(installed.detail_refresh_pending_&&installed.queued_==ManagerUI::Job::None);
    voice.Close();
    board.http=false;
   }
   installed.background_tick();
   assert(installed.queued_==ManagerUI::Job::AppDetail);
   try{installed.work();}catch(const Stop&){}
   assert(search_filter==R"({"ids":["xiaozhi"]})");
   if(scenario==2) installed.back();
   installed.background_tick();
   assert(bool(installed.detail_.sha256[0])==(scenario==0));
   if(scenario==2) {
    assert(!strcmp(installed.installed_summaries_[0],"Voice chat and conversations"));
    continue;
   }
   assert(!strcmp(installed.detail_.description,"Live app introduction"));
   assert(!strcmp(installed.detail_.publisher,scenario==3?"Test publisher":"Release uploader"));
   assert(!strcmp(installed.installed_summaries_[0],"Live app introduction"));
   char body[320];installed.app_detail_text(body,sizeof(body));
   assert(std::string(body).find("Live app introduction\n")==0 && std::string(body).find("xiaozhi")!=std::string::npos);
#if XIAOKE_CARD_ARTWORK
   assert(installed.detail_icon_.data==lookup_icon.data);
   assert(installed.installed_icons_[0].data==lookup_icon.data);
#endif
   if(scenario==1) {
    installed.back();
    installed.select_column(terminal::Column::Latest);
    installed.select_column(terminal::Column::Installed);
    assert(!strcmp(installed.installed_summaries_[0],"Live app introduction"));
#if XIAOKE_CARD_ARTWORK
    assert(installed.list_icon(0)->data==lookup_icon.data);
#endif
   }
   if(scenario==3) {
    board.connected=false;
    installed.background_tick();
    board.connected=true;
    installed.finished_=ManagerUI::Job::Register;
    installed.reply_auth_=1;
    installed.background_tick();
    installed.background_tick();
    assert(installed.queued_==ManagerUI::Job::AppDetail);
   }
   if(scenario!=0) continue;
   assert(installed.action(installed.selected_)==ManagerUI::Action::Back);
   int update=0;
   while(update<installed.item_count() && installed.action(update)!=ManagerUI::Action::Install)++update;
   assert(update<installed.item_count());
   installed.selected_=update;
   installed.choose();
   assert(installed.screen_==ManagerUI::Screen::Transfer && !installed.install_task_.replace);
   manager.pending=true;manager.saved_app=lookup_release;
   manager.saved_task={1,1,InstallPhase::Replace,false};
   installed.queued_=ManagerUI::Job::None;
   installed.finished_=ManagerUI::Job::Install;
   installed.reply_ok_=false;
   installed.background_tick();
   assert(installed.screen_==ManagerUI::Screen::Replace);
   installed.selected_=1;
   installed.choose();
   assert(installed.queued_==ManagerUI::Job::Install && installed.install_task_.replace);
   assert(!strcmp(installed.transfer_status_,"Prepare storage"));
  }
  {
   AppManager manager;
   ManagerUI list(&manager);
   list.worker_mutex_=(void*)1;
   list.access_=terminal::Access::Registered;
   list.refresh_installed();
   strcpy(lookup_release.description,"List introduction");
   lookup_failures=1;
   lookup_installed_catalog=true;
   list.refresh_list();
   try{list.work();}catch(const Stop&){}
   lookup_installed_catalog=false;
   list.background_tick();
   assert(!strcmp(list.installed_summaries_[0],"List introduction"));
#if XIAOKE_CARD_ARTWORK
   assert(list.list_icon(0)->data==lookup_icon.data);
#endif
   list.reply_index_.reset(new ManifestIndex{});
   list.reply_index_->count=1;
   strcpy(list.reply_index_->apps[0].id,lookup_release.id);
   list.finished_=ManagerUI::Job::Catalog;
   list.background_tick();
   assert(!strcmp(list.installed_summaries_[0],"List introduction"));
#if XIAOKE_CARD_ARTWORK
   assert(list.list_icon(0)->data==lookup_icon.data);
#endif
  }
  lookup_release={};board.connected=false;
 }
 registry.apps[1]=r;
 strcpy(registry.apps[1].id,"remembered-app");strcpy(registry.apps[1].label,"app1");
 for(int scenario:{0,1,2,3}){
  registry.count=scenario==3?0:2;
  last_app_id=scenario==2?"app-removed":"remembered-app";
  AppManager manager;if(scenario==1)manager.unstartable="app1";
  ManagerUI ui(&manager);
  try{ui.run();}catch(const Stop&){}
  assert(ui.screen_==ManagerUI::Screen::Installed&&manager.opened==0);
  if(scenario==3)assert(ui.action(ui.selected_)==ManagerUI::Action::None);
  else assert(ui.selected_==(scenario==0?1:0)&&ui.action(ui.selected_)==ManagerUI::Action::App);
 }
 {
  auto &board=Board::GetInstance();
  registry.count=2;
  last_app_id="remembered-app";
  auto boot=[](ManagerUI &ui){
   create_ui_worker=true;ui_worker_created=false;
   startup_display_reads=0;
   try{ui.run();}catch(const Stop&){}
   create_ui_worker=false;
   assert(startup_display_reads==registry.count);
   ui.refresh_installed();
   assert(startup_display_reads==registry.count);
  };
  for (int scenario : {0,1,2,3,4,5,6,7,8,9,10}) {
   AppManager manager;
   ManagerUI ui(&manager);
   manager.pending=scenario==5;
   if (manager.pending) strcpy(manager.saved_app.id,"another-app");
   reset_reason=scenario==1||scenario==9?ESP_RST_SW:0;
   board.levels[int(BoardButton::Ok)]=scenario==1;
   board.use_primary_buffer=board.primary_buffer.startup_blocked=scenario==9;
   board.animated=scenario!=6;
   board.display_height=scenario==7?80:240;
   board.touch=board.pointer_valid=scenario==8;
   board.pointer_sample={12,12,true};
   if (scenario==10) strcpy(registry.apps[1].id,"replacement-app");
   boot(ui);
   if (scenario==10) {
    assert(ui.selected_==0&&ui.auto_open_seconds_==0&&manager.opened==0);
    strcpy(registry.apps[1].id,"remembered-app");
    continue;
   }
   assert(ui.selected_==1);
   if (scenario==5) {
    assert(ui.auto_open_seconds_==0&&manager.opened==0);
    continue;
   }
   assert(ui.starting_&&ui.auto_open_seconds_==15&&manager.opened==0);
   now_us+=120000000;
   ui.auto_open_tick(now_us);
   assert(ui.starting_&&ui.auto_open_seconds_==15&&manager.opened==0);
   try{ui.work();}catch(const Stop&){}
   ui.background_tick();
   assert(!ui.starting_);
   if (scenario==8) {
    board.pointer_sample.down=false;
    ui.handle_pointer(ui.pointer_.Update(board.pointer_sample, now_us));
    assert(ui.screen_==ManagerUI::Screen::Installed && ui.selected_==1 && !manager.opened);
   }
   if (scenario==7) assert(base_ui::header_status=="Open in 15 s");
   else assert(base_ui::rendered_notice=="Auto-open in 15 s");
   if (scenario==1 || scenario==9) {
    ui.poll_buttons(); // Same tick as finish_startup, including buffered startup_blocked.
    now_us+=17000000;
    ui.auto_open_tick(now_us);
    assert(ui.auto_open_seconds_==15&&manager.opened==0);
    board.levels[int(BoardButton::Ok)]=false;
    board.primary_buffer.startup_blocked=false;
    ui.poll_buttons();
    assert(ui.auto_open_carried_keys_==0&&ui.auto_open_seconds_==15);
   }
   const auto deadline=ui.auto_open_at_;
   now_us=deadline-10000001;
   ui.auto_open_tick(now_us);
   assert(ui.auto_open_seconds_==(scenario==6?15:11));
   now_us=deadline-1;
   ui.auto_open_tick(now_us);
   assert(ui.auto_open_seconds_==(scenario==6?5:1)&&manager.opened==0);
   now_us=deadline;
   if (scenario==2) {
    board.levels[int(BoardButton::Down)]=true;
    ui.poll_buttons();
    board.levels[int(BoardButton::Down)]=false;
   }
   if (scenario==3) {
    board.use_primary_buffer=true;
    board.primary_buffer.edges[0]={true,now_us-25000,2};
    board.primary_buffer.edges[1]={false,now_us,2};
    board.primary_buffer.count=2;
    ui.poll_buttons();
    board.use_primary_buffer=false;
   }
   if (scenario==4) ui.install_running_=true;
   ui.auto_open_tick(now_us);
   assert(ui.auto_open_seconds_==0);
   const bool cancelled=scenario==2||scenario==3||scenario==4;
   assert(manager.opened==(cancelled?0:1));
   if (!cancelled) assert(manager.opened_label=="app1"&&manager.opened_id=="remembered-app");
   ui.auto_open_tick(now_us+1000000);
   assert(manager.opened==(cancelled?0:1));
   board.use_primary_buffer=false;
  }
  board.touch=board.pointer_valid=false;
  board.animated=true;
  board.display_height=320;
  // A firmware restarted while BOOT was down. Its release must not
  // interrupt Wi-Fi association or open a local app.
  for (bool buffered : {false,true}) {
   for (int held : {100000,900000}) {
    AppManager manager;
    ManagerUI returned(&manager);
    reset_reason=ESP_RST_SW;
    board.connected=false;
    board.use_primary_buffer=buffered;
    board.primary_buffer={};
    board.primary_buffer.down=board.levels[int(BoardButton::Ok)]=true;
    boot(returned);
    now_us+=held;
    returned.poll_buttons();
    board.primary_buffer.down=board.levels[int(BoardButton::Ok)]=false;
    if (buffered) {
     board.primary_buffer.edges[0]={false,now_us,1};
     board.primary_buffer.count=1;
    }
    returned.poll_buttons();
    now_us+=400000;
    returned.poll_buttons();
    assert(returned.starting_ && !manager.opened);
    board.use_primary_buffer=false;
   }
  }
  reset_reason=0;
 }
 registry.count=1;last_app_id.clear();
 {
  auto &board=Board::GetInstance();
  AppManager manager;
  ManagerUI returned(&manager);
  reset_reason=ESP_RST_SW;
  board.levels[int(BoardButton::Ok)]=true;
  try{returned.run();}catch(const Stop&){}
  now_us+=100000;
  board.levels[int(BoardButton::Ok)]=false;
  returned.poll_buttons();
  now_us+=400000;
  returned.poll_buttons();
  assert(returned.screen_==ManagerUI::Screen::Installed&&manager.opened==0);
  board.levels[int(BoardButton::Ok)]=true;
  returned.poll_buttons();
  now_us+=100000;
  board.levels[int(BoardButton::Ok)]=false;
  returned.poll_buttons();
  now_us+=400000;
  returned.poll_buttons();
  assert(returned.screen_==ManagerUI::Screen::App&&manager.opened==0);
  reset_reason=0;
 }
 {
  auto &board=Board::GetInstance();
  for(bool connected:{false,true}){
   board.connected=false;
   AppManager manager;
   ManagerUI startup(&manager);
   create_ui_worker=true;ui_worker_created=false;
   try{startup.run();}catch(const Stop&){}
   create_ui_worker=false;
   assert(startup.queued_==ManagerUI::Job::Network&&startup.network_starting_);
   assert(startup.starting_&&base_ui::list_title=="XIAOKE"&&base_ui::show_loading);
   assert(base_ui::selected_status=="Connecting...");
   char title[32],value[32];
   startup.system_text(1,title,sizeof(title),value,sizeof(value));
   assert(!strcmp(value,"Connecting..."));
   startup.choose();
   startup.back();
   startup.move(1);
   startup.switch_page(1);
   startup.voice_edge(voice_input::Edge::Begin);
   startup.handle_pointer({base_ui::PointerAction::Tap,12,12,50000});
   assert(startup.starting_ && startup.selected_==0 && !manager.opened);
   assert(startup.screen_==ManagerUI::Screen::Installed && !startup.network_after_job_);
   board.connected=connected;
   try{startup.work();}catch(const Stop&){}
   startup.background_tick();
   assert(!startup.network_starting_&&startup.selected_==0&&startup.installed_.count==1);
   startup.system_text(1,title,sizeof(title),value,sizeof(value));
   assert(!strcmp(value,connected?"Connected":"Offline"));
   assert(startup.queued_==ManagerUI::Job::None);
   assert(startup.access_==(connected?terminal::Access::Unregistered:terminal::Access::Offline));
  }
  board.connected=false;
 }
 {
  // Drive the real network worker through the first registration reply.
  // No UI tick, second TLS request or catalog lookup between link and check.
  using Job=ManagerUI::Job;
  using Screen=ManagerUI::Screen;
  auto &board=Board::GetInstance();
  // The exit press belongs to the previous app, even if registration finishes first.
  for(bool buffered:{false,true}){
   AppManager manager;
   ManagerUI held(&manager);
   reset_reason=ESP_RST_SW;
   board.use_primary_buffer=buffered;
   board.primary_buffer={};
   board.primary_buffer.down=board.levels[int(BoardButton::Ok)]=true;
   board.connected=true;pair_result=1;pair_update={true,"1.10.0","first"};
   create_ui_worker=true;
   try{held.run();}catch(const Stop&){}
   create_ui_worker=false;
   try{held.work();}catch(const Stop&){}
   held.background_tick();
   assert(held.screen_==Screen::LauncherUpdate&&held.ota_prompt_&&held.selected_==1);
   board.primary_buffer.down=board.levels[int(BoardButton::Ok)]=false;
   held.poll_buttons();now_us+=400000;held.poll_buttons();
   assert(held.screen_==Screen::LauncherUpdate&&!held.pending_valid_&&!manager.opened);
   board.use_primary_buffer=false;
   reset_reason=0;
  }
  for(int scenario=0;scenario<7;++scenario){
   AppManager manager;
   ManagerUI startup(&manager);
   board.connected=false;
   board.touch=scenario==3;
   create_ui_worker=true;
   try{startup.run();}catch(const Stop&){}
   create_ui_worker=false;
   assert(startup.starting_ && startup.queued_==Job::Network);
   now_us+=180000000;
   startup.background_tick();
   assert(startup.starting_ && startup.queued_==Job::Network);
   board.connected=scenario!=0;
   pair_result=scenario==1?0:scenario==5?-1:1;
   pair_update={};
   pair_update.checked=scenario!=4;
   if(scenario==2 || scenario==3 || scenario==6){
    strcpy(pair_update.version,"1.10.0");strcpy(pair_update.sha256,"first");
   }
   const auto before=pair_calls;
   try{startup.work();}catch(const Stop&){}
   assert(pair_calls==before+int(board.connected));
   assert(startup.finished_==(board.connected?Job::Register:Job::Network));
   startup.background_tick();
   assert(!startup.starting_&&!startup.network_starting_&&!startup.pending_valid_);
   if(!scenario){
    assert(startup.screen_==Screen::Installed&&startup.access_==terminal::Access::Offline);
   } else if(scenario==1){
    assert(startup.screen_==Screen::Registration&&!strcmp(startup.pair_code_,"123456"));
    assert(!startup.auto_checked_&&!startup.ota_version_[0]);
    startup.finished_=Job::Watch;startup.reply_auth_=1;
    startup.reply_update_={true,"1.10.0","first"};
    startup.background_tick();
    assert(startup.screen_==Screen::LauncherUpdate&&startup.ota_prompt_);
   } else if(scenario==5){
    assert(startup.screen_==Screen::Installed&&!startup.market_ready());
    assert(startup.retry_watch_at_>now_us);
   } else if(scenario==4){
    assert(startup.screen_==Screen::Installed&&startup.market_ready()&&!startup.auto_checked_);
    assert(startup.queued_==Job::Catalog && !startup.ota_check_requested_);
    startup.queued_=Job::None; startup.background_tick();
    assert(startup.queued_==Job::None);
    now_us+=31000000; startup.background_tick();
    assert(startup.queued_==Job::CheckOTA);
   } else {
    assert(startup.market_ready()&&startup.auto_checked_);
    assert(startup.screen_==Screen::LauncherUpdate&&startup.action(1)==ManagerUI::Action::Back);
    assert(startup.selected_==1 && startup.item_count()==2 && startup.queued_==Job::None);
    assert(base_ui::detail_first=="1.10.0" && base_ui::selected_status=="Update available");
    if(scenario==6){
     startup.selected_=0;startup.choose();startup.background_tick();
     assert(startup.queued_==Job::CheckOTA && startup.ota_install_requested_);
     startup.queued_=Job::None;startup.finished_=Job::CheckOTA;startup.reply_ok_=true;
     startup.reply_app_.is_base=true;strcpy(startup.reply_app_.version,"1.10.0");
     strcpy(startup.reply_app_.sha256,"first");startup.background_tick();
     assert(startup.queued_==Job::Install&&startup.pending_valid_);
    }else{
     startup.choose();
     assert(startup.screen_==Screen::Installed&&startup.selected_==0);
     startup.background_tick();
     assert(startup.queued_==Job::None);
     now_us+=120000000;startup.background_tick();
     assert(!startup.pending_valid_&&startup.queued_==Job::CheckOTA);
     startup.queued_=Job::None;startup.finished_=Job::CheckOTA;startup.reply_ok_=true;
     startup.reply_app_.is_base=true;strcpy(startup.reply_app_.version,scenario==3?"1.11.0":"1.10.0");
     strcpy(startup.reply_app_.sha256,scenario==3?"next":"first");startup.background_tick();
     if(scenario==3){
      assert(startup.pending_valid_&&startup.queued_==Job::Install);
     }else{
      now_us+=120000000;startup.background_tick();
      assert(!startup.pending_valid_&&startup.queued_==Job::None);
     }
    }
   }
  }
  AppManager manager;
  ManagerUI current(&manager);
  board.connected=true;board.touch=false;pair_result=1;pair_update={true,"",""};
  create_ui_worker=true;
  try{current.run();}catch(const Stop&){}
  create_ui_worker=false;
  assert(current.starting_&&base_ui::selected_status=="Checking registration");
  try{current.work();}catch(const Stop&){}
  current.background_tick();
  assert(!current.starting_&&current.screen_==Screen::Installed&&current.auto_checked_);
  assert(!current.ota_version_[0]&&current.queued_==Job::Catalog);
  current.queued_=Job::None;current.background_tick();assert(current.queued_==Job::None);
  now_us+=31000000;current.background_tick();
  assert(current.queued_==Job::CheckOTA);
  current.queued_=Job::None;current.finished_=Job::CheckOTA;current.reply_ok_=true;
  current.reply_app_.is_base=true;strcpy(current.reply_app_.version,"1.11.0");
  strcpy(current.reply_app_.sha256,"next");current.background_tick();
  assert(current.pending_valid_&&current.queued_==Job::Install);
  pair_result=0;pair_update={};board.connected=false;
 }
 {
  // Redraw writes the visible task into retained memory. Exercise the actual
  // startup path with the saved install phase and the reported reset cause.
  for(int scenario=0;scenario<6;++scenario){
   AppManager manager;
   manager.pending=true;
   strcpy(manager.saved_app.id,"xiaozhi");
   strcpy(manager.saved_app.version,"2.5.3");
   strcpy(manager.saved_app.sha256,"ABC012");
   strcpy(manager.saved_app.name,"Xiaozhi AI");
   manager.saved_task={1,1,InstallPhase::Restart,false};
   ManagerUI previous(&manager);
   previous.pending_valid_=true;
   previous.pending_=manager.saved_app;
   previous.enter_transfer();
   if(scenario==1) previous.back();
   if(scenario==2) strcpy(manager.saved_app.version,"2.5.4");
   if(scenario==3) manager.saved_task.phase=InstallPhase::Waiting;
   if(scenario==5) manager.saved_task={};
   if(scenario==0) strcpy(manager.saved_app.sha256,"abc012");
   reset_reason=scenario==4?0:ESP_RST_SW;
   ManagerUI resumed(&manager);
   create_ui_worker=true;
   try{resumed.run();}catch(const Stop&){}
   create_ui_worker=false;
   if(scenario==0){
    assert(resumed.screen_==ManagerUI::Screen::Transfer&&resumed.resuming_install());
    assert(base_ui::selected_status=="Waiting to resume installation");
    assert(resumed.action(resumed.selected_)==ManagerUI::Action::Cancel);
    resumed.back();
    resumed.choose();
    assert(resumed.starting_&&resumed.screen_==ManagerUI::Screen::Transfer&&!resumed.cancel_pending_);
    try{resumed.work();}catch(const Stop&){}
    resumed.background_tick();
    assert(!resumed.starting_&&resumed.screen_==ManagerUI::Screen::Transfer);
    resumed.back();
    assert(resumed.screen_==ManagerUI::Screen::Installed);
   }else{
    assert(resumed.screen_==ManagerUI::Screen::Installed);
   }
  }
  reset_reason=0;
 }
 {
  AppManager manager;
  ManagerUI running(&manager);
  running.worker_mutex_=(void*)1;
  running.screen_=ManagerUI::Screen::Transfer;
  running.pending_valid_=running.install_running_=true;
  running.active_=ManagerUI::Job::Install;
  running.progress("Restart Core",100);
  assert(running.action(1)==ManagerUI::Action::Back);
  running.cancel_install();
  assert(!running.cancel_install_&&!running.cancel_pending_);
  running.active_=ManagerUI::Job::None;
  running.finished_=ManagerUI::Job::Install;
  running.reply_ok_=running.reply_restart_=true;
  running.background_tick();
  assert(running.pending_valid_&&running.install_running_&&base_ui::rendered_install_handoff);
  assert(base_ui::selected_status=="Waiting to resume installation");
 }
 {
  // LAN admission, both planned restart paths, and manual departure.
  const auto prior_registry=registry;
  registry.count=2;
  strcpy(registry.apps[0].id,"last-app");strcpy(registry.apps[0].label,"last");
  strcpy(registry.apps[1].id,"new-lan-app");strcpy(registry.apps[1].label,"new");
  last_app_id="last-app";
  for(int scenario=0;scenario<4;++scenario){
   AppManager manager;
   ManagerUI running(&manager);
   running.worker_mutex_=(void*)1;
   running.install_running_=true;
   running.active_=ManagerUI::Job::LANInstall;
   running.screen_=ManagerUI::Screen::Info;
   auto &app=running.reply_app_;
   strcpy(app.id,"new-lan-app");strcpy(app.version,"1.0.0");strcpy(app.sha256,"abc012");
   strcpy(app.name,"LAN test app");strcpy(app.bin_url,kLANInstallSource);
   running.progress("Downloading / verifying",0,true);
   running.background_tick();
   assert(running.pending_valid_&&running.screen_==ManagerUI::Screen::Transfer);
   assert(running.action(running.selected_)==ManagerUI::Action::Back);
   assert(running.transfer_status_[0]);
   if(scenario<2){
    running.progress("Restart Core",100);
    assert(running.lan_reboot_frame_pending_);
    running.background_tick();
    assert(!strcmp(running.transfer_status_,"Waiting to resume installation")&&running.displayed_percent_==-1);
    assert(base_ui::rendered_install_handoff&&!running.lan_reboot_frame_pending_);
    manager.pending=true;manager.saved_app=app;
    manager.saved_task={0,0,InstallPhase::Restart,false};
   }else{
    running.progress("Installed / restart",100);
    running.background_tick();
    assert(!strcmp(running.transfer_status_,"Installed")&&running.displayed_percent_==-1);
    assert(base_ui::rendered_install_handoff&&!running.lan_reboot_frame_pending_);
    if(scenario==3) running.back();
   }
   reset_reason=ESP_RST_SW;
   ManagerUI resumed(&manager);
   try{resumed.run();}catch(const Stop&){}
   if(scenario<2){
    assert(resumed.screen_==ManagerUI::Screen::Transfer&&resumed.lan_waiting_);
    assert(!resumed.resume_install_&&base_ui::selected_status=="Waiting to resume installation");
    assert(resumed.action(resumed.selected_)==ManagerUI::Action::Back);
    if(scenario==1) resumed.back();
    resumed.install_running_=true;
    resumed.active_=ManagerUI::Job::LANInstall;
    resumed.reply_app_=app;
    resumed.progress("Install app",25,true);
    resumed.background_tick();
    assert(!resumed.lan_waiting_);
    assert(resumed.screen_==(scenario==0?ManagerUI::Screen::Transfer:ManagerUI::Screen::Installed));
    resumed.finished_=ManagerUI::Job::LANInstall;
    resumed.active_=ManagerUI::Job::None;
    resumed.reply_ok_=true;
    resumed.background_tick();
   }
   assert(resumed.screen_==ManagerUI::Screen::Installed);
   assert(resumed.selected_==(scenario==0||scenario==2?1:0));
  }
  reset_reason=0;
  last_app_id.clear();
  registry=prior_registry;
 }
 {
  AppManager manager;
  ManagerUI task(&manager);
  task.worker_mutex_=(void*)1;
  task.pending_valid_=task.install_running_=true;
  strcpy(task.pending_.name,"Xiaozhi AI");
  base_ui::test_info_actions=true;
  task.select_column(terminal::Column::System);
  task.redraw();
  assert(task.action(task.selected_)==ManagerUI::Action::Transfer);
  assert(base_ui::detail_action=="View installation"&&base_ui::selected_status.empty());
  assert(base_ui::system_last_label=="Current installation"&&base_ui::system_last_value=="Installing"&&
         base_ui::system_last_supporting=="Xiaozhi AI");
  task.choose();
  assert(task.screen_==ManagerUI::Screen::Transfer);
  task.back();
  assert(task.screen_==ManagerUI::Screen::Info&&task.action(task.selected_)==ManagerUI::Action::Transfer);
  base_ui::test_info_actions=false;
 }
 {
  const auto count=registry.count;
  registry.apps[1]=registry.apps[0];
  strcpy(registry.apps[1].id,"newly-installed");
  registry.count=2;
  for(int scenario=0;scenario<3;++scenario){
   AppManager manager;
   ManagerUI task(&manager);
   task.worker_mutex_=(void*)1;
   task.pending_valid_=task.install_running_=true;
   strcpy(task.pending_.id,"newly-installed");
   task.enter_transfer();
   if(scenario==1) task.select_column(terminal::Column::System);
   task.finished_=ManagerUI::Job::Install;
   task.reply_ok_=scenario!=2;
   task.reply_app_=task.pending_;
   if(scenario==2)strcpy(task.reply_error_,"Download failed");
   task.background_tick();
   if(scenario==0)assert(task.screen_==ManagerUI::Screen::Installed&&task.selected_==1&&task.completed_valid_);
   if(scenario==1)assert(task.screen_==ManagerUI::Screen::Info&&task.completed_valid_);
   if(scenario==2)assert(task.screen_==ManagerUI::Screen::Transfer&&!task.completed_valid_&&
                         base_ui::selected_status=="Download failed");
   assert(manager.opened==0);
  }
  registry.count=count;
 }
 {AppManager manager;ManagerUI check(&manager);check.worker_mutex_=(void*)1;check.refresh_installed();check.screen_=ManagerUI::Screen::Installed;char title[160],summary[256];check.item_text(0,title,sizeof(title),summary,sizeof(summary));assert(!strcmp(summary,"Voice chat and conversations"));
 check.adjacent_[0].page=1;check.adjacent_[0].count=1;strcpy(check.adjacent_[0].apps[0].id,"xiaozhi");strcpy(check.adjacent_[0].apps[0].version,"99.0");check.item_text(0,title,sizeof(title),summary,sizeof(summary));assert(!strcmp(summary,"Voice chat and conversations"));}
 for(auto access:{terminal::Access::Offline,terminal::Access::Checking,terminal::Access::Unregistered,terminal::Access::Registered,terminal::Access::Unavailable}){
  AppManager m;ManagerUI ui(&m);ui.worker_mutex_=(void*)1;ui.access_=access;ui.refresh_installed();
  assert(terminal::local_apps(access));
  ui.screen_=ManagerUI::Screen::Installed;ui.selected_=0;ui.choose();assert(ui.screen_==ManagerUI::Screen::App);
  assert(ui.action(ui.selected_)==ManagerUI::Action::Open);ui.redraw();
  assert(base_ui::detail_action=="Open"&&base_ui::detail_body.find("Voice chat and conversations")!=std::string::npos);
  ui.choose();assert(m.opened==1);
  // Read-only network startup must never lock local launch.
  ui.active_=ManagerUI::Job::Network;ui.choose();assert(m.opened==2);ui.active_=ManagerUI::Job::None;
  ui.move(1);assert(ui.action(ui.selected_)==ManagerUI::Action::Remove);
  assert(base_ui::detail_action=="Remove"&&base_ui::detail_body.find("Voice chat and conversations")!=std::string::npos);
  ui.choose();assert(ui.screen_==ManagerUI::Screen::Remove);
  ui.back();assert(ui.screen_==ManagerUI::Screen::App);ui.back();assert(ui.screen_==ManagerUI::Screen::Installed);
 }
 for(auto background:{ManagerUI::Job::Network,ManagerUI::Job::Register,
                      ManagerUI::Job::Watch,ManagerUI::Job::Catalog}){
  for(bool finished:{false,true}){
   AppManager manager;ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;
   ui.screen_=ManagerUI::Screen::Remove;ui.selected_=1;ui.remove_=r;
   ui.active_=finished?ManagerUI::Job::None:background;
   ui.finished_=finished?background:ManagerUI::Job::None;
   strcpy(ui.request_filter_,"{\"ids\":[\"catalog-request\"]}");
   ui.choose();
   assert(ui.queued_==ManagerUI::Job::Remove&&!strcmp(ui.request_.id,"xiaozhi"));
   assert(ui.remove_pending_&&ui.item_count()==0&&base_ui::rendered_progress&&
          base_ui::selected_status=="Please wait");
   ui.back();ui.choose();
   const int focus=ui.selected_;
   auto &board=Board::GetInstance();
   board.levels[int(BoardButton::Down)]=true;
   ui.poll_buttons();
   board.levels[int(BoardButton::Down)]=false;
   ui.poll_buttons();
   ui.handle_pointer({base_ui::PointerAction::Back});
   next_voice_action="back";ui.voice_tick();
   assert(!next_voice_action&&ui.selected_==focus);
   assert(ui.screen_==ManagerUI::Screen::Remove&&ui.queued_==ManagerUI::Job::Remove);
   assert(!strcmp(ui.request_filter_,"{\"ids\":[\"catalog-request\"]}"));
  }
 }
 // Progress belongs to the removal, even when cleaning up for a paused install.
 for(bool animated:{true,false}){
  auto &board=Board::GetInstance();
  const auto old=registry;
  board.animated=animated;
  AppManager manager;ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;
  ui.screen_=ManagerUI::Screen::Remove;ui.selected_=1;ui.remove_=r;
  ui.displayed_percent_=17;ui.removal_percent_=98;ui.removal_frame_=98;
  ui.choose();
  assert(ui.remove_pending_&&base_ui::rendered_percent==-1&&base_ui::selected_status=="Please wait");
  const int interval=animated?125000:2000000;
  int waits=0;
  on_removal_yield=[&](){
   now_us+=1000;
   // The main loop wakes after five ticks. The worker must wait for the frame.
   if(++waits%5==0)ui.background_tick();
  };
  const auto start=now_us;
  ui.removal_checkpoint(-1);
  assert(waits==5&&ui.removal_frame_==ManagerUI::kNoRemovalFrame);
  now_us=start+interval-1;
  ui.removal_checkpoint(10);
  assert(waits==5&&base_ui::rendered_percent==-1);
  ++now_us;
  ui.removal_checkpoint(41);
  assert(waits==10&&base_ui::rendered_percent==41&&base_ui::rendered_progress&&ui.item_count()==0);
  now_us+=interval;
  const auto stalled=now_us;
  on_removal_yield=[&](){now_us+=1000;};
  ui.removal_checkpoint(99);
  assert(now_us-stalled==80000&&base_ui::rendered_percent==41);
  ui.removal_checkpoint(99);
  assert(now_us-stalled==80000);
  ui.background_tick();
  assert(base_ui::rendered_percent==99&&ui.displayed_percent_==17);
  try{ui.work();}catch(const Stop&){}
  on_removal_yield=nullptr;
  assert(ui.finished_==ManagerUI::Job::Remove && ui.reply_ok_);
  ui.background_tick();
  assert(base_ui::rendered_percent==100&&ui.displayed_percent_==17);
  registry=old;
  board.animated=true;
 }
 // Keep rendering throughout a sustained sequence of blocking flash calls.
 // Only the worker's frame windows let the UI wake and run in this model.
 {
  AppManager manager;ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;
  ui.screen_=ManagerUI::Screen::Remove;ui.remove_=r;ui.remove_pending_=true;
  ui.redraw();
  const auto start=now_us;
  auto last=start;
  int frames=0,ticks=0,previous=-1;
  on_removal_yield=[&](){
   now_us+=1000;
   if(++ticks%5)return;
   ui.background_tick();
   assert(base_ui::rendered_percent>=previous&&base_ui::rendered_percent<100);
   previous=base_ui::rendered_percent;
   now_us+=25000; // Simulated synchronous display transfer.
   assert(now_us-last<=200000);
   last=now_us;
   ++frames;
  };
  for(int sector=1;sector<=400;sector++){
   now_us+=40000;
   ui.removal_checkpoint(sector*90/400);
   assert(ui.removal_frame_==ManagerUI::kNoRemovalFrame);
  }
  assert(frames>=100&&previous>=89&&now_us-last<=200000);
  on_removal_yield=nullptr;
  now_us=start;
 }
 {
  AppManager manager;ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;
  ui.screen_=ManagerUI::Screen::Remove;ui.remove_=r;ui.remove_pending_=true;
  ui.finished_=ManagerUI::Job::Remove;ui.reply_ok_=false;ui.removal_frame_=99;
  strcpy(ui.reply_error_,"Cannot remove app");
  ui.background_tick();
  assert(!ui.remove_pending_&&ui.item_count()==2&&base_ui::rendered_percent==-1);
  assert(base_ui::selected_status=="Cannot remove app");
 }
 for(auto conflict:{ManagerUI::Job::Favorite,ManagerUI::Job::Install,
                    ManagerUI::Job::Cancel,ManagerUI::Job::Remove}){
  AppManager manager;ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;
  ui.screen_=ManagerUI::Screen::Remove;ui.selected_=1;ui.remove_=r;
  ui.active_=conflict;strcpy(ui.request_.id,"active-request");
  ui.choose();
  assert(ui.queued_==ManagerUI::Job::None&&!strcmp(ui.request_.id,"active-request"));
  assert(!ui.remove_pending_&&ui.item_count()==2&&!strcmp(ui.status_,"Please wait"));
 }
 AppManager m;ManagerUI ui(&m);ui.worker_mutex_=(void*)1;ui.refresh_installed();
 ui.screen_=ManagerUI::Screen::App;ui.selected_=1;strcpy(ui.detail_.description,"Long application summary to read in full");
 ui.choose();assert(ui.reading_&&ui.reading_offset_==0);ui.move(1);assert(ui.reading_offset_==1);ui.move(-1);assert(ui.reading_offset_==0);
 ui.back();assert(!ui.reading_&&ui.screen_==ManagerUI::Screen::App);ui.choose();assert(ui.reading_);ui.choose();assert(ui.reading_);ui.back();assert(!ui.reading_);
 auto &voice=VoiceClient::Instance();voice.active_=true;
 ui.voice_view_=false;voice.state_.changed=42;voice.state_.revision=0;strcpy(voice.state_.text,"Continue talking");
 ui.voice_tick();assert(ui.voice_.changed==42&&!strcmp(ui.voice_.text,"Continue talking"));
 ui.voice_edge(voice_input::Edge::Begin);assert(!voice.Conversing()); // stop even during another view
 auto &b=Board::GetInstance();
 {
  using Notice=ManagerUI::InstallNotice;
  ManagerUI updating(&m);
  updating.screen_=ManagerUI::Screen::Transfer;
  updating.install_running_=true;
  updating.pending_.is_base=true;
  assert(!updating.update_install_notice()&&updating.install_notice_==Notice::Inactive);
  b.display_width=b.display_height=64;
  const auto start=now_us;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Power);
  now_us=start+2999999;
  assert(!updating.update_install_notice()&&updating.install_notice_==Notice::Power);
  now_us++;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Progress);
  now_us=start+6000000;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Apps);
  now_us=start+9000000;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Pairing);
  now_us=start+12000000;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Power);
  updating.cancel_pending_=true;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Inactive);
  updating.cancel_pending_=false;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Power);
  b.animated=false;now_us+=9000000;
  assert(!updating.update_install_notice()&&updating.install_notice_==Notice::Power);
  updating.install_running_=false;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Inactive);
  updating.install_running_=true;updating.pending_.is_base=false;strcpy(updating.pending_.id,"another-app");
  assert(!updating.update_install_notice());
  b.animated=true;b.display_width=128;b.display_height=32;
  updating.wifi_share_notice_=kShareWifiName|kShareWifiPassword;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Sharing);
  updating.redraw();
  assert(base_ui::list_title=="Share Wi-Fi name and password");
  now_us+=3000000;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Progress);
  updating.wifi_share_notice_=0;
  assert(updating.update_install_notice()&&updating.install_notice_==Notice::Inactive);
  b.display_width=b.display_height=320;
 }
 {
  b.connected=true;
  AppManager manager;
  ManagerUI resumed(&manager);resumed.worker_mutex_=(void*)1;
  resumed.access_=terminal::Access::Registered;
  ManifestApp base{};
  base.is_base=true;
  resumed.enter_transfer();
  resumed.install(base,false,true);
  assert(resumed.install_running_&&resumed.displayed_percent_<0);
  resumed.redraw();
  assert(base_ui::selected_status=="Verify package");
  b.display_width=b.display_height=64;
  resumed.redraw(); // start cycling the small-screen update notices
  now_us+=3000000;
  resumed.redraw();
  assert(base_ui::selected_status=="Verify package");
  b.connected=false;b.display_width=b.display_height=320;
 }
 {
  b.display_width=b.display_height=64;
  b.hint="Click: next; double-click: open";
  ManagerUI compact(&m);compact.worker_mutex_=(void*)1;compact.refresh_installed();
  for(bool online:{false,true}){
   b.connected=online;
   compact.access_=online?terminal::Access::Registered:terminal::Access::Offline;
   compact.status_[0]=0;
   compact.navigate(ManagerUI::Screen::Installed);
   assert(compact.item_count()==7&&compact.action(0)==ManagerUI::Action::App);
   assert(compact.action(compact.item_count()-2)==ManagerUI::Action::LauncherUpdate);
   assert(compact.action(compact.item_count()-1)==ManagerUI::Action::WifiSetup);
   compact.redraw();
   assert(base_ui::header_status==(online?"":"Available offline"));
   b.levels[int(BoardButton::Ok)]=true;
   now_us+=100000;compact.poll_buttons();
   now_us+=650000;compact.poll_buttons();
   assert(compact.screen_==ManagerUI::Screen::Installed);
   assert(compact.column_==terminal::Column::Installed);
   b.levels[int(BoardButton::Ok)]=false;
   now_us+=100000;compact.poll_buttons();
   VoiceClient::Instance().Close();
   compact.select_column(terminal::Column::Latest);
   assert(compact.screen_==ManagerUI::Screen::Installed&&compact.selected_==0);
  }
  const auto key=[&](bool down,int64_t elapsed){
   now_us+=elapsed;b.levels[int(BoardButton::Ok)]=down;compact.poll_buttons();
  };
  const auto single=[&]{key(true,100000);key(false,100000);key(false,360000);};
  const auto twice=[&]{key(true,100000);key(false,100000);key(true,100000);key(false,100000);};
  compact.installed_.apps[1]=compact.installed_.apps[0];
  strcpy(compact.installed_.apps[1].id,"offline-2");
  compact.installed_.count=2;
  compact.selected_=0;
  b.connected=false;
  compact.access_=terminal::Access::Offline;
  compact.redraw();
  assert(base_ui::list_total==2&&base_ui::list_position==1);
  compact.selected_=compact.item_count()-1;
  compact.redraw();
  assert(base_ui::list_total==2&&base_ui::list_position==0);
  compact.selected_=0;
  single();assert(compact.selected_==1);
  assert(base_ui::list_total==2&&base_ui::list_position==2);
  key(true,100000);key(false,100000);
  strcpy(compact.installed_.apps[1].id,"changed-after-first-click");
  const int opened=m.opened;
  key(true,100000);key(false,100000);
  assert(m.opened==opened);
  twice();assert(m.opened==opened+1);
  m.opened=opened;
  for(int apps:{0,2}){
   compact.installed_.count=apps;
   compact.selected_=0;
   compact.redraw();
   assert(base_ui::list_total==apps);
   for(int row=std::max(1,apps);row<compact.item_count()-2;row++)
    assert(compact.action(row)==ManagerUI::Action::None);
  }
  b.connected=true;
  compact.network_was_up_=true;
  compact.access_=terminal::Access::Unregistered;
  strcpy(compact.pair_code_,"123456");
  compact.background_tick();
  assert(compact.screen_==ManagerUI::Screen::Registration);
  single();assert(compact.action(compact.selected_)==ManagerUI::Action::Back);
  twice();assert(compact.screen_==ManagerUI::Screen::Installed);
  compact.background_tick();
  assert(compact.screen_==ManagerUI::Screen::Installed);
  b.connected=false;b.display_width=b.display_height=320;
  b.hint="Up/down: choose; confirm: open";
 }
 for(bool buffered:{false,true}){
  b.display_width=b.display_height=64;
  b.hint="Click: next; double-click: open";
  AppManager manager;ManagerUI compact(&manager);compact.worker_mutex_=(void*)1;
  compact.refresh_installed();
  compact.installed_.apps[1]=compact.installed_.apps[0];
  strcpy(compact.installed_.apps[1].id,"second-app");
  compact.installed_.count=2;
  b.use_primary_buffer=buffered;
  const auto key=[&](bool down,int64_t elapsed){
   now_us+=elapsed;
   b.primary_buffer={};b.primary_buffer.down=down;
   if(b.levels[int(BoardButton::Ok)]!=down){
    b.primary_buffer.edges[0]={down,now_us};b.primary_buffer.count=1;
   }
   b.levels[int(BoardButton::Ok)]=down;
   compact.poll_buttons();
  };
  key(true,100000);key(false,40000);
  key(true,350001);
  assert(compact.selected_==1&&manager.opened==0);
  key(false,40000);key(false,350000);
  assert(compact.selected_==1&&manager.opened==0); // old press cannot affect the new selection
  key(true,40000);key(false,40000);key(true,40000);key(false,40000);
  assert(compact.selected_==1&&manager.opened==1);
  b.use_primary_buffer=false;
  b.display_width=b.display_height=320;
  b.hint="Up/down: choose; confirm: open";
 }
 {
  b.touch=b.connected=true;base_ui::test_list_footer=true;
  ManagerUI touch(&m);touch.worker_mutex_=(void*)1;touch.refresh_installed();
  touch.screen_=ManagerUI::Screen::Installed;touch.access_=terminal::Access::Registered;
  const BoardPointer press{100,70,true},release{100,70,false};
  assert(!touch.voice_pointer(true,press));now_us+=100000;
  assert(!touch.voice_pointer(true,release));
  touch.handle_pointer({base_ui::PointerAction::Tap,100,70});
  assert(touch.screen_==ManagerUI::Screen::Installed&&voice.Conversing());
  touch.handle_pointer({base_ui::PointerAction::Tap,100,70});
  assert(touch.screen_==ManagerUI::Screen::Installed&&!voice.Conversing());
  touch.handle_pointer({base_ui::PointerAction::Tap,15,26});
  assert(touch.screen_==ManagerUI::Screen::App);
  touch.handle_pointer({base_ui::PointerAction::Tap,48,20});assert(touch.reading_);
  touch.back();touch.back();assert(touch.screen_==ManagerUI::Screen::Installed);
  assert(!touch.voice_pointer(true,press));now_us+=400000;
  assert(!touch.voice_pointer(true,press));assert(!touch.voice_pointer(true,release));
  assert(touch.screen_==ManagerUI::Screen::Installed);
  voice.Close();base_ui::test_list_footer=false;b.touch=b.connected=false;
 }
 {
  ManagerUI states(&m);
  states.screen_=ManagerUI::Screen::Installed;states.installed_=registry;
  b.connected=false;
  strcpy(states.status_,"Installation cancelled");
  states.redraw();
  assert(base_ui::rendered_notice=="Offline: installed apps"&&base_ui::selected_status=="Installation cancelled");
  states.installed_.count=0;states.redraw();
  assert(base_ui::header_status.empty());
  b.connected=true;
  states.status_[0]=0;
  states.screen_=ManagerUI::Screen::Registration;
  states.access_=terminal::Access::Checking;states.pair_checking_=true;states.redraw();
  assert(base_ui::show_loading&&base_ui::detail_body.empty()&&
         base_ui::selected_status=="Checking registration");
  states.pair_checking_=false;strcpy(states.pair_code_,"123456");states.redraw();
  assert(!base_ui::show_loading&&!base_ui::detail_body.empty()&&
         base_ui::selected_status.empty());
  b.connected=false;
 }
 {
  AppManager modal_manager;ManagerUI modal(&modal_manager);
  modal.worker_mutex_=(void*)1;modal.remove_=r;modal.screen_=ManagerUI::Screen::Remove;
  b.touch=base_ui::test_toolbar=true;
  modal.handle_pointer({base_ui::PointerAction::Tap,1,1});
  assert(modal.screen_==ManagerUI::Screen::Remove&&modal.queued_==ManagerUI::Job::None);
  modal.handle_pointer({base_ui::PointerAction::Tap,10,35});
  assert(modal.screen_==ManagerUI::Screen::App&&modal.queued_==ManagerUI::Job::None);
  modal.screen_=ManagerUI::Screen::Remove;
  modal.handle_pointer({base_ui::PointerAction::Tap,120,35});
  assert(modal.queued_==ManagerUI::Job::Remove);
  b.touch=base_ui::test_toolbar=false;
 }
 {
  ManagerUI nav(&m);
  nav.worker_mutex_=(void*)1;
  b.touch=base_ui::test_toolbar=true;
  nav.screen_=ManagerUI::Screen::App;
  nav.handle_pointer({base_ui::PointerAction::Tap,145,7});
  assert(nav.screen_==ManagerUI::Screen::App);
  nav.handle_pointer({base_ui::PointerAction::NextColumn});
  assert(nav.screen_==ManagerUI::Screen::App);
  nav.screen_=ManagerUI::Screen::Installed;
  nav.handle_pointer({base_ui::PointerAction::Tap,145,7});
  assert(nav.screen_==ManagerUI::Screen::Installed);
  nav.handle_pointer({base_ui::PointerAction::PreviousColumn});
  assert(nav.screen_==ManagerUI::Screen::Info&&nav.column_==terminal::Column::System);
  assert(nav.pointer_target(8,7).tap==ManagerUI::Tap::None);
  assert(nav.item_count()==nav.system_field_count()+2&&
         nav.action(nav.system_field_count())==ManagerUI::Action::LauncherUpdate&&
         nav.action(nav.item_count()-1)==ManagerUI::Action::WifiSetup);
  char wifi_title[48],wifi_note[32];
  nav.item_text(nav.item_count()-1,wifi_title,sizeof(wifi_title),wifi_note,sizeof(wifi_note));
  assert(!strcmp(wifi_title,"Change Wi-Fi"));
  b.wifi_setup_capable=false;
  assert(nav.item_count()==nav.system_field_count()+1&&
         nav.action(nav.item_count()-1)==ManagerUI::Action::LauncherUpdate);
  b.wifi_setup_capable=true;
  nav.pending_valid_=true;
  assert(nav.item_count()==nav.system_field_count()+3&&
         nav.action(nav.item_count()-1)==ManagerUI::Action::WifiSetup&&
         nav.action(nav.system_field_count())==ManagerUI::Action::Transfer&&
         nav.action(nav.system_field_count()+1)==ManagerUI::Action::LauncherUpdate);
  nav.pending_valid_=false;
  nav.handle_pointer({base_ui::PointerAction::NextColumn});
  assert(nav.screen_==ManagerUI::Screen::Installed);
  nav.screen_=ManagerUI::Screen::Registration;
  nav.handle_pointer({base_ui::PointerAction::Tap,8,7});
  assert(nav.screen_==ManagerUI::Screen::Registration);
  nav.handle_pointer({base_ui::PointerAction::Tap,120,38});
  assert(nav.screen_==ManagerUI::Screen::Installed);
  b.touch=base_ui::test_toolbar=false;
 }
 // A task ending must not turn a press on the progress screen into a retry.
 {
  AppManager manager;
  ManagerUI task(&manager);
  task.worker_mutex_=(void*)1;
  task.install_running_=task.pending_valid_=true;
  task.screen_=ManagerUI::Screen::Transfer;
  task.selected_=1;
  task.access_=terminal::Access::Registered;
  b.touch=b.pointer_valid=true;b.pointer_sample={60,70,true};
  task.pointer_.Update(b.pointer_sample,now_us);
  b.levels[int(BoardButton::Ok)]=true;
  task.poll_buttons();
  task.finished_=ManagerUI::Job::Install;task.reply_ok_=false;
  task.background_tick();
  now_us+=800000;
  task.poll_buttons();
  assert(!VoiceClient::Instance().Conversing());
  b.levels[int(BoardButton::Ok)]=false;
  task.poll_buttons();
  assert(task.pointer_.Update({},now_us).action==base_ui::PointerAction::None);
  assert(!task.primary_click_.InProgress());
  b.pointer_sample={};b.touch=b.pointer_valid=false;
 }
 // Automatic provisioning and registration stay independent of current local navigation.
 {
  AppManager manager;
  ManagerUI setup(&manager);
  setup.worker_mutex_=(void*)1;
  setup.refresh_installed();
  setup.auto_checked_=true;
  b.connected=false;
  portal_active=true;
  unsigned shown=portal_shown;
  setup.finished_=ManagerUI::Job::Network;
  setup.background_tick();
  assert(setup.wifi_setup_pending_&&portal_shown==shown);
  setup.background_tick();
  assert(portal_active&&portal_shown==shown+1&&setup.screen_==ManagerUI::Screen::Installed);
  setup.background_tick();
  assert(portal_shown==shown+1&&setup.action(0)==ManagerUI::Action::App);

  setup.choose();
  assert(setup.screen_==ManagerUI::Screen::App&&setup.action(2)==ManagerUI::Action::Open);
  portal_done=true;
  setup.background_tick();
  assert(!portal_active&&setup.queued_==ManagerUI::Job::Register&&setup.screen_==ManagerUI::Screen::App);
  setup.queued_=ManagerUI::Job::None;
  setup.finished_=ManagerUI::Job::Register;
  setup.reply_auth_=0;
  setup.reply_pair_valid_ms_=10000;
  strcpy(setup.reply_code_,"012345");
  setup.background_tick();
  assert(setup.screen_==ManagerUI::Screen::App&&!strcmp(setup.pair_code_,"012345"));
  setup.selected_=2;
  setup.choose();
  assert(manager.opened==1);
  setup.back();
  setup.background_tick();
  assert(setup.screen_==ManagerUI::Screen::Registration&&setup.item_count()==1);
  setup.back();
  assert(setup.screen_==ManagerUI::Screen::Installed&&setup.selected_==0);
  setup.finished_=ManagerUI::Job::Watch;
  setup.reply_auth_=1;
  setup.background_tick();
  assert(setup.screen_==ManagerUI::Screen::Installed&&setup.selected_==0&&
         setup.access_==terminal::Access::Registered&&!setup.pair_code_[0]);
 }
 {
  AppManager manager;
  ManagerUI failure(&manager);
  failure.worker_mutex_=(void*)1;
  b.connected=true;
  failure.network_was_up_=true;
  failure.finished_=ManagerUI::Job::Register;
  failure.reply_auth_=-1;
  failure.background_tick();
  assert(failure.access_==terminal::Access::Unavailable);
  now_us+=4999999;
  failure.background_tick();
  assert(failure.queued_==ManagerUI::Job::None);
  ++now_us;
  failure.background_tick();
  assert(failure.queued_==ManagerUI::Job::Register);
  failure.queued_=ManagerUI::Job::None;
  failure.finished_=ManagerUI::Job::Register;
  failure.reply_auth_=0;
  strcpy(failure.reply_code_,"123456");
  b.connected=false;
  failure.background_tick();
  assert(failure.access_==terminal::Access::Offline&&!failure.pair_code_[0]);
 }
 // A failed saved network gives local control back before the next attempt.
 {
  using Job=ManagerUI::Job;
  ManagerUI local(&m);
  local.worker_mutex_=(void*)1;
  local.refresh_installed();
  local.starting_=local.network_starting_=retry_saved=true;
  b.connected=false;
  local.finished_=Job::Network;
  local.background_tick();
  assert(!local.starting_ && !local.network_starting_ && local.access_==terminal::Access::Offline);
  assert(local.action(0)==ManagerUI::Action::App && local.queued_==Job::None);
  now_us+=4999999;local.background_tick();
  assert(local.queued_==Job::None);
  portal_active=true;
  ++now_us;local.background_tick();
  assert(local.queued_==Job::None);
  portal_active=false;local.background_tick();
  assert(local.queued_==Job::Network && !local.starting_ && !local.network_starting_);
  retry_saved=false;
  local.queued_=Job::None;local.finished_=Job::Register;
  b.connected=true;local.reply_auth_=1;local.reply_update_.checked=true;
  local.background_tick();
  assert(local.market_ready()&&!local.starting_&&local.screen_==ManagerUI::Screen::Installed);
 }
 // Wi-Fi recovers before the previous registration request reports failure.
 // The replacement must start on this tick, without showing an outage.
 enum class CheckSource { Startup, SavedNetworkRetry, Register };
 for(auto source:{CheckSource::Startup,CheckSource::SavedNetworkRetry,CheckSource::Register}){
  using Job=ManagerUI::Job;
  ManagerUI recovering(&m);
  recovering.worker_mutex_=(void*)1;
  recovering.network_was_up_=true;
  recovering.starting_=recovering.network_starting_=source==CheckSource::Startup;
  recovering.pair_checking_=source==CheckSource::Register;
  recovering.active_=recovering.pair_checking_?Job::Register:Job::Network;
  b.connected=false;recovering.background_tick();
  b.connected=true;recovering.background_tick();
  recovering.active_=Job::None;recovering.finished_=Job::Register;
  recovering.reply_auth_=-1;recovering.background_tick();
  assert(recovering.starting_==(source==CheckSource::Startup) && recovering.queued_==Job::Register);
  assert(recovering.access_==terminal::Access::Checking&&!recovering.retry_watch_at_);
  recovering.queued_=Job::None;recovering.finished_=Job::Register;
  recovering.reply_auth_=1;recovering.reply_update_.checked=true;
  recovering.background_tick();
  assert(!recovering.starting_&&recovering.market_ready());
 }
 // Denied proof has no code to show. Retry pairing, not an empty watch.
 for(bool watching:{false,true}){
  using Job=ManagerUI::Job;
  ManagerUI denied(&m);
  denied.worker_mutex_=(void*)1;
  b.connected=denied.network_was_up_=true;
  denied.starting_=!watching;
  if(watching){
   strcpy(denied.pair_code_,"123456");denied.show_registration();
  }
  denied.finished_=watching?Job::Watch:Job::Register;denied.reply_auth_=-2;
  denied.background_tick();denied.background_tick();
  assert(!denied.starting_&&denied.screen_==ManagerUI::Screen::Installed);
  assert(!denied.pair_code_[0]&&!denied.watch_enabled_&&denied.queued_==Job::None);
  now_us+=5000000;denied.background_tick();assert(denied.queued_==Job::Register);
  denied.queued_=Job::None;denied.finished_=Job::Register;denied.reply_auth_=0;
  strcpy(denied.reply_code_,"678901");denied.background_tick();denied.background_tick();
  assert(denied.screen_==ManagerUI::Screen::Registration&&denied.watch_enabled_);
 }
 // Opening setup a second time must not reopen a declined version.
 {
  using Job=ManagerUI::Job;
  ManagerUI again(&m);
  again.worker_mutex_=(void*)1;
  b.connected=again.network_was_up_=again.starting_=true;
  strcpy(again.deferred_ota_version_,"1.10.0");
  again.finished_=Job::Register;again.reply_auth_=1;
  again.reply_update_={true,"1.10.0","abc"};
  again.background_tick();
  assert(again.screen_==ManagerUI::Screen::Installed&&!again.pending_valid_);
  assert(!again.starting_&&!again.ota_prompt_&&again.ota_version_[0]&&again.idle_recheck_);
 }
 // Reconnect while an accepted install owns the worker. Its completion must
 // still be followed by exactly one registration check.
 {
  AppManager manager;
  ManagerUI reconnect(&manager);
  reconnect.worker_mutex_=(void*)1;
  reconnect.refresh_installed();
  reconnect.active_=ManagerUI::Job::Install;
  reconnect.screen_=ManagerUI::Screen::Transfer;
  reconnect.install_running_=true;
  b.connected=false;
  reconnect.background_tick();
  b.connected=true;
  reconnect.background_tick();
  assert(reconnect.queued_==ManagerUI::Job::None&&!reconnect.pair_checking_);
  reconnect.active_=ManagerUI::Job::None;
  reconnect.background_tick();
  assert(reconnect.queued_==ManagerUI::Job::Register&&reconnect.pair_checking_);
  reconnect.queued_=ManagerUI::Job::None;
  reconnect.active_=ManagerUI::Job::Register;
  reconnect.background_tick();
  assert(reconnect.queued_==ManagerUI::Job::None&&reconnect.screen_==ManagerUI::Screen::Transfer);
 }
 // Navigation stays on the requested column while registration is being checked.
 {
  AppManager manager;
  ManagerUI checking(&manager);
  checking.worker_mutex_=(void*)1;
  b.connected=true;
  checking.access_=terminal::Access::Checking;
  checking.switch_page(1);
  assert(checking.screen_==ManagerUI::Screen::Store&&!checking.registration_shown_);
 }
 // Wait for an ongoing direction gesture before presenting a startup prompt.
 for(bool online:{false,true}){
  AppManager manager;
  ManagerUI prompt(&manager);
  prompt.worker_mutex_=(void*)1;
  b.connected=online;
  prompt.access_=online?terminal::Access::Unregistered:terminal::Access::Offline;
  strcpy(prompt.pair_code_,"012345");
  portal_active=prompt.wifi_setup_pending_=!online;
  const auto shown=portal_shown;
  b.levels[int(BoardButton::Down)]=true;
  prompt.poll_buttons();
  now_us+=200000;
  prompt.background_tick();
  assert(portal_shown==shown&&!prompt.registration_shown_);
  b.levels[int(BoardButton::Down)]=false;
  prompt.poll_buttons();
  prompt.background_tick();
  assert(online?prompt.registration_shown_:portal_shown==shown+1);
  portal_active=false;
 }
 // A valid code must not interrupt the first half of a local tap or BOOT gesture.
 for(const bool touch:{false,true}){
  AppManager manager;
  ManagerUI prompt(&manager);
  prompt.worker_mutex_=(void*)1;
  prompt.network_was_up_=true;
  prompt.access_=terminal::Access::Unregistered;
  b.connected=true;
  b.touch=touch;
  const auto announced_before=announcements;
  strcpy(prompt.pair_code_,"012345");
  if(touch)
   (void)prompt.pointer_.Update({8,45,true},now_us);
  else
   (void)prompt.primary_click_.UpdateLevel(true,now_us);
  prompt.background_tick();
  assert(!prompt.registration_shown_&&prompt.screen_==ManagerUI::Screen::Installed);
  assert(announcements==announced_before);
  prompt.pointer_.Cancel();
  prompt.primary_click_.DiscardPress();
  prompt.background_tick();
  assert(prompt.registration_shown_&&prompt.screen_==ManagerUI::Screen::Registration);
  assert(announcements==announced_before+1&&announced_code=="012345");
  prompt.finished_=ManagerUI::Job::Watch;
  prompt.reply_auth_=0;
  strcpy(prompt.reply_code_,"001234");
  prompt.reply_pair_valid_ms_=1000;
  prompt.background_tick();
  assert(announcements==announced_before+2&&announced_code=="001234");
  prompt.finished_=ManagerUI::Job::Watch;
  prompt.background_tick();
  assert(announcements==announced_before+2&&announced_code=="001234");
  now_us+=1000000;
  prompt.background_tick();
  assert(announced_code.empty()&&announcements==announced_before+2);
  prompt.finished_=ManagerUI::Job::Watch;
  strcpy(prompt.reply_code_,"000123");
  prompt.background_tick();
  assert(announced_code=="000123");
  prompt.navigate(ManagerUI::Screen::Installed);
  assert(announced_code.empty());
  prompt.finished_=ManagerUI::Job::Watch;
  strcpy(prompt.reply_code_,"000012");
  prompt.background_tick();
  assert(announced_code.empty()&&announcements==announced_before+3);
 }
 b.touch=false;
 for(const bool modem:{false,true}){
  AppManager manager;
  ManagerUI retry(&manager);
  retry.worker_mutex_=(void*)1;
  b.connected=false;
  b.http=modem;
  retry.finished_=ManagerUI::Job::Network;
  retry.background_tick();
  now_us+=4999999;
  retry.background_tick();
  assert(retry.queued_==ManagerUI::Job::None);
  ++now_us;
  retry.background_tick();
  assert(retry.queued_==(modem?ManagerUI::Job::Network:ManagerUI::Job::None));
 }
 b.http=false;
 {
  AppManager manager;
  ManagerUI boot(&manager);
  boot.worker_mutex_=(void*)1;
  boot.refresh_installed();
  auto click=[&](uint8_t source){
   b.primary_source=source;
   b.levels[int(BoardButton::Ok)]=true; now_us+=50000; boot.poll_buttons();
   b.primary_source=0;
   b.levels[int(BoardButton::Ok)]=false; now_us+=50000; boot.poll_buttons();
   now_us+=350000; boot.poll_buttons();
  };
  b.connected=false;
  boot.starting_=true;
  click(1);
  click(2);
  assert(boot.starting_&&boot.screen_==ManagerUI::Screen::Installed);
  boot.finish_startup();
  click(1);
  assert(boot.screen_==ManagerUI::Screen::App);
 }
 b.connected=false;
 // Touch save during an active conversation reuses its WS, including AT
 // boards. No HTTP job, disconnect, or optimistic saved-state update.
 for(bool modem:{false,true}){
  b.connected=b.touch=true;b.http=modem;voice.active_=true;
  ui.access_=terminal::Access::Registered;ui.screen_=ManagerUI::Screen::App;ui.reading_=false;strcpy(ui.detail_.id,"xiaozhi");ui.detail_.favorited=false;
  const int before=favorite_requests;ui.handle_pointer({base_ui::PointerAction::Tap,142,7});
  assert(favorite_requests==before+1&&favorite_target=="xiaozhi"&&favorite_add&&voice.Conversing()&&!ui.detail_.favorited&&ui.queued_==ManagerUI::Job::None);
 }
 b.touch=b.http=false;voice.Close();
 {
  AppManager manager;ManagerUI limited(&manager);limited.worker_mutex_=(void*)1;
  limited.screen_=ManagerUI::Screen::App;limited.origin_=ManagerUI::Screen::Installed;
  limited.access_=terminal::Access::Registered;
  strcpy(limited.detail_.id,"xiaozhi");b.touch=true;b.connected=false;
  limited.handle_pointer({base_ui::PointerAction::Tap,142,7});
  assert(!limited.detail_.favorited&&limited.queued_==ManagerUI::Job::None);
  limited.voice_edge(voice_input::Edge::Begin);
  assert(!voice.Conversing()&&!strcmp(limited.voice_.status,"Offline"));
  b.connected=true;limited.access_=terminal::Access::Unregistered;
  limited.voice_edge(voice_input::Edge::Begin);
  assert(!voice.Conversing()&&!strcmp(limited.voice_.status,"Register to use voice"));
  limited.access_=terminal::Access::Registered;voice_available=false;
  limited.voice_edge(voice_input::Edge::Begin);
  assert(!voice.Conversing()&&!strcmp(limited.voice_.status,"Voice unavailable"));
  limited.back();
  assert(limited.screen_==ManagerUI::Screen::Installed);
  voice_available=true;b.touch=false;
 }
 // Directory refresh waits for the single AT connection without stopping
 // voice. Wi-Fi can submit the same request while the conversation continues.
 {
  using Job=ManagerUI::Job;
  const auto saved_time=now_us;
  const bool saved_connection=b.connected;
  b.connected=true;
  now_us+=31000000;
  ManagerUI check(&m);
  check.worker_mutex_=(void*)1;
  check.network_was_up_=true;
  check.access_=terminal::Access::Registered;
  check.last_input_=now_us-31000000;
  check.background_tick();
  assert(check.queued_==Job::CheckOTA);
  check.queued_=Job::None;check.finished_=Job::CheckOTA;check.reply_ok_=false;
  check.background_tick();
  assert(check.access_==terminal::Access::Registered && check.retry_ota_at_>now_us);
  check.fetch_page(1,true);
  assert(check.queued_==Job::Catalog);
  check.queued_=Job::None;check.finished_=Job::CheckOTA;check.reply_ok_=true;
  check.reply_app_={};
  check.background_tick();
  assert(check.auto_checked_ && !check.pending_valid_);
  check.invalidate_cloud();
  check.access_=terminal::Access::Unregistered;
  check.background_tick();
  assert(check.queued_!=Job::CheckOTA);
  ManagerUI early(&m);
  early.worker_mutex_=(void*)1;
  early.network_was_up_=true;
  early.access_=terminal::Access::Registered;
  early.last_input_=now_us;
  early.auto_open_seconds_=15;
  early.background_tick();
  assert(early.queued_==Job::CheckOTA&&!early.pending_valid_&&early.auto_open_seconds_==15);
  auto detected = [&](const char* version, const char* digest){
   early.queued_=Job::None;early.finished_=Job::CheckOTA;early.reply_ok_=true;
   early.reply_app_={};early.reply_app_.is_base=true;
   strcpy(early.reply_app_.version,version);strcpy(early.reply_app_.sha256,digest);
   early.background_tick();
  };
  detected("1.4.0","first");
  assert(early.auto_open_seconds_==15&&!early.pending_valid_&&!strcmp(early.ota_version_,"1.4.0"));
  early.navigate(ManagerUI::Screen::Info);
  early.selected_=early.first_action();
  char title[96], subtitle[32];
  early.item_text(early.selected_,title,sizeof(title),subtitle,sizeof(subtitle));
  assert(!strcmp(title,"Launcher update"));
  early.choose();
  assert(early.screen_==ManagerUI::Screen::LauncherUpdate&&early.ota_check_requested_);
  early.background_tick();
  assert(early.queued_==Job::CheckOTA);
  detected("1.4.0","first");
  assert(!early.pending_valid_);
  early.choose();
  early.background_tick();
  detected("1.5.0","second");
  assert(!early.pending_valid_&&!strcmp(early.ota_version_,"1.5.0"));
  early.choose();
  early.background_tick();
  detected("1.5.0","second");
  assert(early.pending_valid_&&early.pending_.is_base&&early.queued_==Job::Install);
  ManagerUI task(&m);
  task.worker_mutex_=(void*)1;
  task.navigate(ManagerUI::Screen::Info);
  task.pending_valid_=true;
  strcpy(task.pending_.id,"other");
  task.selected_=task.system_field_count()+1;
  assert(task.action(task.selected_)==ManagerUI::Action::LauncherUpdate);
  task.choose();
  assert(task.screen_==ManagerUI::Screen::LauncherUpdate&&!task.ota_check_requested_);
  assert(!strcmp(task.ota_status_,"Finish or cancel the current installation"));
  task.back();
  assert(task.action(task.selected_)==ManagerUI::Action::LauncherUpdate);
  task.selected_=task.system_field_count();
  task.choose();
  assert(task.screen_==ManagerUI::Screen::Transfer&&!strcmp(task.pending_.id,"other"));
  ManagerUI offline(&m);
  offline.worker_mutex_=(void*)1;
  offline.navigate(ManagerUI::Screen::Info);
  offline.selected_=offline.first_action();
  b.connected=false;
  offline.choose();
  assert(offline.screen_==ManagerUI::Screen::LauncherUpdate && !strcmp(offline.ota_status_,"Offline"));
  offline.background_tick();
  assert(offline.queued_==Job::None && !offline.ota_check_requested_);
  offline.back();
  assert(offline.screen_==ManagerUI::Screen::Info &&
         offline.action(offline.selected_)==ManagerUI::Action::LauncherUpdate);
  now_us=saved_time;b.connected=saved_connection;
 }
 for(bool modem:{false,true}){
  AppManager manager;ManagerUI sharing(&manager);sharing.worker_mutex_=(void*)1;
  sharing.column_=terminal::Column::Latest;sharing.screen_=ManagerUI::Screen::Store;
  sharing.access_=terminal::Access::Registered;
  b.connected=true;b.http=modem;voice.active_=true;
  sharing.fetch_page(2,true);
  assert(voice.Conversing()&&sharing.desired_page_==2);
  if(modem){
   assert(sharing.queued_==ManagerUI::Job::None&&sharing.catalog_needed_);
   sharing.refresh_list();
   assert(sharing.queued_==ManagerUI::Job::None&&voice.Conversing());
   voice.Close();
   sharing.refresh_list();
  }
  assert(sharing.queued_==ManagerUI::Job::Catalog&&!sharing.catalog_needed_&&sharing.request_page_==2);
  try{sharing.work();}catch(const Stop&){}
  assert(manifest_url.find("page=2")!=std::string::npos);
  voice.Close();b.http=false;
 }
 b.connected=false;ui.access_=terminal::Access::Registered;ui.refresh_list();assert(ui.queued_==ManagerUI::Job::None);
 b.connected=true;ui.access_=terminal::Access::Unregistered;ui.refresh_list();assert(ui.queued_==ManagerUI::Job::None);
 ui.finished_=ManagerUI::Job::Register;ui.reply_auth_=0;strcpy(ui.reply_code_,"123456");ui.network_was_up_=true;
 ui.background_tick();assert(ui.access_==terminal::Access::Unregistered&&!strcmp(ui.pair_code_,"123456"));
 assert(ui.installed_.count==1&&ui.watch_enabled_==false); // event wait is enabled only on idle iteration
 ui.background_tick();assert(ui.watch_enabled_);
 ui.access_=terminal::Access::Registered;ui.watch_enabled_=false;ui.background_tick();assert(!ui.watch_enabled_); // no registered-state watcher
 ui.finished_=ManagerUI::Job::Register;ui.reply_auth_=1;ui.access_=terminal::Access::Unregistered;ui.watch_enabled_=false;ui.background_tick();
 assert(ui.access_==terminal::Access::Registered&&ui.detail_refresh_pending_&&ui.queued_==ManagerUI::Job::None);
 for(const auto origin:{terminal::Column::Installed,terminal::Column::Latest}){
  ManagerUI registered(&m);
  registered.worker_mutex_=(void*)1;
  registered.network_was_up_=registered.auto_checked_=true;
  registered.column_=origin;
  registered.registration_origin_=origin==terminal::Column::Installed?ManagerUI::Screen::Installed:ManagerUI::Screen::Store;
  registered.navigate(ManagerUI::Screen::Registration);
  registered.access_=terminal::Access::Unregistered;
  strcpy(registered.pair_code_,"123456");
  registered.finished_=ManagerUI::Job::Watch;
  registered.reply_auth_=1;
  registered.reply_update_.checked=true;
  registered.background_tick();
  assert(registered.access_==terminal::Access::Registered&&!registered.pair_code_[0]);
  const bool local=origin==terminal::Column::Installed;
  assert(registered.screen_==(local?ManagerUI::Screen::Installed:ManagerUI::Screen::Store));
  assert(registered.queued_==ManagerUI::Job::Catalog);
  registered.reply_index_.reset(new ManifestIndex{});
  registered.reply_index_->count=1;
  strcpy(registered.reply_index_->apps[0].id,"hub-only");
  registered.queued_=ManagerUI::Job::None;
  registered.finished_=ManagerUI::Job::Catalog;
  registered.reply_ok_=true;
  registered.background_tick();
  assert(registered.screen_==(local?ManagerUI::Screen::Installed:ManagerUI::Screen::Store));
  registered.redraw();
  assert(base_ui::list_title==(local?"XIAOKE":"Latest")&&base_ui::header_status.empty());
  if(local)assert(registered.installed_.count==1&&!strcmp(registered.installed_.apps[0].id,"xiaozhi"));
  else assert(registered.index_.count==1&&!strcmp(registered.index_.apps[0].id,"hub-only"));
 }
 {
  ManagerUI waiting(&m);
  waiting.worker_mutex_=(void*)1;
  waiting.network_was_up_=waiting.auto_checked_=true;
  waiting.refresh_installed();
  waiting.registration_origin_=ManagerUI::Screen::Installed;
  waiting.navigate(ManagerUI::Screen::Registration);
  waiting.finished_=ManagerUI::Job::Register;
  waiting.reply_auth_=0;
  waiting.reply_pair_valid_ms_=5000;
  strcpy(waiting.reply_code_,"012345");
  waiting.background_tick();
  const int64_t expiration=waiting.pair_expiry_;
  assert(!strcmp(waiting.pair_code_,"012345")&&expiration==now_us+5000000);
  now_us+=1000000;
  waiting.finished_=ManagerUI::Job::Register;
  waiting.background_tick();
  assert(waiting.pair_expiry_==expiration&&!strcmp(waiting.pair_code_,"012345"));
  waiting.finished_=ManagerUI::Job::Watch;
  waiting.reply_auth_=-1;
  waiting.background_tick();
  assert(waiting.access_==terminal::Access::Unavailable&&!strcmp(waiting.pair_code_,"012345"));
  now_us=expiration;
  waiting.background_tick();
  assert(!waiting.pair_code_[0]&&waiting.queued_==ManagerUI::Job::Register);
  waiting.queued_=ManagerUI::Job::None;
  waiting.finished_=ManagerUI::Job::Register;
  waiting.reply_auth_=0;
  waiting.background_tick();
  assert(!waiting.pair_code_[0]);
  waiting.finished_=ManagerUI::Job::Watch;
  strcpy(waiting.reply_code_,"000042");
  waiting.reply_pair_valid_ms_=10000;
  waiting.background_tick();
  assert(!strcmp(waiting.pair_code_,"000042")&&waiting.pair_expiry_==now_us+10000000);
  waiting.navigate(ManagerUI::Screen::Installed);
  waiting.selected_=0;
  waiting.finished_=ManagerUI::Job::Watch;
  waiting.reply_auth_=1;
  waiting.background_tick();
  assert(waiting.access_==terminal::Access::Registered&&waiting.screen_==ManagerUI::Screen::Installed&&waiting.selected_==0);
  waiting.queued_=ManagerUI::Job::None;
  waiting.pending_valid_=true;
  waiting.install_task_.user=auth_user;
  waiting.install_task_.device=auth_device;
  waiting.index_.count=1;
  waiting.adjacent_[0].count=1;
  waiting.detail_.favorited=true;
  waiting.voice_.count=1;
  auth_user=9;
  const uint32_t previous=waiting.view_generation_;
  waiting.finished_=ManagerUI::Job::Register;
  waiting.background_tick();
  assert(waiting.cloud_user_==9&&waiting.view_generation_>previous&&!waiting.index_.count&&!waiting.adjacent_[0].count);
  assert(!waiting.detail_.favorited&&!waiting.voice_.count&&waiting.pending_valid_&&waiting.install_binding_changed_);
  assert(waiting.screen_==ManagerUI::Screen::Installed&&waiting.selected_==0&&waiting.installed_.count==1);
  auth_user=1;
 }
 ui.queued_=ManagerUI::Job::None;ui.active_=ManagerUI::Job::Install;ui.pending_valid_=true;ui.screen_=ManagerUI::Screen::Transfer;ui.install_running_=true;ui.selected_=1;
 ui.choose();assert(ui.cancel_install_&&ui.active_==ManagerUI::Job::Install); // cancellation never races partition cleanup
 ui.screen_=ManagerUI::Screen::Installed;ui.selected_=0;ui.choose();assert(ui.screen_==ManagerUI::Screen::App || ui.screen_==ManagerUI::Screen::Transfer);if(ui.screen_==ManagerUI::Screen::App){ui.selected_=2;ui.choose();}assert(m.opened==0); // cannot reboot during partition mutation
 ui.active_=ManagerUI::Job::None;ui.screen_=ManagerUI::Screen::Installed;
 ui.screen_=ManagerUI::Screen::Info;ui.selected_=4;assert(ui.action(4)==ManagerUI::Action::Transfer);
 ui.choose();assert(ui.screen_==ManagerUI::Screen::Transfer);
 ui.finished_=ManagerUI::Job::Catalog;ui.reply_ok_=false;ui.request_generation_=ui.view_generation_;account_required=true;ui.background_tick();
 assert(ui.access_==terminal::Access::Unregistered&&ui.pair_checking_);
 assert(ui.queued_==ManagerUI::Job::Register);assert(ui.installed_.count==1);
 account_required=false;ui.queued_=ManagerUI::Job::None;ui.access_=terminal::Access::Registered;ui.network_was_up_=true;ui.screen_=ManagerUI::Screen::Store;b.connected=false;
 ui.background_tick();assert(ui.access_==terminal::Access::Offline&&ui.screen_==ManagerUI::Screen::Installed&&ui.installed_.count==1);
 // Production key polling, with synthetic hardware levels (not a reimplementation).
 b.connected=true;ui.access_=terminal::Access::Registered;ui.active_=ui.queued_=ui.finished_=ManagerUI::Job::None;ui.pending_valid_=false;
 ui.index_.count=3;ui.voice_view_=false;ui.screen_=ManagerUI::Screen::Store;ui.selected_=0;
 const auto tick=[&](BoardButton key,bool down,int64_t elapsed){now_us+=elapsed;b.levels[int(key)]=down;ui.poll_buttons();};
 tick(BoardButton::Down,true,100000);tick(BoardButton::Down,false,100000);assert(ui.selected_==1);
 ui.column_=terminal::Column::Installed;
 // A missing key sample is neither a tap nor a long press at release.
 for(auto key:{BoardButton::Up,BoardButton::Down})for(auto elapsed:{100000,510000}){
  tick(key,true,100000);b.cancelled[int(key)]=true;tick(key,false,elapsed);
  assert(ui.selected_==1&&ui.column_==terminal::Column::Installed&&!base_ui::column_key_press_feedback.pressed);
 }
 tick(BoardButton::Down,true,100000);assert(base_ui::column_key_press_feedback.pressed);
 tick(BoardButton::Down,true,449999);assert(ui.column_==terminal::Column::Installed&&ui.selected_==1);
 tick(BoardButton::Down,true,1);assert(!base_ui::column_key_press_feedback.pressed);
 assert(ui.screen_==ManagerUI::Screen::Store&&ui.column_==terminal::Column::Mine);
 tick(BoardButton::Down,true,900000);assert(ui.column_==terminal::Column::Mine);
 tick(BoardButton::Down,false,100000);assert(ui.column_==terminal::Column::Mine);
 tick(BoardButton::Up,true,100000);tick(BoardButton::Up,true,610000);tick(BoardButton::Up,false,100000);
 assert(ui.screen_==ManagerUI::Screen::Installed&&ui.column_==terminal::Column::Installed);
 // Unbuffered direction keys should also respond on press when there is no page gesture.
 {
  ManagerUI keypad(&m);
  b.display_width=160;b.display_height=80;
  keypad.navigate(ManagerUI::Screen::Installed);
  const auto press=[&](BoardButton key,bool down,int64_t elapsed){
   now_us+=elapsed;b.levels[int(key)]=down;keypad.poll_buttons();
  };
  press(BoardButton::Down,true,100000);assert(keypad.selected_==1);
  press(BoardButton::Down,true,610000);assert(keypad.selected_==1);
  press(BoardButton::Down,false,100000);assert(keypad.selected_==1);
  b.display_width=b.display_height=320;
  keypad.installed_.count=1;
  strcpy(keypad.installed_.apps[0].id,"installed-app");
  strcpy(keypad.detail_.id,"installed-app");
  keypad.navigate(ManagerUI::Screen::App);
  keypad.selected_=3;
  press(BoardButton::Up,true,100000);assert(keypad.selected_==2);
  press(BoardButton::Up,false,100000);assert(keypad.selected_==2);
 }
 ui.queued_=ManagerUI::Job::None;
 // The worker is idle before the UI has consumed the install completion.
 assert(ui.install_running_);
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,true,610000);tick(BoardButton::Ok,false,100000);
 assert(!voice.Conversing()&&ui.screen_!=ManagerUI::Screen::Transfer);
 ui.install_running_=ui.cancel_pending_=false;
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,true,610000);assert(voice.Conversing());
 tick(BoardButton::Ok,true,1000000);assert(voice.Conversing());tick(BoardButton::Ok,false,100000);assert(voice.Conversing());
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,true,610000);assert(!voice.Conversing());tick(BoardButton::Ok,false,100000);
 // On a page without a hold action, buffered keys still move on press.
 {
  b.display_width=160;b.display_height=80;b.use_direction_buffer=true;
  ManagerUI square(&m);square.navigate(ManagerUI::Screen::Installed);
  b.down_buffer.down=true;b.down_buffer.count=1;
  b.down_buffer.edges[0]={true,now_us};
  square.poll_buttons();assert(square.selected_==1);
  now_us+=700000;square.poll_buttons();assert(square.selected_==1);
  b.down_buffer.down=false;b.down_buffer.count=1;
  b.down_buffer.edges[0]={false,now_us};
  square.poll_buttons();assert(square.selected_==1);
  b.up_buffer.count=2;
  b.up_buffer.edges[0]={true,now_us+20000};
  b.up_buffer.edges[1]={false,now_us+50000};now_us+=80000;
  square.poll_buttons();assert(square.selected_==0);
  // Exercise the buffered inputs with six pages enabled.
  b.display_width=b.display_height=240;
  square.access_=terminal::Access::Registered;
  square.navigate(ManagerUI::Screen::Installed);
  square.installed_.count=2;
  const auto press=[&](bool down,int64_t elapsed) {
   now_us+=elapsed;
   b.down_buffer.down=down;
   b.down_buffer.count=1;
   b.down_buffer.edges[0]={down,now_us};
   square.poll_buttons();
  };
  press(true,20000);
  assert(square.selected_==0&&square.down_press_.Pending());
  press(false,50000);
  assert(square.selected_==1&&square.column_==terminal::Column::Installed);
  press(true,20000);
  now_us+=449999;square.poll_buttons();
  assert(square.selected_==1&&square.column_==terminal::Column::Installed);
  ++now_us;square.poll_buttons();
  assert(square.selected_==0&&square.column_==terminal::Column::Mine);
  press(false,50000);
  assert(square.selected_==0&&square.column_==terminal::Column::Mine);
  square.select_column(terminal::Column::Installed);
  b.down_buffer.count=2;
  b.down_buffer.edges[0]={true,now_us+20000};
  b.down_buffer.edges[1]={false,now_us+470000};
  now_us+=500000;square.poll_buttons();
  assert(square.column_==terminal::Column::Mine&&square.selected_==0);
  square.select_column(terminal::Column::Installed);
  b.down_buffer.overflow=b.down_buffer.down=true;
  square.poll_buttons();
  now_us+=600000;square.poll_buttons();
  press(false,30000);
  assert(square.column_==terminal::Column::Installed&&square.selected_==0);
  press(true,20000);
  square.navigate(ManagerUI::Screen::Registration);
  press(false,50000);
  assert(square.screen_==ManagerUI::Screen::Registration);
  b.use_direction_buffer=false;b.display_width=b.display_height=320;
 }
 // Single-key native drivers synthesize a Down edge after the short-click delay.
 b.touch=true;b.hint="Click: next; double-click: open";ui.index_.count=3;ui.voice_view_=false;ui.screen_=ManagerUI::Screen::Store;ui.selected_=1;
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,false,100000);b.edges[int(BoardButton::Down)]=true;
 tick(BoardButton::Ok,false,360000);assert(ui.selected_==2);tick(BoardButton::Ok,false,100000);assert(ui.selected_==2);
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,false,100000);tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,false,100000);
 assert(ui.screen_==ManagerUI::Screen::App);
 ui.reading_=true;ui.reading_offset_=1;
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,false,100000);tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,false,100000);
 assert(!ui.reading_&&ui.screen_==ManagerUI::Screen::App);

 // The dedicated touch target starts and stops voice with one tap. A swipe
 // over the target only scrolls the current list.
 b.touch=true;ui.screen_=ManagerUI::Screen::Store;ui.selected_=1;
 const auto touch_tick=[&](bool down,int64_t elapsed,bool inside=true){
  now_us+=elapsed;
  ui.voice_pointer(true,{inside?80:5,75,down});
 };
 touch_tick(true,30000);touch_tick(false,30000);touch_tick(false,360000);
 assert(ui.selected_==1&&ui.screen_==ManagerUI::Screen::Store);
 touch_tick(true,30000);touch_tick(true,620000);assert(!voice.Conversing());
 touch_tick(false,30000);
 ui.handle_pointer({base_ui::PointerAction::Tap,80,75});assert(voice.Conversing());
 ui.handle_pointer({base_ui::PointerAction::Tap,80,75});
 assert(!voice.Conversing());
 touch_tick(true,30000);touch_tick(true,30000,false);touch_tick(false,400000,false);
 assert(ui.screen_==ManagerUI::Screen::Store);
 ui.selected_=ui.scroll_=0;ui.index_.count=3;
 ui.handle_pointer({base_ui::PointerAction::Next});
 assert(ui.selected_==1&&ui.screen_==ManagerUI::Screen::Store&&!voice.Conversing());
 b.touch=false;

 // A changing PIN row must preserve the selected action and discard a stale tap.
 for(bool compact:{false,true})for(bool task:{false,true}){
  b.touch=true;b.display_width=b.display_height=compact?200:320;
  ManagerUI menu(&m);
  menu.pending_valid_=task;
  menu.refresh_installed();
  menu.navigate(ManagerUI::Screen::Info);
  assert(menu.local_only()==compact);
  for(int offset:{1,2}){
   menu.selected_=menu.item_count()-offset;
   auto expected=offset==1?ManagerUI::Action::WifiSetup:ManagerUI::Action::LauncherUpdate;
   for(bool connected:{true,false}){
    int fields=menu.system_field_count();
    menu.pointer_.Update({15,30,true},now_us);
    lan_install::present=connected;
    menu.adjust_system_focus(fields);
    assert(menu.action(menu.selected_)==expected);
    assert(menu.pointer_.Update({},now_us+80000).action==base_ui::PointerAction::None);
   }
  }
 }
 b.touch=false;b.display_width=b.display_height=320;
 // Small touch panels use the local list for recovery and current installation.
 {
  b.display_width=b.display_height=200;b.touch=b.connected=true;
  ManagerUI small(&m);small.worker_mutex_=(void*)1;small.access_=terminal::Access::Registered;
  small.navigate(ManagerUI::Screen::Installed);
  small.handle_pointer({base_ui::PointerAction::Tap,145,7});
  assert(small.screen_==ManagerUI::Screen::Installed);
  small.select_column(terminal::Column::System);
  small.pending_valid_=true;
  assert(small.screen_==ManagerUI::Screen::Installed);
  small.selected_=std::max(1,int(small.installed_.count))+small.system_field_count();
  assert(small.action(small.selected_)==ManagerUI::Action::Transfer);
  small.choose();
  assert(small.screen_==ManagerUI::Screen::Transfer);
  b.touch=false;b.display_width=b.display_height=320;
 }
 // The six-page profiles share column ordering and app detail.
 {
  b.hint="Turn: choose; press knob: open";
  b.display_width=b.display_height=412;b.touch=true;b.physical_columns=false;
  ManagerUI watcher(&m);watcher.access_=terminal::Access::Registered;watcher.navigate(ManagerUI::Screen::Installed);
  assert(!watcher.local_only());
  watcher.handle_pointer({base_ui::PointerAction::NextColumn});
  assert(watcher.screen_==ManagerUI::Screen::Store&&watcher.column_==terminal::Column::Mine);
  b.touch=false;watcher.select_column(terminal::Column::Installed);
  assert(watcher.local_only());
  watcher.handle_pointer({base_ui::PointerAction::NextColumn});
  assert(watcher.screen_==ManagerUI::Screen::Installed);
  b.display_width=b.display_height=320;b.physical_columns=true;
 }
 {
  b.connected=true;
  for(const char *hint:{"Up/down: choose; confirm: open",
                        "Click: next; double-click: open",
                        "Turn: choose; press: open"}){
   b.hint=hint;
   b.touch=strcmp(hint,"Up/down: choose; confirm: open")!=0;
   ManagerUI menu(&m);menu.worker_mutex_=(void*)1;menu.access_=terminal::Access::Registered;
   menu.refresh_installed();menu.navigate(ManagerUI::Screen::Installed);
   assert(menu.action(menu.selected_)==ManagerUI::Action::App);
   const auto direction=base_ui::PointerAction::NextColumn;
   for(int n=1;n<=int(terminal::Column::Count);++n){
    if(b.touch) menu.handle_pointer({direction});
    else menu.switch_page(1);
    assert(menu.column_==terminal::Column(n%int(terminal::Column::Count)));
    const int items=menu.item_count();
    for(int item=0;item<items;++item)
     assert(menu.action(item)!=ManagerUI::Action::Back);
    const auto screen=menu.screen_;
    menu.back();
    assert(menu.screen_==screen&&menu.column_==terminal::Column(n%int(terminal::Column::Count)));
   }
   menu.switch_page(-1);
   assert(menu.screen_==ManagerUI::Screen::Info&&menu.column_==terminal::Column::System);
   menu.switch_page(1);
   menu.switch_page(1);
   menu.queued_=ManagerUI::Job::None;
   menu.switch_page(1);
   assert(menu.screen_==ManagerUI::Screen::Store&&menu.column_==terminal::Column::Latest);
   try{menu.work();}catch(const Stop&){}
   assert(manifest_url.find("&column=latest")!=std::string::npos&&manifest_url.find("category=")==std::string::npos);
   menu.finished_=ManagerUI::Job::None;
   menu.index_.count=2;strcpy(menu.index_.apps[0].id,"xiaozhi");strcpy(menu.index_.apps[0].name,"App name from Hub");
   strcpy(menu.index_.apps[1].id,"candidate");strcpy(menu.index_.apps[1].sha256,"digest");
   for(int col=int(terminal::Column::Mine);col<int(terminal::Column::System);++col){
    menu.column_=terminal::Column(col);
    menu.navigate(ManagerUI::Screen::Store);
    assert(menu.selected_==0&&menu.item_count()==2&&menu.action(0)==ManagerUI::Action::App&&menu.action(1)==ManagerUI::Action::App);
    char title[128],subtitle[128];menu.item_text(0,title,sizeof(title),subtitle,sizeof(subtitle));
    assert(!strcmp(title,"App name from Hub"));
   }
   strcpy(menu.index_.apps[1].description,"Candidate full summary");
   strcpy(menu.index_.apps[1].publisher,"Candidate publisher");menu.status_[0]=0;
   menu.selected_=0;menu.redraw();assert(base_ui::selected_status.empty());
   ++menu.selected_;menu.redraw();assert(base_ui::selected_status.empty());menu.choose();
   assert(menu.screen_==ManagerUI::Screen::App&&menu.action(menu.selected_)==ManagerUI::Action::Install&&menu.queued_==ManagerUI::Job::None);
   menu.redraw();assert(base_ui::detail_action=="Install app"&&base_ui::detail_body=="Candidate full summary\nCandidate publisher\ncandidate");
   for(int n=0;n<menu.item_count();++n)assert(menu.action(n)!=ManagerUI::Action::Remove&&menu.action(n)!=ManagerUI::Action::Open);
   if(b.touch){
    menu.handle_pointer({base_ui::PointerAction::Tap,50,40});
    assert(menu.reading_&&menu.queued_==ManagerUI::Job::None);
    menu.back();
    const int first=menu.first_action();
    const auto box=base_ui::action_box(base_ui::layout(b),2-first,menu.item_count()-first);
    menu.handle_pointer({base_ui::PointerAction::Tap,box.x+box.width/2,box.y+box.height/2});
   }else menu.choose();
   assert(menu.screen_==ManagerUI::Screen::Transfer&&menu.queued_==ManagerUI::Job::Install);
  }
  b.touch=false;
  for(const char* hint:{"Click: next; double-click: open","Turn: choose; press: open"}){
   b.hint=hint;
   ManagerUI menu(&m);menu.worker_mutex_=(void*)1;menu.access_=terminal::Access::Registered;
   menu.column_=terminal::Column::Mine;menu.index_.count=2;menu.navigate(ManagerUI::Screen::Store);
   menu.selected_=1;
   auto hold=[&]{
    b.levels[int(BoardButton::Ok)]=true;
    now_us+=100000;menu.poll_buttons();
    now_us+=650000;menu.poll_buttons();
    b.levels[int(BoardButton::Ok)]=false;
    now_us+=100000;menu.poll_buttons();
   };
   const auto screen=menu.screen_;
   hold();
   assert(voice.Conversing()&&menu.screen_==screen&&menu.selected_==1);
   hold();
   assert(!voice.Conversing()&&menu.screen_==screen&&menu.selected_==1);
  }
  ManagerUI search(&m);search.worker_mutex_=(void*)1;search.access_=terminal::Access::Registered;
  search.screen_=ManagerUI::Screen::Store;search.voice_view_=true;search.voice_.epoch=17;
  strcpy(search.voice_.filter,R"({"category":"games","subcategory":"arcade"})");
  search.fetch_page(2,true);
  try{search.work();}catch(const Stop&){}
  assert(search_filter==search.voice_.filter&&search.request_epoch_==17);
 }

 // Drive the production worker and its UI handoff separately. A queued
 // intermediate column never goes on the wire, a running one cannot retry.
 {
  using C=terminal::Column;
  using J=ManagerUI::Job;
  static ManagerUI *switch_during_fetch=nullptr;
  static int switch_direction=1;
  static int calls=0;
  static bool partial=true;
  catalog_fetch=[](ManifestIndex *out){
   ++calls;
   if(switch_during_fetch) switch_during_fetch->switch_page(switch_direction);
   out->page=1;out->total=out->count=3;out->epoch=21;
   for(int i=0;i<3;++i){
    auto &a=out->apps[i];
    snprintf(a.id,sizeof(a.id),"item-%d",i);strcpy(a.name,a.id);strcpy(a.version,"1.0");
    memset(a.sha256,'a',64);a.sha256[64]=0;
    out->card_icons[i].state=(partial&&i==1)?CardIcon::Unspecified:CardIcon::Missing;
   }
   return true;
  };
  ManagerUI list(&m);list.worker_mutex_=(void*)1;list.access_=terminal::Access::Registered;
  list.network_was_up_=list.auto_checked_=true;
  const auto finish=[&](){try{list.work();}catch(const Stop&){} list.background_tick();};
  list.select_column(C::Curated);list.switch_page(1);
  assert(list.request_column_==C::Downloads&&list.queued_==J::Catalog);
  finish();
  assert(calls==1&&manifest_url.find("&column=downloads")!=std::string::npos);
  assert(manifest_url.find("&include_categories=0")!=std::string::npos);
  assert(list.index_.count==3&&!list.catalog_loading_&&list.queued_==J::None);
  list.selected_=2;list.redraw();const int scroll=list.scroll_;
  lookup_release=list.index_.apps[1];lookup_installed_catalog=true;
  lookup_icon.state=CardIcon::Available;lookup_icon.side=48;
  lookup_icon.data.reset(new uint8_t[CardIcon::bytes(48)]{});
  list.background_tick();
  assert(list.queued_==J::CatalogIcons&&!list.catalog_loading_);
  finish();
  assert(calls==1&&search_filter==R"({"ids":["item-1"]})");
  assert(list.index_.card_icons[1].state==CardIcon::Available&&list.index_.card_icons[0].state==CardIcon::Missing);
  assert(list.selected_==2&&list.scroll_==scroll&&list.index_.epoch==21&&!list.status_[0]);
  for(int mismatch=0;mismatch<3;++mismatch){
   list.select_column(C::Downloads);finish();list.background_tick();
   assert(list.queued_==J::CatalogIcons);
   lookup_release=list.index_.apps[1];
   if(mismatch==0)lookup_release.sha256[0]='b';
   if(mismatch==1)strcpy(lookup_release.version,"2.0");
   if(mismatch==2)lookup_failures=1;
   finish();list.background_tick();
   assert(list.index_.card_icons[1].state==CardIcon::Unspecified&&list.queued_==J::None&&!list.status_[0]);
  }
  list.select_column(C::Curated);finish();list.background_tick();
  assert(list.queued_==J::CatalogIcons);
  list.switch_page(1);assert(list.queued_==J::Catalog&&list.request_column_==C::Downloads);
  list.select_column(C::System);assert(list.queued_==J::None&&!list.catalog_loading_);
  // A reply that crosses a column change cannot patch an identically
  // named release in the new column. The next page still gets priority.
  list.select_column(C::Latest);finish();list.background_tick();
  lookup_release=list.index_.apps[1];
  try{list.work();}catch(const Stop&){}
  assert(list.finished_==J::CatalogIcons);
  list.select_column(C::Downloads);list.background_tick();
  assert(!list.index_.count&&list.catalog_needed_&&!list.reply_index_);
  list.refresh_list();finish();
  list.fetch_page(2,false);
  assert(list.queued_==J::Catalog&&!list.request_display_);
  list.fetch_page(2,true);
  assert(list.request_display_&&list.request_page_==2&&!list.catalog_needed_);
  calls=0;switch_during_fetch=&list;
  list.select_column(C::Curated);finish();switch_during_fetch=nullptr;
  assert(calls==1&&list.column_==C::Downloads&&list.catalog_needed_&&list.index_.count==0);
  list.auto_checked_=false;list.background_tick();assert(list.queued_==J::None);
  partial=false;list.refresh_list();finish();list.auto_checked_=true;list.background_tick();
  assert(calls==2&&list.index_.count==3&&list.queued_==J::None);
  // A late market reply must leave the installed display refresh pending.
  list.installed_registry_loaded_=true;
  list.installed_.count=1;
  strcpy(list.installed_.apps[0].id,"local-item");
  strcpy(list.installed_.apps[0].version,"1.0");
  switch_direction=-1;switch_during_fetch=&list;
  list.select_column(C::Mine);finish();switch_during_fetch=nullptr;
  assert(list.screen_==ManagerUI::Screen::Installed&&list.catalog_needed_&&!list.index_.count);
  list.refresh_list();
  assert(list.queued_==J::Catalog&&list.request_column_==C::Installed&&!list.catalog_needed_);
  strcpy(lookup_release.id,"local-item");
  strcpy(lookup_release.description,"Updated introduction");
  finish();
  assert(search_filter==R"({"ids":["local-item"]})");
  assert(!strcmp(list.installed_summaries_[0],"Updated introduction")&&!list.catalog_needed_);
  // Opening and immediately closing a detail must not lose a queued list refresh.
  list.select_column(C::Installed);
  assert(list.queued_==J::Catalog);
  list.choose();assert(list.screen_==ManagerUI::Screen::App);
  list.back();
  assert(list.screen_==ManagerUI::Screen::Installed&&list.catalog_needed_&&!list.catalog_loading_);
  strcpy(lookup_release.description,"Refreshed after back");
  list.refresh_list();finish();
  assert(!strcmp(list.installed_summaries_[0],"Refreshed after back")&&!list.catalog_needed_);
  // The original column can still be waiting for its first page when speech ends.
  list.select_column(C::Downloads);
  assert(list.queued_==J::Catalog&&!list.total_known_);
  voice.active_=true;voice.state_=VoiceSnapshot{};
  voice.state_.changed=voice.state_.results_changed=1;
  voice.state_.generation=list.view_generation_;voice.state_.revision=1;voice.state_.count=1;
  list.voice_tick();assert(list.voice_view_);
  list.back();voice.Close();voice.state_=VoiceSnapshot{};
  assert(!list.voice_view_&&list.column_==C::Downloads&&list.catalog_needed_&&!list.catalog_loading_);
  list.refresh_list();finish();
  assert(list.index_.count==3&&list.total_known_&&!list.catalog_needed_);
  // An abandoned speculative page must not trigger a foreground refresh.
  list.fetch_page(2,false);list.voice_view_=true;list.leave_results();
  assert(!list.catalog_needed_&&list.queued_==J::None&&list.page_==1);
  // Confirm installation during a missing-icon lookup and at its UI handoff.
  partial=true;
  for(bool running:{true,false}){
   AppManager installer;installer.save_requests=true;
   ManagerUI installing(&installer);installing.worker_mutex_=(void*)1;
   installing.access_=terminal::Access::Registered;
   installing.network_was_up_=installing.auto_checked_=true;
   installing.select_column(C::Downloads);
   try{installing.work();}catch(const Stop&){}
   installing.background_tick();installing.background_tick();
   assert(installing.queued_==J::CatalogIcons);
   installing.selected_=1;installing.choose();
   assert(installing.action(installing.selected_)==ManagerUI::Action::Install);
   static ManagerUI *confirm=nullptr;
   confirm=&installing;
   if(running) during_search=[](){
    assert(confirm->active_==J::CatalogIcons);
    confirm->choose();
   };
   try{installing.work();}catch(const Stop&){}
   during_search=nullptr;confirm=nullptr;
   assert(installing.finished_==J::CatalogIcons);
   if(!running) installing.choose();
   assert(installing.queued_==J::Install&&installing.install_running_&&installing.pending_valid_);
   assert(!strcmp(installing.request_.id,"item-1")&&installing.screen_==ManagerUI::Screen::Transfer);
   installing.background_tick();
   assert(installing.queued_==J::Install&&!installing.reply_index_);
   const auto attempts=install_attempts;
   if(!running) installing.cancel_install();
   try{installing.work();}catch(const Stop&){}
   assert(installing.finished_==J::Install&&installing.queued_==J::None);
   assert(!strcmp(installer.saved_app.id,"item-1")&&installer.saved_task.belongs_to(auth_user,auth_device));
   assert(install_attempts==attempts+unsigned(running)&&installing.reply_cancelled_!=running);
  }
  list.queued_=J::CheckOTA;list.select_column(C::Latest);assert(list.queued_==J::Catalog);
  list.queued_=J::CheckOTA;list.ota_check_requested_=true;list.select_column(C::Downloads);
  assert(list.queued_==J::CheckOTA&&list.catalog_needed_);
  list.queued_=J::Install;list.select_column(C::Latest);assert(list.queued_==J::Install);
  catalog_fetch=nullptr;lookup_installed_catalog=false;lookup_release={};lookup_icon={};
 }
 // Final columns are independent lazy scopes. No cloud data is fetched for
 // system information; the permanent home remains the local inventory.
 b.hint="Up/down: choose; confirm: open";
 ManagerUI columns(&m);columns.worker_mutex_=(void*)1;columns.access_=terminal::Access::Registered;columns.network_was_up_=true;columns.auto_checked_=true;
 for(int n=1;n<int(terminal::Column::System);n++) {columns.queued_=ManagerUI::Job::None;columns.select_column(terminal::Column(n));assert(columns.screen_==ManagerUI::Screen::Store);assert(columns.queued_==ManagerUI::Job::Catalog&&columns.request_column_==terminal::Column(n));assert(!columns.total_known_&&columns.index_.count==0);}
 columns.queued_=ManagerUI::Job::None;columns.select_column(terminal::Column::System);assert(columns.queued_==ManagerUI::Job::None&&columns.screen_==ManagerUI::Screen::Info);
 voice.active_=true;
 for(const char *removed:{"growth","favorites","likes","comments"}){
  next_voice_action="navigate";
  next_voice_target=removed;
  columns.voice_tick();
  assert(columns.column_==terminal::Column::System&&columns.screen_==ManagerUI::Screen::Info);
 }
 voice.Close();
 columns.select_column(terminal::Column::Mine);const auto old_generation=columns.request_generation_;
 columns.select_column(terminal::Column::Latest);columns.queued_=ManagerUI::Job::None;columns.finished_=ManagerUI::Job::Catalog;columns.reply_ok_=true;columns.request_generation_=old_generation;
 columns.reply_index_.reset(new ManifestIndex{});columns.reply_index_->count=1;strcpy(columns.reply_index_->apps[0].id,"late-private-response");columns.background_tick();
 assert(columns.column_==terminal::Column::Latest&&columns.index_.count==0&&columns.catalog_needed_);
 columns.catalog_needed_=false;columns.fetch_page(1,true);columns.queued_=ManagerUI::Job::None;columns.finished_=ManagerUI::Job::Catalog;columns.reply_ok_=true;columns.reply_index_.reset(new ManifestIndex{});
 auto &batch=*columns.reply_index_;batch.count=8;batch.page=1;batch.total=19;batch.has_more=true;batch.epoch=8;
 for(int n=0;n<8;n++)snprintf(batch.apps[n].id,sizeof(batch.apps[n].id),"first-%d",n);
 columns.background_tick();assert(columns.page_==1&&columns.index_.total==19&&columns.total_known_);
 // A failed speculative read cannot overwrite an active list or turn the
 // edge of the list into a tight request loop. A direction press can retry.
 columns.selected_=6;columns.fetch_page(2,false);
 assert(columns.queued_==ManagerUI::Job::Catalog&&!columns.request_display_);
 columns.queued_=ManagerUI::Job::None;columns.finished_=ManagerUI::Job::Catalog;columns.reply_ok_=false;
 columns.background_tick();
 assert(columns.page_==1&&columns.selected_==6&&columns.index_.count==8&&!columns.status_[0]);
 assert(columns.failed_prefetch_page_==2);
 columns.fetch_page(2,false);
 assert(columns.queued_==ManagerUI::Job::None);
 columns.selected_=7;columns.move(1);assert(columns.request_page_==2&&columns.page_==1&&columns.selected_==7); // old content remains while loading
 columns.queued_=ManagerUI::Job::None;columns.finished_=ManagerUI::Job::Catalog;columns.reply_ok_=false;columns.background_tick();assert(columns.page_==1&&columns.selected_==7);
 columns.move(1);columns.queued_=ManagerUI::Job::None;columns.finished_=ManagerUI::Job::Catalog;columns.reply_ok_=true;columns.reply_index_.reset(new ManifestIndex{});columns.reply_index_->page=2;columns.reply_index_->count=8;columns.reply_index_->total=19;columns.reply_index_->epoch=8;columns.reply_index_->has_more=true;
 columns.background_tick();assert(columns.page_==2&&columns.selected_==0&&!columns.failed_prefetch_page_);
 columns.redraw();
 assert(base_ui::list_total==19&&base_ui::list_position==int(columns.catalog_page_size()+1));
 columns.move(-1);assert(columns.page_==1&&columns.selected_==7&&!strcmp(columns.index_.apps[7].id,"first-7"));
 columns.redraw();
 assert(base_ui::list_total==19&&base_ui::list_position==8);
 {
  ManagerUI results(&m);
  results.worker_mutex_=(void*)1;
  results.access_=terminal::Access::Registered;
  results.network_was_up_=true;
  results.screen_=ManagerUI::Screen::Store;
  results.voice_view_=true;
  results.voice_.page=2;results.voice_.total=19;results.voice_.count=1;
  auto &entry=results.voice_.entries[0];
  strcpy(entry.id,"voice-app-code");strcpy(entry.name,"Voice app");
  strcpy(entry.version,"1.2.3");strcpy(entry.publisher,"Voice uploader");
  results.redraw();
  assert(base_ui::list_position==6);
  results.choose();results.redraw();
  assert(results.screen_==ManagerUI::Screen::App);
  assert(base_ui::detail_body=="Voice uploader\nvoice-app-code");
 }
 {
  const int previous_width=b.display_width,previous_height=b.display_height;
  b.display_width=320;b.display_height=240;
  base_ui::test_info_actions=true;
  for(int n=0;n<=int(terminal::Column::System);++n){
   ManagerUI permanent(&m);
   permanent.access_=terminal::Access::Registered;
   permanent.column_=terminal::Column(n);
   permanent.screen_=n==0?ManagerUI::Screen::Installed:
        n==int(terminal::Column::System)?ManagerUI::Screen::Info:ManagerUI::Screen::Store;
   permanent.total_known_=true;
   permanent.index_.count=4;permanent.index_.total=9;
   permanent.installed_.count=4;
   permanent.selected_=n==int(terminal::Column::System)?0:3;
   permanent.redraw();
   assert(base_ui::rendered_height==240&&!base_ui::rendered_notice_in_footer);
   const int selected=permanent.selected_,scroll=permanent.scroll_;
   const int position=base_ui::list_position,total=base_ui::list_total;
   strcpy(permanent.voice_.status,"Listening");
   permanent.voice_feedback_until_=now_us+4000000;
   permanent.redraw();
   assert(base_ui::rendered_height==240&&base_ui::rendered_notice_in_footer);
   assert(permanent.selected_==selected&&permanent.scroll_==scroll);
   assert(base_ui::list_position==position&&base_ui::list_total==total);
   if(n==0){
    permanent.voice_.status[0]=0;
    const bool connected=b.connected;
    b.connected=false;
    permanent.redraw();
    assert(base_ui::rendered_notice=="Offline: installed apps"&&base_ui::header_status.empty());
    assert(base_ui::rendered_height==240&&base_ui::rendered_notice_in_footer);
    assert(permanent.selected_==selected&&permanent.scroll_==scroll);
    assert(base_ui::list_position==4&&base_ui::list_total==4);
    b.connected=true;
    permanent.redraw();
    assert(base_ui::rendered_notice.empty()&&base_ui::header_status.empty());
    assert(permanent.selected_==selected&&permanent.scroll_==scroll);
    b.connected=connected;
   }
  }
  base_ui::test_info_actions=false;
  b.display_width=previous_width;b.display_height=previous_height;
 }
 {
  ManagerUI cache(&m);
  cache.worker_mutex_=(void*)1;
  cache.index_.card_icons[0].data.reset(new uint8_t[8]{});
  cache.adjacent_[1].card_icons[0].data.reset(new uint8_t[8]{});
  const std::weak_ptr<uint8_t[]> current=cache.index_.card_icons[0].data;
  const std::weak_ptr<uint8_t[]> adjacent=cache.adjacent_[1].card_icons[0].data;
  cache.failed_prefetch_page_=3;
  cache.select_column(terminal::Column::Latest);
  assert(current.expired()&&adjacent.expired()&&!cache.failed_prefetch_page_);
 }
 {
  ManagerUI ranks(&m);
  ranks.worker_mutex_=(void*)1;ranks.access_=terminal::Access::Registered;
  ranks.network_was_up_=true;ranks.auto_checked_=true;
  ranks.select_column(terminal::Column::Curated);
  ranks.queued_=ManagerUI::Job::None;
  ranks.index_.page=ranks.page_=2;ranks.index_.epoch=10;ranks.index_.count=3;
  strcpy(ranks.index_.apps[0].id,"withdrawn");
  strcpy(ranks.index_.apps[1].id,"keep-focus");
  strcpy(ranks.index_.apps[2].id,"another");
  ranks.selected_=1;ranks.adjacent_[0].page=1;ranks.adjacent_[1].page=3;
  const auto expire=[&]{
   ranks.queued_=ManagerUI::Job::None;ranks.finished_=ManagerUI::Job::Catalog;ranks.reply_ok_=false;
   catalog_changed=true;ranks.background_tick();catalog_changed=false;
   assert(ranks.catalog_needed_&&ranks.catalog_refreshing_&&ranks.desired_page_==2);
   assert(!ranks.index_.epoch&&!ranks.adjacent_[0].page&&!ranks.adjacent_[1].page);
   ranks.refresh_list();
   assert(ranks.request_page_==2&&!ranks.request_epoch_&&ranks.selected_==1);
  };
  const auto reply=[&](unsigned page,unsigned total,std::initializer_list<const char*> ids){
   ranks.queued_=ManagerUI::Job::None;ranks.finished_=ManagerUI::Job::Catalog;ranks.reply_ok_=true;
   ranks.reply_index_.reset(new ManifestIndex{});ranks.reply_index_->page=page;
   ranks.reply_index_->total=total;ranks.reply_index_->epoch=11;
   for(auto id:ids)strcpy(ranks.reply_index_->apps[ranks.reply_index_->count++].id,id);
   ranks.background_tick();
  };
  expire();reply(2,12,{"replacement","another","keep-focus"});
  assert(ranks.page_==2&&ranks.selected_==2&&!ranks.adjacent_[0].page&&!ranks.adjacent_[1].page);
  ranks.selected_=1;expire();reply(2,1,{});
  assert(ranks.catalog_needed_&&ranks.desired_page_==1&&ranks.page_==2&&ranks.selected_==1);
  ranks.refresh_list();assert(ranks.request_page_==1&&!ranks.request_epoch_);
  reply(1,1,{"replacement"});
  assert(ranks.page_==1&&ranks.selected_==0&&!ranks.catalog_refreshing_&&ranks.index_.count==1);
 }
 // A detail/reader is a child of temporary search, not a new search scope.
 columns.voice_view_=true;columns.voice_.count=1;columns.voice_.total=23;columns.voice_.revision=5;strcpy(columns.voice_.entries[0].id,"found");strcpy(columns.voice_.entries[0].name,"Found");columns.result_origin_selected_=4;columns.selected_=0;
 strcpy(columns.voice_.entries[0].summary,"在岛屿之间搭桥，连通整张地图。");
 columns.choose();assert(columns.screen_==ManagerUI::Screen::App&&columns.selected_==2&&columns.voice_view_);
 assert(!strcmp(columns.detail_.description,columns.voice_.entries[0].summary));
 columns.back();columns.voice_.installed_mode=true;
 columns.choose();assert(columns.screen_==ManagerUI::Screen::App);
 assert(!strcmp(columns.detail_.description,columns.voice_.entries[0].summary));
 columns.voice_.installed_mode=false;
 columns.back();assert(columns.screen_==ManagerUI::Screen::Store&&columns.voice_view_&&columns.selected_==0);
 auto gen=columns.view_generation_;columns.back();assert(!columns.voice_view_&&columns.selected_==4&&columns.column_==terminal::Column::Latest&&columns.view_generation_>gen);
 {
  AppManager manager;
  ManagerUI launch(&manager);
  launch.worker_mutex_=(void*)1;
  launch.access_=terminal::Access::Registered;
  launch.screen_=ManagerUI::Screen::Store;
  launch.voice_view_=true;
  launch.installed_.count=1;
  strcpy(launch.installed_.apps[0].id,"clock");
  strcpy(launch.installed_.apps[0].label,"app1");
  launch.installed_.apps[0].valid=true;
  launch.voice_.count=1;
  launch.voice_.revision=7;
  strcpy(launch.voice_.entries[0].id,"clock");
  strcpy(launch.voice_.entries[0].name,"Clock");
  voice.active_=true;
  voice.state_=VoiceSnapshot{};
  launch.publish_context();
  assert(!voice_app_detail&&voice_focus=="clock");
  for(auto rev:{0,6,7}){
   next_voice_action="detail";next_voice_target="clock";next_voice_revision=rev;
   launch.voice_tick();
   if(rev!=7)assert(launch.screen_==ManagerUI::Screen::Store);
  }
  launch.publish_context();
  assert(launch.screen_==ManagerUI::Screen::App&&voice_app_detail&&voice_focus=="clock");
  assert(launch.action(launch.selected_)==ManagerUI::Action::Open);
  next_voice_action="open";next_voice_target="clock";
  launch.voice_tick();
  assert(manager.opened==1&&manager.opened_id=="clock");
  launch.back();
  assert(!voice_app_detail&&voice_focus=="clock");
  voice.Close();
 }
 // A queued voice start belongs to the current view while the modem stops watching.
 {
  ManagerUI waiting(&m);
  waiting.worker_mutex_=(void*)1;
  waiting.access_=terminal::Access::Registered;
  waiting.network_was_up_=waiting.auto_checked_=true;
  b.connected=b.http=true;
  voice.Close();
  waiting.navigate(ManagerUI::Screen::Installed);
  waiting.active_=ManagerUI::Job::Watch;
  waiting.voice_edge(voice_input::Edge::Begin);
  waiting.voice_edge(voice_input::Edge::End);
  assert(waiting.voice_start_pending_&&!voice.Conversing());
  waiting.select_column(terminal::Column::System);
  assert(!waiting.voice_start_pending_);
  waiting.voice_edge(voice_input::Edge::Begin);
  assert(waiting.voice_start_pending_);
  assert(waiting.stop_voice()&&!waiting.voice_start_pending_);
  waiting.voice_edge(voice_input::Edge::Begin);
  waiting.voice_edge(voice_input::Edge::End);
  waiting.active_=ManagerUI::Job::None;
  waiting.background_tick();
  assert(voice.Conversing()&&!waiting.voice_start_pending_);
  voice.Close();
  b.http=false;
 }
 // A late result index must never operate the control at that index on another page.
 for(auto screen:{ManagerUI::Screen::Transfer,ManagerUI::Screen::Remove,ManagerUI::Screen::Replace,
                  ManagerUI::Screen::LauncherUpdate,ManagerUI::Screen::Info}){
  AppManager manager;
  ManagerUI task(&manager);
  task.worker_mutex_=(void*)1;
  task.access_=terminal::Access::Registered;
  task.screen_=screen;
  task.voice_view_=true;
  task.voice_.count=2;task.voice_.revision=9;
  strcpy(task.voice_.entries[1].id,"second");
  if(screen==ManagerUI::Screen::Transfer){
   task.pending_valid_=task.install_running_=true;
   task.active_=ManagerUI::Job::Install;
   strcpy(task.pending_.id,"other");
  }
  voice.active_=true;voice.state_=VoiceSnapshot{};
  next_voice_action="detail";next_voice_target="second";next_voice_revision=9;
  task.voice_tick();
  assert(task.screen_==screen&&task.selected_==0&&task.queued_==ManagerUI::Job::None);
  assert(!task.cancel_install_&&!task.remove_pending_&&!task.ota_check_requested_);
  if(screen!=ManagerUI::Screen::Info){
   task.redraw();const int focus=task.selected_;
   // A delayed search response must not take the user out of a protected flow.
   voice.state_.changed=voice.state_.results_changed=1;
   voice.state_.generation=task.view_generation_;voice.state_.revision=10;
   voice.state_.count=1;
   next_voice_action="navigate";next_voice_target="latest";
   task.voice_tick();
   assert(task.screen_==screen&&task.selected_==focus&&task.voice_.revision==9);
   assert(!next_voice_action);
  }
  if(screen==ManagerUI::Screen::Transfer){
   next_voice_action="back";task.voice_tick();
   assert(task.screen_==ManagerUI::Screen::Installed&&!task.cancel_install_);
  }
  voice.Close();
 }
 // Accepted tasks cannot be replaced by a different application; completing
 // in the background never steals a reader or an unrelated selected column.
 columns.pending_valid_=true;strcpy(columns.pending_.id,"accepted");strcpy(columns.pending_.version,"1");strcpy(columns.pending_.sha256,"abc");
 ManifestApp other{};strcpy(other.id,"other");columns.queued_=columns.active_=ManagerUI::Job::None;columns.install(other);
 assert(!strcmp(columns.pending_.id,"accepted")&&columns.screen_==ManagerUI::Screen::Transfer&&columns.queued_==ManagerUI::Job::None);
 // Ending a search during a local flow must preserve that flow until Back.
 for(bool removing:{false,true}){
  ManagerUI flow(&m);
  flow.worker_mutex_=(void*)1;
  flow.column_=terminal::Column::Installed;
  flow.screen_=ManagerUI::Screen::Store;
  flow.result_origin_selected_=1;
  flow.voice_view_=true;flow.voice_.count=1;
  strcpy(flow.voice_.entries[0].id,"clock");
  flow.choose();assert(flow.screen_==ManagerUI::Screen::App);
  if(removing)flow.navigate(ManagerUI::Screen::Remove);
  else {flow.reading_=true;flow.reading_offset_=2;}
  const int selected=flow.selected_;
  flow.leave_results();
  assert(!flow.voice_view_&&flow.selected_==selected);
  if(removing)assert(flow.screen_==ManagerUI::Screen::Remove&&!flow.remove_pending_);
  else assert(flow.screen_==ManagerUI::Screen::App&&flow.reading_&&flow.reading_offset_==2);
  flow.back();assert(flow.screen_==ManagerUI::Screen::App&&!flow.reading_);
  flow.back();assert(flow.screen_==ManagerUI::Screen::Installed&&flow.selected_==1);
 }
 // A conversation may finish while the accepted installation is still visible.
 columns.voice_view_=true;columns.result_origin_selected_=0;
 columns.leave_results();
 assert(!columns.voice_view_&&columns.screen_==ManagerUI::Screen::Transfer&&columns.pending_valid_);
 columns.back();assert(columns.screen_==ManagerUI::Screen::Store&&columns.selected_==0);
 columns.select_column(terminal::Column::System);columns.queued_=ManagerUI::Job::None;columns.finished_=ManagerUI::Job::Install;columns.reply_ok_=true;
 strcpy(columns.reply_app_.id,registry.apps[0].id);columns.background_tick();
 assert(columns.screen_==ManagerUI::Screen::Info&&columns.column_==terminal::Column::System&&columns.completed_valid_&&!columns.pending_valid_);
 {
  ManagerUI recovery(&m);
  recovery.worker_mutex_=(void*)1;
  recovery.network_was_up_=recovery.auto_checked_=true;
  recovery.access_=terminal::Access::Registered;
  recovery.navigate(ManagerUI::Screen::Info);
  recovery.active_=ManagerUI::Job::Install;
  const int configured=b.network_configurations;
  recovery.selected_=recovery.item_count()-1;
  assert(recovery.action(recovery.selected_)==ManagerUI::Action::WifiSetup);
  recovery.choose();
  assert(recovery.network_after_job_);
  recovery.back();
  recovery.active_=ManagerUI::Job::None;
  recovery.background_tick();
  assert(!recovery.network_after_job_&&b.network_configurations==configured&&
         recovery.screen_==ManagerUI::Screen::Info);
  recovery.active_=ManagerUI::Job::Install;
  recovery.selected_=recovery.item_count()-1;
  assert(recovery.action(recovery.selected_)==ManagerUI::Action::WifiSetup);
  recovery.choose();
  recovery.background_tick();
  assert(recovery.network_after_job_&&b.network_configurations==configured);
  recovery.active_=ManagerUI::Job::None;
  recovery.background_tick();
  assert(!recovery.network_after_job_&&b.network_configurations==configured+1&&
         !strcmp(recovery.status_,"Network setup closed"));
  recovery.background_tick();
  assert(b.network_configurations==configured+1&&recovery.screen_==ManagerUI::Screen::Info);
  recovery.pending_valid_=true;
  strcpy(recovery.pending_.id,"accepted");
  recovery.install_task_={1,1,InstallPhase::Space,false};
  recovery.background_tick();
  assert(recovery.queued_==ManagerUI::Job::None);
  recovery.resume_install_=true;
  recovery.install_task_.device=2;
  recovery.background_tick();
  assert(recovery.install_binding_changed_&&recovery.queued_==ManagerUI::Job::None);
  recovery.resume_install_=true;
  recovery.install_task_.phase=InstallPhase::Cancelling;
  b.connected=false;
  recovery.background_tick();
  assert(recovery.queued_==ManagerUI::Job::Cancel&&recovery.cancel_pending_);
  recovery.screen_=ManagerUI::Screen::Transfer;
  assert(recovery.item_count()==2&&recovery.action(1)==ManagerUI::Action::Back);
  recovery.finished_=ManagerUI::Job::Cancel;recovery.queued_=ManagerUI::Job::None;
  recovery.reply_ok_=false;recovery.background_tick();
  assert(!recovery.cancel_pending_&&recovery.action(1)==ManagerUI::Action::Cancel);
  b.connected=true;
 }
 // Voice turns one rendered screen at a time, then loads an adjacent batch.
 {
  ManagerUI results(&m);results.worker_mutex_=(void*)1;results.access_=terminal::Access::Registered;
  results.screen_=ManagerUI::Screen::Store;results.voice_view_=true;
  results.voice_.count=5;results.voice_.total=5;results.voice_.revision=8;results.voice_.epoch=23;
  strcpy(results.voice_.filter,R"({"query":"game","sort":"downloads"})");
  for(int n=0;n<5;n++)snprintf(results.voice_.entries[n].name,sizeof(results.voice_.entries[n].name),"Game %d",n+1);
  base_ui::test_list_rows=3;
  voice.active_=true;voice.state_=VoiceSnapshot{};
  results.redraw();
  results.publish_context();assert(voice_screen_first==1&&voice_screen_last==3);
  auto page=[&](const char *action,uint64_t revision=8){
   next_voice_action=action;next_voice_revision=revision;results.voice_tick();
  };
  page("next_screen",7);
  assert(results.selected_==0&&results.scroll_==0);
  page("next_screen");
  assert(results.selected_==3&&results.scroll_==3&&results.queued_==ManagerUI::Job::None);
  assert(voice_screen_first==4&&voice_screen_last==5);
  page("next_screen");
  assert(results.selected_==3&&results.scroll_==3&&results.queued_==ManagerUI::Job::None);
  page("prev_screen");
  assert(results.scroll_==0&&results.selected_<3);
  page("prev_screen");
  assert(results.scroll_==0&&results.queued_==ManagerUI::Job::None);
  results.voice_.has_more=true;
  page("next_screen");
  assert(results.voice_.page==1&&results.scroll_==3&&results.queued_==ManagerUI::Job::None);
  b.connected=false;
  page("next_screen");
  assert(results.scroll_==3&&results.queued_==ManagerUI::Job::None);
  b.connected=true;
  page("next_screen");
  assert(results.queued_==ManagerUI::Job::Catalog&&results.request_page_==2&&results.voice_.page==1);
  assert(results.request_epoch_==23&&!strcmp(results.request_filter_,results.voice_.filter));
  page("next_screen");
  assert(results.queued_==ManagerUI::Job::Catalog&&!results.catalog_needed_&&results.request_page_==2);
  results.voice_.page=2;
  char title[32],subtitle[32];results.item_text(3,title,sizeof(title),subtitle,sizeof(subtitle));
  assert(!strcmp(title,"4. Game 4"));
  // Locally paged installed results must be painted before the new focus and revision are published.
  const auto saved_registry=registry;
  registry=AppRegistry{};
  registry.count=6;
  for(unsigned n=0;n<registry.count;n++){
   auto &app=registry.apps[n];
   snprintf(app.id,sizeof(app.id),"game-%u",n+1);
   snprintf(app.name,sizeof(app.name),"Game %u",n+1);
  }
  results.voice_.installed_mode=true;
  results.voice_.page=1;results.voice_.total=6;results.voice_.has_more=true;
  results.queued_=ManagerUI::Job::None;
  results.selected_=4;results.redraw();
  const auto before=base_ui::renders;
  page("next_screen");
  assert(base_ui::renders==before+1&&base_ui::list_position==6);
  assert(results.voice_.page==2&&results.voice_.revision==9&&voice_focus=="game-6");
  page("prev_screen",9);
  assert(results.voice_.page==1&&results.voice_.revision==10&&base_ui::list_position==5);
  registry=saved_registry;
  base_ui::test_list_rows=1;
 }
 // Reopening a conversation restores a bounded results batch, without moving
 // the visible detail reader or its scroll position.
 columns.voice_view_=true;columns.screen_=ManagerUI::Screen::App;columns.reading_=true;columns.reading_offset_=2;
 voice.active_=true;voice.state_=VoiceSnapshot{};voice.state_.changed=100;voice.state_.generation=columns.view_generation_;voice.state_.results_changed=100;voice.state_.revision=10;voice.state_.restored=true;
 columns.voice_tick();assert(columns.screen_==ManagerUI::Screen::App&&columns.reading_&&columns.reading_offset_==2);
 voice.Close();b.connected=false;
 columns.voice_tick();assert(columns.screen_==ManagerUI::Screen::App&&columns.reading_&&columns.reading_offset_==2);
 b.connected=true;voice.active_=true;
 voice.state_.changed++;voice.state_.results_changed++;voice.state_.restored=true;
 columns.voice_tick();assert(columns.screen_==ManagerUI::Screen::App&&columns.reading_&&columns.reading_offset_==2);
 columns.handle_pointer({base_ui::PointerAction::NextColumn});
 assert(columns.screen_==ManagerUI::Screen::App&&columns.reading_&&columns.reading_offset_==2);
 columns.reading_=false;columns.screen_=ManagerUI::Screen::Store;columns.completed_valid_=false;
 columns.result_origin_selected_=3;columns.pending_valid_=true;
 strcpy(columns.pending_.id,"accepted");columns.install_task_={1,1,InstallPhase::Waiting,false};
 columns.leave_results();
 assert(!columns.voice_view_&&columns.selected_==3&&columns.pending_valid_&&
        !strcmp(columns.pending_.id,"accepted")&&columns.install_task_.phase==InstallPhase::Waiting);
 columns.pending_valid_=false;
 columns.select_column(terminal::Column::Latest);
 // Starting conversation does not navigate or replace the visible column.
 voice.active_=false;columns.voice_edge(voice_input::Edge::Begin);assert(voice.Conversing()&&columns.column_==terminal::Column::Latest&&!columns.voice_view_);

}
''')
   binary=p/'test';compiler=os.environ.get('CXX') or shutil.which('c++')
   subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-g','-DHOST_TEST=1','-DXIAOKE_PREVIEW_DEVICE_FIXTURES','-DXIAOKE_CARD_ARTWORK=1','-I'+str(p),'-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/manifest'),'-I'+str(ROOT/'main/app_manager'),'-I'+str(ROOT/'main/network'),*library_flags('cjson','cjson'),str(p/'manager.cpp'),str(p/'test.cc'),str(p/'station.cc'),'-o',str(binary)],check=True)
   subprocess.run([str(binary)],check=True)
   # The same production poller also runs against two-key and dedicated-back
   # build profiles, including BOOT physically mapped to the old Back input.
   prefix=(p/'test.cc').read_text().split('int main(){')[0]
   (p/'keys.cc').write_text(prefix+r'''
int main(){
 auto &b=Board::GetInstance();b.connected=true;
 registry.count=1;strcpy(registry.apps[0].id,"local");
 AppManager manager;ManagerUI ui(&manager);ui.worker_mutex_=(void*)1;ui.access_=terminal::Access::Registered;
 ui.index_.count=3;for(int i=0;i<3;i++){snprintf(ui.index_.apps[i].id,64,"app%d",i);strcpy(ui.index_.apps[i].name,"App");}
 ui.screen_=ManagerUI::Screen::Store;ui.refresh_installed();
 constexpr bool swap=(XIAOKE_DEDICATED_BACK||XIAOKE_SELECTION_BACK)&&sizeof(XIAOKE_BACK_KEY_NAME)>1;
 const auto primary=swap?BoardButton::Back:BoardButton::Ok;
 const auto secondary=swap?BoardButton::Ok:BoardButton::Back;
 const auto tick=[&](BoardButton key,bool down,int64_t elapsed){now_us+=elapsed;b.levels[int(key)]=down;ui.poll_buttons();};
 if(XIAOKE_SELECTION_BACK){
  b.hint="Next: choose; confirm: open";
  tick(secondary,true,100000);tick(secondary,false,100000);assert(ui.selected_==1);
  tick(secondary,true,100000);assert(base_ui::column_key_press_feedback.pressed);
  tick(secondary,true,449999);assert(ui.column_==terminal::Column::Installed&&ui.selected_==1);
  tick(secondary,true,1);assert(ui.column_==terminal::Column::Mine&&!base_ui::column_key_press_feedback.pressed);
  tick(secondary,true,1000000);assert(ui.column_==terminal::Column::Mine);tick(secondary,false,100000);
  for(int n=2;n<=int(terminal::Column::Count);++n){
   tick(secondary,true,100000);tick(secondary,true,610000);tick(secondary,false,100000);
   assert(ui.column_==terminal::Column(n%int(terminal::Column::Count)));
  }
  ui.screen_=ManagerUI::Screen::Store;ui.index_.count=3;ui.selected_=0;
 }else{
  b.edges[int(BoardButton::Down)]=true;tick(BoardButton::Down,true,100000);assert(ui.selected_==0);
  tick(BoardButton::Down,false,100000);assert(ui.selected_==1);
 }
 tick(primary,true,100000);tick(primary,false,100000);tick(primary,false,360000);assert(ui.screen_==ManagerUI::Screen::App);
 if(XIAOKE_SELECTION_BACK){
  tick(primary,true,100000);tick(primary,false,100000);tick(primary,true,100000);tick(primary,false,100000);
  assert(ui.screen_==ManagerUI::Screen::Store);
 }else{
  tick(secondary,true,100000);b.cancelled[int(secondary)]=true;tick(secondary,false,100000);
  assert(ui.screen_==ManagerUI::Screen::App);
  tick(secondary,true,100000);tick(secondary,false,100000);assert(ui.screen_==ManagerUI::Screen::Store);
  tick(secondary,true,100000);tick(secondary,true,610000);assert(ui.screen_==ManagerUI::Screen::Store);
  tick(secondary,false,100000);
  tick(BoardButton::Down,true,100000);assert(base_ui::column_key_press_feedback.pressed);
  tick(BoardButton::Down,true,450000);assert(ui.column_==terminal::Column::Mine&&!base_ui::column_key_press_feedback.pressed);
  tick(BoardButton::Down,false,100000);
  assert(ui.column_==terminal::Column::Mine);
 }
 // Temporary views keep their item navigation. Four-key arrows repeat
 // without requiring repeat edges from the BSP.
 if(XIAOKE_SELECTION_BACK){
  ui.screen_=ManagerUI::Screen::App;ui.selected_=0;
  strcpy(ui.detail_.description,"Application summary");
  tick(secondary,true,100000);assert(ui.screen_==ManagerUI::Screen::App&&ui.selected_==1);
  tick(secondary,true,610000);tick(secondary,false,100000);assert(ui.selected_==1);
  ui.reading_=true;ui.reading_offset_=0;tick(secondary,true,100000);tick(secondary,true,610000);tick(secondary,false,100000);assert(ui.reading_&&ui.reading_offset_==1);ui.reading_=false;
 }else{
  ui.screen_=ManagerUI::Screen::Store;ui.voice_view_=true;ui.voice_.count=8;ui.selected_=0;
  tick(BoardButton::Down,true,100000);assert(ui.selected_==1);tick(BoardButton::Down,true,419999);assert(ui.selected_==1);
  tick(BoardButton::Down,true,1);assert(ui.selected_==2);tick(BoardButton::Down,true,110000);assert(ui.selected_==3);tick(BoardButton::Down,false,100000);
 }
 tick(primary,true,100000);tick(primary,true,610000);assert(VoiceClient::Instance().Conversing());
 tick(primary,true,1000000);assert(VoiceClient::Instance().Conversing());tick(primary,false,100000);
 tick(primary,true,100000);tick(primary,true,610000);assert(!VoiceClient::Instance().Conversing());tick(primary,false,100000);
}
''')
   for dedicated,selection,confirm,back in [(0,1,'BOOT',''),(0,1,'','BOOT'),(1,0,'BOOT',''),(1,0,'','BOOT')]:
    with self.subTest(dedicated=dedicated,selection=selection,confirm=confirm,back=back):
     subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
      '-DXIAOKE_DEDICATED_BACK='+str(dedicated),'-DXIAOKE_SELECTION_BACK='+str(selection),
      '-DXIAOKE_CONFIRM_KEY_NAME="'+confirm+'"','-DXIAOKE_BACK_KEY_NAME="'+back+'"',
      '-I'+str(p),'-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/manifest'),
      '-I'+str(ROOT/'main/app_manager'),'-I'+str(ROOT/'main/network'),*library_flags('cjson','cjson'),str(p/'manager.cpp'),str(p/'keys.cc'),'-o',str(binary)],check=True)
     subprocess.run([str(binary)],check=True)


   (p/'three.cc').write_text(prefix+r''' 
int main(){
 auto &b=Board::GetInstance();b.connected=true;
 AppManager m;ManagerUI ui(&m);ui.worker_mutex_=(void*)1;ui.access_=terminal::Access::Registered;ui.network_was_up_=true;
 ui.screen_=ManagerUI::Screen::Store;ui.column_=terminal::Column::Latest;ui.index_.count=3;ui.selected_=1;
 const auto tick=[&](BoardButton key,bool down,int64_t elapsed){now_us+=elapsed;b.levels[int(key)]=down;ui.poll_buttons();};
 // BOOT is mapped to the BSP Back slot; the former confirm slot supplies the
 // missing direction. No input is counted twice or configured over another bus.
 tick(BoardButton::Ok,true,100000);tick(BoardButton::Ok,false,100000);assert(ui.selected_==1+XIAOKE_BACK_DIRECTION);
 tick(BoardButton::Ok,true,100000);assert(base_ui::column_key_press_feedback.pressed);
 tick(BoardButton::Ok,true,449999);assert(ui.column_==terminal::Column::Latest);
 tick(BoardButton::Ok,true,1);assert(!base_ui::column_key_press_feedback.pressed);
 const auto target=terminal::Column(int(terminal::Column::Latest)+XIAOKE_BACK_DIRECTION);
 assert(ui.screen_==ManagerUI::Screen::Store&&ui.column_==target);
 tick(BoardButton::Ok,true,900000);assert(ui.column_==target);tick(BoardButton::Ok,false,100000);
 ui.screen_=ManagerUI::Screen::App;ui.selected_=2;auto column=ui.column_;
 ui.installed_.count=1;strcpy(ui.installed_.apps[0].id,"local");strcpy(ui.detail_.id,"local");
 strcpy(ui.detail_.description,"Application summary");
 tick(BoardButton::Ok,true,100000);assert(ui.selected_==2+XIAOKE_BACK_DIRECTION);
 tick(BoardButton::Ok,true,610000);assert(ui.column_==column);tick(BoardButton::Ok,false,100000);
 assert(ui.selected_==2+XIAOKE_BACK_DIRECTION);
 tick(BoardButton::Back,true,100000);tick(BoardButton::Back,true,610000);assert(VoiceClient::Instance().Conversing());
 tick(BoardButton::Back,true,1000000);assert(VoiceClient::Instance().Conversing());tick(BoardButton::Back,false,100000);
 tick(BoardButton::Back,true,100000);tick(BoardButton::Back,true,610000);assert(!VoiceClient::Instance().Conversing());tick(BoardButton::Back,false,100000);
}
''')
   for direction in [-1,1]:
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
      '-DXIAOKE_BACK_DIRECTION='+str(direction),'-DXIAOKE_DEDICATED_BACK=1','-DXIAOKE_BACK_KEY_NAME="BOOT"',
      '-I'+str(p),'-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/manifest'),
      '-I'+str(ROOT/'main/app_manager'),'-I'+str(ROOT/'main/network'),*library_flags('cjson','cjson'),str(p/'manager.cpp'),str(p/'three.cc'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)

   # Run the production input dispatcher once for every catalog entry, using its
   # firmware compile flags and its screen/input profile. Identical flags share a binary.
   import sys
   sys.path.insert(0, str(ROOT/'scripts'))
   from render_ui_preview import profiles
   boards = [(geometry, row) for geometry, rows in profiles().items() for row in rows]
   adapters = json.loads((ROOT/'main/boards/adapters.json').read_text())
   self.assertEqual({row['id'] for _, row in boards}, set(adapters))
   gestures = json.loads((ROOT/'catalog/wifi-voice-setup.json').read_text())
   cmake_source = (ROOT/'main/CMakeLists.txt').read_text()
   screen_flags = cmake_source[cmake_source.index('foreach(FIELD width height round'):
                               cmake_source.index('if(SCREEN_round')].replace(
                                   '${CMAKE_CURRENT_LIST_DIR}/ui/', str(ROOT/'main/ui')+'/')
   compile_flags = cmake_source[cmake_source.index('file(READ "${BUTTON_NAMES_FILE}"'):
                                cmake_source.index('file(GLOB BOARD_SRCS')].replace('${CMAKE_CURRENT_LIST_DIR}/../catalog/', str(ROOT/'catalog')+'/')
   cmake_test = p/'input_flags.cmake'
   cmake_test.write_text(
    'cmake_minimum_required(VERSION 3.20)\n'
    f'set(BUTTON_NAMES_FILE "{ROOT}/catalog/button-names.json")\n'
    f'file(READ "{ROOT}/main/boards/adapters.json" adapters)\n'
    f'foreach(BASE_BOARD_NAME {" ".join(adapters)})\n'
    'string(JSON dir GET "${adapters}" "${BASE_BOARD_NAME}" directory)\n'
    f'file(READ "{ROOT}/main/boards/${{dir}}/port.json" BOARD_PORT)\n'
    'set(BOARD_COMPILE_DEFINITIONS "")\n' + screen_flags + compile_flags +
    'file(APPEND "${CMAKE_CURRENT_LIST_DIR}/flags.tsv" '
    '"${BASE_BOARD_NAME}\\t${BOARD_COMPILE_DEFINITIONS}\\n")\nendforeach()\n')
   subprocess.run(['cmake', '-P', str(cmake_test)], check=True)
   flags = dict(line.split('\t', 1) for line in (p/'flags.tsv').read_text().splitlines())
   source = p/'board_gestures.cc'
   source.write_text(prefix + (ROOT/'scripts/tests/board_gestures.cc').read_text())
   binaries = {}
   for geometry, row in boards:
    board = row['id']
    with self.subTest(board=board):
     policy = flags[board]
     if policy not in binaries:
      output = p/f'gesture-profile-{len(binaries)}'
      subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
        *['-D'+flag for flag in policy.split(';')], '-I'+str(p), '-I'+str(ROOT/'main/ui'),
        '-I'+str(ROOT/'main'), '-I'+str(ROOT/'main/manifest'), '-I'+str(ROOT/'main/app_manager'),
        '-I'+str(ROOT/'main/network'), *library_flags('cjson','cjson'),
        str(p/'manager.cpp'), str(source), '-o', str(output)], check=True)
      binaries[policy] = output
     env = row['preview_input']
     subprocess.run([str(binaries[policy]), board, env['XIAOKE_PREVIEW_NAVIGATION'],
                     str(int(geometry[2])), str(geometry[0]), str(geometry[1]),
                     str(int(not env.get('XIAOKE_PREVIEW_NO_PHYSICAL_COLUMN'))),
                     str(int(board in gestures['voice_setup'])), row['page_mode'], row['network']], check=True)
