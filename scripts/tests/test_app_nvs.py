"""Run the production NVS mapping with separate Core and App NVS adapters."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class AppNVSTest(unittest.TestCase):
    def test_only_seed_declared_keys_in_new_private_nvs(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "esp_partition.h").write_text("""
#pragma once
#include <cstdint>
struct esp_partition_t { const char *label; int subtype; };
constexpr int ESP_OK=0, ESP_PARTITION_SUBTYPE_DATA_NVS=2;
""")
            (path / "nvs.h").write_text("""
#pragma once
#include <cstddef>
#include <cstdint>
using nvs_handle_t=int;
using esp_err_t=int;
constexpr int NVS_READONLY=0,NVS_READWRITE=1,ESP_ERR_NVS_NOT_FOUND=4;
int nvs_open(const char *,int,nvs_handle_t *);
int nvs_open_from_partition(const char *,const char *,int,nvs_handle_t *);
int nvs_get_u8(int,const char *,uint8_t *); int nvs_get_str(int,const char *,char *,size_t *);
int nvs_set_str(int,const char *,const char *); int nvs_commit(int); void nvs_close(int);
int nvs_erase_key(int,const char *);
""")
            (path / "nvs_flash.h").write_text("""
#pragma once
int nvs_flash_init_partition(const char *); int nvs_flash_deinit_partition(const char *);
""")
            (path / "test.cpp").write_text(r'''
#include "AppNVS.hpp"
#include <cassert>
#include <map>
#include <string>
const char *transport="wifi";
bool fail_ssid=false;
int mounts=0, commits=0, core_opens=0;
std::map<std::string,std::string> values;
int nvs_flash_init_partition(const char *p){assert(!strcmp(p,"d001e0000_00"));++mounts;return 0;}
int nvs_flash_deinit_partition(const char *){--mounts;return 0;}
int nvs_open(const char *name,int mode,int *h){assert(!strcmp(name,"xiaoke_net")&&!mode);++core_opens;*h=1;return 0;}
int nvs_open_from_partition(const char *p,const char *name,int mode,int *h){
    assert(mounts==1&&!strcmp(p,"d001e0000_00")&&!strcmp(name,"station")&&mode==NVS_READWRITE);*h=2;return 0;
}
int nvs_get_u8(int h,const char *,uint8_t *v){assert(h==1);*v=1;return 0;}
int nvs_get_str(int h,const char *key,char *v,size_t *size){
    if(h==2) return values.count(key)?0:ESP_ERR_NVS_NOT_FOUND;
    const char *s=!strcmp(key,"transport")?transport:!strcmp(key,"ssid")?"local-net":"test-pass";
    assert(strlen(s)<*size);strcpy(v,s);return 0;
}
esp_err_t credential_storage::Read(nvs_handle_t h,const char *key,size_t limit,std::string &value,bool *,Domain){
    assert(limit==64&&!strcmp(key,"pass"));
    char password[65];size_t size=sizeof(password);
    const auto err=nvs_get_str(h,key,password,&size);
    if(err==ESP_OK)value=password;
    return err;
}
void credential_storage::Wipe(void *p,size_t n){memset(p,0,n);}
int nvs_set_str(int h,const char *k,const char *v){
    assert(h==2);
    if(fail_ssid && !strcmp(k,"network_name")) return -1;
    values[k]=v;
    return 0;
}
int nvs_erase_key(int h,const char *k){assert(h==2);values.erase(k);return 0;}
int nvs_commit(int h){assert(h==2);++commits;return 0;}
void nvs_close(int){}
int main(){
    esp_partition_t data{"d001e0000_00",2}, core{"nvs",2};
    const ManifestNVS both{"settings","station","network_name","network_pass","",""};
    app_nvs::seed(&core,both,"zh-CN","dark",true);
    app_nvs::seed(&data,{},"zh-CN","dark",true);
    transport="rndis";app_nvs::seed(&data,both,"zh-CN","dark",true);transport="wifi";assert(!commits&&values.empty());
    app_nvs::seed(&data,both,"zh-CN","dark",true);
    assert(!mounts&&commits==1&&values.size()==2&&values.at("network_name")=="local-net"&&values.at("network_pass")=="test-pass");
    values={{"network_name","chosen-by-app"}};
    app_nvs::seed(&data,both,"zh-CN","dark",true);
    assert(!mounts&&commits==1&&values.size()==1&&values.at("network_name")=="chosen-by-app");
    values.clear();
    app_nvs::seed(&data,{"settings","station","network_name","","",""},"zh-CN","dark",true);
    assert(!mounts&&commits==2&&values.size()==1&&values.at("network_name")=="local-net");
    values.clear();fail_ssid=true;
    app_nvs::seed(&data,both,"zh-CN","dark",true);
    assert(!mounts&&values.empty());
    fail_ssid=false;
    int before=commits;
    const ManifestNVS all{"settings","station","network_name","network_pass","locale","appearance"};
    app_nvs::seed(&data,all,"zh-CN","dark",true);
    assert(!mounts&&commits==before+1&&values.size()==4);
    assert(values.at("locale")=="zh-CN"&&values.at("appearance")=="dark");
    transport="ml307"; values={{"locale","ja"}}; before=commits;
    app_nvs::seed(&data,all,"zh-CN","mono",true);
    assert(!mounts&&commits==before+1&&values.size()==2);
    assert(values.at("locale")=="ja"&&values.at("appearance")=="mono");
    transport="wifi";
    const int core_opens_before_local = core_opens;
    values.clear();
    app_nvs::seed(&data,all,"zh-CN","light",false);
    assert(core_opens==core_opens_before_local && !mounts && values.size()==2);
    assert(values.at("locale")=="zh-CN" && values.at("appearance")=="light");

    // A local reinstall can fill missing display preferences without replacing App data.
    values={{"locale","ja"},{"network_name","chosen-by-app"},{"network_pass",""},{"score","42"}};
    app_nvs::seed(&data,all,"zh-CN","light",false);
    assert(core_opens==core_opens_before_local && !mounts && values.size()==5);
    assert(values.at("locale")=="ja" && values.at("appearance")=="light");
    assert(values.at("network_name")=="chosen-by-app" && values.at("network_pass").empty());
    assert(values.at("score")=="42");
}
''')
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", directory,
                            "-I", str(ROOT / "main/network"), str(path / "test.cpp"),
                            "-o", str(path / "test")], check=True)
            subprocess.run([str(path / "test")], check=True)
