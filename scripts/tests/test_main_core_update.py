"""Run real app_main through ordinary, update, cleanup and failure boot paths."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]


class MainCoreUpdateTests(unittest.TestCase):
    def test_interrupted_purge_and_adjacent_live_data(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            (folder / "nvs_platform.hpp").write_text(r'''
#pragma once
#include <cassert>
inline bool locked;
namespace nvs { struct Lock {
    Lock() { assert(!locked); locked=true; }
    ~Lock() { locked=false; }
}; }
''')
            (folder / "nvs_bootloader_private.h").write_text(r'''
#pragma once
#include "nvs_platform.hpp"
#include <cstdint>
#include <cstring>
#include <array>
#include <algorithm>
constexpr int ESP_OK=0, ESP_ERR_NVS_INVALID_STATE=1;
constexpr int ESP_PARTITION_TYPE_DATA=1, ESP_PARTITION_SUBTYPE_DATA_NVS=2;
constexpr int NVS_CONST_PAGE_SIZE=4096, NVS_CONST_ENTRY_SIZE=32, NVS_CONST_ENTRY_COUNT=126;
constexpr int NVS_CONST_PAGE_ENTRY_DATA_OFFSET=64, NVS_CONST_ENTRY_STATE_ERASED=0;
constexpr int NVS_CONST_PAGE_STATE_ACTIVE=1, NVS_CONST_PAGE_STATE_FULL=2, NVS_CONST_NVS_VERSION=254;
constexpr char NVS_DEFAULT_PART_NAME[]="nvs";
struct esp_partition_t { bool readonly=false, encrypted=false; size_t size=8192; };
struct nvs_bootloader_page_header_t { int page_state,nvs_format_version; };
struct nvs_bootloader_page_entry_states_t { uint8_t bits[32]; };
#define NVS_BOOTLOADER_GET_ENTRY_STATE(s,i) ((s->bits[(i)/4] >> (2*((i)%4))) & 3)
inline esp_partition_t part;
inline std::array<uint8_t,8192> flash;
inline int writes, cut, reads, fault;
inline auto esp_partition_find_first(int type,int subtype,const char *name) {
    assert(locked && type==1 && subtype==2 && !strcmp(name,"nvs"));
    return &part;
}
inline int nvs_bootloader_read_page_header(const esp_partition_t*,size_t page,nvs_bootloader_page_header_t *h) {
    *h={int(page+1),254};
    if(fault==1)return ESP_ERR_NVS_INVALID_STATE;
    if(fault==2)h->page_state=3;
    if(fault==3)h->nvs_format_version=253;
    return fault==4 ? -1 : 0;
}
inline int nvs_bootloader_read_page_entry_states(const esp_partition_t*,size_t page,nvs_bootloader_page_entry_states_t *s) {
    memcpy(s->bits,flash.data()+page*4096+32,32);
    if(fault==5 && ++reads==2)s->bits[0]^=2;
    return fault==6 ? -1 : 0;
}
inline int esp_partition_read_raw(const esp_partition_t*,size_t off,void *out,size_t n) {
    assert(locked && off+n<=flash.size());
    memcpy(out,flash.data()+off,n);
    return fault==7 ? -1 : 0;
}
inline int esp_partition_write_raw(const esp_partition_t*,size_t off,const void *in,size_t n) {
    assert(locked && off%32==0 && n%32==0 && off+n<=flash.size());
    ++writes;
    for(size_t i=off;i<off+n;++i){
        const auto index=(i%4096)/32;
        assert(index>=2 && ((flash[i/4096*4096+32+(index-2)/4]>>(2*((index-2)%4)))&3)==0);
        assert(!static_cast<const uint8_t*>(in)[i-off]);
        if(cut==0)return -1;
        if(cut>0)--cut;
        if(fault!=8)flash[i]=0;
    }
    return 0;
}
''')
            (folder / "test.cc").write_text(r'''
#include "nvs_bootloader_private.h"
#include "NvsRecovery.hpp"
int main(){
    flash.fill(0x65);
    for(int page:{0,4096}) {
        // 0 = deleted, 1 = invalid, 2 = live, 3 = empty.
        std::fill_n(flash.begin()+page+32,32,0xe4);
        std::fill_n(flash.begin()+page+34,18,0);
        flash[page+63]=0xc2;
    }
    const auto original=flash;
    auto expected=flash;
    int bytes=0;
    for(int page:{0,4096})for(int i=0;i<126;++i)
        if(((flash[page+32+i/4]>>(2*(i%4)))&3)==0){
            std::fill_n(expected.begin()+page+64+i*32,32,0);
            bytes+=32;
        }
    cut=-1;
    for(fault=1;fault<=8;++fault){
        reads=writes=0;
        assert(finish_interrupted_nvs_purge()==(fault<=3));
        assert(!locked && flash==original && writes==int(fault==8));
    }
    fault=0;
    for(int i=0;i<bytes;i+=17){
        flash=original;cut=i;assert(!finish_interrupted_nvs_purge());
        cut=-1;assert(finish_interrupted_nvs_purge() && flash==expected);
        writes=0;assert(finish_interrupted_nvs_purge() && !writes && !locked);
    }
    for(auto invalid:{esp_partition_t{true,false},esp_partition_t{false,true},esp_partition_t{false,false,8191}}){
        flash=original;part=invalid;assert(!finish_interrupted_nvs_purge()&&!writes&&flash==original);
    }
}
''')
            subprocess.run([os.environ.get('CXX') or shutil.which('c++'), '-std=c++17', '-O1',
                            '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                            '-I'+str(folder), '-I'+str(ROOT/'main/app_manager'),
                            str(ROOT/'main/app_manager/NvsRecovery.cpp'), str(folder/'test.cc'),
                            '-o', str(folder/'test')], check=True)
            subprocess.run([str(folder/'test')], check=True)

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
namespace native_boot {
inline bool clear_retired(){events.push_back("scratch");return true;}
}
inline bool purge_ok=true;
inline bool finish_interrupted_nvs_purge(){
 assert(nvs_ready&&events==std::vector<std::string>{"nvs"});
 events.push_back("purge");return purge_ok;
}
using nvs_handle_t=int;
constexpr int NVS_READWRITE_PURGE=2;
inline int nvs_open(const char* group,int mode,nvs_handle_t* handle){
 assert(nvs_ready&&std::strcmp(group,"xiaoke_ui")==0&&mode==NVS_READWRITE_PURGE);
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
            for name in ['AppManager.hpp','CoreUpdate.hpp','NvsRecovery.hpp','BootScratch.hpp','http_client.h','board.h','config.h',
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
 if(mode==7)purge_ok=false;
 bool restarted=false,paused=false;
 try{app_main();}catch(const Restart&){restarted=true;}catch(const Paused&){paused=true;}
 assert(live_managers==0);
 auto has=[](const char* s){return std::find(events.begin(),events.end(),s)!=events.end();};
 assert(has("purge")==nvs_ready);
 assert(has("scratch")== (mode==0||mode==6||mode==7));
 if(mode==0||mode==6||mode==7){
  assert(!restarted&&!paused&&has("ui")&&!network&&!has("network"));
  assert(has("save_language")==language_missing&&has("commit_language")==language_missing);
  auto pos=[](const char* s){return std::find(events.begin(),events.end(),s)-events.begin();};
  assert(pos("display")<pos("manager")&&pos("manager")<pos("ui"));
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
            for mode in range(8):subprocess.run([str(folder/'test'),str(mode)],check=True)
