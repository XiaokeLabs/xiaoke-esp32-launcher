"""Run the production receipt sender against bounded NVS/HTTP substitutes."""
from pathlib import Path
import os, shutil, subprocess, tempfile, unittest, sys
from test_install_geometry import function
ROOT=Path(__file__).resolve().parents[2]
class ReceiptTests(unittest.TestCase):
 def test_commit_retry_binding_and_queue_limit(self):
  with tempfile.TemporaryDirectory() as folder:
   p=Path(folder);(p/'psa').mkdir()
   header=(ROOT/'main/app_manager/AppManager.hpp').read_text()
   (p/'AppManager.hpp').write_text('#pragma once\n#include "manifest/manifest_parser.h"\n'+
       function(header, 'struct PendingLayout')+';\nstruct AppManager { bool release_committed_manifest(); };\n')
   (p/'stub.h').write_text(r'''
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <cassert>
inline std::vector<unsigned char> disk;
inline std::string token="binding-one",last_body,last_auth;
inline int calls=0,status=201,transport_result=0,read_error=0;inline bool connected=true,commit_ok=true,redirects=false;
using esp_err_t=int;constexpr int ESP_OK=0,ESP_FAIL=-1,NVS_READWRITE=1,NVS_READWRITE_PURGE=2,ESP_ERR_NVS_NOT_FOUND=2,ESP_ERR_NVS_INVALID_LENGTH=3;
using nvs_handle_t=int;
constexpr int NVS_READONLY=0,ESP_ERR_NVS_NOT_ENOUGH_SPACE=4357;
struct nvs_stats_t { size_t available_entries; };
inline size_t write_entries=630, icon_entries=0, glyph_entries=0, manifest_entries=0;
inline unsigned int evictions=0, released=0;
inline int nvs_get_stats(const char*,nvs_stats_t* s){s->available_entries=write_entries;return 0;}
inline int nvs_open(const char*name,int,int*out){
 assert(strlen(name)<=15);
 if(!strcmp(name,"xiaoke_market")){*out=1;return 0;}
 if(!strcmp(name,"xk_display")){*out=2;return icon_entries?0:ESP_ERR_NVS_NOT_FOUND;}
 assert(!strcmp(name,"xk_title_v1"));*out=3;return glyph_entries?0:ESP_ERR_NVS_NOT_FOUND;
}
inline int nvs_erase_all(int h){assert(h==2||h==3);auto& cache=h==2?icon_entries:glyph_entries;write_entries+=cache;cache=0;++evictions;return 0;}
inline int nvs_erase_key(int h,const char*key){assert(h==1&&!strcmp(key,"receipts_v1"));if(!commit_ok)return ESP_FAIL;disk.clear();return 0;}
inline int nvs_get_blob(int,const char*key,void*out,size_t*n){assert(strlen(key)<=15);if(read_error)return read_error;if(disk.empty())return ESP_ERR_NVS_NOT_FOUND;if(disk.size()>*n)return ESP_ERR_NVS_INVALID_LENGTH;*n=disk.size();memcpy(out,disk.data(),*n);return 0;}
inline int nvs_set_blob(int,const char*key,const void*data,size_t n){assert(strlen(key)<=15);if(!commit_ok)return -1;if(2+(n+31)/32>write_entries)return ESP_ERR_NVS_NOT_ENOUGH_SPACE;disk.assign((const unsigned char*)data,(const unsigned char*)data+n);return 0;}
inline int nvs_commit(int){return commit_ok?0:-1;}inline void nvs_close(int){}
#define ESP_LOGW(...) ((void)0)
constexpr int PSA_ALG_SHA_256=1,PSA_SUCCESS=0;
inline int psa_hash_compute(int,const uint8_t*data,size_t n,uint8_t*out,size_t,size_t*written){for(size_t i=0;i<32;i++)out[i]=data[i%n];*written=32;return 0;}
struct cJSON{std::map<std::string,std::string> fields;};
inline cJSON*cJSON_CreateObject(){return new cJSON;}inline void cJSON_Delete(cJSON*j){delete j;}
inline cJSON*cJSON_AddStringToObject(cJSON*j,const char*k,const char*v){j->fields[k]=v;return j;}
inline char*cJSON_PrintUnformatted(cJSON*j){std::string text;for(auto&[k,v]:j->fields)text+=k+"="+v+";";return strdup(text.c_str());}
inline void cJSON_free(void*p){free(p);}
class Board{public:static Board&GetInstance(){static Board b;return b;}bool NetworkConnected(){return connected;}bool NeedsHttpTransport(){return false;}const char*name(){return "test-exact-board";}};
using esp_transport_handle_t=void*;inline void esp_transport_destroy(void*){}
struct esp_http_client;using esp_http_client_handle_t=esp_http_client*;
constexpr int HTTP_METHOD_POST=1,HTTP_EVENT_ON_DATA=2;
struct esp_http_client_event_t{int event_id,data_len;void*user_data;};
struct esp_http_client_config_t{const char*url;int method;int(*crt_bundle_attach)(void*);int timeout_ms,buffer_size_tx;bool disable_auto_redirect;void*user_data;int(*event_handler)(esp_http_client_event_t*);};
inline int esp_crt_bundle_attach(void*){return 0;}
struct esp_http_client{std::string body,auth;};
inline esp_http_client*esp_http_client_init(const esp_http_client_config_t*c){assert(c->timeout_ms==5000);assert(c->buffer_size_tx>=1024);assert(c->disable_auto_redirect);assert(std::string(c->url)=="https://xiaoke.click/api/v1/device/install-events");return new esp_http_client;}
inline void esp_http_client_cleanup(esp_http_client*c){delete c;}
inline int esp_http_client_set_header(esp_http_client*c,const char*k,const char*v){if(std::string(k)=="Authorization")c->auth=v;return 0;}
inline int esp_http_client_set_post_field(esp_http_client*c,const char*s,int n){c->body.assign(s,n);return 0;}
inline int esp_http_client_perform(esp_http_client*c){calls++;last_body=c->body;last_auth=c->auth;return transport_result;}
inline int esp_http_client_get_status_code(esp_http_client*){return status;}
extern "C" inline bool market_auth_get(char*out,size_t n){if(token.empty()||token.size()>=n)return false;strcpy(out,token.c_str());return true;}
inline bool market_auth_token_binding(const char*value,uint64_t& user,uint64_t& device){
 const bool other=std::string(value)=="binding-two";
 user=other?2:1;device=other?20:10;return *value!=0;
}
''')
   for name in ['board.h','esp_http_client.h','esp_transport.h','cJSON.h','esp_crt_bundle.h','esp_log.h','nvs.h','psa/crypto.h']:
    (p/name).write_text('#include "stub.h"\n')
   (p/'main.cc').write_text(r'''
#include "stub.h"
#include "network/install_receipts.cpp"
bool AppManager::release_committed_manifest(){++released;write_entries+=manifest_entries;manifest_entries=0;return true;}
int main(){
 AppManager manager;
 PendingLayout a{};strcpy(a.app_id,"u2-game");strcpy(a.release_version,"1.0.0");memset(a.artifact_sha256,'a',64);
 assert(market_stage_install_receipt(a,&manager));assert(calls==0&&disk.empty());
 a.install_user=1;a.install_device=10;a.receipt_nonce[0]=1;
 // An empty 1.3.34 receipt queue still occupies 2,908 bytes. At the
 // captured 34-entry copy-on-write budget the old full replacement cannot fit.
 install_receipts::Queue legacy{}; legacy.version=2;
 assert(scope_for(1,10,legacy.scope));
 const auto* bytes=reinterpret_cast<const unsigned char*>(&legacy);
 disk.assign(bytes,bytes+sizeof(legacy));write_entries=34;
 assert(sizeof(legacy)==2908 && 2+(sizeof(legacy)+31)/32>write_entries);
 auto original_disk=disk;
 assert(nvs_set_blob(1,"receipts_v1",&legacy,sizeof(legacy))==ESP_ERR_NVS_NOT_ENOUGH_SPACE);
 assert(disk==original_disk);
 token.clear();assert(market_stage_install_receipt(a,&manager));assert(calls==0&&!disk.empty());
 assert(market_stage_install_receipt(a,&manager));assert(calls==0); // Recovery before clearing the request.
 assert(disk.size()==427 && evictions==0 && released==0);
 token="binding-one";transport_result=0x7007;status=-1;market_retry_install_receipt();assert(calls==1);auto first=last_body;assert(last_auth=="Bearer binding-one");
 assert(first.find("status=installed")!=std::string::npos);assert(first.find("board=test-exact-board")!=std::string::npos);
 token="renewed-same-binding";transport_result=0;status=201;market_retry_install_receipt();assert(calls==2&&last_body==first&&last_auth=="Bearer renewed-same-binding");market_retry_install_receipt();assert(calls==2&&disk.empty());
 a.receipt_nonce[0]=2;status=503;assert(market_stage_install_receipt(a,&manager));market_retry_install_receipt();assert(calls==3);
 const auto staged=disk;
 a.receipt_nonce[0]=3;read_error=ESP_FAIL;
 assert(!market_stage_install_receipt(a,&manager));market_retry_install_receipt();assert(disk==staged&&calls==3);
 read_error=ESP_OK;
 token="binding-two";status=201;market_retry_install_receipt();assert(calls==3);
 const auto previous=disk;
 a.receipt_nonce[0]=3;assert(market_stage_install_receipt(a,&manager));assert(disk==previous); // Old task finished after a new binding.
 a.install_user=2;a.install_device=20;
 disk.clear();commit_ok=false;assert(!market_stage_install_receipt(a,&manager));assert(calls==3);commit_ok=true;
 write_entries=630;connected=false;for(int i=0;i<12;i++){a.receipt_nonce[0]=i+4;assert(market_stage_install_receipt(a,&manager));}assert(calls==3);
 install_receipts::Queue q{};assert(disk.size()<2176);memcpy(&q,disk.data(),disk.size());assert(q.unpack(disk.size())&&q.valid()&&q.count==8&&q.items[0].event_id[1]=='8');
 connected=true;status=201;for(int i=0;i<10;i++)market_retry_install_receipt();assert(calls==11);
 assert(disk.empty());
 // Retired encodings are never delivered. A current queue is stored atomically.
 assert(!legacy.unpack(sizeof(legacy)));
 legacy.count=2;std::memcpy(legacy.scope,q.scope,sizeof(q.scope));
 legacy.items[0]=q.items[0];legacy.items[1]=q.items[1];
 disk.assign(bytes,bytes+sizeof(legacy));market_retry_install_receipt();assert(disk.empty()&&calls==11);
 legacy.version=3;
 strcpy(legacy.items[1].board,"wrong-board");assert(!legacy.pack());
 legacy.items[1]=q.items[1];
 auto encoded=legacy.pack(); assert(encoded>0);
 disk.assign(bytes,bytes+encoded);write_entries=0;icon_entries=34;
 a.receipt_nonce[0]=99;assert(market_stage_install_receipt(a,&manager));
 assert(evictions==1 && released==0);
 auto first_legacy=std::string(q.items[0].event_id);
 market_retry_install_receipt();assert(last_body.find(first_legacy)!=std::string::npos);
 market_retry_install_receipt();market_retry_install_receipt();assert(disk.empty()&&calls==14);
 // No cache remains. Only a committed install may release its superseded manifest.
 write_entries=0;manifest_entries=70;assert(market_stage_install_receipt(a,&manager));
 assert(released==1 && !disk.empty());market_retry_install_receipt();assert(disk.empty());
 disk.assign(17,255);market_retry_install_receipt();assert(calls==15);
}
''')
   compiler=shutil.which('clang++') or shutil.which('c++');self.assertIsNotNone(compiler)
   run=subprocess.run([compiler,'-std=c++17','-fsanitize=address,undefined','-fno-omit-frame-pointer',f'-I{p}',f'-I{ROOT/"main"}',f'-I{ROOT/"main/config"}','-DXIAOKE_LAYOUT_ID="test"',str(p/'main.cc'),'-o',str(p/'test')],capture_output=True,text=True)
   self.assertEqual(run.returncode,0,run.stderr)
   run=subprocess.run([str(p/'test')],capture_output=True,text=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0' if sys.platform=='darwin' else 'detect_leaks=1'})
   self.assertEqual(run.returncode,0,run.stdout+run.stderr)
