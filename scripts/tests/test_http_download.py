"""Production download request/redirect validation with SDK I/O substituted."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class DownloadRequestTests(unittest.TestCase):
    def test_signed_url_headers_ranges_and_redirect_policy(self):
        source = (ROOT / 'main/network/http_client.cpp').read_text()
        first = source.index('class HttpGet {')
        last = source.index('\nconst char *finish_sha256(', first)
        production = source[first:last] + function(source, 'static bool fetch_manifest(')
        stub = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <strings.h>
#include <vector>
#include "manifest_parser.h"
#include "InstallTask.hpp"
#include "InstallPackageCache.hpp"
#include "HttpRange.hpp"
#include "HttpsRedirect.hpp"
#include "HubClock.hpp"
#define ESP_LOGW(...) ((void)0)
#define PLATFORM_BASE_URL "https://hub.example"
#define DEVICE_OTA_URL PLATFORM_BASE_URL "/api/v1/device/ota"
#define MARKET_DEVICE_INDEX_URL PLATFORM_BASE_URL "/api/v1/device/index.json"
#define CONFIG_IDF_TARGET "esp32s3"
#define XIAOKE_LAYOUT_ID "test"
#define XIAOKE_OTA_IMAGE_IDENTITY 1
constexpr int ESP_OK=0, HTTP_METHOD_GET=0, HTTP_METHOD_POST=1, HTTP_EVENT_ON_HEADER=1;
using esp_err_t=int;
using InstallProgress=void(*)(const char*,unsigned,void*);
bool (*local_install_read)(uint32_t,uint8_t*,size_t,void*)=nullptr;
void *local_install_context=nullptr;
inline void esp_crt_bundle_attach(){}
struct esp_http_client_event_t {void*user_data;int event_id;const char*header_key;const char*header_value;};
struct esp_http_client_config_t {
 const char*url=nullptr;int method=0,timeout_ms=0,buffer_size=0,buffer_size_tx=512;
 void(*crt_bundle_attach)()=nullptr;bool disable_auto_redirect=false;void*user_data=nullptr;
 int(*event_handler)(esp_http_client_event_t*)=nullptr;
};
struct Response{int status;int64_t length;std::vector<std::pair<std::string,std::string>>headers;std::string body="";bool chunked=false;};
struct Client{esp_http_client_config_t config;std::string url,range;size_t step=0;std::string cached="",posted="";};
using esp_http_client_handle_t=Client*;
std::vector<Response> responses;Client* current=nullptr;
std::string stored_token, replace_token, authorization;
bool manifest_account_required=false, manifest_catalog_changed=false;
unsigned parsed_manifests=0;
void market_retry_install_receipt() {}
bool market_auth_get(char* out, size_t size) {
 if (stored_token.empty() || stored_token.size() >= size) return false;
 std::strcpy(out, stored_token.c_str());return true;
}
bool market_auth_is_current(const char* token) { return stored_token == token; }
bool market_auth_clear_if(const char* token) {
 if (!market_auth_is_current(token)) return false;
 stored_token.clear();return true;
}
bool market_auth_token_binding(const char* token, uint64_t& user, uint64_t& device) {
 user=std::strcmp(token,"owner-one")==0?1:2;device=3;return token && *token;
}
struct Board {
 static Board GetInstance() {return {};}
 const char* name() const {return "test-board";}
};
int esp_flash_get_size(void*, uint32_t* size) {*size=4u<<20;return ESP_OK;}
void manifest_clear(ManifestIndex *index) { if (index) *index = {}; }
const char* i18n_current_lang(){return "en";}
const char* http_ui_theme(){return "light";}
const char* http_base_code(){return "test-core";}
bool manifest_parse(const char* payload, size_t, const char*, const char*, const char*, ManifestIndex* index) {
 if (std::strcmp(payload,"{}")) return false;
 ++parsed_manifests;index->count=1;return true;
}
bool manifest_parse_ota(const char* json,size_t,const char*,const char*,const char*,const ManifestCoreProfile*,ManifestApp*){return !std::strcmp(json,"{}");}
struct HttpTransport{bool Configure(esp_http_client_config_t&){return true;}bool UsesNativeTls()const{return true;}};
bool market_auth_identity(char*out,size_t size){if(size<18)return false;std::strcpy(out,"02:00:00:00:00:01");return true;}
bool install_cancelled(){return false;}
std::vector<uint8_t> flash(0x20000,0xff);
std::vector<std::string> opened_urls;
int esp_flash_read_encrypted(void*,uint32_t,void*,size_t){return -1;}
int esp_flash_read(void*,void*dst,uint32_t at,size_t size){assert(at+size<=flash.size());std::memcpy(dst,flash.data()+at,size);return 0;}
int esp_flash_erase_region(void*,uint32_t at,size_t size){assert(at+size<=flash.size());std::memset(flash.data()+at,0xff,size);return 0;}
int esp_flash_write_encrypted(void*,uint32_t,const void*,size_t){return -1;}
int esp_flash_write(void*,const void*src,uint32_t at,size_t size){assert(at+size<=flash.size());std::memcpy(flash.data()+at,src,size);return 0;}
Client* esp_http_client_init(const esp_http_client_config_t*c){current=new Client{*c,c->url,"",0};return current;}
void esp_http_client_cleanup(Client*c){delete c;current=nullptr;}
int esp_http_client_set_header(Client*c,const char*k,const char*v){if(!std::strcmp(k,"Range"))c->range=v;if(!std::strcmp(k,"Authorization"))authorization=v;return 0;}
int esp_http_client_open(Client*c,int){opened_urls.push_back(c->url);return 0;}
int esp_http_client_write(Client*c,const char*body,int size){int n=std::min(size,7);c->posted.append(body,n);return n;}
int64_t esp_http_client_fetch_headers(Client*c){if(!replace_token.empty())stored_token=replace_token;assert(c->step<responses.size());auto&r=responses[c->step];c->cached+=r.body;for(auto&h:r.headers){esp_http_client_event_t e{c->config.user_data,1,h.first.c_str(),h.second.c_str()};c->config.event_handler(&e);}return r.length;}
int esp_http_client_get_status_code(Client*c){return responses[c->step].status;}
int esp_http_client_close(Client*){return 0;}
int esp_http_client_set_url(Client*c,const char*u){c->url=u;++c->step;return 0;}
int esp_http_client_clear_response_buffer(Client*c){c->cached.clear();return 0;}
bool esp_http_client_is_chunked_response(Client*c){return responses[c->step].chunked;}
int esp_http_client_read(Client*c,char*out,int size){size_t n=std::min<size_t>(size,c->cached.size());std::memcpy(out,c->cached.data(),n);c->cached.erase(0,n);return n;}
bool esp_http_client_is_complete_data_received(Client*c){return c->cached.empty();}
'''
        cases = r'''
Response valid(){return {206,4096,{{"Content-Range","bytes 32768-36863/9080781"}},std::string(4096,'T')};}
void check_one_download() {
 ManifestApp app{};
 app.size=0x12000;app.app_source_offset=0x10000;app.app_image_size=0x1143;
 app.install_partition_count=1;app.install_partitions[0].source_offset=0xa000;app.install_partitions[0].copy_size=83;
 InstallPackageCache cache(app,0x8000);cache.address=0x1000;
 std::string bytes(app.size,' ');for(size_t i=0;i<bytes.size();++i)bytes[i]=char(i^(i>>8));
 const std::string ticket="https://hub.example/file", direct="https://objects.example/one-bin";
 responses={{307,0,{{"Location",direct}}},{206,int64_t(app.size),{{"Content-Range","bytes 0-73727/73728"}},bytes}};
 struct Capture {InstallPackageCache &cache;uint32_t at;uint8_t buffer[4096];} captured{cache,0,{}};
 opened_urls.clear();
 assert(stream(ticket.c_str(),0,app.size,[](const uint8_t *data,size_t n,void *context) {
   auto &c=*static_cast<Capture*>(context);
   bool ok=c.cache.capture(c.at,data,n,c.buffer,[](uint32_t at,const uint8_t *p){return save_cache_sector(at,p,false);});
   c.at+=n;return ok;
 },&captured));
 assert(captured.at==app.size);
 responses.clear();
 for(auto span: {std::pair<uint32_t,uint32_t>{0x8000,4096},{0xa000,83},{0x10000,0x1143}}){
   std::vector<uint8_t> copy(span.second);
   assert(fetch_exact(ticket.c_str(),span.first,span.second,copy.data(),&cache));
   assert(!std::memcmp(copy.data(),bytes.data()+span.first,span.second));
 }
 assert((opened_urls==std::vector<std::string>{ticket,direct}));
}
void check_completion_progress() {
 const auto consume=[](const uint8_t*,size_t,void*){return true;};
 const auto progress=[](const char*,unsigned value,void* state){static_cast<std::vector<unsigned>*>(state)->push_back(value);};
 std::vector<unsigned> observed;
 responses={valid()};responses[0].body+='X';
 assert(!stream("https://objects.example/file",32768,4096,consume,&observed,progress,&observed));
 assert(observed==std::vector<unsigned>{0});
 responses={valid()};observed.clear();
 assert(stream("https://objects.example/file",32768,4096,consume,&observed,progress,&observed));
 assert((observed==std::vector<unsigned>{0,100}));
}
void check_binding_snapshot() {
 auto index=std::make_unique<ManifestIndex>();
 const InstallTask accepted{1,3};
 stored_token="owner-one";
 responses={{200,2,{},"{}"}};
 assert(fetch_manifest(MARKET_DEVICE_INDEX_URL,index.get(),nullptr,&accepted));
 assert(authorization=="Bearer owner-one" && parsed_manifests==1);
 ManifestApp ota{};
 assert(fetch_manifest(DEVICE_OTA_URL,nullptr,nullptr,&accepted,&ota) && authorization=="Bearer owner-one");
 assert(!fetch_manifest(MARKET_DEVICE_INDEX_URL,nullptr,nullptr,&accepted,&ota));
 assert(!fetch_manifest(DEVICE_OTA_URL,index.get(),nullptr,&accepted));
 replace_token="owner-two";
 assert(!fetch_manifest(MARKET_DEVICE_INDEX_URL,index.get(),nullptr,&accepted));
 assert(authorization=="Bearer owner-one" && parsed_manifests==1 && stored_token=="owner-two");
 stored_token="owner-one";
 responses={{401,2,{},"{}"}};
 assert(!fetch_manifest(MARKET_DEVICE_INDEX_URL,index.get(),nullptr,&accepted));
 assert(stored_token=="owner-two" && !manifest_account_required);
 replace_token.clear();
 assert(!fetch_manifest(MARKET_DEVICE_INDEX_URL,index.get(),nullptr,&accepted) && stored_token=="owner-two");
 assert(!fetch_manifest(MARKET_DEVICE_INDEX_URL,index.get(),nullptr,nullptr));
 assert(stored_token.empty() && manifest_account_required && parsed_manifests==1);
 assert(!fetch_manifest(DEVICE_OTA_URL,nullptr,nullptr,nullptr,&ota) && manifest_account_required);
}
int main(){
 check_one_download();
 check_binding_snapshot();
 check_completion_progress();
 const std::string credential(400,'t');
 responses={{200,2,{},"{}"}};
 {const char *body=R"({"query":"离线游戏","sort":"newest"})";HttpGet h("https://hub.example/search",0,0,credential.c_str(),body);assert(current->config.method==HTTP_METHOD_POST);assert(h.open(false));assert(current->posted==body);}
 const std::string url="https://download.example/"+std::string(430,'s');
 responses={valid()};
 {HttpGet h(url.c_str(),32768,4096);assert(current->config.buffer_size_tx>=MANIFEST_URL_LEN+1024);assert(current->config.buffer_size_tx==https_redirect::kSignedUrlLimit+512);assert(current->config.disable_auto_redirect);assert(current->config.crt_bundle_attach);assert(current->range=="bytes=32768-36863");assert(h.open(true));}
 responses={valid()};
 {HttpGet h(url.c_str(),32768,4096,credential.c_str());assert(h.open(true));}
 const std::string prefix="https://objects.example/bin?x-cos-security-token=";
 const std::string signed_url=prefix+std::string(https_redirect::kSignedUrlLimit-1-prefix.size(),'t');
 responses={{307,32,{{"Location",signed_url+"x"}}},valid()};
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses={{307,32,{{"Location",signed_url}}},valid()};
 {HttpGet h(url.c_str(),32768,4096);assert(h.open(true));assert(current->step==1);assert(current->range=="bytes=32768-36863");}
 {HttpGet h(url.c_str(),32768,4096,credential.c_str());assert(!h.open(true));assert(current->step==0);}
 // IDF retains bytes cached by fetch_headers across close/open. A 307 may
 // deliver its HTML body together with headers; it is not firmware data.
 responses={{307,8,{{"Location","https://objects.example/signed"}},"redirect"},valid()};
 {uint8_t table[4096]{};assert(fetch_exact(url.c_str(),32768,sizeof(table),table));for(auto b:table)assert(b=='T');}
 uint32_t next=32768;
 local_install_context=&next;
 local_install_read=[](uint32_t offset,uint8_t *dst,size_t count,void *ctx){
   auto &expected=*static_cast<uint32_t*>(ctx);
   assert(offset==expected);
   expected+=count;
   memset(dst,'L',count);
   return true;
 };
 {uint8_t table[4100]{};assert(fetch_exact(url.c_str(),32768,sizeof(table),table));for(auto b:table)assert(b=='L');}
 assert(next==32768+4100 && current==nullptr);
 local_install_read=[](uint32_t,uint8_t*,size_t,void*){return false;};
 {uint8_t table[64]{};assert(!fetch_exact(url.c_str(),0,sizeof(table),table));}
 local_install_read=nullptr;
 local_install_context=nullptr;
 for(const auto&target:{"http://objects.example/file","https://user:pass@objects.example/file","https://objects.example/file#fragment"}){
  responses={{307,32,{{"Location",target}}},valid()};HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));
 }
 responses={{307,32,{{"Location","https://objects.example/a"},{"Location","https://objects.example/b"}}},valid()};
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses.assign(4,{307,32,{{"Location","https://objects.example/file"}}});
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses={{302,0,{{"Location","https://release.example/files/firmware"}}},{200,8,{},"abcdefgh"}};
 {uint8_t bytes[3]{}; assert(fetch_exact(url.c_str(),2,3,bytes)); assert(!std::memcmp(bytes,"cde",3));}
 responses={{302,0,{{"Location","https://release.example/files/firmware"}}},valid()};
 {HttpGet h(url.c_str(),0,3,credential.c_str());assert(!h.open(true));assert(current->step==0);}
 responses={{200,8,{},"abcdefgh"}};
 {HttpGet h(url.c_str(),0,3);assert(!h.open(true,true));}
 const auto discard=[](const uint8_t*,size_t,void*){return true;};
 int context=0;
 for(int status:{200,206}){
   responses={{status,0,{},"abc",true}};
   if(status==206)responses[0].headers={{"Content-Range","bytes 0-2/3"}};
   auto complete=[&]{return stream(url.c_str(),0,3,discard,&context,nullptr,nullptr,"Download",true,nullptr,true);};
   assert(complete());
   responses[0].body="ab"; assert(!complete());
   responses[0].body="abcd"; assert(!complete());
 }
 responses={{206,3,{{"Content-Range","bytes 0-2/8"}},"abc"}};
 {HttpGet h(url.c_str(),0,3);assert(!h.open(true,true));}
 responses={{200,0,{},"abcdefgh",true}};
 {uint8_t bytes[3]{};assert(fetch_exact(url.c_str(),2,3,bytes));assert(!std::memcmp(bytes,"cde",3));}
 responses={valid()};responses[0].status=200;
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses={valid()};responses[0].headers[0].second="bytes 0-4095/9080781";
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses={valid()};responses[0].headers.push_back({"Content-Encoding","gzip"});
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses={valid()};responses[0].length=4095;
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
 responses={valid()};responses[0].headers.push_back(responses[0].headers[0]);
 {HttpGet h(url.c_str(),32768,4096);assert(!h.open(true));}
}
'''
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            cpp = folder / 'test.cpp'
            cpp.write_text(stub + production + cases)
            binary = folder / 'test'
            subprocess.run([shutil.which('c++'), '-std=c++17', '-Wall', '-Wextra',
                            '-Werror', '-fsanitize=address,undefined',
                            '-I' + str(ROOT / 'main/manifest'),
                            '-I' + str(ROOT / 'main/app_manager'),
                            '-I' + str(ROOT / 'main/network'), str(cpp),
                            '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
