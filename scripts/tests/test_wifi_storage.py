"""Exercise the production Wi-Fi persistence paths with Mbed TLS and an NVS double."""
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


class CredentialStorageTest(unittest.TestCase):
    def test_only_encrypted_reconnect_data(self):
        pkg_config = shutil.which("pkg-config")
        if not pkg_config or subprocess.run([pkg_config, "--exists", "mbedcrypto"]).returncode:
            self.skipTest("host Mbed TLS development files are unavailable")
        crypto_flags = shlex.split(subprocess.check_output(
            [pkg_config, "--cflags", "--libs", "mbedcrypto"], text=True))
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / "esp_mac.h").write_text("#pragma once\n#include <cstdint>\nint esp_efuse_mac_get_default(uint8_t *);\n")
            (tmp / "esp_random.h").write_text("#pragma once\n#include <cstddef>\nvoid esp_fill_random(void *, size_t);\n")
            (tmp / "nvs.h").write_text(r'''
#pragma once
#include <cstddef>
#include <cstdint>
using nvs_handle_t=int;
using esp_err_t=int;
constexpr int ESP_OK=0, ESP_FAIL=1, ESP_ERR_INVALID_ARG=2, ESP_ERR_INVALID_CRC=3,
    ESP_ERR_NVS_NOT_FOUND=4, ESP_ERR_NVS_TYPE_MISMATCH=5, ESP_ERR_NVS_INVALID_LENGTH=6;
constexpr int NVS_READONLY=0, NVS_READWRITE_PURGE=2;
int nvs_open(const char *,int,int *);
void nvs_close(int);
int nvs_commit(int);
int nvs_purge_all(int);
int nvs_get_blob(int,const char *,void *,size_t *);
int nvs_get_str(int,const char *,char *,size_t *);
int nvs_get_u8(int,const char *,uint8_t *);
int nvs_set_blob(int,const char *,const void *,size_t);
int nvs_set_str(int,const char *,const char *);
int nvs_set_u8(int,const char *,uint8_t);
int nvs_erase_key(int,const char *);
int nvs_erase_all(int);
''')
            (tmp / "test.cpp").write_text(r'''
#include "CredentialStorage.hpp"
#include "network_handoff.h"
#include "wifi_settings.hpp"
#include <cassert>
#include <cstring>
#include <map>
#include <string>

struct Entry{bool blob;std::string data;};
std::map<std::string,Entry> namespaces[2];
unsigned char device=1, nonce=1;
int purges=0;

int esp_efuse_mac_get_default(uint8_t *mac){memset(mac,device,6);return ESP_OK;}
void esp_fill_random(void *out,size_t size){memset(out,nonce++,size);}
int nvs_open(const char *name,int mode,int *handle){
    assert(mode==NVS_READONLY||mode==NVS_READWRITE_PURGE);
    *handle=strcmp(name,"wifi")!=0;
    return ESP_OK;
}
void nvs_close(int){}
int nvs_commit(int){return ESP_OK;}
int nvs_purge_all(int){++purges;return ESP_OK;}
int read(int h,const char *key,bool blob,void *out,size_t *length){
    auto found=namespaces[h].find(key);
    if(found==namespaces[h].end())return ESP_ERR_NVS_NOT_FOUND;
    if(found->second.blob!=blob)return ESP_ERR_NVS_TYPE_MISMATCH;
    const auto &value=found->second.data;
    if(out){
        if(*length<value.size())return ESP_ERR_NVS_INVALID_LENGTH;
        memcpy(out,value.data(),value.size());
    }
    *length=value.size();
    return ESP_OK;
}
int nvs_get_blob(int h,const char *k,void *p,size_t *n){return read(h,k,true,p,n);}
int nvs_get_str(int h,const char *k,char *p,size_t *n){return read(h,k,false,p,n);}
int nvs_get_u8(int h,const char *k,uint8_t *p){size_t n=1;return read(h,k,true,p,&n);}
int nvs_set_blob(int h,const char *k,const void *p,size_t n){
    namespaces[h][k]={true,std::string(static_cast<const char *>(p),n)};
    return ESP_OK;
}
int nvs_set_str(int h,const char *k,const char *p){namespaces[h][k]={false,std::string(p,strlen(p)+1)};return ESP_OK;}
int nvs_set_u8(int h,const char *k,uint8_t v){return nvs_set_blob(h,k,&v,1);}
int nvs_erase_key(int h,const char *k){return namespaces[h].erase(k)?ESP_OK:ESP_ERR_NVS_NOT_FOUND;}
int nvs_erase_all(int h){namespaces[h].clear();return ESP_OK;}

int main(){
    assert(nvs_set_str(0,"profiles",R"({"networks":[{"ssid":"home","password":"old-password","bssid":""}],"max_tx_power":62,"remember_bssid":false,"sleep_mode":true})")==ESP_OK);
    wifi_settings::Settings saved;
    assert(!wifi_settings::Load(saved) && saved.networks.empty());
    namespaces[0].clear();
    saved.networks.push_back({"home","old-password",""});
    assert(wifi_settings::Save(saved));
    const auto first=namespaces[0].at("profiles");
    assert(first.blob&&first.data.find("old-password")==std::string::npos);
    assert(wifi_settings::Load(saved)&&saved.networks[0].password=="old-password");
    assert(wifi_settings::Save(saved)&&namespaces[0].at("profiles").data!=first.data);

    assert(nvs_set_str(1,"pass","old-password")==ESP_OK);
    std::string rejected;
    assert(credential_storage::Read(1,"pass",64,rejected)!=ESP_OK&&rejected.empty());
    assert(network_handoff_publish("wifi","home","old-password",nullptr));
    const auto handoff=namespaces[1].at("pass");
    assert(handoff.blob&&handoff.data.find("old-password")==std::string::npos);
    assert(network_handoff_publish("wifi","home","old-password",nullptr));
    assert(namespaces[1].at("pass").data==handoff.data);
    assert(nvs_set_u8(1,"ready",0)==ESP_OK);
    assert(network_handoff_publish("wifi","home","old-password",nullptr));
    assert(namespaces[1].at("pass").data!=handoff.data);
    std::string password;
    assert(credential_storage::Read(1,"pass",64,password)==ESP_OK&&password=="old-password");
    assert(credential_storage::Read(1,"pass",3,password)==ESP_ERR_NVS_INVALID_LENGTH);
    namespaces[1]["other"]=handoff;
    assert(credential_storage::Read(1,"other",64,password)==ESP_ERR_INVALID_CRC&&password.empty());
    ++device;
    assert(credential_storage::Read(1,"pass",64,password)==ESP_ERR_INVALID_CRC&&password.empty());
    --device;
    namespaces[1]["pass"].data.back()^=1;
    assert(credential_storage::Read(1,"pass",64,password)==ESP_ERR_INVALID_CRC&&password.empty());

    assert(network_handoff_publish("wifi","open","",nullptr));
    assert(credential_storage::Read(1,"pass",64,password)==ESP_OK&&password.empty());
    constexpr auto hub=credential_storage::Domain::Hub;
    assert(credential_storage::Write(1,"device_token","first-hub-token",hub)==ESP_OK);
    const auto credential=namespaces[1].at("device_token");
    assert(credential.blob&&credential.data.find("first-hub-token")==std::string::npos);
    assert(credential_storage::Read(1,"device_token",64,password)==ESP_ERR_INVALID_CRC);
    assert(credential_storage::Read(1,"device_token",64,password,hub)==ESP_OK&&password=="first-hub-token");
    assert(credential_storage::Write(1,"device_token","updated-hub-token",hub)==ESP_OK);
    assert(credential_storage::Read(1,"device_token",64,password,hub)==ESP_OK&&password=="updated-hub-token");
    assert(nvs_erase_key(1,"device_token")==ESP_OK);
    assert(credential_storage::Read(1,"device_token",64,password,hub)==ESP_ERR_NVS_NOT_FOUND);
    assert(network_handoff_publish("rndis","","",nullptr)&&!namespaces[1].count("pass"));
    assert(network_handoff_clear()&&namespaces[1].empty());
}
''')
            network = ROOT / "main/network"
            cjson = ROOT / "components/cjson"
            subprocess.run(["cc", "-c", str(cjson / "cJSON.c"), "-o", str(tmp / "cjson.o")], check=True)
            subprocess.run([
                "c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", directory,
                "-I", str(network), "-I", str(cjson), str(tmp / "test.cpp"),
                str(network / "CredentialStorage.cpp"), str(network / "wifi_settings.cpp"),
                str(network / "network_handoff.cpp"), str(tmp / "cjson.o"),
                *crypto_flags, "-o", str(tmp / "test"),
            ], check=True)
            subprocess.run([str(tmp / "test")], check=True)
