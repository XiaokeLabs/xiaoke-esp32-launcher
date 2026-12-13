"""Exercise production current-format registry with a bounded transactional NVS adapter."""
from pathlib import Path
import shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
class RegistryStorageTest(unittest.TestCase):
    def test_compact_current_format_capacity_and_failure_boundaries(self):
        with tempfile.TemporaryDirectory()as folder:
            p=Path(folder)
            shutil.copyfile(ROOT/'scripts/tests/registry_nvs_fixture.hpp', p/'nvs.h')
            (p/'esp_partition.h').write_text(r'''#pragma once
#include <cstdint>
constexpr int ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
constexpr int ESP_PARTITION_SUBTYPE_ANY=255,ESP_PARTITION_SUBTYPE_APP_OTA_MIN=16,ESP_PARTITION_SUBTYPE_APP_OTA_MAX=32;
struct esp_partition_t{uint32_t address,size;uint8_t subtype;};
const esp_partition_t*esp_partition_find_first(int,int,const char*);
''')
            (p/'test.cc').write_text(r'''
#include "app_manager/AppRegistry.hpp"
#include "app_manager/RegistryStorage.hpp"
#include "esp_partition.h"
#include "nvs.h"
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>
esp_partition_t factory{0x20000,0x1c0000,0},app{0x1e0000,0x240000,16};
const esp_partition_t*esp_partition_find_first(int,int subtype,const char*){return subtype==0?&factory:&app;}
unsigned device_card_icon_side(){return 16;}
AppRegistry initial(){AppRegistry r;r.count=1;auto&a=r.apps[0];a.valid=1;a.install_id[0]=1;a.subtype=16;a.address=app.address;a.size=app.size;strcpy(a.id,"xiaozhi");strcpy(a.name,"Xiaozhi");strcpy(a.label,"app");strcpy(a.version,"2.5.3");return r;}
void reset(){
  durable.clear();pending.clear();write_budget=512;last_write=0;
  commits=fail_commit=open_error=erase_error=purge_error=write_error=erases=0;
  Bytes encoded(sizeof(AppRegistry));
  const size_t size=registry_storage::encode(initial(),encoded.data(),encoded.size());
  assert(size>0);encoded.resize(size);durable["registry_v2"]=encoded;
}
void coexistence_and_restart(int fault, bool remove_first) {
  reset();
  durable["xiaoke_net/ssid"] = {1, 2, 3};
  durable["wifi/settings"] = {4, 5, 6};
  ManifestApp release{};
  strcpy(release.id, "counter");
  strcpy(release.version, "1.0.0");
  strcpy(release.name, "Counter");
  strcpy(release.description, "Offline test counter");
  uint8_t install_id[16]{0xa3};
  const auto prior = durable;
  const uint32_t address = app.address + app.size;
  if (fault == 1) write_error = 4357;
  if (fault == 2) fail_commit = 1;
  if (fault) {
    assert(!app_registry_upsert(release, "counter-slot", 17, address, 0x40000, nullptr, 0, install_id));
    assert(durable == prior);
    write_budget = 1024;
    write_error = 0;
    fail_commit = 0;
  } else {
    write_budget = 1024;
  }
  assert(app_registry_upsert(release, "counter-slot", 17, address, 0x40000, nullptr, 0, install_id));
  AppRegistry after_restart;
  assert(app_registry_load(&after_restart) && after_restart.count == 2);
  auto* other = app_registry_find(after_restart, "counter");
  assert(other && other->address == address && !strcmp(other->version, release.version));
  assert(!memcmp(install_id, other->install_id, sizeof(install_id)));
  char summary[64];
  assert(app_registry_summary(*other, summary, sizeof(summary)) && !strcmp(summary, release.description));
  const char* removed = remove_first ? "xiaozhi" : "counter";
  const char* retained = remove_first ? "counter" : "xiaozhi";
  const char* remembered = remove_first ? removed : retained;
  durable["app-info/last_app_id"] = Bytes(remembered, remembered + strlen(remembered) + 1);
  assert(app_registry_remove(removed));
  assert(durable.count("app-info/last_app_id") == !remove_first);
  assert(app_registry_load(&after_restart) && after_restart.count == 1);
  assert(!app_registry_find(after_restart, removed) && app_registry_find(after_restart, retained));
  assert(durable["xiaoke_net/ssid"] == prior.at("xiaoke_net/ssid"));
  assert(durable["wifi/settings"] == prior.at("wifi/settings"));
}
void card_icon_states_survive_reopen() {
  reset();
  const auto original = initial().apps[0];
  CardIcon stored;
  const auto read = [](const InstalledAppRecord &app, CardIcon &icon) {
    InstalledDisplay display;
    app_registry_display(app, display);
    icon = display.icon;
  };
  const auto save = [](const InstalledAppRecord &app, const CardIcon &icon) {
    app_registry_save_display(app, "", "", &icon);
  };
  read(original, stored);
  assert(stored.state == CardIcon::Unspecified);
  CardIcon missing;
  missing.state = CardIcon::Missing;
  save(original, missing);
  read(original, stored);
  assert(stored.state == CardIcon::Missing && !stored.data);
  save(original, {});
  read(original, stored);
  assert(stored.state == CardIcon::Missing);
  auto updated = original;
  strcpy(updated.version, "2.5.4");
  read(updated, stored);
  assert(stored.state == CardIcon::Unspecified);
  CardIcon available;
  available.state = CardIcon::Available;
  available.side = device_card_icon_side();
  const auto bytes = CardIcon::bytes(available.side);
  available.data.reset(new uint8_t[bytes]{});
  available.data[bytes - 1] = 0xed;
  write_budget = 1024;
  save(updated, available);
  save(updated, missing);
  read(updated, stored);
  assert(stored.state == CardIcon::Available && stored.side == available.side && stored.data[bytes - 1] == 0xed);
  auto reinstall=updated;
  ++reinstall.install_id[0];
  read(reinstall, stored);
  assert(stored.state==CardIcon::Unspecified);
  read(original, stored);
  assert(stored.state == CardIcon::Unspecified);
  assert(app_registry_remove(original.id));
  read(updated, stored);
  assert(stored.state == CardIcon::Unspecified);
}
void removal_retries_display_cleanup() {
  reset();
  durable["icon/app"] = {2};
  durable["icon/other"] = {3};
  erase_error = 7;
  AppRegistry registry;
  assert(!app_registry_remove("xiaozhi"));
  assert(app_registry_load(&registry) && registry.count == 1);
  assert(durable.count("icon/app"));
  erase_error = 0;
  purge_error = 7;
  assert(!app_registry_remove("xiaozhi"));
  assert(app_registry_load(&registry) && registry.count == 1);
  assert(durable.count("icon/app"));
  purge_error = 0;
  fail_commit = commits + 1;
  assert(!app_registry_remove("xiaozhi"));
  assert(app_registry_load(&registry) && registry.count == 1);
  assert(durable.count("icon/app"));
  fail_commit = 0;
  assert(app_registry_remove("xiaozhi"));
  assert(app_registry_load(&registry) && registry.count == 0);
  assert(!durable.count("icon/app") && durable.count("icon/other"));
}
int main(){
 removal_retries_display_cleanup();
 reset();AppRegistry r;assert(app_registry_load(&r)&&r.count==1&&r.version==XIAOKE_APP_REGISTRY_VERSION);assert(app_registry_save(r));assert(last_write==61);assert(erases==0);
 assert(app_registry_load(&r)&&r.count==1&&!strcmp(r.apps[0].name,"Xiaozhi"));
 for(int failure:{1,2}){
  reset();assert(app_registry_load(&r));auto prior=durable["registry_v2"];strcpy(r.apps[0].name,"Changed");if(failure==1)write_error=4357;else fail_commit=1;
  assert(!app_registry_save(r));assert(durable["registry_v2"]==prior&&erases==0);
  assert(app_registry_load(&r)&&!strcmp(r.apps[0].name,"Xiaozhi"));write_error=fail_commit=0;assert(app_registry_save(r));
 }
 reset();auto missing_id=initial();memset(missing_id.apps[0].install_id,0,16);
 assert(!app_registry_save(missing_id) && commits==0);
 auto& missing=durable["registry_v2"];missing[17]&=0x7f;missing.resize(missing.size()-16);
 assert(!app_registry_load(&r)&&!r.count);
 // Unsupported formats cannot change current NVS contents.
 reset();auto old=initial();old.version=1;auto*oldBytes=(const unsigned char*)&old;
 durable["registry_v1"]=Bytes(oldBytes,oldBytes+sizeof(old));durable.erase("registry_v2");
 assert(app_registry_load(&r)&&r.count==0&&commits==0&&erases==0);
 durable["registry_v2"]=Bytes(oldBytes,oldBytes+offsetof(AppRegistry,apps)+sizeof(InstalledAppRecord));
 assert(!app_registry_load(&r)&&r.count==0&&commits==0&&erases==0);
 old.version=2;
 durable["registry_v2"]=Bytes(oldBytes,oldBytes+offsetof(AppRegistry,apps)+sizeof(InstalledAppRecord));
 assert(!app_registry_load(&r)&&r.count==0&&commits==0&&erases==0);
 reset();durable["registry_v2"]=Bytes{3,0,0,0};assert(!app_registry_load(&r)&&r.count==0);
 reset();durable["registry_v2"][4]=17;assert(!app_registry_load(&r));
 reset();open_error=7;assert(!app_registry_load(&r));open_error=ESP_ERR_NVS_NOT_FOUND;assert(app_registry_load(&r)&&r.count==0);
 reset();assert(app_registry_load(&r));assert(app_registry_remove("xiaozhi"));assert(last_write==8);assert(app_registry_load(&r)&&r.count==0);
 reset();assert(app_registry_load(&r));r.count=16;for(size_t i=0;i<16;++i){r.apps[i]=r.apps[0];snprintf(r.apps[i].id,sizeof(r.apps[i].id),"a%u",unsigned(i));snprintf(r.apps[i].label,sizeof(r.apps[i].label),"a%u",unsigned(i));r.apps[i].address=0x1e0000+i*0x10000;r.apps[i].size=0x10000;}
 write_budget=900;assert(app_registry_save(r));assert(last_write<900);assert(app_registry_load(&r)&&r.count==16);
 reset();assert(app_registry_load(&r));r.apps[0].data_count=2;strcpy(r.apps[0].data_labels[0],"roms");strcpy(r.apps[0].data_labels[1],"settings");
 assert(app_registry_save(r));const auto encoded=durable["registry_v2"];
 assert(app_registry_load(&r)&&r.apps[0].data_count==2&&!strcmp(r.apps[0].data_labels[1],"settings"));
 for(size_t n=0;n<encoded.size();++n){
  durable["registry_v2"]=Bytes(encoded.begin(),encoded.begin()+n);
  assert(!app_registry_load(&r)&&r.count==0);
 }
 durable["registry_v2"]=encoded;durable["registry_v2"].push_back(0);assert(!app_registry_load(&r)&&r.count==0);
 durable["registry_v2"]=encoded;durable["registry_v2"][0]=XIAOKE_APP_REGISTRY_VERSION+1;assert(!app_registry_load(&r)&&r.count==0);
 for (int fault : {0, 1, 2})
   for (bool remove_first : {false, true}) coexistence_and_restart(fault, remove_first);
 card_icon_states_survive_reopen();
}
''')
            subprocess.run([shutil.which('c++'),'-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-DXIAOKE_CARD_ARTWORK=1','-I'+str(p),'-I'+str(ROOT/'main/app_manager'),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/manifest'),str(ROOT/'scripts/tests/local_display_no_flash.cc'),str(ROOT/'main/app_manager/AppRegistry.cpp'),str(p/'test.cc'),'-o',str(p/'test')],check=True)
            subprocess.run([str(p/'test')],check=True,timeout=10)
