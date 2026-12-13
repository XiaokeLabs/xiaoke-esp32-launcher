"""Run the production registry against old and compact recovery geometries."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]


class RegistryGeometryTests(unittest.TestCase):
    def test_saved_apps_respect_the_loaded_factory_boundary(self):
        with tempfile.TemporaryDirectory() as temporary:
            path=Path(temporary)
            (path/'nvs.h').write_text(r'''
#pragma once
#include <cstddef>
using nvs_handle_t=int;
using esp_err_t=int;
constexpr int ESP_OK=0, ESP_ERR_NVS_NOT_FOUND=1, NVS_READONLY=0, NVS_READWRITE=1, NVS_READWRITE_PURGE=2;
int nvs_open(const char*,int,nvs_handle_t*);
int nvs_get_blob(nvs_handle_t,const char*,void*,size_t*);
int nvs_set_blob(nvs_handle_t,const char*,const void*,size_t);
int nvs_erase_key(nvs_handle_t,const char*);
inline int nvs_purge_all(nvs_handle_t){return ESP_OK;}
int nvs_commit(nvs_handle_t);
void nvs_close(nvs_handle_t);
constexpr int ESP_ERR_NVS_NOT_ENOUGH_SPACE = 4357;
struct nvs_stats_t { size_t available_entries; };
inline size_t cache_available = 630;
inline int nvs_get_stats(const char*, nvs_stats_t* stats) { stats->available_entries=cache_available; return ESP_OK; }
inline int nvs_erase_all(nvs_handle_t) { return ESP_ERR_NVS_NOT_FOUND; }
''')
            (path/'esp_partition.h').write_text(r'''
#pragma once
#include <cstdint>
constexpr int ESP_PARTITION_TYPE_APP=0, ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
constexpr int ESP_PARTITION_SUBTYPE_ANY=255, ESP_PARTITION_SUBTYPE_APP_OTA_MIN=16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX=32;
struct esp_partition_t { uint32_t address,size; uint8_t subtype; };
const esp_partition_t* esp_partition_find_first(int,int,const char*);
''')
            (path/'test.cc').write_text(r'''
#include "app_manager/AppRegistry.hpp"
#include "esp_partition.h"
#include "nvs.h"
#include <cassert>
#include <cstring>
#include <vector>
#include <string>
#include <map>
std::map<std::string,std::vector<unsigned char>> blobs;int writes=0;
esp_partition_t factory{0x20000,0x200000,0}, app{0x220000,0x13000,16};
bool missing=false;
const esp_partition_t* esp_partition_find_first(int,int subtype,const char* label) {
    if(missing)return nullptr;
    return subtype==ESP_PARTITION_SUBTYPE_APP_FACTORY ? &factory : label ? &app : nullptr;
}
int nvs_open(const char*name,int,nvs_handle_t* handle){*handle=!strcmp(name,"xiaoke_apps")?1:2;return ESP_OK;}
int nvs_get_blob(nvs_handle_t handle,const char*key,void* output,size_t* size){
 auto found=blobs.find(std::to_string(handle)+key);if(found==blobs.end())return ESP_ERR_NVS_NOT_FOUND;
 auto &blob=found->second;if(!output){*size=blob.size();return ESP_OK;}if(*size<blob.size())return 2;*size=blob.size();memcpy(output,blob.data(),blob.size());return ESP_OK;
}
int nvs_set_blob(nvs_handle_t handle,const char*key,const void* input,size_t size){++writes;auto first=static_cast<const unsigned char*>(input);blobs[std::to_string(handle)+key]=std::vector<unsigned char>(first,first+size);return ESP_OK;}
int nvs_erase_key(nvs_handle_t handle,const char*key){return blobs.erase(std::to_string(handle)+key)?ESP_OK:ESP_ERR_NVS_NOT_FOUND;}
int nvs_commit(nvs_handle_t){return ESP_OK;}
void nvs_close(nvs_handle_t){}
int main(){
    for(uint32_t size:{0x200000u,0x1c0000u,0x180000u,0x170000u,0x160000u}){
        blobs.clear();factory.size=size;app.address=factory.address+size;
        ManifestApp manifest{};std::strcpy(manifest.id,"xiaozhi");std::strcpy(manifest.name,"Xiaozhi");std::strcpy(manifest.version,"2.5.3");std::strcpy(manifest.description,"Voice chat and conversations");
        std::strcpy(manifest.publisher,"BIN uploader");
        uint8_t id[16]={1};
        assert(app_registry_upsert(manifest,"app_x",16,app.address,app.size,nullptr,0,id));
        AppRegistry loaded;assert(app_registry_load(&loaded));
        assert(loaded.count==1 && loaded.apps[0].address==app.address);
 char summary[128], publisher[64];
 assert(app_registry_summary(loaded.apps[0],summary,sizeof(summary),publisher,sizeof(publisher)));
 assert(!strcmp(summary,manifest.description)&&!strcmp(publisher,manifest.publisher));
 auto wrong=loaded.apps[0];wrong.install_id[0]++;assert(!app_registry_summary(wrong,summary,sizeof(summary)));
 wrong=loaded.apps[0];strcpy(wrong.id,"another-app");assert(!app_registry_summary(wrong,summary,sizeof(summary)));
 wrong=loaded.apps[0];strcpy(wrong.version,"2.5.4");
 assert(!app_registry_summary(wrong,summary,sizeof(summary),publisher,sizeof(publisher))&&!publisher[0]);
 const auto before=writes;assert(app_registry_save_summary(loaded.apps[0],manifest.description,manifest.publisher));assert(writes==before);
 std::string longText;for(int i=0;i<43;++i)longText+="中";assert(app_registry_save_summary(loaded.apps[0],longText.c_str(),manifest.publisher));assert(app_registry_summary(loaded.apps[0],summary,sizeof(summary)));assert(strlen(summary)==126);
 auto invalid=loaded.apps[0];invalid.valid=0;assert(!app_registry_save_summary(invalid,"test",manifest.publisher));
        loaded.apps[0].address-=0x10000;assert(!app_registry_save(loaded));
        assert(app_registry_load(&loaded));
        missing=true;assert(!app_registry_save(loaded));missing=false;
        assert(app_registry_remove("xiaozhi"));assert(app_registry_load(&loaded));assert(!loaded.count);
    }
    factory.size=0xffff0000u;assert(!app_registry_save(AppRegistry{}));
}
''')
            subprocess.run([shutil.which('c++'),'-std=c++17','-O1','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(path),
                '-I'+str(ROOT/'main/app_manager'),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/manifest'),'-I'+str(ROOT/'scripts/tests'),
                str(ROOT/'scripts/tests/local_display_no_flash.cc'),str(ROOT/'main/app_manager/AppRegistry.cpp'),str(path/'test.cc'),'-o',str(path/'test')],check=True)
            subprocess.run([str(path/'test')],check=True)
