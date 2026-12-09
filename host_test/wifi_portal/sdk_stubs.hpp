#include "nvs.h"
#include "CredentialStorage.hpp"
#include "wifi_settings.hpp"
#include "i18n_strings.h"
#include <cJSON.h>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <algorithm>
#include <map>

// The portal fixture simulates storage and commit failures. The storage test
// links Mbed TLS to exercise the encryption and migration separately.
esp_err_t credential_storage::Read(nvs_handle_t, const char *key, size_t limit, std::string &value, bool *legacy, Domain) {
    if (legacy) *legacy = false;
    const auto entry = db.find(key);
    if (entry == db.end()) return ESP_ERR_NVS_NOT_FOUND;
    if (entry->second.size() > limit) return ESP_FAIL;
    value = entry->second;
    return ESP_OK;
}
esp_err_t credential_storage::Write(nvs_handle_t, const char *key, std::string_view value, Domain) {
    pending[key] = value;
    return ESP_OK;
}
void credential_storage::Wipe(void *buffer, size_t length) { memset(buffer, 0, length); }

struct httpd_req_t {const char*uri;size_t content_len;std::string input,output;size_t read=0;int status=200;std::map<std::string,std::string>headers,response_headers;};
constexpr int HTTPD_400_BAD_REQUEST=400,HTTPD_403_FORBIDDEN=403;
int httpd_resp_set_type(httpd_req_t*r,const char*s){r->response_headers["Content-Type"]=s;return 0;}
int httpd_resp_set_hdr(httpd_req_t*r,const char*k,const char*v){r->response_headers[k]=v;return 0;}
int httpd_resp_set_status(httpd_req_t*r,const char*s){r->status=atoi(s);return 0;}
int httpd_resp_send(httpd_req_t*r,const char*s,int length){r->output=s?std::string(s,length<0?strlen(s):length):"";return 0;}
int httpd_resp_sendstr(httpd_req_t*r,const char*s){r->output=s;return 0;}
int httpd_resp_send_err(httpd_req_t*r,int code,const char*s){r->status=code;r->output=s;return 0;}
size_t httpd_req_get_hdr_value_len(httpd_req_t*r,const char*k){return r->headers[k].size();}
int httpd_req_get_hdr_value_str(httpd_req_t*r,const char*k,char*out,size_t size){auto v=r->headers[k];if(v.size()>=size)return -1;strcpy(out,v.c_str());return 0;}
int httpd_req_recv(httpd_req_t*r,char*out,size_t size){size=std::min(size,r->input.size()-r->read);memcpy(out,r->input.data()+r->read,size);r->read+=size;return size;}
int httpd_req_get_url_query_str(httpd_req_t*r,char*out,size_t n){auto q=strchr(r->uri,'?');if(!q||strlen(q+1)>=n)return -1;strcpy(out,q+1);return 0;}
int httpd_query_key_value(const char*query,const char*key,char*out,size_t n){std::string q=query;auto start=q.find(std::string(key)+"=");if(start==std::string::npos)return -1;auto value=q.substr(start+strlen(key)+1);value=value.substr(0,value.find('&'));if(value.size()>=n)return -1;strcpy(out,value.c_str());return 0;}
long long esp_timer_get_time(){return 1000000;}
struct wifi_ap_record_t {uint8_t ssid[33]{};int rssi=-40,authmode=3;uint8_t bssid[6]={0,1,2,3,4,5};};
std::mutex s_scan_mu;
std::mutex s_portal_commit_mu;
std::mutex s_portal_command_mu;
std::vector<wifi_ap_record_t> s_scan_records;
wifi_settings::Settings s_settings;
std::atomic<bool>s_connecting{false},s_connected{false};bool s_submission_saved=false;
bool s_portal_accepts_submission=true,s_portal_cancelled=false,s_startup_setup_requested=false;
bool handoff=false;int s_events=0;constexpr int CONNECTED_BIT=1,FAIL_BIT=2,PROVISIONED_BIT=4;
using EventBits_t=int;
struct wifi_config_t {struct {uint8_t ssid[32]{},password[64]{};struct {int authmode;}threshold;int scan_method,failure_retry_cnt;bool bssid_set=false;uint8_t bssid[6]{};}sta;} active_config;
constexpr int WIFI_IF_STA=0,WIFI_AUTH_OPEN=0,WIFI_ALL_CHANNEL_SCAN=1,WIFI_PS_MIN_MODEM=1,WIFI_PS_NONE=0;
int tx_power=80,power_save=1;
int esp_wifi_set_config(int,wifi_config_t*c){active_config=*c;return 0;}
int esp_wifi_connect(){s_connected=std::string(reinterpret_cast<char*>(active_config.sta.password),strnlen(reinterpret_cast<char*>(active_config.sta.password),64))!="wrong-password";return 0;}
int esp_wifi_disconnect(){s_connected=false;return 0;}
int esp_wifi_sta_get_ap_info(wifi_ap_record_t*r){if(!s_connected)return -1;*r=wifi_ap_record_t{};memcpy(r->ssid,active_config.sta.ssid,32);return 0;}
int esp_wifi_set_max_tx_power(int v){tx_power=v;return 0;}
int esp_wifi_set_ps(int v){power_save=v;return 0;}
void vTaskDelay(int){}
#define pdMS_TO_TICKS(x) (x)
int xEventGroupWaitBits(int,int,int,int,int){return s_connected?CONNECTED_BIT:0;}
void xEventGroupClearBits(int,int){}
void xEventGroupSetBits(int,int bit){s_events|=bit;}
constexpr bool pdTRUE=true,pdFALSE=false;
bool network_handoff_publish(const char*,const char*,const char*,const char*){handoff=true;return true;}
bool network_handoff_clear(){handoff=false;return true;}
#include <atomic>
