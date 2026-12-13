#include "install_geometry_stubs.hpp"
#include "app_manager/AppRegistry.hpp"
#include "app_manager/AppDisplayPartition.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>

constexpr uint8_t ESP_PARTITION_TYPE_ANY=255, ESP_PARTITION_SUBTYPE_APP_OTA_MIN=16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX=32;
constexpr char APP_PARTITION_NAME[]="app";
#define ESP_LOGW(...) ((void)0)
using nvs_handle_t = int;
constexpr int NVS_READONLY=1, NVS_READWRITE_PURGE=2, ESP_ERR_NVS_NOT_FOUND=3;
void *esp_flash_default_chip = &fixed;
std::vector<esp_partition_info_t> table;
std::vector<esp_partition_t> loaded;
AppRegistry registry;
std::vector<uint8_t> flash;
std::vector<bool> allowed, erased;
bool factory=true, active=false, marker=false, namespace_exists=true;
std::string busy;
enum class Fault { None, Open, Find, Table, Registry, Size, Read, Erase, Verify, ReadBack, Display, Purge, Commit };
Fault fault;
int handles=0, iterators=0, reads=0, erases=0, progress_value=-1;
struct AppManager { bool running_from_factory() const {return factory;} } manager;
bool core_update_active() {return active;}
const esp_partition_t *esp_ota_get_running_partition() {return factory ? &fixed[3] : nullptr;}
int esp_flash_get_physical_size(void*,uint32_t* n) {
    *n=physical_flash-(fault==Fault::Size?kSector:0);return ESP_OK;
}
int nvs_open(const char *ns,int mode,int *h) {
    assert(!strcmp(ns,"xiaoke_handoff"));
    if (fault==Fault::Open) return -1;
    if (!namespace_exists && mode==NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND;
    ++handles;*h=mode;return ESP_OK;
}
void nvs_close(int){assert(--handles==0);}
int nvs_find_key(int h,const char *key,void*) {
    assert(h==NVS_READONLY);
    if(fault==Fault::Find) return -1;
    return (busy==key || (marker&&!strcmp(key,"pool_clean_v1"))) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}
int nvs_erase_key(int h,const char *key) {
    assert(h==NVS_READWRITE_PURGE && !strcmp(key,"pool_clean_v1"));
    for(size_t s=0;s<allowed.size();++s)
        if(allowed[s]) assert(std::all_of(flash.begin()+s*kSector,flash.begin()+(s+1)*kSector,[](auto b){return b==255;}));
    return ESP_OK;
}
int nvs_purge_all(int) {
    return fault==Fault::Purge ? -1 : ESP_OK;
}
int nvs_commit(int) {
    if(fault==Fault::Commit) return -1;
    marker=false;return ESP_OK;
}
size_t esp_partition_find(int,int,const char*) {if(loaded.empty())return 0;++iterators;return 1;}
const esp_partition_t *esp_partition_get(size_t i) {return &loaded.at(i-1);}
void esp_partition_iterator_release(size_t) {assert(--iterators==0);}
size_t esp_partition_next(size_t i) {
    if(i<loaded.size())return i+1;
    esp_partition_iterator_release(i);return 0;
}
namespace partition_table {
bool ReadChecksummed(RawTable &out,int &n) {
    if(fault==Fault::Table)return false;
    n=table.size();std::copy(table.begin(),table.end(),out.begin());return true;
}
}
bool app_registry_load(AppRegistry *out) {*out=registry;return fault!=Fault::Registry;}
bool app_registry_retire_legacy_display() {return fault!=Fault::Display;}
void vTaskDelay(int) {}
void progress(unsigned pct) {assert(pct<=100 && int(pct)>progress_value);progress_value=pct;}
int esp_flash_read(void*,void *out,uint32_t at,uint32_t n){
    assert(n==kSector && at%kSector==0 && allowed.at(at/kSector));
    ++reads;
    if(fault==Fault::Read || (fault==Fault::ReadBack && erased[at/kSector]))return -1;
    memcpy(out,flash.data()+at,n);return ESP_OK;
}
int esp_flash_erase_region(void*,uint32_t at,uint32_t n) {
    assert(n && n%kSector==0 && at%kSector==0 && at/kAppAlignment==(at+n-1)/kAppAlignment);
    if(++erases==2 && fault==Fault::Erase)return -1;
    for(uint32_t p=at;p<at+n;p+=kSector) {
        assert(allowed.at(p/kSector) && !erased.at(p/kSector));
        assert(!std::all_of(flash.begin()+p,flash.begin()+p+kSector,[](auto b){return b==255;}));
        erased[p/kSector]=true;
    }
    if(fault!=Fault::Verify)memset(flash.data()+at,255,n);
    return ESP_OK;
}
#include "migration.inc"

void add(const char *name,uint8_t type,uint8_t subtype,uint32_t at,uint32_t n){
    esp_partition_info_t e{};
    e.magic=ESP_PARTITION_MAGIC;e.type=type;e.subtype=subtype;e.pos={at,n};
    strcpy(reinterpret_cast<char*>(e.label),name);table.push_back(e);
    esp_partition_t p{type,subtype,at,n,{}};
    strcpy(p.label,name);p.flash_chip=esp_flash_default_chip;loaded.push_back(p);
    std::fill(allowed.begin()+at/kSector,allowed.begin()+(at+n)/kSector,false);
}
void reset(uint32_t size=0x400000){
    fault=Fault::None;marker=active=false;namespace_exists=factory=true;busy.clear();
    legacy_pool::completed=false;
    reads=erases=0;progress_value=-1;physical_flash=size;
    table.clear();loaded.clear();registry={};
    flash.assign(size,0x5a);
    erased.assign(size/kSector,false);allowed.assign(size/kSector,true);
    for(const auto &p:fixed) add(p.label,p.type,p.subtype,p.address,p.size);
    const auto begin=fixed[3].address+fixed[3].size;
    std::fill_n(allowed.begin(),begin/kSector,false);
}
void setup(uint32_t size=0x400000) {
    reset(size);
    auto &app=registry.apps[registry.count++];
    app.valid=1;app.address=0x1a0000;app.size=0x21000;app.subtype=16;
    strcpy(app.label,"slot");app.data_count=1;strcpy(app.data_labels[0],"save");
    add("save",1,2,0x1d1000,0x6000);
    add(app.label,0,app.subtype,app.address,app.size);
    add(app_display_partition::label(app.address).data(),1,0x40,0x194000,0x2000);
    for(size_t i=0;i<allowed.size();++i)if(allowed[i] && i%3==0) {
        memset(flash.data()+i*kSector,255,kSector);
        if(i%9==0)flash[(i+1)*kSector-1]=0;
    }
}
void run(){
    progress_value=-1;
    http_reclaim_legacy_storage(&manager,progress);
    assert(handles==0 && iterators==0);
}
void blocked() {run();assert(!reads&&!erases&&!legacy_pool::completed);}
void complete(){
    const auto before=flash;
    run();assert(legacy_pool::completed&&!marker);
    for(size_t i=0;i<flash.size();++i) assert(flash[i]==(allowed[i/kSector]?255:before[i]));
    const auto count=reads;run();assert(reads==count);
}
#define XIAOKE_OTA_IMAGE_IDENTITY XIAOKE_OTA_LEGACY
constexpr char DEVICE_OTA_URL[] = "https://test.invalid/ota";
struct InstallTask {};
struct Board {
    static Board GetInstance() { return {}; }
    const char *name() const { return "board"; }
};
namespace query_value {
std::string encode(const char *value) { return value; }
}
const char *http_base_code() { return "launcher-code"; }
const char *i18n_current_lang() { return "en"; }
const char *http_ui_theme() { return "light"; }
bool wifi_ready = true;
bool account_ready = true;
int ota_requests = 0;
bool wifi_manager_update_storage_ready() { return wifi_ready; }
bool market_auth_update_storage_ready() { return account_ready; }
bool fetch_manifest(const char *url, void *, void *, const InstallTask *, ManifestApp *) {
    assert(std::string(url).find("&ota_identity=1%2C2&ota_cleanup=1") != std::string::npos);
    ++ota_requests;
    return true;
}
#include "ota_resume.inc"

void verify_ota_gate() {
    ManifestApp app{};
    app.is_base = true;
    app.ota_identity = XIAOKE_OTA_LAUNCHER_CODE;
    strcpy(app.id, "launcher");
    strcpy(app.version, "9.0.2");
    strcpy(app.sha256, "hash");
    PendingLayout pending{};
    strcpy(pending.app_id, app.id);
    strcpy(pending.release_version, app.version);
    strcpy(pending.artifact_sha256, app.sha256);

    setup();
    assert(!http_check_ota(&app, nullptr));
    assert(!matches_cleaned_transition(app, pending));
    complete();
    assert(http_check_ota(&app, nullptr));

    memcpy(pending.transition_cleanup_proof, kTransitionCleanupProof, sizeof(kTransitionCleanupProof));
    legacy_pool::completed = false;  // Factory restarted to load the staging partition.
    assert(!http_check_ota(&app, nullptr));
    assert(matches_cleaned_transition(app, pending));
    assert(fetch_ota(&app, nullptr, matches_cleaned_transition(app, pending)));
    wifi_ready = false;
    assert(!fetch_ota(&app, nullptr, true));
    wifi_ready = true;
    account_ready = false;
    assert(!fetch_ota(&app, nullptr, true));
    account_ready = true;

    pending.version = PendingLayout::Downloading;
    assert(!matches_cleaned_transition(app, pending));
    pending.version = PendingLayout::Staged;
    pending.install_user = 1;
    assert(!matches_cleaned_transition(app, pending));
    pending.install_user = 0;
    app.is_base = false;
    assert(!matches_cleaned_transition(app, pending));
    app.is_base = true;
    app.ota_identity = XIAOKE_OTA_LEGACY;
    assert(!matches_cleaned_transition(app, pending));
    app.ota_identity = XIAOKE_OTA_LAUNCHER_CODE;
    app.sha256[0] = 'c';
    assert(!fetch_ota(&app, nullptr, matches_cleaned_transition(app, pending)));
    assert(ota_requests == 2);
}

int main() {
    verify_ota_gate();
    for(auto size:{4u,8u,16u,32u}){setup(size<<20);complete();}
    reset();namespace_exists=false;add("app",0,16,0x180000,0x100000);complete();
    reset();std::fill(flash.begin(),flash.end(),255);complete();assert(!erases);
    reset();add("app",0,16,0x180000,0x280000);complete();assert(!reads);
    for(auto key:{"pending_v3","layout_v3","install_phase"}){setup();busy=key;blocked();}
    for(auto f:{Fault::Open,Fault::Find,Fault::Table,Fault::Registry,Fault::Size}){setup();fault=f;blocked();}
    setup();active=true;blocked();
    setup();factory=false;blocked();
    setup();registry.apps[0].address+=kAppAlignment;blocked();
    setup();strcpy(registry.apps[0].data_labels[0],"gone");blocked();
    setup();table[3].pos.size-=kSector;blocked();
    setup();table.back().pos.offset=table[4].pos.offset;blocked();
    setup();loaded.pop_back();blocked();
    setup();loaded.back().size+=kSector;blocked();
    setup();add("unexpected",1,2,0x200000,0x1000);blocked();
    setup();registry.count=0;blocked();
    setup();marker=true;complete();
    for(auto f:{Fault::Read,Fault::Erase,Fault::Verify,Fault::ReadBack,Fault::Display,Fault::Purge,Fault::Commit}){
        setup();marker=true;fault=f;run();assert(!legacy_pool::completed);
        if(f==Fault::Verify)std::fill(erased.begin(),erased.end(),false);
        fault=Fault::None;complete();
    }
    puts("Verified offline cleanup, failure deferral, retry, geometry and marker retirement");
}
