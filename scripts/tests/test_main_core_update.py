"""Run real app_main through ordinary, update, cleanup and failure boot paths."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]


class MainCoreUpdateTests(unittest.TestCase):
    def test_normal_allocation_order_and_update_before_peripherals(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder=Path(temporary)
            (folder/'freertos').mkdir()
            (folder/'boot_stubs.hpp').write_text(r'''
#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "theme.hpp"
inline std::vector<std::string> events;
inline bool display=false,network=false,nvs_ready=true,cleanup_ok=true,language_missing=false;
inline int live_managers=0;
using esp_err_t=int;
constexpr int ESP_OK=0;
struct Restart{};struct Paused{};
enum class CoreUpdateAction {None,Restart,Reclaim,Failed};
inline CoreUpdateAction action=CoreUpdateAction::None;
struct CoreUpdateRecord{};
struct AppManager {
 AppManager(){++live_managers;events.push_back("manager");}
 ~AppManager(){--live_managers;events.push_back("destroy");}
};
inline CoreUpdateAction core_update_resume(CoreUpdateRecord*){events.push_back("resume");return action;}
inline bool http_finish_core_update(AppManager*){assert(!display&&!network&&live_managers==1);events.push_back("cleanup");return cleanup_ok;}
inline void http_reclaim_legacy_storage(AppManager*,void (*progress)(unsigned)){
 assert(display&&!network&&live_managers==1);events.push_back("sweep");progress(50);
}
inline const char* http_ui_theme(){return "light";}
struct Board {
 static Board& GetInstance(){static Board b;return b;}
 void Initialize(){assert(live_managers==0);events.push_back("board");}
 void DisplayInit(){display=true;events.push_back("display");}
 bool StartNetwork(){assert(display&&live_managers==1);network=true;events.push_back("network");return true;}
 bool NetworkConnected(){return true;}
 bool SynchronizeClock(){return true;}
};
namespace base_ui {
inline void reset_text_pages(){}
inline bool animate_footer(Board&){return false;}
inline void message(Board&,const char* title,const char*,const char*,const char*,const char*,
                    bool=false,bool=false,bool=true,StatusTone=StatusTone::Notice){
 if(std::string(title)=="RECOVERY")events.push_back("recovery");
}
}
struct ManagerUI {
 explicit ManagerUI(AppManager*){}
 void run(){assert(display&&!network&&live_managers==1);events.push_back("ui");}
};
inline int nvs_flash_init(){events.push_back("nvs");return nvs_ready?0:1;}
using nvs_handle_t=int;
constexpr int NVS_READWRITE=1;
inline int nvs_open(const char* group,int mode,nvs_handle_t* handle){
 assert(nvs_ready&&std::strcmp(group,"xiaoke_ui")==0&&mode==NVS_READWRITE);
 *handle=1;return ESP_OK;
}
inline int nvs_get_str(nvs_handle_t,const char* key,char* value,size_t* size){
 if(std::strcmp(key,"theme")==0){
  if(*size<sizeof("light"))return 1;
  std::memcpy(value,"light",sizeof("light"));*size=sizeof("light");return ESP_OK;
 }
 assert(std::strcmp(key,"language")==0);
 if(*size<3)return 1;
 if(!language_missing){std::memcpy(value,"en",3);*size=3;return ESP_OK;}
 return 1;
}
inline int nvs_set_str(nvs_handle_t,const char* key,const char* value){
 assert(std::strcmp(key,"language")==0&&std::strcmp(value,"en")==0);
 events.push_back("save_language");return ESP_OK;
}
inline int nvs_commit(nvs_handle_t){events.push_back("commit_language");return ESP_OK;}
inline void nvs_close(nvs_handle_t){}
inline const char* esp_err_to_name(int){return "error";}
inline const char* i18n_text(const char*value){return value;}
inline const char* i18n_compact(const char*value){return value;}
inline void i18n_set_lang(const char*){}
inline const char* i18n_current_lang(){return "en";}
inline const char* I18N_BACKUP_LANG="en";
struct esp_partition_t {const char* label;int subtype;};
inline const esp_partition_t* esp_ota_get_running_partition(){static esp_partition_t p{"factory",0};return &p;}
inline void esp_restart(){events.push_back("restart");throw Restart{};}
inline void vTaskDelay(int){throw Paused{};}
#define pdMS_TO_TICKS(x) (x)
template<class... Args> void test_log(const char*,const char*,Args&&...){}
#define ESP_LOGI(...) test_log(__VA_ARGS__)
#define ESP_LOGW(...) test_log(__VA_ARGS__)
#define ESP_LOGE(...) test_log(__VA_ARGS__)
''')
            for name in ['AppManager.hpp','CoreUpdate.hpp','http_client.h','board.h','config.h',
                         'i18n_strings.h','manager_ui.h','list_renderer.hpp','esp_log.h',
                         'esp_ota_ops.h','esp_system.h','esp_err.h','nvs.h','nvs_flash.h',
                         'freertos/FreeRTOS.h','freertos/task.h']:
                (folder/name).write_text('#include "boot_stubs.hpp"\n')
            (folder/'test.cc').write_text(r'''
#include "boot_stubs.hpp"
#include <algorithm>
#include <cstdlib>
extern "C" void app_main();
int main(int,char** argv){
 int mode=std::atoi(argv[1]);
 if(mode==1)action=CoreUpdateAction::Restart;
 if(mode==2||mode==3)action=CoreUpdateAction::Reclaim;
 if(mode==3)cleanup_ok=false;
 if(mode==4)action=CoreUpdateAction::Failed;
 if(mode==5)nvs_ready=false;
 if(mode==6)language_missing=true;
 bool restarted=false,paused=false;
 try{app_main();}catch(const Restart&){restarted=true;}catch(const Paused&){paused=true;}
 assert(live_managers==0);
 auto has=[](const char* s){return std::find(events.begin(),events.end(),s)!=events.end();};
 assert(has("sweep")== (mode==0||mode==6));
 if(mode==0||mode==6){
  assert(!restarted&&!paused&&has("ui")&&!network&&!has("network"));
  assert(has("save_language")==language_missing&&has("commit_language")==language_missing);
  auto pos=[](const char* s){return std::find(events.begin(),events.end(),s)-events.begin();};
  assert(pos("display")<pos("manager")&&pos("manager")<pos("sweep")&&pos("sweep")<pos("ui"));
 }else if(mode==1||mode==2){
  assert(restarted&&!paused&&!display&&!network&&!has("board")&&!has("ui"));
  assert(has("cleanup")== (mode==2));
 }else{
  assert(paused&&!restarted&&display&&!network&&!has("ui")&&has("recovery"));
  assert(has("manager")== (mode==3));
  if(mode==5)assert(!has("resume"));
  assert(!has("save_language"));
 }
}
''')
            subprocess.run([os.environ.get('CXX') or shutil.which('c++'),'-std=c++17',
                '-O1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                '-I'+str(folder),'-I'+str(ROOT/'main/ui'),str(ROOT/'main/main.cpp'),str(folder/'test.cc'),
                '-o',str(folder/'test')],check=True)
            for mode in range(7):subprocess.run([str(folder/'test'),str(mode)],check=True)
