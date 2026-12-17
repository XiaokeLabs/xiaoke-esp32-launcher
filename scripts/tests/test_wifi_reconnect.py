"""Execute the production event handler: no credentials/portal must not block scans."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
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
  source=(ROOT/'main/network/wifi_manager.cpp').read_text();body=source[source.index('static void on_wifi_event'):source.index('static esp_err_t send_json')]
  stub=r'''
#include <atomic>
#include <mutex>
#include <vector>
#include <cstdint>
#include <cassert>
using esp_event_base_t=int;
constexpr int WIFI_EVENT=1,IP_EVENT=2,WIFI_EVENT_STA_START=1,WIFI_EVENT_STA_DISCONNECTED=2,WIFI_EVENT_SCAN_DONE=3,IP_EVENT_STA_GOT_IP=4,CONNECTED_BIT=1;
std::atomic<bool>s_connected{false},s_connecting{false},s_portal_active{false},s_reconnect_allowed{false};
struct wifi_ap_record_t{};std::vector<wifi_ap_record_t>s_scan_records;std::mutex s_scan_mu;int s_events=0,calls=0;
void esp_wifi_connect(){++calls;}void xEventGroupClearBits(int,int){}void xEventGroupSetBits(int,int){}
void esp_wifi_scan_get_ap_num(uint16_t*n){*n=3;}void esp_wifi_scan_get_ap_records(uint16_t*,wifi_ap_record_t*){}
#define ESP_LOGI(...) ((void)0)
'''
  scenarios=r'''
int main(){
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);assert(calls==0);
 s_reconnect_allowed=true;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);assert(calls==1);
 s_portal_active=true;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==1);
 s_portal_active=false;s_connecting=true;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_START,nullptr);on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==1);
 s_connecting=false;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==2);
 s_reconnect_allowed=false;on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,nullptr);assert(calls==2);
 on_wifi_event(nullptr,WIFI_EVENT,WIFI_EVENT_SCAN_DONE,nullptr);assert(s_scan_records.size()==3);
 on_wifi_event(nullptr,IP_EVENT,IP_EVENT_STA_GOT_IP,nullptr);assert(s_connected);
}
'''
  with tempfile.TemporaryDirectory()as t:
   p=Path(t);(p/'test.cc').write_text(stub+body+scenarios);subprocess.run(['clang++','-std=c++17',str(p/'test.cc'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
 def test_setup_signal_and_phone_completion_use_live_portal(self):
  source=(ROOT/'main/network/wifi_manager.cpp').read_text()
  start=source.index("bool wifi_manager_trying_saved_networks(void) {")
  request=source[start:source.index("bool wifi_manager_start(void)",start)]
  finish=source[source.index("bool wifi_manager_finish_setup(void) {"):
                source.index("bool wifi_manager_show_setup(void) {")]
  stub=r"""
#include <atomic>
#include <cassert>
constexpr int FAIL_BIT=2,PROVISIONED_BIT=4;
constexpr bool pdTRUE=true,pdFALSE=false;
std::atomic<bool> s_starting=false,s_connected=false,s_startup_setup_requested=false,s_portal_active=false;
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
 assert(!wifi_manager_request_startup_setup());
 assert(!s_events&&!s_startup_setup_requested);
 s_starting=true;
 assert(wifi_manager_request_startup_setup());
 assert(s_startup_setup_requested&&(s_events&FAIL_BIT));
 s_startup_setup_requested=false;
 s_connected=true;
 assert(!wifi_manager_request_startup_setup()&&!s_startup_setup_requested);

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
   (p/'test.cc').write_text(stub+request+finish+test)
   subprocess.run(['clang++','-std=c++17',str(p/'test.cc'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
 def test_startup_saved_networks_timeout_and_manual_setup(self):
  source=(ROOT/'main/network/wifi_manager.cpp').read_text()
  startup=source[source.index('bool wifi_manager_trying_saved_networks(void) {'):
                 source.index('bool wifi_manager_sync_time(void) {')]
  sdk=r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

constexpr int ESP_OK=0, ESP_ERR_INVALID_STATE=1, WIFI_EVENT=2, ESP_EVENT_ANY_ID=-1,
    IP_EVENT=3, IP_EVENT_STA_GOT_IP=4, WIFI_STORAGE_RAM=0, WIFI_MODE_STA=0,
    WIFI_PS_MIN_MODEM=1, WIFI_PS_NONE=0, FAIL_BIT=2;
constexpr bool pdTRUE=true, pdFALSE=false;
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
std::atomic<bool> s_starting=false, s_connected=false, s_startup_setup_requested=false;
std::atomic<bool> s_portal_active=false, s_reconnect_allowed=false;
bool s_saved_attempt_failed=false, configured_after_failure=false, portal_available=true;
bool handoff_ok=true, request_in_connect=false, late_ip=false;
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
bool wifi_manager_request_startup_setup(void);
bool connect_sta(const char *ssid,const char *,int timeout){
  assert(s_starting);
  attempts.push_back({ssid,timeout,now});
  if (request_in_connect) {
    assert(wifi_manager_request_startup_setup());
    s_connected=late_ip; // association may finish while the user requests setup
    return s_connected;
  }
  s_connected=available==ssid;
  now+=s_connected?1000:static_cast<int64_t>(timeout)*1000;
  return s_connected;
}
bool network_handoff_publish(const char *,const char *ssid,const char *password,const char *){
  published_ssid=ssid;published_password=password;return handoff_ok;
}
bool wifi_manager_configure(){
  assert(!s_starting);
  ++portals;
  configured_after_failure=s_saved_attempt_failed;
  s_portal_active=portal_available;
  return portal_available;
}
void reset(){
  now=0;purges=starts=portals=queued_bits=0;
  s_connected=s_reconnect_allowed=s_portal_active=false;
  s_starting=s_startup_setup_requested=false;
  configured_after_failure=late_ip=request_in_connect=false;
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
  assert(now==1500000 && portals==1 && attempts.empty() && !configured_after_failure);
  assert(!wifi_manager_is_connected() && !wifi_manager_request_startup_setup());

  reset();
  wifi_settings::saved.networks={{"work","old"},{"home","new"}};
  wifi_settings::saved.sleep_mode=false;
  available="home";
  assert(wifi_manager_start() && wifi_manager_is_connected());
  assert(attempts.size()==2 && attempts[0].ssid=="work" && attempts[1].ssid=="home");
  assert(attempts[1].start==8000000 && attempts[1].timeout==8000);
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
  assert(wifi_manager_start() && wifi_manager_portal_active());
  assert(now==60000000 && attempts.size()==7 && attempts.back().timeout==6000);
  assert(portals==1 && configured_after_failure && published_ssid.empty());

  for (const bool overlaps_ip : {false,true}) {
    reset();
    wifi_settings::saved.networks={{"work","old"},{"home","new"}};
    request_in_connect=true;
    late_ip=overlaps_ip;
    assert(wifi_manager_start() && wifi_manager_portal_active());
    assert(!wifi_manager_is_connected() && attempts.size()==1 && portals==1);
    assert(!configured_after_failure && published_ssid.empty());
  }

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
