"""Execute the production event handler: no credentials/portal must not block scans."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
def station_driver(source):
  body=source[source.index('static void on_wifi_event'):source.index('static esp_err_t send_json')]
  stub=r'''
#include <atomic>
#include <mutex>
#include <vector>
#include <cstdint>
#include <cassert>
using esp_event_base_t=int;
constexpr int WIFI_EVENT=1,IP_EVENT=2,WIFI_EVENT_STA_START=1,WIFI_EVENT_STA_DISCONNECTED=2,WIFI_EVENT_SCAN_DONE=3,IP_EVENT_STA_GOT_IP=4,CONNECTED_BIT=1;
std::atomic<bool>s_connected{false},s_connecting{false},s_portal_active{false},s_reconnect_allowed{false};
struct wifi_event_sta_disconnected_t{int reason;};
constexpr int WIFI_REASON_ASSOC_LEAVE=8,WIFI_REASON_AUTH_EXPIRE=2,FAIL_BIT=2,AUTH_EXPIRED_BIT=8;
struct wifi_ap_record_t{};std::vector<wifi_ap_record_t>s_scan_records;std::mutex s_scan_mu;int s_events=0,calls=0;
#include <string>
#include <cstring>
#include <cstdio>
using EventBits_t=int;
constexpr int ESP_OK=0,WIFI_IF_STA=1,WIFI_AUTH_OPEN=0,WIFI_ALL_CHANNEL_SCAN=1,WIFI_FAST_SCAN=0;
constexpr bool pdTRUE=true,pdFALSE=false;
#define pdMS_TO_TICKS(x) (x)
struct Network { std::string ssid,bssid; };
struct { bool remember_bssid=false; std::vector<Network> networks; } s_settings;
struct wifi_config_t {struct {uint8_t ssid[32],password[64],channel,bssid[6];bool bssid_set;
  int scan_method,failure_retry_cnt;struct {int authmode;} threshold;} sta;};
bool s_portal_cancelled=false,s_retry_saved=false;
int configs=0;
std::vector<int> reasons;
int esp_wifi_set_config(int,wifi_config_t*){++configs;return ESP_OK;}
void esp_wifi_disconnect(){}
static void vTaskDelay(int){}
static void on_wifi_event(void*,int,int32_t,void*);
void (*before_event)()=nullptr;
int esp_wifi_connect(){
  if(before_event)before_event();
  ++calls;
  if(reasons.empty())return ESP_OK;
  wifi_event_sta_disconnected_t event{reasons.front()};
  reasons.erase(reasons.begin());
  if(event.reason)on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&event);
  else on_wifi_event(nullptr,IP_EVENT,IP_EVENT_STA_GOT_IP,nullptr);
  return ESP_OK;
}
void xEventGroupClearBits(int,int bits){s_events&=~bits;}
void xEventGroupSetBits(int,int bits){s_events|=bits;}
int xEventGroupWaitBits(int,int mask,bool clear,bool,int){
  int bits=s_events&mask;
  if(clear)s_events&=~mask;
  return bits;
}
void esp_wifi_scan_get_ap_num(uint16_t*n){*n=3;}void esp_wifi_scan_get_ap_records(uint16_t*,wifi_ap_record_t*){}
#define ESP_LOGI(...) ((void)0)
'''
  connect=source[source.index("static bool connect_sta("):source.index("// Callers serialize provisioning")]
  return stub+body.replace('void *arg,','void *,')+connect

class Reconnect(unittest.TestCase):
 def test_setup_ssid_uses_softap_mac_and_four_uppercase_hex_digits(self):
  source=(ROOT/'main/network/wifi_manager.cpp').read_text()
  start=source.index('static void build_ap_ssid(')
  builder=source[start:source.index('static bool start_portal(',start)]
  stub=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
enum MacType { ESP_MAC_WIFI_SOFTAP };
std::string s_ap_ssid;
uint8_t high, low;
void esp_read_mac(uint8_t *mac, MacType type) {
  assert(type == ESP_MAC_WIFI_SOFTAP);
  mac[4] = high;
  mac[5] = low;
}
'''
  checks=r'''
int main() {
  high = 0x9e; low = 0x15; build_ap_ssid(); assert(s_ap_ssid == "Xiaoke-9E15");
  high = 0x00; low = 0x0a; build_ap_ssid(); assert(s_ap_ssid == "Xiaoke-000A");
}
'''
  with tempfile.TemporaryDirectory() as folder:
   path=Path(folder)/'ssid.cc'
   path.write_text(stub+builder+checks)
   binary=path.with_suffix('')
   subprocess.run(['clang++','-std=c++17',str(path),'-o',str(binary)],check=True)
   subprocess.run([str(binary)],check=True)

 def test_real_event_handler_across_provisioning_states(self):
  driver=station_driver((ROOT/'main/network/wifi_manager.cpp').read_text())
  scenarios=r'''
int main(){
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);assert(calls==0);
 s_reconnect_allowed=true;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);assert(calls==1);
 s_portal_active=true;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==1);
 s_portal_active=false;s_connecting=true;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==1);
 wifi_event_sta_disconnected_t event{WIFI_REASON_ASSOC_LEAVE};
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&event);assert(!s_events);
 event.reason=WIFI_REASON_AUTH_EXPIRE;
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&event);assert(s_events==AUTH_EXPIRED_BIT);
 s_events=0;event.reason=201;
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&event);assert(s_events==FAIL_BIT);
 s_events=0;s_portal_active=true;
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&event);assert(!s_events);s_portal_active=false;
 s_connecting=false;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==2);
 s_reconnect_allowed=false;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==2);
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_SCAN_DONE,nullptr);assert(s_scan_records.size()==3);
 on_wifi_event(nullptr,IP_EVENT,IP_EVENT_STA_GOT_IP,nullptr);assert(s_connected);
 // After RST several authentication exchanges can expire before GOT_IP.
 for(int expired=0;expired<=6;++expired) for(int outcome : {0,201,202}){
   calls=configs=0;s_connected=false;
   reasons.assign(expired,WIFI_REASON_AUTH_EXPIRE);
   reasons.push_back(outcome);
   bool online=connect_sta("saved","pass",8000);
   assert(online==(expired<6 && outcome==0));
   assert(configs==1 && calls==(expired<6?expired+1:6) && !s_connecting);
 }
 reasons={WIFI_REASON_AUTH_EXPIRE,0};calls=0;s_retry_saved=true;
 assert(!connect_sta("saved","pass",8000) && calls==1);
 reasons={WIFI_REASON_AUTH_EXPIRE,0};calls=0;s_retry_saved=false;s_portal_active=true;
 assert(!connect_sta("new","pass",8000,true) && calls==1);
}
'''
  with tempfile.TemporaryDirectory()as t:
   p=Path(t);(p/'test.cc').write_text(driver+scenarios);subprocess.run(['clang++','-std=c++17',str(p/'test.cc'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
 def test_phone_completion_uses_live_portal(self):
  source=(ROOT/'main/network/wifi_manager.cpp').read_text()
  finish=source[source.index("bool wifi_manager_finish_setup(void) {"):
                source.index("bool wifi_manager_show_setup(void) {")]
  stub=r"""
#include <atomic>
#include <cassert>
constexpr int PROVISIONED_BIT=4;
constexpr bool pdTRUE=true,pdFALSE=false;
std::atomic<bool> s_portal_active=false;
int s_events=0,stops=0;
void xEventGroupSetBits(int& events,int bits){events|=bits;}
int xEventGroupWaitBits(int& events,int bits,bool clear,bool,int ticks){
 assert(!ticks);
 const auto mask=events&bits;
 if(clear)events&=~bits;
 return mask;
}
void stop_portal(){++stops;s_portal_active=false;}
"""
  test=r"""
int main(){
 // Leaving the device prompt does not clear the portal's active session.
 s_portal_active=true;
 assert(!wifi_manager_finish_setup()&&s_portal_active&&!stops);
 s_events|=PROVISIONED_BIT;
 assert(wifi_manager_finish_setup()&&!s_portal_active&&stops==1);
 assert(!wifi_manager_finish_setup()&&!(s_events&PROVISIONED_BIT)&&stops==1);
}
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp)
   (p/'test.cc').write_text(stub+finish+test)
   subprocess.run(['clang++','-std=c++17',str(p/'test.cc'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
 def test_startup_saved_networks_and_manual_setup(self):
  source=(ROOT/'main/network/wifi_manager.cpp').read_text()
  startup=source[source.index('static uint8_t last_channel() {'):
                 source.index('bool wifi_manager_sync_time(void) {')]
  startup=startup[:startup.index('static bool begin_wifi_clock()')] + startup[startup.index('bool wifi_manager_retry_pending(void) {'):]
  sdk=r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
#include <ctime>
namespace hub_clock { constexpr std::time_t kFirstValidUtc = 1704067200; }
bool begin_wifi_clock() {return true;}

constexpr int ESP_OK=0, ESP_ERR_INVALID_STATE=1, WIFI_EVENT=2, ESP_EVENT_ANY_ID=-1,
    IP_EVENT=3, IP_EVENT_STA_GOT_IP=4, WIFI_STORAGE_RAM=0, WIFI_MODE_STA=0,
    WIFI_PS_MIN_MODEM=1, WIFI_PS_NONE=0;
bool first_error=false;
std::atomic<bool> s_retry_saved{false};
using esp_err_t=int;
using wifi_init_config_t=int;
#define WIFI_INIT_CONFIG_DEFAULT() 0
#define ESP_ERROR_CHECK(value) assert((value)==ESP_OK)
#define ESP_LOGI(...)
#define ESP_LOGE(...)
#define ESP_LOGW(...)
#define pdMS_TO_TICKS(ms) (ms)

namespace wifi_settings {
struct Network { std::string ssid, password; };
struct Settings {
  std::vector<Network> networks;
  int max_tx_power=62;
  bool sleep_mode=true;
};
Settings saved;
bool readable=true;
int rewrites=0;
bool Load(Settings &out) { out=saved; return readable; }
bool Save(const Settings &out) { saved=out; ++rewrites; return true; }
}
wifi_settings::Settings s_settings;
std::atomic<bool> s_connected=false;
std::atomic<bool> s_portal_active=false, s_reconnect_allowed=false;
bool portal_available=true;
bool handoff_ok=true;
int s_events=0, queued_bits=0, initialized=0, portals=0, starts=0, tx_power=0, power_save=0;
int64_t now=0;
std::string available, published_ssid, published_password;
struct Attempt { std::string ssid; int timeout; int64_t start; };
std::vector<Attempt> attempts;

int xEventGroupCreate(){return 1;}
void xEventGroupSetBits(int,int bits){queued_bits|=bits;}
int xEventGroupWaitBits(int,int bits,bool clear,bool,int ticks){
  const int ready=queued_bits&bits;
  if (clear) queued_bits&=~bits;
  if (!ready) now+=static_cast<int64_t>(ticks)*1000;
  return ready;
}
int esp_netif_init(){++initialized;return ESP_OK;}
int esp_event_loop_create_default(){return ESP_ERR_INVALID_STATE;}
void esp_netif_create_default_wifi_sta(){}
void esp_netif_create_default_wifi_ap(){}
int esp_wifi_init(wifi_init_config_t*){return ESP_OK;}
int esp_wifi_set_storage(int){return ESP_OK;}
void on_wifi_event(void*,int,int,void*){}
int esp_event_handler_register(int,int,void(*)(void*,int,int,void*),void*){return ESP_OK;}
int esp_wifi_set_mode(int){return ESP_OK;}
int esp_wifi_start(){++starts;return ESP_OK;}
int purges=0;
bool finish_interrupted_nvs_purge(){assert(starts>purges);++purges;return true;}
int esp_wifi_set_max_tx_power(int power){tx_power=power;return ESP_OK;}
int esp_wifi_set_ps(int ps){power_save=ps;return ESP_OK;}
int64_t esp_timer_get_time(){return now;}
void vTaskDelay(int ms){now+=static_cast<int64_t>(ms)*1000;}
struct wifi_scan_config_t {bool show_hidden;};
struct wifi_ap_record_t {const char *ssid;uint8_t primary;};
std::vector<wifi_ap_record_t> visible;
unsigned scans=0,cursor=0;
using nvs_handle_t=int;
constexpr int NVS_READONLY=0,NVS_READWRITE_PURGE=1;
uint8_t cached=0,used=0;
int writes=0;
int nvs_open(const char*,int,int*h){*h=1;return ESP_OK;}
void nvs_close(int){}
int nvs_get_u8(int,const char*,uint8_t*v){*v=cached;return ESP_OK;}
int nvs_set_u8(int,const char*,uint8_t v){cached=v;++writes;return ESP_OK;}
int nvs_commit(int){return ESP_OK;}
int esp_wifi_sta_get_ap_info(wifi_ap_record_t*ap){ap->primary=6;return ESP_OK;}
bool scan_failed=false;
int esp_wifi_scan_start(wifi_scan_config_t* config,bool blocking){
 assert(config->show_hidden && blocking); ++scans; cursor=0; return scan_failed?1:0;
}
int esp_wifi_scan_get_ap_num(uint16_t *count){*count=visible.size();return 0;}
int esp_wifi_scan_get_ap_record(wifi_ap_record_t *ap){*ap=visible.at(cursor++);return 0;}
void esp_wifi_clear_ap_list(){visible.clear();}
bool connect_sta(const char *ssid,const char *,int timeout,bool provisioning,uint8_t channel){
  assert(!provisioning);
  if (!scan_failed && std::string(ssid)=="home" && scans) assert(channel==6);
  used=channel;
  attempts.push_back({ssid,timeout,now});
  if (first_error && attempts.size()==1) {
    return false;
  }
  s_connected=available==ssid;
  now+=s_connected?1000:static_cast<int64_t>(timeout)*1000;
  return s_connected;
}
bool network_handoff_publish(const char *,const char *ssid,const char *password,const char *){
  published_ssid=ssid;published_password=password;return handoff_ok;
}
bool wifi_manager_configure(){
  ++portals;
  s_retry_saved=false;
  s_portal_active=portal_available;
  return portal_available;
}
void reset(){
  first_error=false;cached=0;writes=0;used=0;
  now=0;purges=starts=portals=queued_bits=0;visible.clear();scans=0;scan_failed=false;
  s_connected=s_reconnect_allowed=s_portal_active=false;
  s_retry_saved=false;
  portal_available=handoff_ok=wifi_settings::readable=true;
  attempts.clear();available.clear();published_ssid.clear();published_password.clear();
  wifi_settings::saved={};
  wifi_settings::rewrites=0;
}
'''
  cases=r'''
int main() {
  reset();
  assert(wifi_manager_start() && wifi_manager_portal_active());
  assert(now==0 && !scans && portals==1 && attempts.empty() && !wifi_manager_retry_pending());
  assert(!wifi_manager_is_connected());

  reset();
  wifi_settings::saved.networks={{"work","old"},{"home","new"}};
  wifi_settings::saved.sleep_mode=false;
  visible={{"home",6},{"other",7}};
  available="home";
  assert(wifi_manager_start() && wifi_manager_is_connected());
  assert(scans==1 && attempts.size()==1 && attempts[0].ssid=="home" && attempts[0].start==0);
  assert(portals==0 && initialized==1 && starts==1 && purges==1 && tx_power==62 && power_save==WIFI_PS_NONE);
  assert(published_ssid=="home" && published_password=="new" && s_reconnect_allowed);
  assert(wifi_settings::rewrites==0);

  reset();
  wifi_settings::saved.networks={{"home","new"}};
  available="home";
  handoff_ok=false;
  assert(!wifi_manager_start() && wifi_manager_is_connected() && portals==0);

  reset();
  wifi_settings::saved.networks={{"missing","bad"}};
  assert(!wifi_manager_start() && !wifi_manager_portal_active());
  assert(!scans && attempts.size()==1);
  assert(!portals && wifi_manager_retry_pending() && published_ssid.empty());

  reset();
  wifi_settings::saved.networks={{"work","old"},{"home","new"}};
  assert(!wifi_manager_start() && !wifi_manager_portal_active());
  assert(scans==1 && attempts.empty() && wifi_manager_retry_pending());
  visible={{"home",6}};available="home";
  assert(wifi_manager_start() && scans==2 && attempts.size()==1 && starts==1);
  assert(!wifi_manager_retry_pending() && !portals);
  for (int scenario : {0,1,2}) {
    reset();
    wifi_settings::saved.networks={{"work","old"},{"home","new"}};
    visible={{"home",6},{scenario==0?"work":"",1}};
    scan_failed=scenario==2;
    available="home";
    assert(wifi_manager_start() && wifi_manager_is_connected());
    assert(scans==1 && attempts.size()==2 && attempts[0].ssid=="work" && attempts[1].ssid=="home");
  }
  // No repeat on a failed first attempt. The runtime pass reuses the radio.
  reset(); first_error=true;
  wifi_settings::saved.networks={{"home","new"}};
  available="home";
  assert(!wifi_manager_start() && attempts.size()==1 && !portals && wifi_manager_retry_pending());
  assert(wifi_manager_start() && starts==1 && attempts.size()==2 && !wifi_manager_retry_pending());
  assert(!used && cached==6 && writes==1 && wifi_settings::rewrites==0);
  for (int hint : {6,11}) {
    reset();cached=hint;available="home";
    wifi_settings::saved.networks={{"home","new"}};
    assert(wifi_manager_start() && attempts.size()==1 && !scans && !portals);
    assert(used==hint && cached==6 && writes==(hint!=6));
  }
  // Earlier association attempts cannot take time away from a later profile.
  reset();
  scan_failed=true;
  for (int i=0; i<10; ++i)
    wifi_settings::saved.networks.push_back({std::to_string(i),"secret"});
  available="9";
  assert(wifi_manager_start() && wifi_manager_is_connected());
  assert(attempts.size()==10 && published_ssid==available && portals==0);
  reset();
  wifi_settings::readable=false;
  assert(!wifi_manager_start() && starts==0 && portals==0 && attempts.empty());

  reset();
  portal_available=false;
  assert(!wifi_manager_start() && !wifi_manager_portal_active() && portals==1);
}
'''
  with tempfile.TemporaryDirectory() as directory:
   work=Path(directory)
   program=work/'wifi_startup.cpp'
   program.write_text(sdk+startup+cases)
   subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror',str(program),
                   '-o',str(work/'wifi_startup')],check=True)
   subprocess.run([str(work/'wifi_startup')],check=True)

if __name__=='__main__':unittest.main()
