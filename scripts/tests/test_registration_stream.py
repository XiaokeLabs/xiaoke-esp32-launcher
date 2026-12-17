"""Production registration stream tolerates IDF timeouts without losing ownership flow."""
from pathlib import Path
import os,shlex,subprocess,tempfile,unittest
from host_prefix import library_flags
ROOT=Path(__file__).resolve().parents[2]
class RegistrationStreamTest(unittest.TestCase):
 def test_idle_timeout_notification_cancel_and_invalid_response(self):
  with tempfile.TemporaryDirectory() as folder:
   p=Path(folder)
   (p/'sdk.hpp').write_text(r'''#pragma once
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
using esp_err_t=int;using nvs_handle_t=int;
constexpr int ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_ERR_INVALID_CRC=3,ESP_ERR_HTTP_EAGAIN=0x7007,NVS_READONLY=0,NVS_READWRITE_PURGE=3,ESP_MAC_WIFI_STA=0,HTTP_METHOD_POST=1,HTTP_EVENT_ON_HEADER=1;
#define CONFIG_IDF_TARGET "esp32s3"
constexpr int XIAOKE_OTA_LAUNCHER_CODE=2;
inline const char*http_base_code(){return "test-base";}
inline const char*http_ui_theme(){return "light";}
inline const char*i18n_current_lang(){return "en";}
inline int esp_flash_get_size(void*,uint32_t *out){*out=16<<20;return 0;}
#define PLATFORM_BASE_URL "https://local.test"
#define MAC2STR(m) (m)[0],(m)[1],(m)[2],(m)[3],(m)[4],(m)[5]
inline std::string saved_token;inline bool proof_exists=false;inline int64_t clock_us=0;
inline bool corrupt_proof=false;
inline bool network_connected=true,native_tls=true;
inline int clock_requests=0;
inline long test_utc=1767225600;
inline int nvs_open(const char*,int,int*out){*out=1;return 0;}inline void nvs_close(int){}
inline int nvs_get_str(int,const char*key,char*out,size_t*len){
 std::string v=std::string(key)=="pair_key"?(proof_exists?std::string(64,'a'):""):saved_token;
 if(v.empty())return ESP_ERR_NVS_NOT_FOUND;if(v.size()+1>*len)return 2;strcpy(out,v.c_str());return 0;
}
inline int nvs_set_str(int,const char*key,const char*value){if(std::string(key)=="pair_key")proof_exists=true;else saved_token=value;return 0;}
inline int nvs_commit(int){return 0;}inline int nvs_erase_key(int,const char*){saved_token.clear();return 0;}
inline int nvs_purge_all(int){return 0;}
inline void esp_fill_random(void*p,size_t n){memset(p,10,n);}inline int esp_read_mac(uint8_t*m,int){memset(m,1,6);return 0;}
struct AppDesc{const char*version="1.2.0";};inline const AppDesc*esp_app_get_description(){static AppDesc a;return &a;}
inline int64_t esp_timer_get_time(){return clock_us;}
class Board{public:static Board&GetInstance(){static Board b;return b;}bool NetworkConnected(){return network_connected;}bool SynchronizeClock(){++clock_requests;return true;}const char*name(){return "test-board";}};
inline void esp_crt_bundle_attach(){}
struct esp_http_client{};struct esp_http_client_event_t{void*user_data;int event_id;const char*header_key;const char*header_value;};
struct esp_http_client_config_t{const char*url=nullptr;int method=0;void(*crt_bundle_attach)()=nullptr;int timeout_ms=0;bool disable_auto_redirect=false;void*user_data=nullptr;int(*event_handler)(esp_http_client_event_t*)=nullptr;};
class HttpTransport{public:bool Configure(esp_http_client_config_t&){return true;}bool UsesNativeTls()const{return native_tls;}};
inline std::string wire;inline const char* replacement_token=nullptr;inline size_t cursor=0;inline int timeouts=0,status=200,cleanup=0,reads=0;inline bool complete=true;inline std::atomic<bool>*cancel_on_timeout=nullptr;
inline esp_http_client*esp_http_client_init(esp_http_client_config_t*){return new esp_http_client;}
inline void esp_http_client_cleanup(esp_http_client*p){++cleanup;delete p;}
inline int esp_http_client_set_header(esp_http_client*,const char*,const char*){return 0;}
inline int opens=0,fail_open=0,writes=0;
inline int esp_http_client_open(esp_http_client*,size_t){return ++opens<=fail_open?-1:0;}
inline std::string posted;
inline int esp_http_client_write(esp_http_client*,const char*data,int n){++writes;posted.assign(data,n);return n;}
inline int esp_http_client_fetch_headers(esp_http_client*){if(replacement_token)saved_token=replacement_token;return 0;}
inline int esp_http_client_get_status_code(esp_http_client*){return status;}
inline void esp_http_client_set_timeout_ms(esp_http_client*,int){}
inline bool esp_http_client_is_complete_data_received(esp_http_client*){return complete&&cursor==wire.size();}
inline int esp_http_client_read(esp_http_client*,char*out,int n){
 ++reads;if(timeouts&&cursor>=17){--timeouts;clock_us+=1000000;errno=0;if(cancel_on_timeout)cancel_on_timeout->store(true);return -ESP_ERR_HTTP_EAGAIN;}
 int count=std::min<size_t>(n,wire.size()-cursor);memcpy(out,wire.data()+cursor,count);cursor+=count;return count;
}
''')
   for name in ['esp_flash.h','http_client.h','i18n_strings.h','HttpTransport.hpp','board.h','config.h','esp_app_desc.h','esp_crt_bundle.h','esp_err.h','esp_http_client.h','esp_mac.h','esp_random.h','esp_timer.h','nvs.h']:(p/name).write_text('#include "sdk.hpp"\n')
   (p/'mbedtls').mkdir()
   (p/'mbedtls/base64.h').write_text('#include <cstddef>\ninline int mbedtls_base64_decode(unsigned char*, size_t, size_t*, const unsigned char*, size_t) { return -1; }\n')
   (p/'market_auth.h').write_bytes((ROOT/'main/network/market_auth.h').read_bytes())
   (p/'auth.cpp').write_text((ROOT/'main/network/market_auth.cpp').read_text().replace('std::time(nullptr)','test_utc'))
   (p/'test.cpp').write_text(r'''
#include "sdk.hpp"
#include "CredentialStorage.hpp"
#include "market_auth.h"
#include "HubClock.hpp"
#include <cassert>
esp_err_t credential_storage::Read(nvs_handle_t h,const char *key,size_t limit,std::string &value,
                                    Domain domain){
 assert(domain==Domain::Hub);
 if(std::string_view(key)=="pair_key"&&corrupt_proof)return ESP_ERR_INVALID_CRC;
 std::string data(limit+1,'\0');
 size_t size=data.size();
 const auto err=nvs_get_str(h,key,data.data(),&size);
 if(err==ESP_OK)value.assign(data.data(),strlen(data.c_str()));
 return err;
}
esp_err_t credential_storage::Write(nvs_handle_t h,const char *key,std::string_view value,Domain domain){
 assert(domain==Domain::Hub);
 return nvs_set_str(h,key,std::string(value).c_str());
}
void credential_storage::Wipe(void *buffer,size_t size){memset(buffer,0,size);}
void reset(const char*s){opens=fail_open=writes=0;wire=s;cursor=0;timeouts=0;status=200;reads=0;complete=true;replacement_token=nullptr;cancel_on_timeout=nullptr;clock_us=0;}
int main(){std::atomic<bool>interrupt{false};char code[7];
 char token[513];
 saved_token="stored-token";
 assert(market_auth_get(token,sizeof(token))&&!strcmp(token,"stored-token"));
 assert(market_auth_clear()&&saved_token.empty());
 corrupt_proof=true;
 assert(market_auth_pair(code)==-1&&!proof_exists);
 corrupt_proof=false;
 reset("{\"waiting\":true}\n{\"bound\":true,\"token\":\"real-device-token\"}\n");timeouts=3;
 assert(market_auth_wait(code,false,interrupt)==1);assert(saved_token=="real-device-token"&&clock_us==3000000&&cleanup==1);
 reset("{\"waiting\":true}\n");timeouts=1;cancel_on_timeout=&interrupt;
 assert(market_auth_wait(code,false,interrupt)==2&&cleanup==2);interrupt=false;
 reset("{\"waiting\":true}\n");assert(market_auth_wait(code,false,interrupt)==2&&cleanup==3);
 reset("malformed\n");assert(market_auth_wait(code,false,interrupt)==-1&&cleanup==4);
 reset("");status=401;assert(market_auth_wait(code,false,interrupt)==-2&&saved_token.empty()&&cleanup==5);
 reset("{\"bound\":false,\"code\":\"123456\"}");assert(market_auth_pair(code)==0&&!strcmp(code,"123456"));
 reset("{\"bound\":false,\"code\":\"12ab56\"}");assert(market_auth_pair(code)==-1);
 saved_token="new-device-token";
 assert(!market_auth_clear_if("old-device-token")&&saved_token=="new-device-token");
 assert(market_auth_clear_if("new-device-token")&&saved_token.empty());
 uint32_t ttl=0,expires=0;
 LauncherUpdateHint hint;
 const std::string digest(64,'b');
 const auto available=R"({"bound":true,"token":"owner","ota":{"version":"1.3.0","sha256":")"+digest+R"("}})";
 reset(available.c_str());fail_open=1;
 const auto closed=cleanup;
 assert(market_auth_pair(code,ttl,&expires,&hint)==-1&&!hint.checked&&opens==1&&!writes&&cleanup==closed+1);
 assert(clock_requests==0);
 test_utc=0;
 for(bool native : {false,true}){
   native_tls=native;clock_requests=0;
   reset(available.c_str());
   assert(market_auth_pair(code,ttl,&expires,&hint)==1 && hint.checked);
   assert(clock_requests==int(native) && opens==1 && writes==1);
 }
 test_utc=1767225600;clock_requests=0;
 reset(available.c_str());fail_open=1;
 assert(market_auth_wait(code,false,interrupt)==-1&&opens==1&&!writes);
 reset(available.c_str());
 assert(market_auth_pair(code,ttl,&expires,&hint)==1 && hint.checked);
 assert(!strcmp(hint.version,"1.3.0") && hint.sha256==digest);
 for(const char* item:{R"("base_code":"test-base")",R"("language":"en")",R"("theme":"light")",R"("target":"esp32s3")",R"("flash_size":16777216)",R"("ota_identity":2)"})
   assert(posted.find(item)!=std::string::npos);
 reset(R"({"bound":true,"token":"owner","ota":null})");
 assert(market_auth_pair(code,ttl,&expires,&hint)==1 && hint.checked && !hint.version[0]);
 for (auto bad : {R"({"bound":true,"token":"owner"})",R"({"bound":true,"token":"owner","ota":{"version":"1.3.0","sha256":"bad"}})"}) {
   reset(bad);
   assert(market_auth_pair(code,ttl,&expires,&hint)==1 && !hint.checked && !hint.version[0]);
 }
 reset((available+"\n").c_str());
 assert(market_auth_wait(code,false,interrupt,&ttl,&expires,&hint)==1 && hint.checked && hint.sha256==digest);
 reset(available.c_str());replacement_token="changed";
 assert(market_auth_pair(code,ttl,&expires,&hint)==-1 && !hint.checked && !hint.version[0]);
 reset(R"({"bound":false,"code":"012345","timeout_ms":1234,"expires_at":1767225600})");
 assert(market_auth_pair(code,ttl,&expires)==0&&!strcmp(code,"012345")&&ttl==1234&&expires==1767225600);
 // Only the service can supply an absolute activation expiry.
 reset(R"({"bound":false,"code":"012345","timeout_ms":37250})");
 assert(market_auth_pair(code,ttl,&expires)==0&&ttl==37250&&!expires);
 reset(R"({"bound":false,"code":"001234","timeout_ms":8120,"expires_at":1767225601})" "\n");
 assert(market_auth_wait(code,false,interrupt,&ttl,&expires)==0&&ttl==8120&&expires==1767225601);
 reset(R"({"bound":false,"code":"012345"})");
 assert(market_auth_pair(code,ttl,&expires)==0&&!ttl&&!expires);
 saved_token="old-device-token";
 reset("");status=401;replacement_token="replacement";
 assert(market_auth_wait(code,false,interrupt)==2&&saved_token=="replacement");
 reset(R"({"revoked":true})" "\n");replacement_token="replacement-two";
 assert(market_auth_wait(code,false,interrupt)==2&&saved_token=="replacement-two");
 reset(R"({"bound":true,"token":"stale-token"})" "\n");replacement_token="replacement-three";
 assert(market_auth_wait(code,false,interrupt)==2&&saved_token=="replacement-three");
 reset(R"({"bound":false,"code":"012345"})");replacement_token="replacement-four";
 assert(market_auth_pair(code,ttl)==-1&&!code[0]&&!ttl&&saved_token=="replacement-four");
 reset(R"({"unavailable":true})" "\n");
 assert(market_auth_wait(code,false,interrupt)==-1&&saved_token=="replacement-four");
 reset("");status=503;
 assert(market_auth_pair(code,ttl)==-1&&opens==1&&writes==1&&!code[0]&&!ttl&&saved_token=="replacement-four");
 reset("");network_connected=false;
 assert(market_auth_pair(code,ttl)==-1&&!code[0]&&!ttl&&saved_token=="replacement-four");
 network_connected=true;
 reset(R"({"id":"counter","completed":true,"favorited":false})");
 assert(market_auth_favorite("counter",false)==1);
 for(const char* invalid : {R"({"id":"counter","completed":true})",
                            R"({"id":"counter","completed":true,"favorited":null})",
                            R"({"id":"counter","completed":true,"favorited":false} unexpected)"}) {
  reset(invalid);
  assert(market_auth_favorite("counter",false)==-1);
 }
 reset(R"({"id":"counter","completed":true,"favorited":false})");complete=false;
 assert(market_auth_favorite("counter",false)==-1);
 reset(R"({"id":"counter","completed":true,"favorited":false})");wire.push_back('\0');wire+="trailing bytes";
 assert(market_auth_favorite("counter",false)==-1);
 reset(R"({"id":"counter","completed":true,"favorited":false})");replacement_token="new-owner";
 assert(market_auth_favorite("counter",false)==-1&&saved_token=="new-owner");
 reset("");status=401;replacement_token="new-owner-renewed";
 assert(market_auth_favorite("counter",false)==-1&&saved_token=="new-owner-renewed");
 reset("");status=401;
 assert(market_auth_favorite("counter",false)==-2&&saved_token.empty());
}
''')
   flags=library_flags('cjson','cjson')
   cmd=shlex.split(os.environ.get('CXX','c++'))+['-std=c++17','-fsanitize=address,undefined','-I'+str(p),'-I'+str(ROOT/'main/network'),'-I'+str(ROOT/'main/app_manager'),*flags,str(p/'auth.cpp'),str(p/'test.cpp'),'-o',str(p/'test')]
   subprocess.run(cmd,check=True,capture_output=True,text=True);subprocess.run([str(p/'test')],check=True)
